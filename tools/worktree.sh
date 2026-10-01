#!/usr/bin/env bash
# Creates your worktree data/worktrees/<agent> on branch <agent> from main, links the gitignored things the
# tools expect at the repo root to the main checkout's (data, .agent, volumes/.venv, swarm/board.md) and
# configures its build/ (tools/configure.sh). An existing worktree is left as it is. Prints the path.
# Usage: tools/worktree.sh <agent>
set -eu
A=${1:?usage: tools/worktree.sh <agent>}
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
WT="$REPO/data/worktrees/$A"
if [ ! -d "$WT" ]; then
  if git -C "$REPO" show-ref -q --verify "refs/heads/$A"; then
    # A branch whose every commit is in main (by patch, as merge_loop cherry-picks) starts again from main.
    if git -C "$REPO" cherry main "$A" | grep -q '^+'; then
      echo "branch $A has commits that are not in main:"; git -C "$REPO" cherry -v main "$A" | grep '^+'; exit 1
    fi
    git -C "$REPO" branch -f "$A" main
  else
    git -C "$REPO" branch "$A" main
  fi
  mkdir -p "$REPO/data/worktrees"
  git -C "$REPO" worktree add -q "$WT" "$A"
  ln -s "$REPO/data" "$WT/data"
  ln -s "$REPO/.agent" "$WT/.agent"
  ln -s "$REPO/volumes/.venv" "$WT/volumes/.venv"
  ln -s "$REPO/swarm/board.md" "$WT/swarm/board.md"
  ln -s "$REPO/swarm/.board.lock" "$WT/swarm/.board.lock"
  "$REPO/tools/configure.sh" "$WT" > /dev/null
fi
echo "$WT"
