#!/usr/bin/env bash
# Builds exactly what is committed at a commit (a detached git worktree, so nobody's uncommitted files matter)
# with the top-level CMake and clang, all targets, and the Windows plugin with mingw. Prints PASS, or each
# failing file with the last commit that touched it. Usage: tools/headcheck.sh [commit]   (default HEAD).
# Exit code 0 = it builds.
# On PASS the commit's source and clang build are published as data/build-head/<commit> (reflink copies of the
# tracked files and build/, data/ linked; CTest files point at the copy). Each is kept 12 hours, and
# data/build-head/latest points at main's when the commit is main. Run tests from there:
#   ctest --test-dir data/build-head/latest/build -R '^state_release$'
set -u
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
TOOLS=$(realpath "$(dirname "$0")")
WT="$REPO/data/scratch/headcheck/src"
LOG="$REPO/data/scratch/headcheck/build.log"
PLUGIN="$REPO/data/scratch/headcheck/plugin"
HEADS="$REPO/data/build-head"
REV=$(git -C "$REPO" rev-parse "${1:-HEAD}")

# One run at a time: every caller shares this worktree and these ninja dirs.
mkdir -p "$REPO/data/locks" "$(dirname "$WT")"
exec 8>"$REPO/data/locks/headcheck.lock"
flock 8
if [ -d "$WT" ]; then
  git -C "$WT" checkout -q --detach "$REV"
else
  git -C "$REPO" worktree add -q --detach "$WT" "$REV"
fi
ln -sfn "$REPO/data" "$WT/data"

"$TOOLS/configure.sh" "$WT" > "$LOG" 2>&1
cfg=$?
if [ $cfg -eq 0 ]; then
  cmake --build "$WT/build" -- -j 12 -k 0 >> "$LOG" 2>&1
  bld=$?
else
  bld=1
fi
# Windows plugin (mingw), which links msm2port into TrevorSwingCore.dll, from the snapshot GTA sessions build
# (gta/plugin/tools/snapshot.txt), so a file the snapshot lacks fails here and not at the next boot.
git -C "$REPO" archive "$REV" $(git -C "$REPO" show "$REV:gta/plugin/tools/snapshot.txt" | grep -v '^#') |
  (command rm -rf "$PLUGIN.tmp" && mkdir -p "$PLUGIN.tmp" && tar -x -C "$PLUGIN.tmp")
rsync -rlpc --delete --exclude /build-mingw "$PLUGIN.tmp/" "$PLUGIN/" && command rm -rf "$PLUGIN.tmp"
"$TOOLS/configure.sh" "$PLUGIN" mingw >> "$LOG" 2>&1 &&
  cmake --build "$PLUGIN/build-mingw" --target TrevorSwing TrevorSwingCore -- -j 12 -k 0 >> "$LOG" 2>&1 || bld=1

short=$(git -C "$REPO" log -1 --format='%h %s' "$REV")
if [ $cfg -eq 0 ] && [ $bld -eq 0 ]; then
  pub="$HEADS/$REV"
  if [ ! -d "$pub" ]; then
    rm -rf "$pub.tmp" && mkdir -p "$pub.tmp"
    (cd "$WT" && git ls-files -z | xargs -0 cp -a --reflink=always --parents -t "$pub.tmp")
    cp -a --reflink=always "$WT/build" "$pub.tmp/build"
    ln -s "$REPO/data" "$pub.tmp/data"
    find "$pub.tmp/build" -name CTestTestfile.cmake -exec sed -i "s#$WT#$pub#g" {} +
    mv -T "$pub.tmp" "$pub"
  fi
  [ "$REV" = "$(git -C "$REPO" rev-parse main)" ] && ln -sfn "$REV" "$HEADS/latest.tmp" && mv -T "$HEADS/latest.tmp" "$HEADS/latest"
  keep=$(readlink "$HEADS/latest" 2>/dev/null)
  find "$HEADS" -mindepth 1 -maxdepth 1 -type d -mmin +720 ! -name "${keep:-latest}" -exec rm -rf {} +
  echo "PASS $short"
  exit 0
fi
[ $cfg -ne 0 ] && echo "FAIL configure at $short" || echo "FAIL build at $short"
grep -oE '^FAILED: \[code=[0-9]+\] [^ ]+' "$LOG" | sed 's/^FAILED: \[code=[0-9]*\] /  failed target: /' | sort -u | head -12
# Files named in compiler/CMake errors, relative to the worktree, with the commit that last touched them.
grep -E "($WT|$PLUGIN)/[^:( ]+(:[0-9]+)?[:(].*(error|Error)" "$LOG" |
  grep -oE "($WT|$PLUGIN)/[^:( ]+(:[0-9]+:[0-9]+)?[:(].{0,160}" | sed -E "s#($WT|$PLUGIN)/##" | sort -u | head -12 |
while IFS= read -r line; do
  f=${line%%:*}; f=${f%%(*}
  echo "  $line"
  echo "    last change: $(git -C "$REPO" log -1 --format='%h %s' "$REV" -- "$f" 2>/dev/null)"
done
grep -oE 'undefined reference to `[^'"'"']+' "$LOG" | sed 's/^/  /' | sort -u | head -8
exit 1
