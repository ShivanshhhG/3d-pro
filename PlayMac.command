#!/bin/bash
set -e
cd "$(dirname "$0")"
if pgrep -x UnrealEditor >/dev/null; then
    echo "Save your work and quit Unreal Editor with Command-Q before starting this build."
    exit 1
fi
bash StartMac.command --play
