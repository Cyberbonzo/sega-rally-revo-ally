#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
test -s "game/SEGA Rally_SSE1.exe"
mkdir -p logs
if [[ -e game/xinput1_3.dll || -L game/xinput1_3.dll ]]; then
    [[ -f logs/steering.sha256 ]] && sha256sum --check logs/steering.sha256 || {
        echo "Existing XInput library detected. Back it up before installing." >&2
        exit 1
    }
fi
if [[ "${1:-}" == "--remove" ]]; then
    if [[ -f logs/steering.sha256 && -f game/xinput1_3.dll ]]; then
        mv game/xinput1_3.dll logs/steering.disabled
        mv logs/steering.sha256 logs/steering.sha256.disabled
    fi
    exit 0
fi
if [[ $# == 0 ]]; then
    i686-w64-mingw32-g++ -std=c++17 -O2 -Wall -static -s -shared steering.cpp steering.def -o logs/steering.dll
    plugin=logs/steering.dll
else
    plugin="$1"
fi
test -s "$plugin"
install -m755 "$plugin" game/xinput1_3.dll.tmp
mv -f game/xinput1_3.dll.tmp game/xinput1_3.dll
sha256sum game/xinput1_3.dll >logs/steering.sha256
