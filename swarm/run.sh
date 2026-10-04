#!/usr/bin/env bash
# One persistent Codex session per agent; Cursor chats remain untouched for provenance.
set -uo pipefail
NAME=${1:?usage: swarm/run.sh <name>}
[[ $NAME =~ ^[a-z][a-z0-9-]*$ ]] || { echo "invalid agent name" >&2; exit 2; }
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
# Agents may call an old worktree copy: always launch the current main version.
[ "$0" -ef "$REPO/swarm/run.sh" ] || exec "$REPO/swarm/run.sh" "$NAME"
cd "$REPO" || exit 1
python3 - "$REPO/swarm/roster.json" "$NAME" <<'PY' || exit 1
import json, sys
roster = json.load(open(sys.argv[1]))
if sys.argv[2] not in roster["agents"]:
    sys.exit("retired/unlisted agent: use one of the ten owners in swarm/roster.json")
if len(roster["agents"]) != 10 or roster["max_agents"] != 10:
    sys.exit("invalid roster: the user authorized ten agents total")
PY
D="$REPO/.agent/swarm/$NAME"
[ "$NAME" != lead ] || D="$REPO/.agent"
mkdir -p "$D/logs"
exec 7>"$D/codex-supervisor.lock"
flock -n 7 || { echo "already supervised: $NAME" >&2; exit 1; }
read -r MODEL EFFORT < <(python3 - "$REPO/swarm/roster.json" <<'PY'
import json, sys
r = json.load(open(sys.argv[1]))
assert r["model"] == "gpt-6.1-sol" and r["reasoning_effort"] == "xhigh"
print(r["model"], r["reasoning_effort"])
PY
)
stopped() { [ -e "$REPO/DONE" ] || [ -e "$REPO/STOP" ] || [ -e "$D/STOP" ]; }
stopped && exit 0
command -v codex >/dev/null || { echo "codex CLI not installed" >&2; exit 1; }
WT=$("$REPO/tools/worktree.sh" "$NAME") || exit 1
[ -s "$D/handoff.md" ] || python3 "$REPO/swarm/handoff.py" "$NAME" || exit 1
unit=""; agent=""
stop_run() {
  [ -z "$unit" ] || systemctl --user kill --signal=TERM "$unit.scope" 2>/dev/null || true
  [ -z "$agent" ] || kill -TERM "$agent" 2>/dev/null || true
}
trap 'stop_run; exit 0' TERM INT
run=0; fails=0
while ! stopped; do
  run=$((run + 1))
  stamp=$(date +%Y%m%d-%H%M%S)
  log="$D/logs/codex-$stamp-$run.jsonl"
  prompt="$D/prompt.md"
  python3 "$REPO/swarm/handoff.py" "$NAME" --board-updates || exit 1
  {
    printf "You are swarm agent '%s', continuing the existing trevorswing project.\n" "$NAME"
    if [ -s "$D/codex_session_id" ]; then
      printf 'Continue your existing work. Read your board_updates.md below and your latest workstream handoff.\n'
    else
      printf 'This is your first turn in this assigned scope. Read the complete handoff at %s/handoff.md first.\n' "$D"
      printf 'Read the migration handoff and preserved source logs/WIP; do not recreate finished ports.\n'
    fi
    printf 'Read current AGENTS.md, GOAL.md, swarm/DELIVERY.md, PENDING.md and PROGRESS.md from %s, plus docs/ENVIRONMENT.md.\n' "$REPO"
    printf 'Work in %s. Preserve its uncommitted work and continue your existing claim; inspect git status before changing anything. Do not blindly rebase a dirty worktree.\n' "$WT"
    python3 - "$REPO/swarm/roster.json" "$NAME" <<'PY'
import json, sys
role = json.load(open(sys.argv[1]))["agents"][sys.argv[2]]
print("The user authorized TEN agents TOTAL including lead, all GPT-6.1 Sol/xhigh. Your current scope (supersedes former broader scopes):")
print(role["scope"])
print("You inherit these former workstreams: " + ", ".join(role["sources"]) + ".")
PY
    printf 'Read %s/consolidated-handoff.md before resuming; read the complete source handoff before editing that inherited workstream. Own only the current roster scope; sequence work by dependencies and the standalone goal. Read migration-handoff.md before editing.\n' "$D"
    printf 'Inherited dirty worktrees and unmerged branches remain intact. You may work in your listed source worktrees as this SAME CLI agent, inspect status first, commit only their owned paths and queue their branches normally. Do not copy/rebase away WIP or restart the former agents.\n'
    printf 'Follow swarm/DELIVERY.md: acknowledge changed delivery priorities with your target session, observed blocker and next confirming run. Coordinate narrow transfers before shared-file edits; verify existing jobs before duplicates.\n'
    printf 'End goal: standalone C++ runtime, loading the user\047s GTA/MSM2 data; Peter/Miles, their own locomotion, traversal, suits and shaders. GTA host is also an oracle, not the final deliverable.\n'
    printf 'Coordinate through %s/swarm/board.md and swarm/post.sh. Read recent/new posts, not the entire multi-megabyte history; your own historical posts are in the handoff. AGENTS.md is newer than the old subagent brief on ownership.\n' "$REPO"
    [ -s "$D/codex_session_id" ] || printf 'Post a short RESUMED acknowledgment naming your claim, WIP and next concrete step, then do the work.\n'
    printf 'Keep RESULT posts short and evidence-based. Commit only your own paths and queue through tools/merge.sh.\n'
    printf 'Only the ten names in %s/swarm/roster.json may run; no extra agents, renamed replacements or built-in subagents. Existing-owner restarts use swarm/spawn.sh only. All use gpt-6.1-sol/xhigh. Do not launch Cursor, paid API fallbacks, or change billing/auth.\n' "$REPO"
    printf 'Do not repeat quota-error retries or poll without work. If blocked, update your handoff and work on another unclaimed useful item; if none exists, touch %s/STOP and finish.\n' "$D"
    printf 'Model processes were paused for migration; detached jobs may still run. Verify named PID/lock owners before starting any duplicate. Follow game locks, shared builds, VPN and private-repo rules. Stop when root STOP/DONE exists.\n'
    [ "$NAME" != lead ] || printf 'Own exact playable-session delivery and observed blocker coordination per swarm/DELIVERY.md. Rerun the integrated session after required dependencies publish; coordinate available owners and Phase 1 finishing work. DRIVING1 is standalone only; player ragdoll choice remains open when reached.\n'
    printf '\nNew/recent board posts: %s/board_updates.md\n' "$D"
    cat "$D/board_updates.md"
  } > "$prompt"
  args=(exec --ignore-user-config --json --color never -m "$MODEL"
    -c "model_reasoning_effort=\"$EFFORT\"" -c 'approval_policy="never"'
    -c 'sandbox_mode="danger-full-access"' -c 'forced_login_method="chatgpt"'
    -o "$D/last-message.md")
  if [ -s "$D/codex_session_id" ]; then
    args+=(resume "$(cat "$D/codex_session_id")" -)
  else
    args+=(-C "$WT" -)
  fi
  unit="swarm-codex-$NAME-$run-$$"
  printf '%s %s run %s model %s effort %s session %s\n' "$(date -Is)" "$NAME" "$run" "$MODEL" "$EFFORT" "$(cat "$D/codex_session_id" 2>/dev/null || echo new)" >> "$D/supervisor.log"
  systemd-run --user --quiet --scope --slice=swarm.slice --unit="$unit" \
    env -u OPENAI_API_KEY -u CODEX_API_KEY codex "${args[@]}" < "$prompt" > "$log" 2>&1 &
  agent=$!
  while kill -0 "$agent" 2>/dev/null; do
    # Save the new thread ID immediately, including if a run is interrupted later.
    if [ ! -s "$D/codex_session_id" ]; then
      python3 "$REPO/swarm/handoff.py" "$NAME" --session-from "$log"
    fi
    if stopped; then stop_run; break; fi
    quiet=$(( $(date +%s) - $(stat -c %Y "$log") ))
    if [ "$quiet" -ge 3600 ]; then
      printf '%s %s no output for %ss; stopping its scope\n' "$(date -Is)" "$NAME" "$quiet" >> "$D/supervisor.log"
      stop_run; break
    fi
    sleep 5
  done
  rc=0; wait "$agent" || rc=$?
  python3 "$REPO/swarm/handoff.py" "$NAME" --session-from "$log"
  unit=""; agent=""
  stopped && break
  if [ "$rc" -ne 0 ] && grep -Eiq 'usage_limit_reached|insufficient_quota|you.ve hit your usage limit|you have hit your usage limit|credit balance is too low' "$log"; then
    printf '%s Codex quota reached by %s. Swarm paused; resume only at user request. See %s\n' "$(date -Is)" "$NAME" "$log" > "$REPO/STOP"
    "$REPO/swarm/post.sh" "$NAME" "BLOCKED: Codex usage limit; swarm paused instead of retrying. Log ${log#"$REPO"/}."
    break
  fi
  if [ "$rc" -eq 0 ]; then
    fails=0
  else
    fails=$((fails + 1))
    printf '%s %s run failed rc=%s (%s consecutive); context retained\n' "$(date -Is)" "$NAME" "$rc" "$fails" >> "$D/supervisor.log"
    if [ "$fails" -ge 3 ]; then
      touch "$D/STOP"
      "$REPO/swarm/post.sh" "$NAME" "BLOCKED: three Codex failures; stopped with session/context retained. See ${log#"$REPO"/}."
      break
    fi
  fi
  delay=20; [ "$fails" -eq 0 ] || delay=$((fails * 60))
  for ((i=0; i<delay; i+=5)); do stopped && break; sleep 5; done
 done
