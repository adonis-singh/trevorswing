#!/usr/bin/env bash
# Agents' jobs started in a new tmux session (own tmux-spawn scope) or with a plain `systemd-run --user` (app.slice)
# land outside swarm.slice and escape the 44 GB cap. Run as swarm-strays.service (in swarm.slice): every 30 s it
# moves those processes into itself. tmux sessions lead, merge, qbt and swarm-* are left alone.
set -euo pipefail
U=/sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service
dest=/sys/fs/cgroup$(cut -d: -f3 /proc/self/cgroup)/cgroup.procs
repo=$HOME/Projects/trevorswing
move() { while read -r q; do echo "$q" > "$dest" 2>/dev/null || true; done < "$1"; }
while sleep 30; do
  tmux list-panes -a -F '#{session_name} #{pane_pid}' | while read -r s p; do
    case $s in swarm-*|lead|merge|qbt) continue ;; esac
    cg=$(cut -d: -f3 "/proc/$p/cgroup" 2>/dev/null) || continue
    if [[ $cg == */tmux-spawn-*.scope ]]; then move "/sys/fs/cgroup$cg/cgroup.procs"; fi
  done
  for f in "$U"/app.slice/*/cgroup.procs; do
    p=$(head -1 "$f") && [ -n "$p" ] || continue
    if [[ $(readlink "/proc/$p/cwd" 2>/dev/null) == "$repo"* ]]; then move "$f"; fi
  done
done
