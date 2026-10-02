#!/usr/bin/env bash
# cloth_oracle on every cloth suit in re/cloth/suits.txt, 3 at a time, each through tools/heavy.sh.
#   run.sh trace ORACLE    executed-RVA traces (8 frames) into data/cloth/traces/<suit>.txt(.edges), for lift.sh
#   run.sh lifted ORACLE   the lifted port against the exe (300 frames); logs in data/cloth/lifted/<suit>.log
# Prints "<suit> <exit code> <last log line>" per suit.
set -euo pipefail
cd "$(dirname "$0")/../.."
mode=$1 oracle=$(realpath "$2")
case $mode in
  trace) dir=data/cloth/traces args='--frames 8 --trace $dir/$n.txt' ;;
  lifted) dir=data/cloth/lifted args='--frames 300 --lifted' ;;
  *) echo "usage: run.sh trace|lifted ORACLE" >&2; exit 2 ;;
esac
mkdir -p "$dir"
export dir oracle
xargs -P 3 -I{} sh -c "n=\$(basename {} .model); tools/heavy.sh \$oracle $args {} > \$dir/\$n.log 2>&1; \
  echo \"\$n \$? \$(tail -n 1 \$dir/\$n.log)\"" < re/cloth/suits.txt
