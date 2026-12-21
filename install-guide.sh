#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
dxvk=compatdata/pfx/drive_c/windows/syswow64/d3d9.dll
test -s "$dxvk" || { echo "Run preparar.sh first." >&2; exit 1; }
for lib in game/d3d9.dll game/RevoDX.dll; do
    if [[ -e "$lib" || -L "$lib" ]]; then
        [[ -f logs/guide.sha256 ]] && sha256sum --check logs/guide.sha256 || {
            echo "Existing libraries detected. Back them up before installing." >&2
            exit 1
        }
    fi
done
if [[ $# == 0 ]]; then
    i686-w64-mingw32-g++ -std=c++17 -O3 -Wall -static -shared -s guide.cpp bridge.def -o logs/revo.dll
    plugin=logs/revo.dll
else
    plugin="$1"
fi
test -s "$plugin"
python3 routes.py
install -m755 "$dxvk" game/RevoDX.dll.tmp
install -m755 "$plugin" game/d3d9.dll.tmp
mv -f game/RevoDX.dll.tmp game/RevoDX.dll
mv -f game/d3d9.dll.tmp game/d3d9.dll
sha256sum game/d3d9.dll game/RevoDX.dll >logs/guide.sha256
