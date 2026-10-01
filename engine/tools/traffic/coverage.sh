#!/usr/bin/env bash
# Basic-block coverage of the translated traffic code under tse_cruise_oracle: builds the oracle with clang source
# coverage in data/scratch/engine-traffic/buildcov, runs CASES cases and prints, per translated function of INC, the
# labels executed of the labels it has. With a function name, lists that function's labels never executed.
#   engine/tools/traffic/coverage.sh INC [CASES] [FUNCTION]
set -euo pipefail
cd "$(dirname "$0")/../../.."
INC=$1 CASES=${2:-2000} FUNC=${3:-}
B=data/scratch/engine-traffic/buildcov
if [ ! -f $B/build.ninja ]; then
    cmake -S . -B $B -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
        -DCMAKE_CXX_FLAGS="-fprofile-instr-generate -fcoverage-mapping" -DCMAKE_EXE_LINKER_FLAGS=-fprofile-instr-generate >/dev/null
fi
ninja -C $B tse_cruise_oracle >/dev/null
LLVM_PROFILE_FILE=$B/cruise.profraw $B/engine/tse_cruise_oracle data/engine/cache/paths.tsc \
    data/gta-re/GTA5_Enhanced.dump.exe "$CASES" | tail -1
llvm-profdata merge -o $B/cruise.profdata $B/cruise.profraw
llvm-cov show $B/engine/tse_cruise_oracle -instr-profile=$B/cruise.profdata "$(realpath "$INC")" >$B/cover.txt
python3 - "$B/cover.txt" "$FUNC" <<'EOF'
import re, sys
func, fn, labels = sys.argv[2], None, {}
for line in open(sys.argv[1]):
    m = re.match(r"\s*\d+\|\s*([0-9.kKM]*)\|(.*)", line)
    if not m:
        continue
    count, code = m.groups()
    f = re.match(r"static void (f[0-9a-f]+)\(Cpu& c\) \{", code)
    if f:
        fn = f.group(1)
    lab = re.match(r"(L[0-9a-f]+):", code)
    if lab and fn:
        labels.setdefault(fn, []).append((lab.group(1), count not in ("", "0")))
for name, ls in labels.items():
    if not func:
        print(f"{name:40} {sum(e for _, e in ls):5} of {len(ls):5}")
    elif name == func:
        print(" ".join(l for l, e in ls if not e))
EOF
