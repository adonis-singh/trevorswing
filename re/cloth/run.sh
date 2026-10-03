#!/usr/bin/env bash
# cloth_oracle on every cloth suit and recorded cloth take, including the creation warm-up.
# run.sh trace|extend|lifted ORACLE: traces in data/cloth/traces, comparison logs in data/cloth/lifted.
# Synthetic suits run 3600 frames for extend/lifted; takes run to their end. Any failed case fails the command.
set -euo pipefail
shopt -s nullglob
cd "$(dirname "$0")/../.."
mode=$1 oracle=$(realpath "$2")
case $mode in
  trace|extend) dir=data/cloth/traces ;;
  lifted) dir=data/cloth/lifted ;;
  *) echo "usage: run.sh trace|extend|lifted ORACLE" >&2; exit 2 ;;
esac
mkdir -p "$dir"
if [ "$mode" = extend ]; then
  rg -o 'liftUnreached\(0x([0-9a-f]+)\)' -r '$1' port/cloth/hcl.inc | sort -u > data/cloth/unreached.txt
fi
run_one() {
  local entry=$1 n status=0
  local -a input args=(--warmup)
  if [[ $entry == '--take '* ]]; then
    local take=${entry#--take }
    n=$(basename "$take")
    input=(--take "$take")
  else
    n=$(basename "$entry" .model)
    input=("$entry")
    [ "$mode" = trace ] || args+=(--frames 3600)
  fi
  local log="$dir/$n.log"
  case $mode in
    trace) args+=(--frames 8 --trace "$dir/$n.txt") ;;
    extend)
      log="$dir/$n.from.log"
      args+=(--trace "$dir/$n.new" --trace-from data/cloth/unreached.txt) ;;
    lifted) args+=(--lifted) ;;
  esac
  tools/heavy.sh "$oracle" "${args[@]}" "${input[@]}" > "$log" 2>&1 || status=$?
  if [ "$mode" = extend ] && [ "$status" -eq 0 ]; then
    local e
    for e in '' .edges; do
      touch "$dir/$n.from.txt$e"
      sort -u "$dir/$n.new$e" "$dir/$n.from.txt$e" -o "$dir/$n.from.txt$e"
      command rm "$dir/$n.new$e"
    done
  fi
  echo "$n $status $(tail -n 1 "$log")"
  return "$status"
}
export mode dir oracle
export -f run_one
{ cat re/cloth/suits.txt; for t in data/recordings/dev/cloth*/rec.bin; do echo "--take $(dirname "$t")"; done; } |
  xargs -d '\n' -P 3 -I{} bash -c 'run_one "$1"' _ '{}'
