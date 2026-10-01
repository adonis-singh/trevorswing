# Pending — map of the whole project (both phases)

Updated 2026-10-01 01:55 (lead, from the workstream handoffs in `docs/log/` and the board `swarm/board.md`).
Any agent may update its own rows; keep each row's status equal to its evidence.

Status values for ports: **not started**, **located** (addresses known and documented in `docs/re/`),
**ported** (C++ compiles and runs; "dev exact" in the notes means 0 mismatches on dev sessions only),
**verified** (every difftest of the system has >0 checks and 0 mismatches on every session in
`tests/testset.txt`, the 18-session set recorded with the current spec union). GOAL "Feel": until the
side-by-side video (real MSM2 left, Trevor in the host right, same pad script, ported physics, graph-driven
clips, ported camera, same hero's clips) exists, no traversal row is more than **ported**, whatever its tests say.
For non-port items: **not started**, **in progress**, **done** (with evidence).

Test set: 18 sessions, 15 Miles (midtown save) and 3 Peter (`corners_turns`, `high_swings`,
`peter_zip_wings`, peter_tower save). Full-suite table: testset-verify (board, `docs/log/testset-verify.md`).

## Phase 1 — MSM2 traversal ported, GTA V as host

### Step 1–2: harness and reverse engineering

| Item | Status | Evidence / notes |
|---|---|---|
| MSM2 headless harness (boot ~52 s, consistent start), hook DLL, pad injection, recorder, locks + queue | done | `docs/log/msm2-harness.md`, `harness/` |
| Caller filters (`callers`), `max_calls_per_frame`, video capture, `sidebyside.py` | done | `harness/hook/README.md`, `harness/SIDEBYSIDE.md` |
| Differential test set, 18 sessions, union of all testset specs | done | `tests/testset.txt`; recorded 00:50–01:36 by `record_testset.py --loop`, 0 sessions failed |
| Caller filter drops tail calls from hooked functions (returns to `ts_exit`) | done | faffed4: `callers` uses the real return address from the shadow stack; dev/harness-stick2: 637 anim_setvar tail calls from anim_swing_bend recorded (were dropped). Recordings start at a frame boundary (ce071b7) |
| StickWorldDirection 0x144e060 (stick -> world direction, magnitude, angle) | ported | msm2-harness, `docs/re/stick.md`: `input_stick_oracle` 20M inputs x 5 helpers vs the exe, 0 mismatches; `input_stick` dev/harness-stick1/2 71,184 + 65,882 checks, 0 mismatches; test set after the 02:52 re-record. Input_Axis 0x348aad0 is an input of the port |
| Pad -> Input_Axis (XInput stick 0x3221970, x negation 0x2a28e90, shaper 0x2a263f0/0x2a25780, history average in 0x348aad0) | ported | msm2-harness, `docs/re/input.md`: `input_stick_oracle` XInputStick + ShapeStick 2M inputs each vs the exe, 0 mismatches; `input_pad` dev/harness-input3 51,490 checks 0 mismatches incl. 15,246 host-model reads (MoveStick + Track from raw shorts + frame dt), camera stick and triggers; test set after the next re-record (input.spec committed) |
| MSM2 static RE tooling, codegen (AVX scalar, no FMA, FTZ/DAZ), config dumps | done | `re/`, `docs/re/codegen.md`, `docs/re/config.md` |

### Step 3: core traversal port

| System | Status | Evidence / notes |
|---|---|---|
| Math: engine trig, Slerp/BasisFromDir, vec/mat helpers, named idioms, Wine ucrtbase CRT | verified | 73 oracle tests 0 mismatches incl. NaN payloads, exhaustive over 2^32 for 1-arg functions (`docs/re/math.md`); `math_rec` on all 18 test-set sessions: 19 hooks, 4.30M calls, 19.7M checks, 0 mismatches (`data/math/math_rec_testset18.txt`, `docs/log/math.md` 10-01) |
| Swing tick: UpdateMotion 0x133b2b0, Physics 0x1334640 + subfunctions, input/config, facing | ported | difftests exact on the 18-session set, waits for the Feel side-by-side; 18-session test set (01:36), 0 mismatches: `swing_physics` 5,153,252 checks, `swing_motion` 5,221,811, `swing_motion_oracle` 5,392,673, `swing_physics_oracle` 5,153,252, `swing_motion_shadow` 10,762,544, `swing_motion_variants` 83,445,413 (mutated pre-states: facing modes 1-4, stages, swing modes 1-3, loop, wall impact, at rest), `swing_shadow` 1,495,159,989; also 0 on 19 dev sessions (`docs/log/port-swing.md`). Recorded coverage incl. loop-de-loop active/completed + mode 2 (dev dive5), stage 1 / facing 1 / mode 3 (dev hang6). Uncovered: collider stuck timer (attach oracle covers it) |
| State machine: TransitionSwing, swing CheckTransitions, Update, OnEnter/OnExit (driver + processor), InitVelocity, release, TransitionSwingJump | ported | difftests exact on the 18-session set, waits for the Feel side-by-side; 18-session test set, 0 mismatches: state_release 79366 checks, state_swing_exit 422993, state_swing_start 33006, state_swing_jump 4347, state_swing_update 45604, state_swing_enter 4655, state_init_vel 179, state_swing_onexit 4227, state_swing_proc 9959 (`docs/log/port-state.md`). AutoRelease 0x1339930 ported (ac5883e, runs inside CheckTransitions): state_swing_exit 422993 checks 0 mismatches on the 18 sessions with the AutoBreak params from the swing_physics tracker dump (scratch variant); the committed test reads the new `ab` dump (next re-record). Volume/apex branch and assist-mode angle not covered. ReleaseMomentum 0x1338550 ported (f60d448, runs inside OnExit), awaiting a recording with the stage dumps (dev/port-state-ar1, then the re-record). ChooseReleaseAnim 0x1338120 ported (0aba863, runs inside CheckTransitions): state_swing_exit 422769 checks 0 mismatches on the 18 sessions (scratch variant; event hooks and the override lookup are new in 4da1c80, so the committed test needs the re-record). dev/port-state-ar1 (hitches pad, spec 4da1c80): all 15 state tests 0 mismatches (state_swing_exit 24733 checks with AutoRelease, ChooseReleaseAnim events/override lookup; state_swing_onexit 232 with ReleaseMomentum on all 10 exits). OnEnter flags seen: 0, 0x20, 0x80, 0x240 (dive + perk); 1/4/8 come from requesters other than TransitionSwing (not on the free-fall path), 2/0x100 unrecorded |
| Air entry: Jump CheckTransitions 0x12e8950, Fall CheckTransitions 0x12d3260 | ported | difftests exact on the 18-session set, waits for the Feel side-by-side; state_air_exit 1749977 checks, 0 mismatches on the 18-session test set |
| Fall state (air motion vf41 + driver vfuncs, FallLocal per-frame, TransitionFall, Jump/Fall driver OnEnter, HeroStateFall processor) | ported | 18-session test set, 0 mismatches: state_air_motion 2288845, state_fall_update 748316, state_fall_enter 12880, state_transition_fall 50495, state_fall_proc 13 of 14 parts; HeroStateFall processor OnEnter 4 mismatches (anim graph +0x74 bit 2 from an anim var setter; fix cafcd6d waits for the re-record). Host seed list: `docs/re/swing-state-machine.md` 'Host seeding of a Fall entry' |
| Attach: SwingPointHunter per-frame entry (gather, generate, line tests, select, commit, hunt now, constructor), SwingCollider | ported | Difftests complete: `attach_rec` (8 recorded stages incl. collider) + `attach_oracle` (5 stages incl. per-frame chain vs original code) 0 mismatches on all 18 test set sessions, 274,118,732 checks (`docs/log/port-attach.md` 10-01 01:55); stays ported until the side-by-side. `sph_hunt` never called: HuntNow 0xf4a1f0 runs only from the cinematic/scripted swing starts 0x113f010/0x113f490 (request dispatch 0xf38cd0), not from free-roam swing starts (0x1119d70); covered by the oracle chain (80-121 calls per session). Oracle-only: collider stuck timer, custom-anchor volumes |
| Attach: DropoffHunter (floor probes for the hunter and swing physics: activation 0xf0a980, issue 0xf0af60, collect 0xf0c700, queries 0xf0bb50/0xf0b700) | ported | `dropoff_oracle` vs original code: 200k random frames 15,577,376 checks + dev/dropoff-1 states 543,114, 0 mismatches incl. NaN payloads; `dropoff_rec` on dev/dropoff-1 (recorded engine answers, chain over 9066 calls): 476,354 checks, 0 mismatches, 3 issues raced by the main thread's hero matrix replayed with the translation they read (`docs/re/dropoff-hunter.md`). Test set: `dropoff.spec` joins the 02:52 re-record. GTA host: `msm2host/dropoff.{h,cpp}` runs every frame in ported.cpp (collect before the hunter, issue after the move); the hunter's floor probes and swing physics' FloorPoint read it (a3ac13e) |
| Web-zip (enter, driver, CheckTransitions incl. AutoLaunchSling ledge crest, exit/launch solver, motion, probes incl. fan, aim/fan/fallback, td build, vf19) | ported | All 8 zip_* tests 0 mismatches with >0 checks on the 18-session test set (01:36): zip_p_enter 2421, zip_d_enter 1395, zip_check 2736, zip_effects 186, zip_ct 20112 (1416 calls, 91 AutoLaunchSling, 4 ledge crest requests), zip_exitvel 688, zip_launchvel 42, zip_setup 1302, zip_duration 93, zip_motion 25488, zip_probes 168096 (351 with the fan), zip_aim 185079 (824 +0x246, 1013 +0x1503f cone), zip_fan 3894253, zip_fallback 1430719, zip_td 506; zip_oracle vs exe: StickCone 0x1457950 4M, SlingExitVelocity 0x1380750 4M, JumpAnimId 0x1392d20 900, 0 mismatches (`docs/log/port-zip.md`). Since 02:15 also HeroWebZipManager (zip_mgr), context flags 0x11414b0 (zip_ctx) and the GTA host web zip HostZip (`gta/plugin/src/msm2host/zip.{h,cpp}`, zip_host chained over whole sessions: port-zip-13 and the 4 re-recorded testset.new sessions done at 03:45, query 647,020 / start 6,815 / zip 479 / target 78,764, 0 mismatches; the 01:36 set lacks the manager hooks); HostZip wired into ported.cpp by swing-host (a8a391f); context head/tail 0x11414b0 numeric part in HostZip (c4a156f, perch-issue's ContextHead/ContextTail; checked by zip_host once a session has both the manager hooks and the ctx_fov dumps); zip_host on the 7 testset.new sessions at 04:10: query 897,462 / start 11,707 / zip 576 / target 138,305, 0 mismatches. dev/tracker-1 (first session with the manager hooks and the context dumps): head/tail 0x11414b0 on 3,258 frames, query 298,380 / start 1,527 / zip 3,437 / target 38,792, 0 mismatches; the context camera is the final camera (vf17 flag 1), ZipFrame.cameraFinal (cbd84fe). HostZip uses the ported tracker (a1d7674). Stays ported until the side-by-side. Never reached in free roam: config getters 0x107d340 (needs combat targets) / 0x107d3e0 (0x14543b0 false outdoors); zip kind 4 (TM flag bit 15, zip_lockout4) and +0x309 camera modifier 0x1060330 (flag bit 15 of the target): caller not identified, never set; volume height zip_volh (no height-limit volume around the test-set routes); attach to an entity (zip_td_left/right pre ent: zips only hit static geometry, a zip onto a moving vehicle would reach it); anim ids in r9 of 0x111b670 (always null). Ported but never recorded: perch branch of the fan. Not ported: zip-point list ranking (0x11512e0/0x114df80/0x1457670/0x14582a0), entity exit 0x13954d0 (+0x2fc never set); root motion +0x1bd is never written |
| HeroTraversalTracker: SetFallMode 0xf329f0, JumpState 0xf2fcd0, SetReleaseBlend 0xf33110, FallMomentum 0xf2d8d0 (caps 0xf2fe00/0xf30000), momentum reward 0xf37ca0 | ported | zip-port, `port/tracker/{fall_mode,momentum}.cpp`, `port/include/msm2/tracker.h` (overlay of the 0x780 tracker bytes), spec `harness/hook/specs/testset/tracker.spec` (not in a test-set recording yet), test `tests/tracker/tracker_test.cpp` (target `tracker`). Dev exact on dev/tracker-1 (web_zip pad, Miles): tracker_fall_mode 691, tracker_release 216, tracker_momentum 1320 checks, 0 mismatches. Not covered: the +0x76c fall-mode lock, FallMomentum's long branch (+0xc04/+0xc0c). Host: HostZip runs them on ported.cpp's tracker bytes (a1d7674; FallModeTag is a stand-in, BonusSum 1.0 from Miles' components) |
| Point launch (velocity, motion, flight, TM, OnEnter, selection 0x10c4190/0x14582a0) | ported | all six launch_* tests 0 mismatches on the 18-session test set (01:36): select and tm on all 18 (select 649k-5.36M checks per session), velocity/motion/flight/enter on the 4 with launches (hitches, point_launch, swing_dive, swing_hang); stays ported until the side-by-side. HeroPerchTargeting candidates ported (launch-port, dev only until the test set is re-recorded with launch.spec from f6fd95c): gather 0x10bfbd0 + mode select 0x1458500 (launch_gather), segment filter 0x10c0970 + 0x310dc40 index (launch_segment), builders 0x10c3490/0x10c2ca0 (launch_build), insert 0x10becc0 (launch_insert), post filter 0x10c1fe0 + ranking 0x10c2440 (launch_post); dev/launch-14: gather 18,419,253, segment 1,019,514, build 1,885,104 (991 alternate), insert 4,874,100, post 9,738,164 (1158 moved slots, 92 standing-ledge deselects), select 3,682,663 checks, 0 mismatches. Post filter queries 0x1457b40 (ledge snap; Target rewrite never true with its hook), 0xfa9840, 0x1464c50 not ported; setup/issue 0x10c0f70 are perch-issue's. ZipSpeedSetupAlt 0x139f5f0 unverified (0 occurrences with its hook) |
| Swing camera: SwingCam, FollowController modes 1/2/3/6/7/8/0xf, mover FrameA/B | ported | every camera test 0 mismatches on dev/camera-dev9; aborting (unported) paths listed in `docs/log/port-camera.md` |
| Ground → swing entry (ground → Jump/Fall → air CheckTransitions → swing) | ported | RE `docs/re/abilities/ground-entry.md`; host uses the ported air CheckTransitions |

### Step 4: GTA side

| Item | Status | Evidence / notes |
|---|---|---|
| GTA headless harness, lock, one-shot sessions (no Proton log) | done | `docs/log/gta.md`, `gta/harness/` |
| Plugin (hot reload, control channel, raycasts), links msm2port, MXCSR handled | done | `gta/plugin/`; `wintests` equal under Wine and native |
| Mode switch: RT → MSM2 Jump (ground) / Fall (air) → ported air CheckTransitions → swing; grounded → GTA | in progress | works with the stand-in swing; stand-in drags Trevor along the ground (no ground exit) |
| Ported swing tick driving the ped (replaces stand-in) | ported | swing-host, commits 42c732a (swing) and 7d10cca (air states): `msm2host/ported.cpp` runs Swing CheckTransitions/UpdateMotion/anim update/Update, OnEnter/OnExit (driver + processor), TransitionSwingJump; `msm2host/air.cpp` runs the ported Jump/SwingJump/Fall OnEnter, air motion vf41, Update on driver images from `tools/airtuning.py` (.tsair next to the .tst), tracker fall speed 0xf34660 (dcdc3a7); web zip through zip-port's HostZip (a8a391f: air vf36 and the swing's early zip slot, exit into SwingJump 0x12, targeting every frame). Host air answers vs recordings: `air_host` 54112 checks (Jump 0, SwingJump 0x11/0x12, Fall 0xb), `tracker_fall_speed` 20742 checks, 0 mismatches on the 18-session set. Offline tse_game: fall -> swing -> swing_jump chain to 76.4 m/s (rt_forward.pad); swing -> release -> zip -> swing_jump 0x12 -> re-zip (zip_test.pad, run13). Not yet in a GTA session with this build. STAND-INs: camera, stick dir 0x144e060, release momentum stages (HeroSwingConfig +0xdc0/+0xdd0 not in the .tst), tracker momentum / fall mode / jump state, air anim answers, fall assist 0xf14c70, platforms, TransitionGroundJump, AirDive (vf34), zip block input 0x20198eae, swing anim graph |
| Free fall into swing (seed Fall with GTA pos/vel, ragdoll suppressed, blend from fall pose) | in progress | host side done: 6 runs (Legion drops, roof jump, heli bail, GTA terminal speed 31.4 m/s) swing 1-3 frames after RT, 0 ragdoll frames; side-by-side against MSM2 `fall_rt170` (RT at 42.5 m/s, swing 8 frames later) and `high_swings`: `data/gta/sessions/voice8-20261001-015536/fall_<run>.mp4`, `fall_compare.json`. Motion after the attach is still the stand-in (swing-host) |
| Falling screams / landing grunts / near-miss via GTA speech, GTA's conditions | done (host) | `docs/re-gta/speech.md` (code-level rules), `msm2host/voice.cpp`, session voice7 |
| Attach queries on `.tsvol` + GTA raycasts incl. vehicles | in progress | brute-force query; analytic vehicle boxes (traffic 10/10) |
| LedgePaths runtime + LedgePathHunter: loader curve init 0x29e7c90, curve queries (closest point, tangent), hunter constructor 0xf9d880, Update 0xfa24f0 (list 3 range, 9 query spheres), filler 0xfa1bb0 (bounds, accept, entry 0xfaa110), LedgeRef refresh 0xfa9d80; host objects `volumes/runtime/ledgeworld.h` | ported | volumes, `docs/re/ledgepaths.md`, tests `tests/ledge/` on `harness/hook/specs/testset/ledge.spec` (joins the 02:52 re-record). Dev exact: dev/ledge-1s full-chain (curve 430,336, fill 161,945, build 192,719 checks) and dev/ledge-3 on the committed test-set spec (build 8,959, curve 61,970, fill 74,751: 27,567 bounds + 13,771 accept decisions, update 127,502 incl. list 3's camera-offset centre), 0 mismatches; ledge_ref on dev/ledge-5 6,845 refreshes (6,405 change the entry), 0 mismatches (lp_ref/lp_refoff join the next re-record). Not ported: spatial query 0x2cf9be0 (host broadphase, candidate order differs). `ledge_world`: 13,513 LS paths built from the .tslp, 261,694 checks |
| Attach volumes from GTA collision (`.tsvol`) and LS LedgePaths (`.tslp`) | in progress | v1 10,231 volumes; LedgePaths decoder round trip 2,755/2,755, 8,732 LS paths; roof-edge support p75 0.01 m vs MSM2 0.01 (path height from the surface under it, 2 m fine-snap samples; 8,969 paths, `tslp_check` and `ledge_world` 172,739 checks 0 mismatches); point perches 36 vs 78 per tile (poles + free-standing rooftop objects, `roof_perch`), 13,513 paths (`docs/log/volumes.md`) |
| Pad script replay in plugin (`padscript`) | done | e1ec0bf (sidebyside) |
| GTA oracle recorder (`TrevorSwingRE.asi`, inline hooks, TSREC001) | done | `docs/log/gta-re.md`; 7 hooks 17 min with no tamper response |
| Trevor pinned (config value), underwear outfit kept | done | GOAL; current save |

### Step 5: animation

| Item | Status | Evidence / notes |
|---|---|---|
| Skeleton, clips, animset decode (node trees, bindings, transitions) | done | `docs/anim.md` §5, `anim/animset_nodes.py` |
| Retarget + bake to ycd, playback in GTA Enhanced (RageOpenV + dlc pack) | done | `@swingvar` 30, `@intro` 85, `@flop` 40 clips play in game |
| Driver variables: swing anim update 0x132daf0 + parts, var table, zip driver, dive pitch | ported | `anim_swing` 9 functions, `anim_vars` 287,040 checks, `anim_zip` dev exact; blend rule 0 mismatches over 200 requests |
| Host anim graph runtime (SetVar/Request/blend rule, variant weights) | in progress | anim-blend claim (board 01:38) |

### Step 6: cross-game interactions (`docs/cross-game.md`)

| Item | Status | Notes |
|---|---|---|
| Rule table | done | `docs/cross-game.md` |
| Swing into car → vehicle impulse | calibrated | peaks 0.68–1.20 m/s vs GTA reference 0.73–1.02 (cal11, cross11) |
| Land on moving truck, zip to heli, wanted level | shown in game | cross3, host2 sessions |
| Peds panic / ragdoll / film | shown in game | ragdoll on impact, watching (host2, cross5); no film or flee, as GTA's own `shockingevents.ymt` sets for the weird-ped event it raises (film chance 0; `docs/cross-game.md`) |

### Step 7: full traversal set (dev exact = 0 mismatches on dev sessions only)

| Ability | Status | Notes |
|---|---|---|
| Swing corner = corner tether | ported | dev exact (entry, update, enter, exits) |
| Slingshot | ported | dev exact (charge, launch) |
| Charged jump | ported | dev exact (charge, ready, launch) |
| Swing-fail dive | ported | dev exact, 1 recorded dive |
| Dive (player) | ported | dev exact except the diving branch (not recorded) |
| Loop-de-loop | ported | difftests exact on the 18-session set, waits for the Feel side-by-side; inside the swing tick (+0x674 from TD 0x200, facing mode 4, swing mode 2): swing tests 0 mismatches on the 18-session test set (testset/swing_dive loop active) and dev dive1/dive5 (loop completed); `swing_motion_variants` loop / loop done on every session |
| Web wings | ported | dev exact on wings4 + wings6 (`abilities_web_wings` 189,167 checks, 0 mismatches): per-frame update 0x143fbe0 whole and per step, probe issue 0x146ca60, collider read 0x146d3b0, OnEnter 0x14370c0 (5), OnExit 0x1437f10 (5), CheckTransitions 0x14378d0 + landing 0x143d9d0 (874 checks, 5 taken). Glide start 0x1120960 + input test 0x1138ee0 + deploy velocity 0x1135b90 ported, replay waits for dev wings7. GTA host `msm2host/wings.{h,cpp}` (HostWings, tuning `wings_tuning.py`), offline check `abilities_wings_host` waits for wings7; wired into the ported host (b394ab4: glide start from the air and swing checks, exits to swing/zip/fall/land; offline tse_game glide f33..330 then swing; stand-ins for the unported HTM input update 0x113d250 and air landing predictor 0x1455380). Volumes trap (none in LS). Test-set spec `abilities_web_wings.spec` + session `web_wings` wait for the next re-record (`docs/re/abilities/web-wings.md`) |
| Air tricks | ported | dev exact on dev/air-tricks (`abilities_air_tricks` 1,402 checks, 0 mismatches; 2 mutations caught) and dev/air-tricks2 (7,999 checks, 0 mismatches): TransitionAirTrick 0x1133780 (206 calls, 8 taken, whole transition data), trick direction 0x12c3750 (517), clips 0x12c3350 (517, phases 1-3, all 4 chains), chain trick 0x12c30d0 (7), driver CheckTransitions 0x12c3cf0 (509, 8 exits). Driver vf29 0x12c4040 (fall request) ported, replay waits for dev/air-tricks3. Trick mode = X. Not yet: phase 4, fall chains 8/9, driver OnEnter 0x12c3ba0, host wiring. Test-set spec `abilities_air_tricks.spec` + session `air_tricks` wait for the next re-record (`docs/re/abilities/air-tricks.md`) |
| Wall run | in progress | swing-port: WallRunMove Motion 0x1428000 + its 20 helpers ported (port/wallrun/), wallrun_oracle vs the originals 6,866,667 checks 0 mismatches, 53/56 mutations caught (3 equivalent). Missing: replay from recordings (engine answers not yet in wallrun.spec), CheckTransitions/OnEnter/OnExit, the other wall run states, host wiring |
| Wall crawl | located | 0x1122ad0; camera mode 2 ported |
| Pole swing | not needed | unused in MSM2: no requester in code (the only HTM caller of the pole-type LedgePath query, 0x113ed30, requests FlyToPerch/BeamIdle) and 0 entries in 63 recordings (`docs/re/abilities/pole-swing.md`) |
| Swing kick | located (partial) | combat system |
| Wind tunnels / slipstreams | located | no authored data in GTA |
| Skill-tree upgrades | located | constants only |

### Step 8: demo

| Item | Status | Notes |
|---|---|---|
| Side-by-side pipeline (MSM2 video + GTA host video, synced by pad-script frame) | done | `gta/harness/sbs_host.py run/render` + `sbs/high_swings.json`; plugin `padscript`; sync within 1 frame (camera-turn onset), GTA latency 81.8 ms measured per run; start spot measured with GTA rays (9a55bb5) |
| Feel side-by-side (GOAL "Feel") | in progress | PortedTraversal runs: `data/gta/sessions/sbs_high_swings-20261001-032007/sbs_high_swings_full.mp4` (Peter, 3422 frames; matches to the first swing), `sbs_corners_turns-20261001-034027`, `sbs_swing_jump_chain-20261001-034537` (Miles, wall-free 0-519: swing/swing-jump events within 0-13 frames after the first, first attach 24 late, reswing 451 missing); missing in the host: wall run, graph-driven clips, ported camera, msm2::input |
| Fall handover side-by-side vs MSM2 rooftop drop | not started | |
| Headless demo video (swing, zip, point launch, traffic landing) | not started | |

## Phase 2 — standalone engine (`engine/`)

| Part | Status | Notes |
|---|---|---|
| GTA oracle recorder | done | gta-re `TrevorSwingRE.asi` (with `callers` filter); locomotion ports `gta_io_norm` 173,520, `gta_mbr_set` 277,694, `gta_stick_mbr` 26,293, `gta_cur_mbr` 47,663 and `gta_mv_params` 75,731 checks exact on 9 GTA sessions (re-recorded 10-01 03:33) |
| 1. World: downtown from player's RPFs → `.tsc` cache | done | 75,785 entities, 31,545 textures; collision equal to Phase 1 on 6,712 records |
| 2. Renderer (deferred from GTA shader bytecode, CSM, sky, fog, tonemap) | in progress | timecycle constants 339,633 values 0 differences; oracle shots 132 PNGs exist (`data/gta/oracle_shots/`), diff not run; clouds, lamps, water, tree billboards missing |
| Engine collision queries (BVH, GTA include flags) + traversal host in engine | in progress | engine-world. LOS vs GTA (session rays1-20261001-020804, 1,848 probes at 8 downtown spots): 4 hit/miss disagreements (objects present in only one world), 792/810 hits within 1 mm, p99 4 mm (board 02:47); not exact: rays2 (hei_ boxes, SHOOT_THROUGH) waits for a boot that works. tse_game hosts `makePorted` over the engine world (swing_street.pad); ped physics is a stand-in |
| 3a. rage clip evaluation (ycd half of row 3) | ported | engine-world, `engine/src/core/anim.cpp` + `engine/src/core/lifted/`, test `tse_clip_oracle` (original code called in-process from the dump): channel evaluator 0x1d280a0 2,617,550,045 checks, mover sampler 0x1d379e0 1,620,905, mover delta 0x1d36810 4,987,400 (24,937 animations in 2,006 dictionaries), mover extraction 0x15c7340 200,000 random inputs; all 0 mismatches. Not yet: clip time mapping, frame compose/blend of the network's clips (recording spec `gta-re/hook/specs/clipeval.spec` and `engine/tools/gta_framewatch.py` wait for a gta-re session) |
| 3. Player locomotion + ycd playback/blending | located | `docs/re-gta/locomotion.md` (velocity from animation); stick → desired → current MBR (0x6d7ee0, 0x18c1b90, 0x19087f0, 0xd692d0) and the move-network parameters (Speed, desiredspeed, Direction, DesiredDirection, clip rate: 0x190afe0, 0x190ca90; `gta_mv_params` 75,731 checks) ported and exact on the 9 ts_* sessions; on-foot network `onfoothuman.mrf` decoded (walk→run state switch at MBR 1.5, run/sprint blend by speed; `docs/re-gta/locomotion.md` Move network); network evaluator for the engine not started |
| 4. Vehicles, traffic AI | not started | |
| 5. Pedestrians, reactions, ragdoll | not started | |
| 6. Police/wanted, weather, day-night, ambient audio | not started | |
| Exit: side-by-side video, real GTA vs engine | not started | |

## How work is split

A swarm of `cursor-agent` processes (`swarm/spawn.sh`, `swarm/status.sh`); claims, results and handoffs on
`swarm/board.md`. Game locks in `docs/AGENT_BRIEF.md`. HEAD build health: `tools/headcheck.sh` (lead loop
`tools/headcheck_loop.sh` posts when HEAD stops building).
