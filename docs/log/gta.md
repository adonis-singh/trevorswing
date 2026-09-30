# GTA workstream log

## Handoff

(updated 2026-09-30 19:50)

- Works: headless boot to Trevor downtown (~74 s); lock `data/locks/gta5` (`gta/harness/gtalock.py`, `GTA_OWNER`
  required by `gta.sh start` and `boot.py`); one-shot `gta/harness/session.py`; plugin built with CMake/mingw
  (`cmake/mingw.cmake`, `gta/plugin/CMakeLists.txt`, top-level `if(WIN32) add_subdirectory(gta/plugin)`), linking
  `msm2port` (currently only `port/math`); host adapter `gta/plugin/src/msm2host/` compiled with a stand-in
  traversal.
- Not yet verified in game: host adapter, pad injection, portcheck, IPL query, cross-game cases. Scripts ready:
  `session.py --owner gta ipl_state.py :: demo_host.py`, then `session.py --owner gta demo_crossgame.py`.
- Lock: none held by gta (anim held it at 19:30-19:50).
- Next: run the two sessions, fill `docs/cross-game.md` with the measured mechanisms, implement the rules found
  necessary in the host (`msm2host/crossgame.cpp`), replace the stand-in piece by piece as `port/state`,
  `port/swing`, `port/attach`, `port/camera` land (interface `msm2host/traversal.h`).

## 2026-09-30 16:00 — Headless boot to story free roam as Trevor

- `gta/harness/gta.sh` (start/stop/shot/key/reload) runs GTA in tmux `gta5`, identifies its own gamescope by PID
  and finds its Wayland socket and X display from the sockets that PID listens on (`ss -xlp`). Another agent's
  MSM2 gamescope ran at the same time on `gamescope-0` / `:0`; ours was `gamescope-1` / `:1`.
- Fresh profile starts in the Prologue. Fix: 100% story save "Uncalculated Risk" (legacy 2015 PC save,
  https://gtasnp.com/lJ9Ss0, md5 `9e8b6da0f1a381097048b6018651fbed`) kept in `~/Games/gta5-saves/lJ9Ss0/`.
  The RUNE crack does not use `Documents/Rockstar Games/GTAV Enhanced/Profiles`; it stores profile and saves in
  `C:\users\Public\Documents\Socialclub\RUNE\GTAV Enhanced\101001101010\` (found by the `pc_settings.bin` it
  wrote). Legacy saves load in Enhanced 1.0.1158.13 unchanged. `boot.py` resets that folder to only this save,
  so the landing page's "Resume Story" always loads it.
- Menus: Display Calibration only on the very first run. Landing page tabs ONLINE / GTA+ / STORY; `boot.py`
  presses E until the STORY tab box is the bright one (pixel check) and only then Enter, so Online cannot be
  entered. Save loads as Franklin on Mt Chiliad in first-person; switch to Trevor with the real character wheel
  (hold Alt, mouse flick to the bottom-right slot; Alt+F7 does not work), then plugin teleport to Legion Square,
  third-person camera, 12:00 frozen, EXTRASUNNY.
- Boot-to-free-roam as Trevor downtown: 81.9 s, 72.9 s, 73.4 s, 74.3 s, 73.8 s over five boots (launch to
  teleport done). Screenshot `data/screenshots/gta/boot_freeroam.png`.

## 2026-09-30 16:30 — ScriptHookV plugin

- `gta/plugin`: mingw build of `TrevorSwing.asi` (stub registered with ScriptHookV) plus `TrevorSwingCore.dll`
  (all logic), hot-reloaded in 2 frames by the `reload` command (`gta.sh reload`). ScriptHookV's own Ctrl+R
  reload did not trigger under gamescope/xdotool. NativeTrainer.asi moved to
  `~/Games/tools/scripthookv/NativeTrainer.asi.disabled`.
- ScriptHookV exports MSVC-mangled C++ names; resolved with GetProcAddress (`src/shv.cpp`).
- Natives: header generated from alloc8or/gta5-nativedb-data (`gen_natives.py`). 5155 of the 5180 hashes of the
  SDK's 2016 `natives.h` are in NativeDB (the 25 missing ones are natives removed from the game). ScriptHookV
  translates these original hashes at runtime; calling an unknown hash is fatal (modal "FATAL: Can't find
  native", game ends), observed once with a made-up hash. So every native the plugin calls without that error is
  verified against 1.0.1158.13. The generic `native` command therefore takes NativeDB names only.
- Finding: shape tests return a handle for map buildings (entity type 0); `GET_ENTITY_MODEL` on such a handle
  crashes inside GTA5_Enhanced.exe+0xFE9A2D. The plugin only queries models of peds/vehicles/objects.

## 2026-09-30 16:50 — Raycast demo

- `gta/harness/demo_raycast.py`, log `data/gta/raycast_demo.log`, screenshots
  `data/screenshots/gta/raycast_car.png`, `raycast_overview.png`, `raycast_traffic.png`.
- `START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` + `GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL`, player ignored,
  flags -1, options 7. Buildings: 8/8 fan rays from Legion Square hit (e.g. heading 0: pos 195.00,-903.91,32.19
  normal -0.574,-0.819,0.000 dist 29.1 m material 0x962C3F7B), roof probe from z=200 hits z=30.12 normal +Z.
  Spawned SULTAN 9.3 m ahead: hit, entity type 2, model 0x39DA2754. Live traffic from 12 m above each car:
  FELON, PRIMO, FUTO hit (type 2, normal ~+Z on the roof).
- Finding: AI traffic that GTA currently simulates as a "dummy" vehicle has no collision; probes pass through it
  (92 misses in that run, hit/miss for the same car flips between rounds, independent of include flags and
  options). Web-attach to cars needs either real-physics cars (near the player) or an analytic test against
  vehicle bounding boxes.

## 2026-09-30 17:00 — Driving demo: launch, rope swing, release, arc onto a roof

- `gta/harness/demo_swing.py --shots --timescale 0.35`, log `data/gta/swing_demo.log`, per-frame CSV
  `data/gta/ctl/swing_demo.csv` (2181 frames), screenshots `data/screenshots/gta/swing_00..83.png`,
  `swing_roof.png`, summary `swing_summary.png`. Same result at time scale 1.0 (landing 137.5,-921.6 vs
  138.8,-921.4).
- Finding: a non-ragdoll ped in the air has its horizontal velocity braked by GTA at a constant ~31.6 m/s^2
  (12 m/s to 0 in 23 frames), and `IS_ENTITY_IN_AIR` stays 0 while it flies. The plugin therefore integrates the
  velocity itself (gravity 9.81, rope constraint) and sets it every frame; GTA does collision. A frame whose actual
  displacement differs from the set velocity by >4 m/s counts as a contact and the measured velocity is taken.
  Landing = driven vz <= 0 and `GET_ENTITY_HEIGHT_ABOVE_GROUND` < 1.3 m.
- Path chosen offline: `gta/harness/swing_sim.py` (same integrator) against a 2.5 m height map recorded with
  2337 downward raycasts (`data/gta/heights_legion.json`); 3459 of the 6048 searched trajectories are clear, 1784 of
  them land in the open square and stay clear with the release moved +-10 and +-20 frames.
- Run: launch (4,-12,24) m/s from 170,-835; apex 179.66,-863.98,60.83; attach ray hits the 133 m tower's east
  face at 126.12,-883.74,121.15 (building, normal 0.94,-0.34,0), rope 83.04 m; release at 162.60,-903.85,49.31
  with vel (-15.35,-11.29,-4.66); landed 138.79,-921.36,30.37 with 0 contacts. The kinematic arc to the brick roof
  was raycast in 24 segments per candidate apex: apex 5-20 m hit the facade (110.7,-927.0,72-84), apex 25 m clear;
  `arc_done` at 100,-928,85.29, landed on the roof at 99.27,-927.99,85.05.
- CSV checks (asserted by the script): modes none/free/rope/free/none/arc/free/none; all 1738 driven frames have
  `CAN_PED_RAGDOLL`=0 and `IS_PED_RAGDOLL`=0; after landing `CAN_PED_RAGDOLL`=1. Re-integrating the 525 rope frames
  from the first logged state with the logged frame times reproduces the game positions within 0.076 m.

## 2026-09-30 19:20-19:50 — Lock, sessions, port build, host adapter

- `gta/harness/gtalock.py lock|unlock|status|require` on `data/locks/gta5` (same stale rule as `harness/msm2.py`:
  owner file > 45 min and no `GTA5_Enhanced.exe`). `gta.sh start` and `boot.py` require `GTA_OWNER` to hold it.
- `gta/harness/session.py --owner O script.py [args] [:: script2.py ...]`: lock (exit 3 if held), boot, scripts,
  collect `data/gta/sessions/<name>-<time>/`, stop, unlock.
- Build moved from the Makefile to CMake: `cmake -S . -B gta/plugin/build -G Ninja
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake && cmake --build gta/plugin/build`. msm2port (port/math: vec, trig,
  slerp, crt + vendored Wine libm) builds with the top-level flags (-ffp-contract=off -mavx2 -mno-fma) under
  mingw 16.2 and links into TrevorSwingCore.dll; no plugin-side warnings.
- `portcheck` / `gta/plugin/tools/selftest.sh`: 896 port results hashed. Linux (clang): game MXCSR
  `9a52ffe94560e956`, default MXCSR `c56ae46ea19dc535`; `Len(1e-39,0,0)` is 0 with DAZ and NaN without
  (1/m overflows), so the MXCSR guard is observable.
- Host adapter `gta/plugin/src/msm2host/` (see gta/README.md): traversal.h interface, host.cpp mode switch,
  input.cpp pad from CONTROL natives + injection, world.cpp volumes/vehicle boxes/rays, coords.h, mxcsr.h,
  standin.cpp (stand-in, not MSM2 code).
