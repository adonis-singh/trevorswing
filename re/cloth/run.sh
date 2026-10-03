#!/usr/bin/env bash
# cloth_oracle on every cloth suit in re/cloth/suits.txt and every cloth take (data/recordings/dev/cloth*, --take),
# 3 at a time, each through tools/heavy.sh.
#   run.sh trace ORACLE    executed-RVA traces (8 frames) into data/cloth/traces/<name>.txt(.edges), for lift.sh
#   run.sh extend ORACLE   3600 frames traced from the instructions port/cloth/hcl.inc has as unreached, merged into
#                          data/cloth/traces/<name>.from.txt(.edges); repeat with lift.sh until nothing is new
#   run.sh lifted ORACLE   the lifted port against the exe (3600 frames); logs in data/cloth/lifted/<name>.log
# Prints "<name> <exit code> <last log line>" per suit or take.
set -euo pipefail
shopt -s nullglob
cd "$(dirname "$0")/../.."
mode=$1 oracle=$(realpath "$2")
case $mode in
  trace) dir=data/cloth/traces log='$n.log' args='--frames 8 --trace $dir/$n.txt' merge=: ;;
  extend)
    dir=data/cloth/traces log='$n.from.log'
    rg -o 'liftUnreached\(0x([0-9a-f]+)\)' -r '$1' port/cloth/hcl.inc | sort -u > data/cloth/unreached.txt
    args='--frames 3600 --trace $dir/$n.new --trace-from data/cloth/unreached.txt'
    merge='for e in "" .edges; do touch $dir/$n.from.txt$e; sort -u $dir/$n.new$e $dir/$n.from.txt$e -o $dir/$n.from.txt$e; \
      rm $dir/$n.new$e; done' ;;
  lifted) dir=data/cloth/lifted log='$n.log' args='--frames 3600 --lifted' merge=: ;;
  *) echo "usage: run.sh trace|extend|lifted ORACLE" >&2; exit 2 ;;
esac
mkdir -p "$dir"
export dir oracle
xargs -P 3 -I{} bash -c "n=\$(basename {} .model); tools/heavy.sh \$oracle $args {} > \$dir/$log 2>&1; \
  r=\$?; $merge; echo \"\$n \$r \$(tail -n 1 \$dir/$log)\"" \
  < <(cat re/cloth/suits.txt; for t in data/recordings/dev/cloth*/rec.bin; do echo "--take $(dirname "$t")"; done)
