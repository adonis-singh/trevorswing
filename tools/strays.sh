#!/usr/bin/env bash
# tmux gives each new session its own systemd scope outside swarm.slice, so jobs agents start in tmux escaped the
# 44 GB cap. Run as swarm-strays.service (in swarm.slice): every 30 s it moves those sessions' processes into itself.
set -euo pipefail
dest=/sys/fs/cgroup$(cut -d: -f3 /proc/self/cgroup)/cgroup.procs
while sleep 30; do
  tmux list-panes -a -F '#{session_name} #{pane_pid}' | while read -r s p; do
    case $s in swarm-*|lead|merge|qbt) continue ;; esac
    cg=$(cut -d: -f3 "/proc/$p/cgroup" 2>/dev/null) || continue
    [[ $cg == */tmux-spawn-*.scope ]] || continue
    while read -r q; do echo "$q" > "$dest" 2>/dev/null || true; done < "/sys/fs/cgroup$cg/cgroup.procs"
  done
done
