#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
steam="${STEAM_COMPAT_CLIENT_INSTALL_PATH:-$HOME/.local/share/Steam}"
proton="$steam/compatibilitytools.d/GE-Proton11-19/proton"
if [[ ! -x "$proton" ]]; then
    proton="$steam/steamapps/common/Proton 11.0/proton"
fi
runtime="$steam/steamapps/common/SteamLinuxRuntime_4/_v2-entry-point"
for tool in "$runtime" "$proton"; do
    [[ -x "$tool" ]] || { echo "Missing executable $tool" >&2; exit 1; }
done
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$steam" STEAM_COMPAT_DATA_PATH="$root/compatdata"
export DXVK_FRAME_RATE=60 DXVK_LOG_PATH="$root/logs"
unset LD_PRELOAD
mkdir -p "$root/compatdata" "$root/logs"
cd "$root/game"
if [[ -f "$root/logs/guide.sha256" && -s RevoDX.dll && -s d3d9.dll ]]; then
    export WINEDLLOVERRIDES="d3d9=n,b;${WINEDLLOVERRIDES:-}"
fi
if [[ -f "$root/logs/steering.sha256" && -s xinput1_3.dll ]]; then
    export WINEDLLOVERRIDES="xinput1_3=n,b;${WINEDLLOVERRIDES:-}"
fi
exec python3 "$root/progress.py" "$runtime" --verb=waitforexitandrun -- \
    "$proton" waitforexitandrun "$PWD/SEGA Rally_SSE1.exe" >"$root/logs/jogo.log" 2>&1
