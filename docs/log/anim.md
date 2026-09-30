# Animation workstream log (`anim`)

Owner: `anim`. Code in `anim/` and `gta/ycdtool/`; docs `docs/anim.md`; outputs in `data/anim/` (gitignored).

## Handoff

- Works: custom clip dictionaries load and play on Trevor in GTA V Enhanced 1.0.1158.13 through a patched
  RageOpenV loader plus a `trevorswing` DLC pack in `~/Games/GTAV/newmods/` (`anim/pack.py install <ycd>...`,
  `anim/pack.py remove`). Evidence `data/screenshots/anim/route_summary.png`. Details in `docs/anim.md`.
- Trevor's skeleton: `data/anim/gta_skeleton_player_two.json` (282 bones) from `ycdtool skeleton`.
- Game state: RageOpenV and `newmods/` are NOT installed between sessions (removed after each session, so other
  workstreams boot the stock install). The gta5 lock is not held.
- Retargeting works offline: `anim/retarget.py` -> 6 dictionaries / 11 clips in `data/anim/ycd/`, renders
  `anim/render_retarget.sh` -> `data/anim/renders/<clip>.png`. Runtime blending plan in `docs/anim.md` section 5.
- Verified in game: all 11 clips play on Trevor and match the renders (`data/screenshots/anim/<clip>_ingame.png`).
  Custom clips need BoneIds sorted by (track, bone id), otherwise the game drops tracks silently.
- Not done: baked twist/bend/lean variants (additive composition order unconfirmed).
- Session recipe: `python3 gta/harness/gtalock.py lock anim; export GTA_OWNER=anim;
  python3 anim/pack.py install data/anim/ycd/*.ycd; python3 gta/harness/boot.py; ...;
  gta/harness/gta.sh stop; python3 anim/pack.py remove; python3 gta/harness/gtalock.py unlock`.
  `boot.py` needs `gta/plugin/build/TrevorSwing{.asi,Core.dll}` (gta workstream's build).

## 2026-09-30 19:20 — Game install repaired

- Found `~/Games/GTAV` broken by the interrupted gta agent's test: modified `update/x64/dlcpacks/patchday2ng/dlc.rpf`
  (md5 f9cb29cf…) installed and `rpf.cache` moved away; its last boot showed "Corrupt game data"
  (`data/gta/run/boot_probe.png` of 17:42). Restored both from `~/Games/backup/gta5/` (dlc.rpf md5 52f5e2cb…,
  rpf.cache md5 dc2324fd… = the original `rpf.cache.moved`) under the gta5 lock.

## 2026-09-30 19:45 — Custom .ycd route proven in game

- `GTA5_Enhanced.exe` .text is encrypted on disk (entropy 7.99). `anim/loader/dump.cpp` (TSDump.asi) dumps the
  in-memory image from inside the game: `data/anim/gtadump/image_{0,2000,20000}.bin` (load base 0x6ffff6ca0000).
  Code is already decrypted when ASIs load (t=0 dump).
- All 18 Enhanced byte patterns of RageOpenV f742117 match exactly once in the dump (none on disk).
- Built RageOpenV with mingw (`anim/loader/build_rageopenv.sh`, `anim/loader/rageopenv-mingw.patch`). Three boots
  to get it working, each fix from the log plus the dump:
  1. Crash while opening `dlcpacks:/trevorswing/dlc.rpf` through RageOpenV's C++ device: its fiDevice vtable is
     the Legacy layout. `anim/loader/vtdump.py` on the game's vtables: Enhanced has 48 slots, slot 35 is new
     (takes a path, returns a device kind: Local 3, DStorage 2), SafeRead/SafeWrite moved to 36/37 (the base
     implementations 0x10da40/0x10daa0 shared by every device vtable). The default at slot 34 returns 0
     (emulated with unicorn; RageOpenV returned 2).
  2. With the vtable fixed the pack mounted and `DOES_ANIM_DICT_EXIST("trevorswing@test")` = 1, but
     `HAS_ANIM_DICT_LOADED` stayed 0: the streamer only queried IsRpf/GetLowLevelDevice/IsMemoryMappedDevice and
     then does its own reads on the OpenBulk handle, which RageOpenV's device fakes with a `std::ifstream*`.
  3. Replaced the C++ device with the game's own `fiDeviceRelative` (its vtable, as the game constructs it at
     rva 0x4f8070: 0x118 bytes, vtable, +8 = 0, SetPath(path, true, null), Mount). Boot 85.1 s,
     `DOES_ANIM_DICT_EXIST` 1, `HAS_ANIM_DICT_LOADED` 1 after 0.5 s, `TASK_PLAY_ANIM` -> `IS_ENTITY_PLAYING_ANIM` 1.
- Clip: `gta/ycdtool/make_test_clip.py` `arm_sweep` (SKEL_R_UpperArm 0..150 deg about local Z from identity),
  held at phases 0, 0.5, 1.0 with `anim_hold`: `data/screenshots/anim/route_before.png`,
  `route_arm_sweep_{000,050,100}.png`, montage `route_summary.png` (right arm out to the side at 0 and 1.0,
  across the body at 0.5; not a stock pose). RageOpenV log `data/anim/RageOpenV_route.log`.
- ycdtool: new `find`, `extract`, `skeleton` commands; `ShadersGen9Conversion.xml` copied next to the tool
  (needed to load .yft). `skeleton ~/Games/GTAV player_two.yft` -> 282 bones from
  `x64v.rpf/models/cdimages/streamedpeds_players.rpf/player_two.yft`.

## 2026-09-30 21:00 — Retargeting pipeline, renders, blend graph variables

- `anim/retarget.py` + `anim/bonemap.tsv` (57 mapped GTA bones) + `anim/ycdxml.py` (CodeWalker YCD XML
  reader/writer). Conventions from stock clips (`skydive@base`, `move_p_m_two_idles@generic` via
  `ycdtool export`): ped faces +Y with SKEL_ROOT rotation ~identity, track 0/1 bone T/R, 5/6 mover.
- `data/venv/bin/python anim/retarget.py` -> `data/anim/ycd/trevorswing@{swing,release,kick,zip,launch,land}.ycd`,
  11 clips (list in docs/anim.md). Every clip: ycd round trip (import -> `ycdtool xml` -> read) max 0.0000 deg;
  aimed-bone direction error vs source 0.000 deg; leg scale 0.9507; landing foot heights within 3 cm of source.
- Renders: `anim/render_retarget.sh 5` (headless Blender 5.2.2, 13 s) -> `data/anim/renders/<clip>.png`,
  reviewed: web_swing_rh_a right arm up the web line from frame 45, LH mirror raises the left arm, legs and spine
  curve match source in front and side views on all sheets; land_tocrouch feet on the ground plane.
- MSM2 blend logic located: driver variables written by `fn_28cebc0(ctx, crc32 name, value)`; swing writers
  fn_132c290 (Swing_Angle, Swing_Angle2 = Swing_Time = sat(arc angle / 180) monotonic, Pitch_Offset,
  Direction_*, Lean), fn_132d160/fn_132daf0 (Twist, SpringStep), fn_132d7d0 (Bend); `Web_Swing_RH_A` graph
  root declares Twist, Swing_Angle2, Bend, Swing_Time, Lean. Plan in docs/anim.md section 5.
- ycdtool: `xml` command (loose .ycd -> XML).

## 2026-09-30 22:30 — Retargeted clips verified in game

- First in-game session: clips played (`anim_playing` 1) but the web arm stayed down and the body stood on the
  ground, unlike the prediction (FK of the round-tripped clip drawn from the in-game camera positions). Switching
  all rotations to `QuatIndex` 3 changed nothing. Cause: our BoneIds were in skeleton order; every stock clip
  sorts them by (track, bone id) and the game drops tracks otherwise. `anim/ycdxml.py` now sorts (commit dbb0e8b).
- Rebuilt (round trip max 0.018 deg, direction error max 0.003 deg, 5/5 `anim/test_retarget.py`), one boot,
  `anim/ingame_shots.py 5` for all 6 dictionaries: 109/110 shots `playing=1` (one side shot of web_swing_rh_a at
  phase 0.97 caught idle; the front shot at that phase played). Sheets `data/screenshots/anim/<clip>_ingame.png`.
- Reviewed: web_swing_rh_a phase 0.48 right arm straight up, left arm out and down, knees bent back, body raised,
  as predicted; LH is the mirror; kicks keep the web arm up; land_tocrouch feet on the ground. Game stopped, pack
  removed, lock released.
