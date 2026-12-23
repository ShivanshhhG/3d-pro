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
if [[ ! -f Content/HarborGenerated/.arcade-v4 ]]; then
    echo "Creating local armour, glass and storm materials..."
    if "$editor/Contents/MacOS/UnrealEditor" "$project" -run=pythonscript \
        "-script=$PWD/Tools/Materials.py" -unattended -nop4 -nosplash -nullrhi -stdout &&
        [[ -f Content/HarborGenerated/Canopy.uasset && -f Content/HarborGenerated/WindowArt.uasset && -f Content/HarborGenerated/Promenade.uasset && -f Content/HarborGenerated/Eclipse.uasset && -f Content/HarborGenerated/Alloy.uasset &&
           -f Content/HarborGenerated/StreetPaint.uasset && -f Content/HarborGenerated/Glass.uasset && -f Content/HarborGenerated/Lamp.uasset ]]; then
        touch Content/HarborGenerated/.arcade-v4
    else
        echo "Material setup incomplete. Using available materials and built-in fallbacks."
    fi
fi
if [[ "${1:-}" == "--play" ]]; then
    exec "$editor/Contents/MacOS/UnrealEditor" "$project" \
        '/Engine/Maps/Entry?game=/Script/LastStand.HarborMode' \
        -game -windowed -ResX=1600 -ResY=900 -stdout
fi
open -n "$editor" --args "$project"
