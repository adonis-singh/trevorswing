#!/usr/bin/env bash
# Keeps one swarm agent alive: swarm/run.sh <name>. Resumes its chat if the process dies; fresh chat after
# 3 failures in a row. Stops on DONE/STOP in the repo root or at the shared deadline.
set -u
NAME=$1
cd "$HOME/Projects/trevorswing"
D=".agent/swarm/$NAME"; mkdir -p "$D/logs"
MODEL=claude-opus-5-5-high
DEADLINE=$(cat .agent/deadline)

new_chat() { cursor-agent create-chat | tail -1 > "$D/chat_id"; }
[ -s "$D/chat_id" ] || new_chat

FIRST="You are swarm agent '$NAME', one of several independent agents working on the goal in GOAL.md. Read AGENTS.md (especially the Swarm section), GOAL.md, docs/ENVIRONMENT.md, PENDING.md, then the whole message board swarm/board.md. There is no hierarchy: nobody assigns you work. Decide with the others, through the board, how to split the work; claim what you take by posting; post results with evidence; commit your own files often. Then work until the goal is met."
NEXT="You are swarm agent '$NAME'. Re-read swarm/board.md (new posts since your last one), GOAL.md if the board says it changed, and PENDING.md. Continue your claimed work or claim the next most valuable unclaimed piece, posting on the board first. Keep going."

run=0; fails=0
while true; do
  [ -f DONE ] && exit 0; [ -f STOP ] && exit 0; [ -f "$D/STOP" ] && exit 0
  [ "$(date +%s)" -ge "$DEADLINE" ] && exit 0
  run=$((run + 1))
  prompt=$NEXT; [ "$run" -eq 1 ] && [ ! -f "$D/started" ] && { prompt=$FIRST; touch "$D/started"; }
  if [ -f "$D/first_prompt" ]; then prompt=$(cat "$D/first_prompt"); rm -f "$D/first_prompt"; touch "$D/started"; fi
  log="$D/logs/run-$(date +%Y%m%d-%H%M%S).jsonl"
  echo "$(date -Is) $NAME run $run chat $(cat "$D/chat_id")" >> "$D/supervisor.log"
  if systemd-run --user --quiet --scope --slice=swarm.slice --unit="swarm-$NAME-$run-$$" \
       cursor-agent -p --force --trust --model "$MODEL" --resume "$(cat "$D/chat_id")" --output-format stream-json "$prompt" > "$log" 2>&1; then
    fails=0
  else
    fails=$((fails + 1)); echo "$(date -Is) $NAME run $run exited with error ($fails in a row)" >> "$D/supervisor.log"
    [ "$fails" -ge 3 ] && { new_chat; fails=0; }
  fi
  sleep 20
done
