# Animation workstream log (`anim`)

Owner: `anim`. Code in `anim/` and `gta/ycdtool/`; docs `docs/anim.md`; outputs in `data/anim/` (gitignored).

## Handoff

Current task: port the MSM2 animation driver variables (part 1), decode the blend-tree order and bake variants
(part 2), arm IK and body-origin spec for the gta workstream (part 3).

- Part 1, swing drivers: `port/anim/swing_anim.cpp` + `port/include/msm2/anim.h` port the HeroStateSwing
  processor's animation update 0x132daf0 and its parts (0x132ea40 hand, 0x132d2f0 phase, 0x132e260 request,
  0x132c290 vars, 0x132dfb0 flop, 0x132d7d0 bend, 0x132e5f0 rate, 0x132ee00 web). `tests/anim/swing_anim_test.cpp`
  (`anim_swing`) replays each recorded call with its graph/engine calls (arguments compared, results replayed)
  and filters the API calls by return address only: all 9 bit-exact on `dev/anim2-*` and `dev/anim3-*`
  (3427 calls each, all Miles like the whole test set). anim1 has no `ret` dumps and is skipped.
- Harness issue (asked the lead): 86ce897 added `callers 1328000-1330000` to the graph API hooks. The DLL's
  `from_callers` compares the raw return address, so a tail call from a hooked driver (0x132d7d0 ends in
  `jmp SetVariable`, returning to the hook's `ts_exit`) is dropped. Fix in `harness/hook/src/hooks.cpp`
  `ts_on_pre`: if `*ret == &ts_exit`, filter with the top shadow entry's `ret`. Until then the test skips the
  Bend SetVariable in sessions whose spec filters anim_setvar (reads the session's spec.spec).
- `port/anim/vars.cpp` (graph variable table 0x28cebc0/0x28d4340/0x308def0): test `anim_vars`
  (tests/anim/vars_test.cpp) 287040 checks, 0 mismatches on `dev/anim2-swing_jump_chain` (1323 swing updates,
  the last session recorded without `callers` on the table hooks). Entry flag bits 0/2 and byte 6 are shared
  with the graph evaluator; only bit 1 is compared.
- Blend rule checked: `anim/blend_rule_check.py` 0 mismatches over 200 swing requests in 7 sessions
  (docs/anim.md 8.1/8.2); "previous" = the layer's current instance.
- Web-zip driver 0x139caf0 (vf35 of ZipToPointLaunch/Ground/Wall/WallCrack/Vent) and AirDive's DivePitch
  0x12d2800 ported (`port/anim/zip_anim.cpp`, `port/include/msm2/anim_zip.h`), hooks `anim_zip_vars` /
  `anim_dive_pitch` in anim.spec (anim_setvar callers now include 139caf0-139cf48), test `anim_zip`
  (tests/anim/zip_anim_test.cpp): anim_zip_vars 422 checks, anim_dive_pitch 157 checks, 0 mismatches on
  `dev/anim3-*` (point_launch, web_zip, zip_wall, swing_dive, fall_rt130). All zip calls were ZipToPointLaunch;
  Ground/Wall/WallCrack/Vent share the code but were not recorded.
- 0x11618c0 is the WebYank combat aim driver (callers HeroStateWebYank*), not traversal: not ported. Drivers
  inside other workstreams' states (jump 12db620, fall 12d18a0 vf29, land 1300360) call AnimGraph::SetVar from
  those state ports.
- Part 2 done (docs/anim.md section 5, docs/re/anim.md): `anim/animset_nodes.py <hero> --parse <Class>` /
  `--group <Group>` decode node trees, variable bindings, transitions and clip groups. Web_Swing_RH_A per joint
  q = W * mirror(L) * T * B * M (additive kernel 0x292fa70: q = nlerp(qa, qb * qa, w)). `anim/bake_swing.py`
  bakes `trevorswing@swingvar` (30 clips), `@intro` (85), `@flop` (40) into `data/anim/ycd/` (played in game).
- Fall-to-swing handover: docs/anim.md section 8 (blend rule 8.1, entry sequence and trees 8.2, host needs
  8.3), blend times of the entry classes and the transitions into them from both animsets.
- Part 3: body origin + web arm IK spec in docs/anim.md section 7. In game 23:15: baked swingvar/intro/flop
  clips play (48/48 shots), SET_IK_TARGET arm IK works on a held custom clip (`anim/ingame_ik.py`). The gta5
  lock is released and RageOpenV/newmods are removed.
- Tools: `anim/tools/symx.py <start> <end> --reg rcx=p --take rva=1` symbolic executor for float code paths.

Earlier (clips route, done):

- Works: custom clip dictionaries load and play on Trevor in GTA V Enhanced 1.0.1158.13 through a patched
  RageOpenV loader plus a `trevorswing` DLC pack in `~/Games/GTAV/newmods/` (`anim/pack.py install <ycd>...`,
  `anim/pack.py remove`). Evidence `data/screenshots/anim/route_summary.png`. Details in `docs/anim.md`.
- Trevor's skeleton: `data/anim/gta_skeleton_player_two.json` (282 bones) from `ycdtool skeleton`.
- Game state: RageOpenV and `newmods/` are NOT installed between sessions. The gta5 lock is not held.
- Retargeting: `anim/retarget.py` -> 6 dictionaries / 11 clips in `data/anim/ycd/`, all verified in game.
  Custom clips need BoneIds sorted by (track, bone id), otherwise the game drops tracks silently.
- Session recipe: `python3 gta/harness/gtalock.py lock anim; export GTA_OWNER=anim;
  python3 anim/pack.py install data/anim/ycd/*.ycd; python3 gta/harness/boot.py; ...;
  gta/harness/gta.sh stop; python3 anim/pack.py remove; python3 gta/harness/gtalock.py unlock`.

## 2026-09-30 22:55 — Blend tree decoded, variants baked, fall-to-swing spec

- Node blob format (types 1/2/5/10, variable table, transitions, clip groups) and the op kernels (lerp ops 5/7,
  additive op 6 0x292fa70, difference op 8) documented in docs/anim.md section 5 and docs/re/anim.md.
- Web_Swing_RH_A: Node 55 = Additive(Node 23, wiggle); Node 23 = Additive(main @ Swing_Time, Additive(Additive(bend,
  twist), Mirror(lean))). LH_A = Mirror(same with plain lean). The 2RH pose clips are deltas (twist_0 exactly
  identity), lean rolls a_body +-90 degrees.
- `anim/bake_swing.py --check`: 3-clip barycentric blend of the Twist x Lean grid within 1.06 degrees of the exact
  tree (5 off-grid points); neutral variant = web_swing_rh_a within 0.05 degrees. Retarget round trip 0.018
  degrees, direction error <= 0.003 degrees on all 155 baked clips. `anim/test_retarget.py`: 5 passed.
  Renders `data/anim/renders/swingvar/sheet_f090.png`, `data/anim/renders/intro/sheet.png`.
- Fall-to-swing: graph+0x68 = 1.0 (0x28c6230), class words 14..17 -> instance +0x41c..+0x428 (0x28d8ef0); from
  Fall_Land / Air_Lean the intro blends in 0.15 s, the flop 0.20 s 10 frames later; intro clip chosen by
  kFallMode (AirPose / Skydive / FastFall group members; no Skydive clip in Fwd_U090_2RH_Group).

## 2026-09-30 22:20 — Swing animation drivers ported, bit-exact

- `anim/survey.py` + `anim/specs/survey.spec` located the drivers of the graph variables (SetVariable 0x28cebc0
  callers); names of the variable hashes from `re/hashname.py` (hash 0x307b620, CRC table 0x83783d0).
- Port of the 9 swing functions; `anim_swing` test: hand 946/946, phase 946/946, request 946/946, vars 962/962,
  flop 946/946, bend 946/946, rate 946/946, web 946/946, update 946/946 calls bit-exact (anim1, 3921 frames).
- Found while testing: 0x3676910 time source flag 8 = actor clock of the handle at state+8; 0x132c290 looks up
  the base-layer instance unconditionally before 0x28da620; 0xaac7a0 writes the new line handle to proc+0x10c;
  Restart/SetRate/SetVariable call 0x28b6720 and fan out to sub-graphs themselves.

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

## 2026-09-30 23:10 — anim2 sessions: swing drivers and blend rule verified

- `anim_swing` (tests/anim/swing_anim_test.cpp, built from HEAD + this file because launch.h in the working
  tree fails its static asserts): 9/9 PASS, 1809 calls each, 0 mismatches, sessions
  `dev/anim2-swing_jump_chain` and `dev/anim2-swing_dive`. Filtering by return address only (heuristics and
  `lineAfter` removed); tail calls from hooked drivers return to the hook stub, outside the image, and are kept.
- `anim/blend_rule_check.py dev/anim2-swing_jump_chain dev/anim2-swing_dive`: 0 mismatches over 140 requests.
- docs/anim.md 8.1-8.3: blend words of the entry classes (Peter and Miles), transition sources, recorded entry
  timings, host rule for the GTA fall pose (previous instance without transitions -> word 14).
- All test set sessions are Miles; the clips are Peter's. Harness `callers` tail-call issue in the Handoff.

## 2026-09-30 23:19 — Zip and dive drivers ported, variants and arm IK checked in game

- `port/anim/zip_anim.cpp`: ZipAnimVars (0x139caf0) and DivePitch (0x12d2800); test `anim_zip` builds, waits
  for anim3 (queued). anim.spec: hooks anim_zip_vars (proc 0x580, actor, post regs) and anim_dive_pitch.
- GTA session (gta5 lock, pack swing + swingvar + intro + flop): `anim/ingame_shots.py 3 <dict>/<clip>...` on 8
  baked clips, `anim_playing` 1 on 48/48 shots, sheets `data/screenshots/anim/<clip>_ingame.png`;
  `anim/ingame_ik.py` right arm IK to a 25 m target on a held clip, `data/screenshots/anim/ik_web_swing_rh_t50_l50.png`.

## 2026-09-30 23:24 — Graph variable table verified

- `anim_vars` (tests/anim/vars_test.cpp): replays each swing update's SetVariable / VarWrite calls on the
  recorded hero table; 287040 checks, 0 mismatches (`dev/anim2-swing_jump_chain`). Fan-out: SetVar calls
  SubGraphs::SetVar per subMask bit; the original resolves each handle (graph+0xcd4+4*slot, 0x29bd7b0) and calls
  vf 0x70 only when it resolves (1 of 9 slots in the recording).

## 2026-10-01 00:00 — Blend rule with several blending-out instances; anim3 results

- 0x28cff60 reads the transition table of the layer's current instance only ([graph+0xe0][layer]), then blends
  out every flagged instance of the layer over the chosen time. anim3-web_zip frame 3837 (two instances with
  transitions 0.35 and 0.15 into Web_Swing_Kick_2RH_A, engine 0.15) confirmed it. `anim/blend_rule_check.py`
  uses the last blend-out's table: 0 mismatches over 200 requests on anim2 + anim3 (7 sessions).
- ctest `anim_swing`, `anim_zip`, `anim_vars` pass: anim_swing 9 x 3427 checks (anim_swing_vars 3485),
  anim_zip_vars 422, anim_dive_pitch 157, anim_vars 287040, all 0 mismatches.
- anim3-fall_rt130: Fall_Cycle -> Air_ToDive -> wall run -> Wall_Run_Jump_Spin_Rt_ToSwing_RH (0.16) ->
  Web_Swing_Intro_Flop_RH (0.20), not a free-fall entry this run (docs/anim.md 8.1).
- Files: anim/blend_rule_check.py, docs/anim.md, docs/log/anim.md, docs/re/anim.md.
