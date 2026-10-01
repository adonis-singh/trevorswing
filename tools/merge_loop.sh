#!/usr/bin/env bash
# The one thing that moves main. Run in tmux, inside swarm.slice:
#   tmux new -d -s merge systemd-run --user --scope -q --slice=swarm.slice tools/merge_loop.sh
# The batch being worked on is kept in data/merge/inflight and goes back to the queue on start, so a restart
# loses nothing.
# Every minute it takes data/merge/queue as one batch (the last entry of each branch), cherry-picks each
# entry's main..<sha> onto main in queue order in data/scratch/merge/src (an entry that conflicts is rejected
# alone), runs tools/headcheck.sh on the result and fast-forwards main to it on PASS. On FAIL with more than
# Uncommitted edits in the main checkout to files a merge touches are carried onto the new version (ff()).
# one entry it retries the entries one at a time in order and keeps those that pass. Results go to
# data/merge/results ("<branch> <sha> merged <main sha>" or "<branch> <sha> rejected <reason>"); each
# rejection is also posted on the board.
set -u
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
TOOLS=$(realpath "$(dirname "$0")")
Q="$REPO/data/merge"
C="$REPO/data/scratch/merge/src"
mkdir -p "$Q" "$(dirname "$C")"
[ -d "$C" ] || git -C "$REPO" worktree add -q --detach "$C" main

reject() {  # branch sha reason
  echo "$1 $2 rejected $3" >> "$Q/results"
  "$REPO/swarm/post.sh" merge "MERGE REJECTED $1 $(git -C "$REPO" rev-parse --short "$2"): $3"
}

# Applies one entry onto the candidate. On a conflict the candidate stays as it was and the entry is rejected.
pick() {  # branch sha
  local base files
  base=$(git -C "$C" rev-parse HEAD)
  git -C "$C" cherry-pick --empty=drop "main..$2" > /dev/null 2>&1 && return 0
  files=$(git -C "$C" diff --name-only --diff-filter=U | paste -sd' ')
  git -C "$C" cherry-pick --abort > /dev/null 2>&1
  git -C "$C" reset -q --hard "$base"
  reject "$1" "$2" "conflicts with main in ${files:-a merge commit}; rebase with tools/merge.sh and queue again"
  return 1
}

# headcheck on the candidate's HEAD; prints its failure summary on one line.
check() {
  local out
  out=$("$TOOLS/headcheck.sh" "$(git -C "$C" rev-parse HEAD)") && return 0
  echo "$out" | head -6 | tr '\n' ';' | cut -c1-300
  return 1
}

requeue() {  # entries, back to the front of the queue
  ( flock 9; { printf '%s\n' "$@"; cat "$Q/queue" 2>/dev/null; } > "$Q/queue.new"; mv "$Q/queue.new" "$Q/queue" ) 9>"$Q/.lock"
}

# Fast-forwards the main checkout from $main0 to $cand. Local edits there in files the merge touches are carried
# over: three-way merged onto the new version, or on a conflict the file is left at main's version and the edit
# is kept in data/merge/carry/<time>/. Prints git's error and restores the edits if the fast-forward fails.
ff() {
  local f files=() lost=() carry="$Q/carry/$(date +%H%M%S)" out
  while IFS= read -r f; do
    [ -f "$REPO/$f" ] && ! git -C "$REPO" diff --quiet -- "$f" && files+=("$f")
  done < <(git -C "$REPO" diff --name-only "$main0" "$cand")
  for f in "${files[@]}"; do mkdir -p "$carry/$(dirname "$f")"; cp "$REPO/$f" "$carry/$f"; done
  [ ${#files[@]} -eq 0 ] || git -C "$REPO" checkout -q -- "${files[@]}"
  if ! out=$(git -C "$REPO" merge -q --ff-only "$cand" 2>&1); then
    for f in "${files[@]}"; do cp "$carry/$f" "$REPO/$f"; done
    echo "$out"
    return 1
  fi
  for f in "${files[@]}"; do
    if git -C "$REPO" show "$main0:$f" > "$carry/$f.base" && git -C "$REPO" show "$cand:$f" > "$carry/$f.new" &&
       git merge-file -q -p "$carry/$f" "$carry/$f.base" "$carry/$f.new" > "$carry/$f.merged"; then
      cp "$carry/$f.merged" "$REPO/$f"
    else
      lost+=("$f")
    fi
    rm -f "$carry/$f".base "$carry/$f".new "$carry/$f".merged
  done
  if [ ${#lost[@]} -eq 0 ]; then
    rm -rf "$carry"
  else
    "$REPO/swarm/post.sh" merge "CARRY CONFLICT: uncommitted edits in the main checkout to ${lost[*]} conflict with $(git -C "$REPO" rev-parse --short "$cand"); the file is at main's version, the edit is in ${carry#"$REPO"/}/. Owner: move it to your worktree."
  fi
}

if [ -s "$Q/inflight" ]; then mapfile -t prev < "$Q/inflight"; requeue "${prev[@]}"; fi
blocked=""
while true; do
  [ -f "$REPO/DONE" ] && exit 0
  batch=$( (flock 9; if [ -s "$Q/queue" ]; then tee "$Q/inflight" < "$Q/queue"; : > "$Q/queue"; else : > "$Q/inflight"; fi) 9>"$Q/.lock" )
  [ -n "$batch" ] || { sleep 60; continue; }
  mapfile -t entries < <(printf '%s\n' "$batch" | tac | awk '!seen[$1]++' | tac)
  main0=$(git -C "$REPO" rev-parse main)
  git -C "$C" checkout -q --detach "$main0" && git -C "$C" reset -q --hard "$main0"

  applied=()
  for e in "${entries[@]}"; do pick $e && applied+=("$e"); done
  kept=()
  if [ ${#applied[@]} -gt 0 ]; then
    if why=$(check); then
      kept=("${applied[@]}")
    elif [ ${#applied[@]} -eq 1 ]; then
      reject ${applied[0]} "headcheck: $why"
    else
      git -C "$C" reset -q --hard "$main0"
      for e in "${applied[@]}"; do
        base=$(git -C "$C" rev-parse HEAD)
        pick $e || continue
        if why=$(check); then kept+=("$e"); else git -C "$C" reset -q --hard "$base"; reject $e "headcheck: $why"; fi
      done
    fi
  fi
  [ ${#kept[@]} -gt 0 ] || continue

  cand=$(git -C "$C" rev-parse HEAD)
  if [ "$(git -C "$REPO" rev-parse main)" != "$main0" ]; then
    requeue "${kept[@]}"
    continue
  fi
  if ! out=$(ff); then
    requeue "${kept[@]}"
    [ "$out" = "$blocked" ] || "$REPO/swarm/post.sh" merge "MERGE BLOCKED (the fast-forward of the main checkout failed): $(echo "$out" | head -6 | tr '\n' ' ' | cut -c1-300)"
    blocked=$out
    sleep 60
    continue
  fi
  blocked=""
  ln -sfn "$cand" "$REPO/data/build-head/latest.tmp" && mv -T "$REPO/data/build-head/latest.tmp" "$REPO/data/build-head/latest"
  for e in "${kept[@]}"; do echo "$e merged $(git -C "$REPO" rev-parse --short "$cand")" >> "$Q/results"; done
done
