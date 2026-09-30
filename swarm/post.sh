#!/usr/bin/env bash
# Append a post to the board: swarm/post.sh <name> <message...>   (message may be multi-line; quote it)
set -u
NAME=${1:?usage: swarm/post.sh <name> <message>}; shift
MSG=$*
cd "$HOME/Projects/trevorswing"
{
  flock 9
  printf '\n## %s  %s\n%s\n' "$(date +%m-%d\ %H:%M)" "$NAME" "$MSG" >> swarm/board.md
} 9>swarm/.board.lock
