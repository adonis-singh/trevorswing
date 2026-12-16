#!/usr/bin/env bash
# Clean Linux Proton launcher for GTA V Enhanced Story Mode with TrevorSwing.
# Optional helper for players launching outside Steam; inside Steam you can also
# set Launch Options directly:
#   WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye
#
# Environment overrides (all optional; auto-detected from Steam libraries):
#   GTA_DIR                 GTA V Enhanced installation directory
#   PROTON_DIR              Proton directory containing the 'proton' script
#   STEAM_COMPAT_DATA_PATH  Wine prefix directory (default: Steam compatdata/3240220)
set -euo pipefail

STEAM_ROOT=""
for cand in \
    "$HOME/.local/share/Steam" \
    "$HOME/.steam/steam" \
    "$HOME/.steam/root" \
    "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    if [ -d "$cand/steamapps" ]; then
        STEAM_ROOT="$cand"
        break
    fi
done

if [ -z "${GTA_DIR:-}" ]; then
    if [ -n "$STEAM_ROOT" ]; then
        GTA_DIR="$(python3 - "$STEAM_ROOT" <<'PY'
import re, sys
from pathlib import Path
roots = [Path(sys.argv[1])]
vdf = roots[0] / "steamapps/libraryfolders.vdf"
if vdf.is_file():
    for m in re.finditer(r'"path"\s+"([^"]+)"', vdf.read_text(errors="ignore")):
        roots.append(Path(m.group(1).replace("\\\\", "/")))
for r in roots:
    for name in ("Grand Theft Auto V Enhanced", "Grand Theft Auto V"):
        p = r / "steamapps/common" / name
        if (p / "GTA5_Enhanced.exe").is_file():
            print(p)
            raise SystemExit(0)
PY
)"
    fi
fi

if [ -z "${GTA_DIR:-}" ] || [ ! -f "$GTA_DIR/GTA5_Enhanced.exe" ]; then
    echo "error: GTA5_Enhanced.exe not found. Set GTA_DIR=/path/to/Grand Theft Auto V Enhanced." >&2
    exit 1
fi

if [ -z "${PROTON_DIR:-}" ]; then
    # Prefer GE-Proton in compatibilitytools.d, then Proton Experimental / Proton 10 / Proton 9 in Steam libraries.
    for cand in \
        "$HOME/.local/share/Steam/compatibilitytools.d"/GE-Proton* \
        "$HOME/.steam/root/compatibilitytools.d"/GE-Proton* \
        "${STEAM_ROOT:+$STEAM_ROOT/steamapps/common/Proton - Experimental}" \
        "${STEAM_ROOT:+$STEAM_ROOT/steamapps/common/Proton 10}"* \
        "${STEAM_ROOT:+$STEAM_ROOT/steamapps/common/Proton 9}"*; do
        if [ -n "$cand" ] && [ -x "$cand/proton" ]; then
            PROTON_DIR="$cand"
            break
        fi
    done
fi

if [ -z "${PROTON_DIR:-}" ] || [ ! -x "$PROTON_DIR/proton" ]; then
    echo "error: Proton not found. Set PROTON_DIR=/path/to/GE-Proton or Proton." >&2
    exit 1
fi

export STEAM_COMPAT_CLIENT_INSTALL_PATH="${STEAM_COMPAT_CLIENT_INSTALL_PATH:-$STEAM_ROOT}"
export STEAM_COMPAT_DATA_PATH="${STEAM_COMPAT_DATA_PATH:-${STEAM_ROOT:+$STEAM_ROOT/steamapps/compatdata/3240220}}"
if [ -z "$STEAM_COMPAT_DATA_PATH" ]; then
    echo "error: STEAM_COMPAT_DATA_PATH could not be detected; set it explicitly." >&2
    exit 1
fi

export SteamAppId=3240220
export SteamGameId=3240220
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-dinput8=n,b;xinput1_4=n,b}"

cd "$GTA_DIR"
exec "$PROTON_DIR/proton" run "$GTA_DIR/GTA5_Enhanced.exe" -nobattleye -noBE "$@"
