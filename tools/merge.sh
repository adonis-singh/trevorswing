#!/usr/bin/env bash
# Queues your branch for main; run it in your worktree (tools/worktree.sh). Returns at once.
#   tools/merge.sh          refuses uncommitted changes to tracked files, rebases the branch on main (on a
#                           conflict: aborts the rebase, prints the files, exits 1) and appends
#                           "<branch> <sha>" to data/merge/queue. tools/merge_loop.sh merges it once
#                           headcheck passes on main plus the queue.
#   tools/merge.sh status   your branch's last line in data/merge/results
# After a merge, run tools/merge.sh or git rebase main again: the commits main took drop out as applied.
set -eu
REPO=$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")
Q="$REPO/data/merge"
B=$(git symbolic-ref --short HEAD)
[ "$B" != main ] || { echo "merge.sh runs in your worktree, not on main"; exit 1; }
mkdir -p "$Q"
if [ "${1:-}" = status ]; then
  grep "^$B " "$Q/results" | tail -1
  exit 0
fi
if ! git diff --quiet HEAD --; then
  echo "uncommitted changes:"; git status --short --untracked-files=no; exit 1
fi
if ! git rebase -q main >/dev/null 2>&1; then
  echo "rebase on main conflicts in:"; git diff --name-only --diff-filter=U; git rebase --abort; exit 1
fi
n=$(git rev-list --count main..HEAD)
[ "$n" -gt 0 ] || { echo "nothing to merge: $B has no commits that main lacks"; exit 0; }
( flock 9; echo "$B $(git rev-parse HEAD)" >> "$Q/queue" ) 9>"$Q/.lock"
echo "queued $B $(git rev-parse --short HEAD) ($n commits)"
