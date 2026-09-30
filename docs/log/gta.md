# GTA workstream log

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
