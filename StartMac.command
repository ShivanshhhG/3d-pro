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
market_ready() {
    local asset
    for asset in Woodland Dunes Meadow Parkland HarborRain AvenueRain Tenement Masonry RidgeStone MetroRoad MetroWall Lacquer CurtainGlass Tide MarketLeaves BoulevardStone CrowdPaint CityTint CityMetal CityGlass CityGlow; do
        [[ -s "Content/HarborGenerated/$asset.uasset" ]] || return 1
    done
}
if [[ ! -f Content/HarborGenerated/.market-v5 ]] || ! market_ready; then
    echo "Creating local armour, glass and storm materials..."
    if "$editor/Contents/MacOS/UnrealEditor" "$project" -run=pythonscript \
        "-script=$PWD/Tools/Materials.py" -unattended -nop4 -nosplash -AllowCommandletRendering -stdout &&
        [[ -f Content/HarborGenerated/MarketLeaves.uasset && -f Content/HarborGenerated/WindowArt.uasset && -f Content/HarborGenerated/BoulevardStone.uasset && -f Content/HarborGenerated/Eclipse.uasset && -f Content/HarborGenerated/Alloy.uasset &&
           -f Content/HarborGenerated/CrowdPaint.uasset && -f Content/HarborGenerated/Glass.uasset && -f Content/HarborGenerated/Lamp.uasset ]]; then
        market_ready || { echo "Missing city materials. Check the Python log above."; exit 1; }
        touch Content/HarborGenerated/.market-v5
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
