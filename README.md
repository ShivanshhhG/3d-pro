# Battleworld: The Last Stand

A single-player PC adventure about an armoured pilot who reunites six allies across fractured worlds.

[Campaign and first playable milestone](Docs/Design.md)

## Project status

Initial Unreal Engine 5.9 C++ project with Blueprint support. It opens on the engine's empty Entry map. The Harbour Run prototype spawns at play time.

## Windows setup

1. Install Unreal Engine 5.9, Visual Studio 2022 with Game development with C++ and a Windows SDK, and Git LFS.
2. Run `git lfs install` and `git lfs pull` in the clone.
3. Right-click `LastStand.uproject` and generate Visual Studio project files.
4. Build LastStandEditor in Development Editor for Win64, then open the project.

Commit source, configuration and content. Git LFS handles Unreal assets, maps, FBX models and WAV audio.

## Mac setup

With Unreal Engine 5.9, Xcode and the Metal Toolchain installed, run `bash StartMac.command` from this directory to build and launch the editor. The script expects Epic’s default install location. Set UE_ENGINE_DIR to the Engine folder for a custom install.

## Harbour Run

Close the editor before rebuilding. Press Play in the Entry map and click the viewport. The city spawns at runtime. The pilot uses articulated procedural armour and the target is an orange cube. This course tests movement and aiming.

| Action | Keyboard | Gamepad |
|---|---|---|
| Move and look | WASD and mouse or arrow keys | Left and right sticks |
| Toggle flight | F | Y |
| Jump or climb | Space | A |
| Descend | Q | B |
| Boost | Left Shift | Left bumper |
| Fire | Left click or E | Right trigger |
| Retry | R | Menu |

Climb to the cyan ring, hit the orange cube and drop onto the mint pad by switching off flight. Stop and press Play again for a new run.

### First art exercise

Outside Play mode, use File > Save Current Level As to save a project copy under /Game/Maps/HarbourArt. Place a cube at X 0, Y -950, Z 200 with scale 1, 1, 4 as a rooftop antenna. Save and press Play to check the silhouette. The runtime course uses world coordinates, so leave the Player Start in place. Reopen HarbourArt manually after restarting. Entry remains the default map.

### Direct play on macOS

Quit Unreal Editor, then run `bash PlayMac.command` from the clone. This builds the editor module and launches a standalone session using the installed editor and the explicit Harbour mode. Keep Terminal open for log output. Quit with Command-Q. Use StartMac.command separately when editing maps.

## Input check

Click the game window once. Hold W on the street. MOVE INPUT should appear under the speed display, even against a wall. Tap F to switch to FLIGHT. Use W with the up/down arrows to steer vertically, or climb with Space and descend with Q. E also fires without using a trackpad button.

### Daylight and storm presets

Daylight is the default in both Play and the editor. The sun lights the city from the northeast. A cool fill, teal distance fog, moving cloud banks and a fixed filmic exposure keep the skyline readable as you turn. Run `bash PlayMac.command --storm` to play under the eclipse with cycling rain, wet roads and lightning. For a direct editor launch the flag is `-HarborStorm`.

The Mac launcher runs the Unreal Python material builder on first use, when a required material is missing or when the style sources change. It uses the bundled Python editor plugin. The first run can take longer during shader compilation. Keep edits in `Tools/Materials.py` and the corresponding `.usf` files. The builder refreshes the affected graphs in place under `Content/HarborGenerated` and reuses unrelated materials. A compilation error stops setup before the launcher marks it complete. Build these local assets before cooking on another platform.

### Visual checks

1. Stand under a market tree, look up and watch the upper branches and leaf tips sway. The trunk base and flower boxes should stay planted.
2. Fly toward the cyan gate. Its gold markers and inner ticks rotate in opposite directions. Crossing the gate clears it. Aim at the orange target and hold **E** or left click to see the white-gold beam, plasma strands, expanding rings and star sparks.
3. Fly low over West Beach and the channel bridge. Look for white foam tracking the sand and pillar bases, turquoise over the shelves and deeper blue over open water. Entering the water still resets the pilot.
4. Hold **C** to face the camera and inspect the suit. Release it and fly past rooftops to check the outline fade. The sky side of the skyline should stay clear.

### Cel shading and outlines

`Alloy` and `CityTint` read the existing `Color` parameter. `CrowdPaint` and `MarketLeaves` read vertex colours. The materials calculate three bands from the atmosphere sun direction and send the result to unlit emissive output. This keeps the colours stable through storm flashes. These surfaces do not receive standard PBR shadows or local lighting. Adjust `RimStrength`, `TealMix` and `Sheen` in the style table in `Tools/Materials.py`.

`HarborInk` runs once per view after tone mapping. The 3×3 depth filter puts ink on the foreground side of silhouettes and fades from 55 to 420 metres of camera depth. It excludes submerged geometry so the underwater shelves do not show through the foam.

For offline shader tests, run `python3 Tests/StyleShaders.py` and `python3 Tests/HarborShaders.py` on Linux with EGL, OpenGL 4.3, ModernGL, NumPy, glslangValidator and spirv-cross. The tests exercise shader math and mesh data independently of the Unreal runtime. These tools are only needed for the tests.

## Spider district

Start at the market crossing facing up the shopping avenue. Follow the boulevard through the houses and villas to the beach. Turn around and head east to cross the bridge on foot. The flight course is above the same streets. Traffic runs in both directions. Approach traffic on foot. X takes the nearest vehicle or greets a nearby pedestrian. Z pays $10 from a $100 session wallet for a driver to continue along the avenue. Steering or braking takes manual control. Use W/S for acceleration and reverse, A/D for steering, Space for braking and X to get out. Vehicles stay where you leave them.

On foot or in flight, hold E or left click to fire. Traffic and pedestrians have individual health. Damage stops vehicles, which smoke and explode at zero health. Blasts affect nearby people and traffic. Pedestrians flee nearby impacts and can fall when killed. Vehicle impacts can damage pedestrians and other vehicles. Traffic uses simplified collision bounds, not a rigid-body simulation. The radial webs and spiders are decorative. The harbour water still triggers a retry. Hold C for the front view of the helmet adapted from the supplied reference.

Street actors share instanced mesh batches. Their animation updates at most about 60 times per second. Flight jets, beam contact and bursts follow the camera every frame. The effects share one quad mesh, with additive light and translucent smoke. Up to twelve overlapping explosions animate independently.

### Market district

Walk along the intersecting avenues to find the shops. Look for `District custom meshes active: 1` in the log to verify the high-detail meshes loaded. Rebuild the vehicles, wheels and rider-free bike frame with `python3 Tools/Traffic.py` and NumPy.

The four car meshes and articulated pedestrian parts are checked into Content/District as binary position, colour and triangle data. A packaged build must stage that directory as non-asset data. For editor play no additional downloads are needed.

The heads in Walker0–3 are adapted from [MakeHuman hm08 base.obj](https://github.com/makehumancommunity/makehuman/blob/master/makehuman/data/3dobjs/base.obj), released under [CC0](https://creativecommons.org/publicdomain/zero/1.0/) by Data Collection AB, Joel Palmius and Jonas Hauquier. To regenerate the district models run `python3 Tools/DistrictModels.py /path/to/base.obj` with NumPy installed.

### Lantern avenues

Hold **M** to see your position and heading. **R** returns to the current flight checkpoint.

The four shop panels share `Tools/Arcade.png`. Store windows are decorative. Look above the roadway for moving lanterns and along the pavement for falling petals. Run `python3 Tools/StreetTrees.py` to rebuild the layered blossom, maple and hanging vine meshes. Their colour high byte holds leaf flexibility. The loader stores bend and flutter weights in UV1 for `CanopyWind.usf`, leaving UV0 available for the woodland mask.

### Metropolitan grid

The market and bridge remain in the original harbour. The main river lies east of the market. Four bridges cross it. Head north from Midtown for Grand Park, or continue east to the docks. All areas share the same continuous level. The terrain footprint is 5 km by 5 km including the river and ridge. The outermost avenues are 4.86 km apart and the outermost cross streets are 4.8 km apart. Blocks are generally 180 by 90 metres.

The skyline uses repeated building meshes with distance culling and procedural window materials. Moving traffic and pedestrians use a pool near the player, so distant traffic is not a persistent citywide simulation. Vehicles that have been taken or parked keep their position for the session. The city is fictional and uses no real-world street database.

The airport, launch pads, transit buildings and monuments are exterior prototypes. The route map is schematic. The Mac launcher imports [Poly Haven surface scans](Tools/Surfaces/CREDITS.md) on first use.

### Grand Park

Follow the avenue north from the market into the park. Hold M to see the two winding roads. The hills use the same elevation function for the collision mesh, foliage and passing traffic. The city beyond the park retains its street grid. West Beach uses scanned sand.

The four tree meshes and shared branch mask are checked in. Rebuild them with Python and Pillow via `python3 Tools/Woodland.py`. The high byte of each Wood mesh colour stores the leaf card corner, with zero reserved for bark.

### Original Zone 6 map

The Mac play launcher asks for a PNG or JPEG when there is no local map. Cancel to keep using the live map. A selection is copied unchanged to `Saved/Maps/Zone6.original`. Run `bash PlayMac.command --choose-map` to replace it.

Hold M to track your location. The blue dot marks your position and the chevron points in your facing direction, including while riding. Tap N while holding M to switch between the original artwork and the exact game grid. The selection lasts for the session. Coordinates are in metres relative to the Unreal world origin.

The image overlay is calibrated for the full, uncropped 864 × 1152 Zone 6 illustration or an identical resize. The artwork stays unchanged. The bridge and landmark positions guide interpolation across the illustrated districts. Individual streets and some features such as West Beach differ from the game. Use the grid for precise coordinates. Outside Zone 6 the marker disappears until you return.
