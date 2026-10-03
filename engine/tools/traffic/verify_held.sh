#!/usr/bin/env bash
# verify_held.sh <recording name> <build dir> [hooks (veh_population ped_population)]: every held call of the hooks
# in data/recordings/gta/<name> (gta_traffic_session.py), each on its own entry dump. tse_traffic_replay --held --twice --lifted: original vs
# recording, original vs itself, translation vs original; then per call a traffic_capture.py capture of the heap pages
# it read (--touched) and tse_traffic_host_replay: the translation on engine memory vs the recording. Logs and
# captures go to data/scratch/world-population/<name>.
set -uo pipefail
cd "$(dirname "$0")/../../.."
R=data/recordings/gta/$1
B=$2/engine
if [ ! -x "$B/tse_traffic_replay" ] || [ ! -x "$B/tse_traffic_host_replay" ]; then
  echo "traffic replay binaries missing: $B" >&2
  exit 2
fi
S=${TRAFFIC_SCRATCH:-data/scratch/world-population}/$1
EXE=~/Games/GTAV/GTA5_Enhanced.exe
mkdir -p "$S"
printf '%s\n' "$(realpath "$B/..")" > "$S/build.txt"
MAIN=$(dirname "$(realpath data)")
stopped() { [ -e "$MAIN/STOP" ] || [ -e "$MAIN/DONE" ] || [ -e "$MAIN/.agent/swarm/world-population/STOP" ]; }
shift 2
if [ "$#" -eq 0 ]; then set -- veh_population ped_population; fi
status=0
for hook in "$@"; do
  stopped && exit 130
  [[ "$hook" =~ ^[a-z_]+$ ]] || { echo "invalid hook: $hook" >&2; exit 2; }
  mapfile -t sequences < <(rg --files "$R/held" | sed -n "s|.*/$hook\.\([0-9]*\)\.bin$|\1|p" | sort -n)
  if [ "${#sequences[@]}" -eq 0 ]; then echo "$hook: no held captures" >&2; exit 2; fi
  "$B/tse_traffic_replay" "$R" data/gta-re/GTA5_Enhanced.dump.exe "$hook" --held --twice --lifted \
    --touched "$S/$hook.touched" > "$S/$hook.txt" 2>&1
  rc=$?
  grep -E "^$hook (original|translation) vs" "$S/$hook.txt"
  # Keep checking after a mismatch; a stopped original cannot supply the page inventory.
  if [ "$rc" -gt 1 ]; then tail -1 "$S/$hook.txt"; exit "$rc"; fi
  [ "$rc" -eq 0 ] || status=1
  i=0
  for seq in "${sequences[@]}"; do
    stopped && exit 130
    awk -v i="$i" '$1 == i' "$S/$hook.touched" > "$S/$hook.$seq.touched"
    if ! python3 engine/tools/traffic/traffic_capture.py "$R/held/$hook.$seq.bin" "$EXE" "$S/$hook.$seq.tscap" \
      "$S/$hook.$seq.touched" > "$S/$hook.$seq.capture.log" 2>&1; then
      cat "$S/$hook.$seq.capture.log" >&2
      status=1
    else
      "$B/tse_traffic_host_replay" "$S/$hook.$seq.tscap" "$HOME/Games/GTAV" "$R" "$hook" "$seq" \
        > "$S/$hook.$seq.log" 2>&1
      rc=$?
      printf '%s %s\n' "$seq" "$(tail -1 "$S/$hook.$seq.log")"
      [ "$rc" -eq 0 ] || status=1
    fi
    i=$((i + 1))
  done
done
exit "$status"
