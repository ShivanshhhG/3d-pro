#!/bin/bash
set -e
cd "$(dirname "$0")"
if pgrep -x UnrealEditor >/dev/null; then
    echo "Save your work and quit Unreal Editor with Command-Q before starting this build."
    exit 1
fi
# Keep the selected artwork local, unchanged and outside version control.
if [[ "${1:-}" == "--choose-map" || ! -s Saved/Maps/Zone6.original ]]; then
    if artwork=$(osascript -e 'POSIX path of (choose file with prompt "Choose the original Zone 6 map (PNG or JPEG). Cancel to play with the live map." of type {"public.png", "public.jpeg"})'); then
        mkdir -p Saved/Maps
        cp "$artwork" Saved/Maps/Zone6.tmp
        mv Saved/Maps/Zone6.tmp Saved/Maps/Zone6.original
    fi
fi
bash StartMac.command --play "${1:-}"
