#!/usr/bin/env bash
# verify_held.sh <recording name> <build dir> [hooks (veh_population ped_population)]: every held call of the hooks
# in data/recordings/gta/<name> (gta_traffic_session.py), each on its own entry dump. tse_traffic_replay --held --twice --lifted: original vs
# recording, original vs itself, translation vs original; then per call a traffic_capture.py capture of the heap pages
# it read (--touched) and tse_traffic_host_replay: the translation on engine memory vs the recording. Logs and
# captures go to data/scratch/engine-traffic/<name>.
set -uo pipefail
cd "$(dirname "$0")/../../.."
R=data/recordings/gta/$1
B=$2/engine
S=data/scratch/engine-traffic/$1
EXE=~/Games/GTAV/GTA5_Enhanced.exe
mkdir -p "$S"
shift 2
for hook in ${@:-veh_population ped_population}; do
  "$B/tse_traffic_replay" "$R" data/gta-re/GTA5_Enhanced.dump.exe $hook --held --twice --lifted \
    --touched "$S/$hook.touched" > "$S/$hook.txt" 2>&1
  rc=$?
  grep -E "^$hook (original|translation) vs" "$S/$hook.txt"
  # 1 is a failed check; anything else stopped the replay
  if [ $rc -gt 1 ]; then tail -1 "$S/$hook.txt"; exit $rc; fi
  i=0
  for seq in $(ls "$R/held" | sed -n "s/^$hook\.\([0-9]*\)\.bin$/\1/p" | sort -n); do
    awk -v i=$i '$1 == i' "$S/$hook.touched" > "$S/$hook.$seq.touched"
    python3 engine/tools/traffic/traffic_capture.py "$R/held/$hook.$seq.bin" $EXE "$S/$hook.$seq.tscap" \
      "$S/$hook.$seq.touched" > /dev/null
    echo "$seq $("$B/tse_traffic_host_replay" "$S/$hook.$seq.tscap" ~/Games/GTAV "$R" $hook $seq 2>&1 | tail -1)"
    i=$((i + 1))
  done
done
