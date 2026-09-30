# Rules for agents working in this repo

Read `GOAL.md` first, then `docs/ENVIRONMENT.md`, `PROGRESS.md` and `PENDING.md`.

## How to work

- You are the lead. Split independent workstreams (reverse engineering, harness, GTA plugin, animation
  retargeting, attach-volume generation) across subagents running Claude Opus 5.5. Give each subagent a
  clear task, the files it owns, and how its result will be checked. Review their results before relying
  on them.
- Progress is only what can be shown. After every meaningful step, append a dated entry to `PROGRESS.md`
  with the evidence: test names and pass counts, recording sessions used, files changed, screenshots.
- Keep `PENDING.md` as the list of every traversal system with its status (not started, located, ported,
  verified). Nothing is "verified" without passing differential tests.
- Commit to git often with short messages describing what changed.
- When the goal is met (steps 1 to 6 verified plus the demo video, per GOAL.md), write `DONE` in the repo root with a summary and the demo
  path, and stop.
- If you are stuck on something only the user can do, write it to `BLOCKED.md` and keep working on
  anything else that is unblocked.

## Hard rules

- This repo is private. Never add a git remote and never push anywhere.
- Never commit game files, extracted game assets, or game binaries. Recordings and generated data that
  contain game content go in `data/` which is gitignored.
- GTA V: story mode, offline only. Never enter GTA Online.
- Network: NordVPN must stay connected. Never run `nordvpn disconnect`, never change NordVPN, Tailscale,
  SSH, firewall or network settings, never reboot, shut down, log out, or suspend the machine. The user
  reaches this machine remotely; breaking the network strands it.
- Downloads of copyrighted material only through the existing qBittorrent (WebUI at 127.0.0.1:8089,
  bound to the VPN interface `nordlynx`). Ordinary tool and library downloads are fine directly.
- Do not touch other projects in `~/Projects` (especially `~/Projects/re4` and `~/Projects/eyebench*`),
  the Steam client or its accounts, or anything outside `~/Projects/trevorswing`, `~/Games`, and the
  Wine/Proton prefixes you create.
- Installing tools with `sudo pacman` is allowed. Nothing else with sudo.
- Time limit: 7 days from the start time recorded in `PROGRESS.md`.
