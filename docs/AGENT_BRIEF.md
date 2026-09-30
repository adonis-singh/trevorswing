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

## Game locks (several workstreams need the same game)

Only one MSM2 and one GTA instance may run at a time. Before starting a game, take its lock:
`mkdir data/locks/msm2` (or `data/locks/gta5`); `mkdir` is atomic and fails if the lock is held. Then write
your workstream name and the time to `data/locks/<game>/owner`. Remove the directory when your game session
ends (after stopping the game). If the lock is held, do other work and retry every few minutes. A lock is
stale only if its owner file is older than 45 minutes and no process of that game is running; then remove
it. Keep sessions short: boot, do the recording or test, stop.

Start MSM2 only through `harness/msm2.py` and GTA only through `gta/harness/`, never by hand.

## Porting and differential tests

- Ported code: `port/<system>/` (sources, plus a `CMakeLists.txt` that does
  `target_sources(msm2port PRIVATE ...)`), public headers in `port/include/msm2/`. Shared math:
  `port/include/msm2/math.h` and `port/math/`, owned by the math workstream; other workstreams use it and
  ask the lead for changes.
- Tests: `tests/<system>/` with `difftest(<name> <sources>)` in its `CMakeLists.txt`. Reader:
  `tests/common/recording.h` (TSREC001). Each test runs on every session in `tests/testset.txt` and
  reports with `ts::Checker` (bit-exact). Call `ts::set_game_mxcsr()` first: the game runs with FTZ|DAZ.
- Build: `cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++ && cmake --build build && ctest --test-dir build`.
- Test set: sessions recorded by the harness workstream with the union of the spec files in
  `harness/hook/specs/testset/`. If your system needs more recorded fields, add a spec file there named
  after your system and re-record the test set with the harness tool (under the MSM2 lock). An exact port
  passes on any recording, so re-recording never invalidates correct work.
- The reference is MSM2 running under GE-Proton here, so CRT math (`expf`, `exp`, `pow`, `powf`, `cosf`,
  `sinf`, `tanf`, ...) is **Wine's builtin ucrtbase** (`src-wine/dlls/msvcrt/math.c`), not Microsoft's.
- Keep RE notes for your system in its own `docs/re/<system>.md`. `re/names.tsv` and
  `docs/re/functions.md` are shared: make small appends, re-read right before editing.

- Pure leaf functions (engine math, Wine CRT math) can also be tested against the original machine code
  directly on Linux: map `Spider-Man2.exe` sections at its preferred base 0x140000000 (no relocations
  needed) and call through `__attribute__((ms_abi))` function pointers; the same works for Wine's
  builtin `ucrtbase.dll` from the msm2 prefix (a PE file). This allows exhaustive input sweeps. It adds to
  the recorded-session tests; it does not replace them.
- Do not wait for other workstreams. If something you need is missing (a math helper, a recorded field),
  code against the declared interface, record a dev session yourself under the lock
  (`data/recordings/dev/<system>-*`), and tell the lead in your final response what you needed.

## Interruptions and handoff

The lead's session can be interrupted, which ends every subagent mid-task. Therefore:
- Commit at least every 30 minutes of work.
- Keep a `## Handoff` section at the top of your `docs/log/<workstream>.md`, updated with every commit:
  what works, what is half done, which game/lock you hold, exact next steps. A fresh agent must be able to
  continue from it.
- On start, read your workstream log's Handoff first. If `data/locks/<game>/owner` names your workstream
  but no game process is running, it is a leftover from an interrupted run: remove it.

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
