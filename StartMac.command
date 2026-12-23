#!/bin/bash
set -e
cd "$(dirname "$0")"
project="$PWD/LastStand.uproject"
engine="${UE_ENGINE_DIR:-/Users/Shared/Epic Games/UE_5.9/Engine}"
build="$engine/Build/BatchFiles/Mac/Build.sh"
editor="$engine/Binaries/Mac/UnrealEditor.app"
if [[ ! -f "$build" || ! -d "$editor" ]]; then
    echo "Cannot find the Mac build script or editor under $engine. Check Epic's install location." >&2
    exit 1
fi
/bin/bash "$build" LastStandEditor Mac Development "-Project=$project" -WaitMutex
style_stamp=Content/HarborGenerated/.cel-style
style_inputs=$(cksum Tools/Materials.py Tools/CelShade.usf Tools/HarborInk.usf)
market_ready() {
    local asset
    for asset in Alloy CityTint CrowdPaint MarketLeaves HarborInk Woodland Dunes Meadow Parkland \
        HarborRain AvenueRain Tenement Masonry RidgeStone MetroRoad MetroWall Lacquer CurtainGlass \
        Tide BoulevardStone CityMetal CityGlass CityGlow WindowArt Eclipse Glass Lamp; do
        [[ -s "Content/HarborGenerated/$asset.uasset" ]] || return 1
    done
}
if [[ ! -f "$style_stamp" || "$(<"$style_stamp")" != "$style_inputs" ]] || ! market_ready; then
    echo "Building cel shading, outlines and city materials..."
    if "$editor/Contents/MacOS/UnrealEditor" "$project" -run=pythonscript \
        "-script=$PWD/Tools/Materials.py" -unattended -nop4 -nosplash -AllowCommandletRendering -stdout &&
        market_ready; then
        printf '%s\n' "$style_inputs" > "$style_stamp"
    else
        echo "Material setup incomplete. Check the Python log above."
        exit 1
    fi
fi
if [[ "${1:-}" == "--play" ]]; then
    exec "$editor/Contents/MacOS/UnrealEditor" "$project" \
        '/Engine/Maps/Entry?game=/Script/LastStand.HarborMode' \
        -game -windowed -ResX=1600 -ResY=900 -stdout
fi
open -n "$editor" --args "$project"
