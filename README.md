# Battleworld: The Last Stand

A single-player PC adventure about an armoured pilot who reunites six allies across fractured worlds.

[Campaign and first playable milestone](Docs/Design.md)

## Project status

Initial Unreal Engine 5.9 C++ project with Blueprint support. It opens on the engine's empty Entry map. Gameplay, original assets and mission maps are still to come.

## Windows setup

1. Install Unreal Engine 5.9, Visual Studio 2022 with Game development with C++ and a Windows SDK, and Git LFS.
2. Run `git lfs install` and `git lfs pull` in the clone.
3. Right-click `LastStand.uproject` and generate Visual Studio project files.
4. Build LastStandEditor in Development Editor for Win64, then open the project.

Commit source, configuration and content. Git LFS handles Unreal assets, maps, FBX models and WAV audio.

## Mac setup

With Unreal Engine 5.9, Xcode and the Metal Toolchain installed, run `bash StartMac.command` from this directory to build and launch the editor. The script expects Epic’s default install location. Set UE_ENGINE_DIR to the Engine folder for a custom install.
