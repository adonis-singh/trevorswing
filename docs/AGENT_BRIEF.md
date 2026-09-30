# Brief for workstream subagents

Read `GOAL.md`, `AGENTS.md` and `docs/ENVIRONMENT.md` first. The lead agent coordinates; you own one
workstream and the directories listed for it in `PENDING.md` ("Workstreams").

## Hard rules (from AGENTS.md, repeated because they matter)

- Never add a git remote, never push. Never commit game files, extracted assets or binaries; those go in
  `data/` (gitignored).
- GTA V story mode offline only. Never GTA Online.
- Never touch NordVPN, Tailscale, SSH, firewall or network settings. Never reboot, shut down, log out or
  suspend. Never run `nordvpn` commands.
- Copyrighted downloads only via the existing qBittorrent (WebUI 127.0.0.1:8089). Tools and libraries
  can be downloaded directly.
- Stay inside `~/Projects/trevorswing`, `~/Games` and the Wine prefixes. Do not touch other projects, the
  Steam client, or tmux sessions `trevorswing` and `qbt`.
- `sudo pacman -S` is allowed; no other sudo.

## Sharing the machine with other workstreams

- Only the MSM2 harness workstream runs MSM2 (tmux session `msm2`), only the GTA workstream runs GTA
  (tmux session `gta5`). Both can run at the same time, each in its own headless gamescope.
- **Never** `pkill -f gamescope` or kill processes you did not start. Stop your game by the PID of your
  own gamescope, then `WINEPREFIX=<your prefix>/pfx wineserver -k`.
- Each gamescope creates its own Wayland socket (`/run/user/1000/gamescope-N`) and Xwayland display.
  Identify yours from your gamescope PID (its child Xwayland's `:N` argument, and the socket it created)
  before sending screenshots or key presses.
- A uinput virtual gamepad is visible to every Wine process on the machine. Prefer in-process input
  injection through your hook DLL / plugin.

## Code conventions

- C++20. Portable port code builds with clang on Linux (tests) and with `x86_64-w64-mingw32-g++` (Windows
  DLLs). Float code: `-ffp-contract=off`, no fast-math, and mirror the original's SSE/AVX/FMA operations
  exactly with intrinsics where needed.
- One code path, fail fast. No speculative fallbacks or defensive validators.
- Python for tooling is fine.
- Commit often with short messages, and only your own paths: `git add <your paths> && git commit -m "..."`.
  If `.git/index.lock` exists, wait a few seconds and retry; never delete it.
- Do not edit `PROGRESS.md` or `PENDING.md` (the lead does). Keep a dated log with evidence in
  `docs/log/<your-workstream>.md` and commit it.
