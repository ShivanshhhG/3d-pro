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
if [[ "${1:-}" == "--play" ]]; then
    exec "$editor/Contents/MacOS/UnrealEditor" "$project" \
        '/Engine/Maps/Entry?game=/Script/LastStand.HarborMode' \
        -game -windowed -ResX=1440 -ResY=900 -log -stdout
fi
open -n "$editor" --args "$project"
