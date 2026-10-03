# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- Current (10-01 22:05, launch-port). (a) Test set testset.1001-1957 (my build of ~20:40, verify_sessions
  -R launch_, data/scratch/hc-launch/ts1957): 17 of the 20 recorded tests 0 mismatches on 19+ sessions.
  launch_issue point_launch 30 'aim sample': fixed by testset-verify's ea866fc1 (driver pi_aim calls).
  launch_post 'sphere radius' (point_launch 2; web_zip, hitches, web_wings on the 17:27 set) and launch_build
  zip_fan frame 5228 candidate +0xb0 (component 0x205d1c90 flags 0x040000ed at entry, 0x040000ef copied; the
  next frame's entry has ef) are races with another thread on the hero bound / LedgePath +0x78. 466f5cea and
  d8afd390 accept the value at exit when the spec dumps it (`post hero [[@rcx+0x10]] 0x80` on pf_post, `post
  comp [@rdx+0x58] 0x90` on pb_build/pa_build, handed to msm2-harness 22:00); until then they stay mismatches.
  launch_wall EMPTY: no ZipToWall in the set.
  (b) GTA: launch6-20261001-180624 and launch8-20261001-225142 (demo_launch.py air): two point launches with
  launch jumps and a grounded hand-back. Ground point launch (08fccc1a): `demo_launch.py ground` gives gta jump
  gta in launch7/launch9, because host.cpp:153 skips ground() while IS_PLAYER_FREE_AIMING and GTA's LT aims on
  foot (proposed to gta-host 23:25: disable INPUT_AIM 25 in traversal mode, drop !aiming). Offline the launch
  takes with GTA's recorded camera (pitch -3 and -8.8), so the camera is not it. Offline with swing-host's
  ebba9a72: data/tmp/lp_tg/ground_launch.pad at heading 200 gives point_launch@40 -> launch_jump@132.
  Side-by-side: launch9-20261001-225649 recorded sbs_point_launch.mkv; `sbs_host.py render <session>
  point_launch` fails on sidebyside's latency range check (103.9 ms), reported.
  (c) HostLaunch root records and facing come from SwingAnim::rootMotion / anim::RequestFacing (5d029b88,
  ca692ed8). Left: the graph +0x48 root hold, the intro probe (never reached in a recording).
  (d) ZipToWall is MSM2-only. From the asset DAG, the only open-world zone placing ZipToWallMarkup
  (vol_ziptowallmarkup.actor) is tile_g09_gameplay.zone (MSM2 x -646..-505, z -2038..-1906); the other 18 are
  mission overlays. A test-set session would need a save in g09 and the markup spot (zone actor placements are
  not decoded, assets/ATTACH_DATA.md). dev/ztw-1..-4 had none and are deleted.
  (e) Point launch from the wall crawl on the host (a4017f3f, e4309bc1, 10-02 00:05). HostWallCrawl's
  TmWebZip calls WallCrawlHost::webZip(0x802) -> Ported::webZipLaunch (shared with the ground check);
  CrawlNext::PointLaunch -> launchEnter(). launchMotion builds the hero matrix from the hold's up axis (the
  wall normal after a crawl) instead of throwing. HostLaunch::enter seeds processor +0x384 PlantedHero with the
  hero matrix: pe_enter pre dumps in testset.1001-1957 point_launch (5, one off a wall, F82 0x30) and
  high_swings (1) have rows 1 and 3 equal to [[rcx+0x10]]; the tuning dump's stale value had moved the hero
  132 m. Offline (data/scratch/launch-port/crawl_launch pads, a scratch try/return around camera mode 2):
  wall_crawl@135 -> point_launch@148, intro 25 frames, approach 36, approach2 10, then CheckExits takes TmFall:
  the path sweep hits the wall because the frozen camera picked a target behind it (dot with the wall normal
  -37). Needs camera-port's mode 2 to choose a target in front of the wall; MSM2's sbs point_launch does
  WallCrawlIdle 266 -> ZipToPointLaunch 335 -> Jump 399.
  00:50, with camera-port's mode 2 (6a54f2b4) and MSM2's input (point_launch pad 295-335: rx 30 frames, 10
  idle, LT+RT): data/scratch/launch-port/cr_45_1.pad (rx -32767 for 45 frames) gives wall_crawl@135 ->
  point_launch@210 -> launch_jump@407 at (229.0, -858.1, 39.2), 47 m, flight 28-29 m/s. Phase times vs MSM2's
  wall launch (pr_rate +0x480, frame qpc): intro 0.417 / 0.373 s, approach 0.600 / 0.616, approach2 0.167 /
  0.171; MSM2's target was 6.4 m up the wall, so its fly (0.284 s) is not comparable. 30 and 60 frames of rx
  find no target at this wall.
  (f) Camera shake (10-02 01:30): ported in `port/camerashake/shake.cpp` (oracle counts in PENDING) and
  hosted as `msm2host::HostShakes` (ec93400b), run by Ported::cameraFrame on the rendered camera after the
  camera tree; the hero still reads the unshaken matrix. Needs `data/gta/tuning/camerashake.tcs`
  (`python3 gta/plugin/tools/camera_shakes.py`, from the typed .config.json files; makePorted throws without
  it). HostLaunch spawns PointLaunch_Flight (0x832e6c2508e29f03, flag 1) with the 0x13abba0 fade and
  pointlaunch_basejump (HeroPointLaunchConfig +0xd4) on exit. Offline tse_game against main's build, same
  pads: ground_launch.pad (170 -835 31 200) camera differs on 169 frames from 64 (flight) through the
  landing, max 0.25 deg; cr_45_1.pad only after launch_jump (32 frames, max 0.85 deg): UpdateMotion's
  flight-shake condition never holds on this wall launch (which term is not traced; OnEnter clears +0x3a8
  bit 4 when +0x3a9 bit 5 is set). Hero path identical in both. Other spawners (dive ShakeFallDiveFlight,
  zip) can call HostShakes::spawn/stop.
  (g) Exit data sets (10-02 02:20, 47a7730d). The getters 0x107c920 / 0x107d6a0 / 0x107ddf0 search an
  array of PointLaunchExitDataSet (0x1fb4db0: pointer +0x30, count +0x38, 0x130 each) for ApplyMode +8
  (enum table 0x9c46548: 0 kDefault, 1 kIndoor, 2 kOutdoor, 3 kAutoVault, 4 kPerchToPerch): first in the
  point launch setup volume 0x1452810 finds (hero_pointlaunch_setup_indoor / _openwater), then in the hero
  config ([cfg+0x48]+0x60, +0x40 or +0x2af0, then +0x1f0+0x68). Default: kIndoor if 0x11389b0 (HTM +0x7ff bit
  2) else kOutdoor, else kDefault; +0x3a5 bit 3 (td +0x83 bit 2, short perch launches) kPerchToPerch; +0x3a9
  bit 0 kAutoVault. dev/launch-sets-2 (full point_launch pad, 2 launches): one default walk dumped all 4
  elements (pl_set_elem). launch.tpl TSPL0003 = `python3 gta/plugin/tools/launch_tuning.py
  data/gta/tuning/launch.tpl dev/launch-sets-2`; cfg and the kDefault set equal the old file except pointer
  words. The old launch.tpl's dev/launch-19/-20 are gone. The sbs point_launch roof slice (Idle 631 ->
  ZipToPointLaunch 650) launches offline at the sbs spot with heading 315 (41 m) and 135 (perch, 1.5 m).
- Earlier (10-01 12:10, launch-port). HeroStateZipToWall ported in 141284e: `port/launch/wall.cpp`,
  `msm2/launch_wall.h` (processor vf10/11/27/31/32/34/40, frame 0x13b2630, BasisFromUpRef 0x311dec0, driver
  vf10-13), plus WarpToFrame 0x13a32d0 and LateRoot 0x13a3a90 in proc.cpp. `launch_wall_oracle`: 12 parts, 0
  mismatches (counts in PENDING). The oracle runs the startup initialisers 0x294f60/0x294fa0 because the
  3x3 identity at 0xa019950 is incomplete in the file. Test set: launch_proc 1,885,915 and launch_driver
  426,522 checks on point_launch, 0 mismatches. Next: (1) dev/ztw-2 (`zsh data/tmp/rec_ztw2.sh`, log
  data/tmp/ztw2.txt, queued for the msm2 lock) records `harness/hook/specs/testset/launch_wall.spec`
  (uncommitted until that session shows its pz_*/zd_*/zt_* hooks fire); then a replay test for the ZipToWall
  enter at pad frame ~961. (2) Done 12:40: HTM vf131 (TransitionZipToWall) and vf130 (TransitionZipToFloor,
  incl. the ZipToGround TD) in `port/launch/wall_request.cpp`, `launch_wall_request_oracle` 0 mismatches
  (f067f0a, 9d1d618; pointlaunch.md 6b corrected: vf130's early exit tests entry +0x125, not the ceiling).
  (3) Host: call vf130/vf131 where HostLaunch runs the TM (TransitionWebZip's prelude +0x418/+0x410 order),
  run ZipToWall on the host; ZipToGround has no port state yet. The ZipToWall exits go to perch-issue's wall
  crawl (HTM +0x540/+0x530) and swing-port's wall run (+0x5c8).
- State (03:45, swarm agent launch-port): everything below is exact (0 mismatches) on the sessions named.
  Driver and launch: `launch_velocity`, `launch_motion`, `launch_flight`, `launch_tm`, `launch_enter`
  (test set of 00:50 and dev/launch-1..-5). HeroPerchTargeting: resolve `launch_select`; builders
  0x10c3490 / 0x10c2ca0 `launch_build` (dev/launch-12: 20,128 default + 2,965 alternate calls, alternate
  accept path covered); insert 0x10becc0 `launch_insert`; segment filter 0x10c0970 + view test 0x10bf3e0
  `launch_segment` (dev/launch-10 filter part 1,912,643 checks); gather 0x10bfbd0 + mode select 0x1458500
  `launch_gather` (dev/launch-12: 3,290 gathers, 229 skipped at hook caps, 17,475,049 checks).
- In progress: post filter 0x10c1fe0 (`post.cpp`, `launch_post`). dev/launch-12: 9,803,935 checks, 266
  mismatches, all from the alternate builder's ledge snap 0x1457b40, which rewrites the record's LedgeRef
  (fixed in f6fd95c: the query hands back the recorded entry). Control point index 0x310dc40 (wrap /
  clamp) ported in f6fd95c. dev/launch-13 (`data/tmp/rec_launch13.sh`) records the dumps both need.
- Done since: dev/launch-13 and -14 pass all of launch_post/segment/gather/build/insert/select (board 03:43).
- Claimed 04:00 (board): host point launch. Step 1, port the rest of HeroStateZipToPointLaunch: processor
  batch A decoded into pointlaunch.md section 5 (vf34 phase change, vf32 per-phase motion, StartFlying);
  next vf35 0x139caf0, vf33 0x139c5c0, 0x13a1af0, arrival 0x139d2b0 / 0x139d570, the sub-motions the
  coverage session reaches. Coverage session: `zsh data/tmp/rec_launchcov1.sh` (data/tmp/launch_cov.spec,
  counts per function + the phase block; queued for the msm2 lock behind msm2-harness). Step 2: HostLaunch
  in gta/plugin/src/msm2host/launch.{h,cpp} over perch-issue's HostPerch target.
- 04:20 state. Ported (9407086, 71a9df3): port/launch/proc.cpp PlayRate (vf33), IntroNext (0x13a1af0),
  ArrivePlanted/ArriveWindow (0x139d2b0/0x139d570), StartFlying (0x13a12f0) over anim::AnimGraph + ProcEngine
  (launch.h); vf35 = anim::ZipAnimVars (anim's). Test tests/launch/proc_test.cpp (pr_* hooks in launch.spec),
  direct build `sh data/tmp/build_launch.sh` makes data/build-launch/direct/launch_proc. Recording dev/launch-15
  (`zsh data/tmp/rec_launch15.sh`, queued for the msm2 lock) is the first with pr_* hooks: run
  `launch_proc data/recordings data/tmp/l15.txt` (create l15.txt = `dev/launch-15`) and fix mismatches.
  Circular inputs in the test (stated in its header): mover velocity of 0x13a1af0, fly clip duration.
  Fail-fast cases: tracker velocity branch (+0x502 with a tracker), target kind unknown with +0x503.
- 04:37 state. dev/launch-15 done: launch_proc 460,946 checks, 0 mismatches; 11 other launch tests 0
  mismatches. Gap: 4 SetRate calls (one per launch) come from the derived vf33 0x1408860 (returns to
  0x140886e, added to pr_setrate callers in launch.spec); not hit: pr_iflag, pr_attach, pr_hash.
  data/tmp/build_launch.sh builds port/math from a HEAD snapshot (git archive) because math has uncommitted
  wine files in the tree.
- Motion warp: fully decoded (pointlaunch.md section 5) and ported in ca27d41 (port/launch/warp.cpp,
  WarpEngine in launch.h). Test tests/launch/warp_test.cpp (launch_warp): wp_upd/wp_samp/wp_cfg/wp_root hooks
  plus extra pr_warp dumps in launch.spec. dev/launch-16 (`zsh data/tmp/rec_launch16.sh`, l16.txt) is the
  first recording with them; run `launch_warp` and `launch_proc` on l16.txt. RootDelta 0x28cbdd0 ->
  0x28d79e0 (clip root sampling, anim runtime) is unowned (engine-world 04:09); claim it next or give the host
  baked root tracks from anim/loader.
- 04:50 state. The point_launch pad never runs the warp from point launch (launch-cov-1: SetFrame 0, every
  launch substate 0, flight = FlightUpdate). The warp hooks now record update from all callers (peds) with the
  hero from wp_ent (0x28b6720 inside the sample). dev/launch-16 (1 launch): launch_proc stops at 1 unmatched
  SetRate (a second vf33 call in the first launch frame from a caller that is not batch A; pr_rate now dumps
  `ret`, read it in launch-17 and add the site to pr_setrate callers). Hold 0x13a4630 ported (72265fe,
  `Hold` in proc.cpp, checked inside launch_proc with pr_hold/pr_face/pr_up/pr_mset/pr_tpt).
  dev/launch-17 (`zsh data/tmp/rec_launch17.sh`, l17.txt) records all of this: run launch_proc and
  launch_warp on it. Next sub-motions: 0x13a3e40 (align to the target transform from the graph's root pose
  +0x5b0..+0x624, LayerTime window, Mat3 slerp; clean listing data/tmp/p_13a3e40c.txt), 0x13a2330, 0x13a4310,
  then vf32 0x139c090 / vf34 0x139c7c0 / batch A 0x139e0e0 as code.
- 05:25 state. Ported in proc.cpp (commits acb58c3..921c8c0): Align 0x13a3e40, IntroFly 0x13a2330,
  FollowRoot 0x13a4310, vf32 0x139c090 (PhaseMotion, including the fly-phase warp curve; 0x13a3a90,
  0x13a29a0, 0x13a2eb0 abort, 0 calls so far), vf34 0x139c7c0 (PhaseChange), batch A body (BatchStep, not
  differentially tested by itself). The facing request 0x28c8f30 rewrites its forward (RequestFacing).
  launch_proc checks each sub-motion and vf32 / vf34 from pr_align, pr_ifly, pr_froot, pr_motion,
  pr_change and their inner hooks. dev/launch-17: warp init 830 checks 0 mismatches, flight 0; dev/launch-18:
  launch_warp 1,439 updates + 5 inits 951,981 checks 0 mismatches, launch_flight 0; launch_proc on l18 lacks
  the later hooks. dev/launch-19 (`zsh data/tmp/rec_launch19.sh`, l19.txt) has all hooks: run launch_proc,
  launch_warp, launch_flight on it and fix mismatches. Then HostLaunch.
- 06:30 state. dev/launch-19: launch_proc 926,001 checks, launch_warp 3,750,690, 0 mismatches. Processor
  OnEnter vf11 0x1399e70 ported (eebb079, port/launch/proc_enter.cpp, EnterEngine in
  msm2/launch_proc_enter.h; decoded in pointlaunch.md section 5b). Test launch_penter
  (tests/launch/penter_test.cpp, pe_* hooks, shared Replay in tests/launch/proc_replay.h) compares the
  processor byte for byte after each part: dev/launch-20 26,028 checks, 0 mismatches. Unchecked: IntroStart
  (0 calls), vf30 curve branch (0 calls), ZipAnimVars SetVars (anim.spec not recorded); vf43 bone locator and
  CustomPointLaunch abort. c40ad7c: launch.spec uses pr_wrange/pr_fdone again (limit 8 per address), so
  dev/launch-20 lacks them for launch_proc/launch_penter; dev/launch-21 (`zsh data/tmp/rec_launch21.sh`,
  l21.txt, queued on the msm2 lock) re-checks. Next: HostLaunch in gta/plugin/src/msm2host/launch.{h,cpp}
  (TM, driver OnEnter, ProcOnEnter, perch-issue's driver API, BatchStep), test tests/launch/launch_host_test.cpp;
  swing-host's PointLaunch() slots (ported.cpp:1186, air.cpp:113) get a diff, not an edit.
- 06:55 state. Processor queries (port/launch/query.cpp: IntroGroup, ApproachDone, Window, WindowEnd,
  CanLaunch, TimeToTarget vf20) and the whole UpdateMotion 0x13ab400 (msm2/launch_motion.h, motion.cpp)
  ported in 178477f. Test tests/launch/query_oracle.cpp (launch_query_oracle, CMake; direct build: compile
  it with the objects in data/build-launch/direct plus tests/math/pe.cpp) runs the exe's originals with
  their real callees: 1,000,000 cases each, 0 mismatches. QueryEngine (HeroMatrix, TimeInPhase, LayerDone,
  NearEnd, TargetVelocity) is the base of ProcEngine. Tool warning: data/tmp/rawdis.py hides every line
  with `xmmword ptr [rsp` or `[r11` (real stack stores included); ports checked only by recordings may
  have been read from filtered listings. Use data/tmp/rawdis_full.py. dev/launch-21 first try timed out at
  boot (msm2.py 'Changing sound listening mode' 240 s); the retry is queued on the lock. Asked anim-blend
  (board 06:55) for the launch event types in anim/graph_data.py. Next: HostLaunch as in the 06:30 entry.
- 07:10 state. HostLaunch committed (8766fdd, 354fb89): gta/plugin/src/msm2host/launch.{h,cpp} (STAND-IN
  list in launch.h), tuning snapshot gta/plugin/tools/launch_tuning.py -> data/gta/tuning/launch.tpl
  (`python3 gta/plugin/tools/launch_tuning.py data/gta/tuning/launch.tpl dev/launch-20 dev/launch-19
  dev/launch-18 dev/launch-17 dev/launch-15`), LockTarget 0x10c1e10 / SetForcedId 0x10c4590 in launch_select. Test
  tests/launch/launch_host (CMake target; `cd data/build-launch && ninja launch_host`; args tslp,
  perch.tpt, launch.tpl, peter.tsag): 1294 LS scenarios, 1262 reach the launch jump at the target,
  deterministic; it FAILS because 32 scenarios request classes 0x7efc1e57 / 0x25539773 that the snapshot
  (dev/launch-20 pe_cinst only) lacks. Fix planned: the clip table from the hero graph instead of the
  snapshot: Clip = Graph::Probe(cls), ClipRange/ClipEvent = Graph::FirstEvent, ClipRoot = end - start of
  the fly clip's root track (data/anim/graph/peter_root.tsr, anim/bake_root.py; only |root| is used, F4b4).
  Blocked on anim-blend adding 0xAFEA2DDE, 0x4CA735F3, 0x3425FD39, 0xC2B52C3B, 0x9716C2CB to EVENT_TYPES
  (board 07:0x). Payload members from the game data (data/tmp/gd_launch.py): 0xC2B52C3B HandType
  (string enum; Mode +0x138), RopeConfig (string; probably Data +0x164), OverrideLocation (object);
  0x9716C2CB has no members in any of its 5 events. In dev/launch-20 every event search returned none,
  so the payload mapping is not checked yet. Validate the graph path against the snapshot's 7 classes.
  Not wired in GTA: ported.cpp has no HostPerch yet; diff for swing-host's PointLaunch() slots
  (ported.cpp:1262, air.cpp:129) follows that. dev/launch-21 re-queued with logging (l21.txt).
- 07:21 state (f4f0642). Done: the clip table left the snapshot (TSPL0002); HostLaunch reads clips from
  the host graph as planned above; planted payload decoded (ctor 0x23cb450 zeroes +0x138..+0x14f, no
  0x9716c2cb event in Peter's data has members, so 0 -> PhaseWindow); zip payload 0x20defa0 throws (+0x138
  set by the reflected defaults vf +0x50, +0x164 inside the +0x158 sub-object; not reached). Peter's window
  clip 0xa3d840c8 has no 0x3bff28c9 event, so WindowMinT = 0 and only an earlier press (+0x509) launches;
  launch_host presses from the start. Local check: build data/tmp/peter_launch.tsag with
  `data/venv/bin/python data/tmp/gd_launch_tsag.py data/tmp/peter_launch.tsag`, then
  `sh data/tmp/lh/build.sh` (links data/scratch/hc-launch/build's msm2port, a private HEAD worktree build)
  and run data/tmp/lh/launch_host with it: 1294/1294 launch jumps, deterministic. The CTest passes once
  anim-blend's peter.tsag carries the 5 types. Next: GTA wiring after HostPerch is in ported.cpp.
- 09:00 state. Wired into the ported host (06f3564, headcheck PASS): ported.cpp runs HostPerch every frame after
  the move (view = zip targeting +0x14), the prompt slot 0xe from the perch target (STAND-IN), the swing slot
  PointLaunch(id) and the air slot (jump types 0x11/0x2c, AirHooks::pointLaunch) into HostLaunch start -> enter
  -> Move::LaunchPull (check/motion, batchB) -> Jump 0x2c (Move::LaunchAir) or Fall. LaunchHost answers the
  chord gate 0x1139300 (port/launch/gate.cpp) and the tracker launch 0xf32450 (port/launch/tracker_launch.cpp).
  tse_game needs `--anim-graph data/anim/graph`. StartWebLineEvent payload decoded (7840649). Offline check:
  `data/scratch/hc-launch/build/engine/tse_game data/engine/cache data/engine/ipl_active.txt
  data/gta/volumes/gta_swing_volumes_v1.tsvol data/tmp/lp_tg/launch_swing.pad data/tmp/lp_tg/launch_swing
  170 -835 80 200 --tuning data/gta/tuning/high_swings.tst --anim-graph data/anim/graph --frames-every 0`:
  swing f72, point_launch f110, launch_jump f159 at 50.9 m/s, landing f259. launch_gate on dev/launch-21:
  41,350 checks, 0 mismatches. tests/launch/tracker_launch_test.cpp (launch_tracker) needs trk_bonus from
  tracker.spec: dev/launch-22 (`zsh data/tmp/rec_launch22.sh`, log data/tmp/l22.txt, list data/tmp/l22.list =
  `dev/launch-22`) adds it; without it, 0xf32450's momentum is off by the perk bonus (k = 1 recorded, 5/8 with 0).
  Not run in GTA yet; the crest point launch (zip CheckTransitions 0x601) is not wired.
- 09:15 state (ea9dac3). Fly motion 0x13a2eb0 ported as FlyRootPaced (proc.cpp); PhaseMotion calls it for
  F4b0 > 0 or Substate 2 (TM LedgeNear). Processor +0x47c is RootLift (0 at vf10 0x1399c10). New engine query
  ProcEngine::ClipRootMotion (0x28ccbe0 out +0x14). Oracle: `launch_query_oracle 1000000` third section, 0
  mismatches; it now runs the startup initialisers 0x294f60/0x294fa0 (identity 0xa019980 for a null hero).
  Host: GraphRootVelocity = SwingAnim::rootVelocity (new interface method), ClipRootMotion = clipRoot of the
  layer 0 instance. Offline tse_game run unchanged (point_launch f110, launch_jump f159). GTA session
  data/tmp/gta_launch1.sh still waits for the gta5 lock (log data/tmp/gta_launch1.txt).
- 10:30 state. Ledge snap 0x1457b40 and its walkers ported (5f6fcd6, port/launch/ledge_snap.cpp,
  msm2/launch_snap.h; SnapWorld is the engine side). Exe oracle `launch_snap_oracle 20000 <repo>` (tests/launch/
  snap_oracle.cpp; regenerate snap_sites.inc with gen_snap_sites.py) over MSM2 tile i22 and LS LedgePaths:
  160,000 cases, 0 mismatches. HostPerch uses it (c3f27fb); perch_host grounded pass 1294/1294. HostLaunch
  ability lock 0x25 (807140e). testset/point_launch (09:54 set): 15 launch tests 0 mismatches (PENDING row).
  Open: launch_driver 72 mismatches (detail run: `tools/heavy.sh <build>/tests/launch/launch_driver
  $PWD/data/recordings $PWD/data/tmp/ts_pl.list`, log data/tmp/driver_dbg.txt; ZipToWallLocal 0x54650f0
  overrides driver slots 1, 2, 5, 9-13, 21, 24-28, so its calls into hooked base functions are suspect).
  launch_proc: the ZipToWall processor (0x5464f68) runs PlayRate from batch step 0x13a2210 (return 0x13a226c);
  20a0380 adds that site to pr_setrate's callers, and proc_test reads the session's spec.spec callers so
  older sessions check those PlayRates without SetRate (counted in its summary line). Re-run log
  data/tmp/proc_dbg.txt. launch_gate/launch_tracker need the next test-set re-record (spec frozen before
  launch_gate.spec landed).
- Then: the sub-motions reached (13a3e40, 13a4630, 13a4310, 13a2330, 139e660), vf34 0x139c7c0 and vf32
  0x139c090 as code, batch A 0x139e0e0; HostLaunch. perch-issue owns the driver side (board 04:00).
- Earlier next steps: run `launch_post`, `launch_segment`, `launch_gather` on dev/launch-13; then the test set re-record
  with launch.spec from f6fd95c or later (msm2-harness); `launch_segment/gather/post` exit 1 on
  recordings without their hooks.
- Not ported: 0xfa9840 (standing ledge test), 0x1464c50 (sphere test) are PostQueries; setup 0x10c5a60, sweep issue 0x10c0f70, target change 0x10c5520 and the frame drivers
  are perch-issue's (`issue.cpp`); CheckTransitions exits other than the launch jump; TM vf+0x460.
  ZipSpeedSetupAlt 0x139f5f0 ported but unverified (pl_zipvel never hit with the hook recorded).
- Build: `sh data/tmp/build_launch.sh` (port/launch without issue.cpp, port/math, port/ledge/curve.cpp,
  wine acosf), then `data/build-launch/direct/launch_X data/recordings data/tmp/lN.txt`. Recording:
  `zsh data/tmp/rec_launchN.sh` (msm2 lock via harness/msm2.py, point_launch pad, frame + launch specs).
- Test notes: nested calls are matched on the same thread (0x795640 runs on 33 threads); caps are per
  frame for all callers of a hook; frames where a capped gather hook reached its cap are skipped.
- Coverage gaps: custom/special launch sets, speed perk, hang/ledge/perch TM branches, CustomPointLaunch
  (OnEnter and TM), OnEnter's 0x144c390 branch, forced targets (gt_force never hit).

## Log

### 2026-09-30

- 19:20 start. Traced the CheckTransitions launch block (0x13a6136-0x13a6b9a) and 0x13a9170 from
  disassembly (data/re/scratch/13a5ae0.asm, 13a9170.asm).
- 19:31 `port/include/msm2/launch.h` (HeroPointLaunchConfig 0xf8, PointLaunchExitDataSet 0x130, exit data
  0x58, momentum 0x30, driver 0x3b0, all offsets static_asserted), `port/launch/launch.cpp`. Builds with
  clang and x86_64-w64-mingw32-g++.
- 19:35 recorded `dev/launch-1` (midtown, miles, `harness/pads/testset/point_launch.pad`, all testset specs
  plus launch.spec): 3481 frames, pl_enter=2, pl_obstacle=2, all hooks installed. Only 2 of the pad's
  5 zip-to-point attempts launched in this run.
- 19:44 `tests/launch/velocity_test.cpp` (`launch_velocity`): per launch, replays the driver at
  CheckTransitions entry with the recorded exit data set, momentum array, boost perk (r12 after the set
  getter), tracker momentum and obstacle flag; compares the blend factor, speed, time to peak, vUp
  (caller xmm8/9/14/7 at the 0x13a9170 call), exit data lo/hi selection (rbx/rdi), pre- and post-obstacle
  velocity, gravity and anim, driver +0x328/+0x39c/+0x3aa/+0x38c, and the HeroStateJump data
  (vy +0x58, horizontal speed +0x5c, gravities +0x60/+0x64, anim +0x2c, flag +0x94). Result on
  `dev/launch-1`: 52 checks, 0 mismatches. Coverage: both launches boosted (fx 2), default exit set with 2
  momentum entries, one wall-branch obstacle adjust. Mutation check: changing 1.1111112 by one ulp gives 3
  mismatches.
- Constant bits read from the image: 57.2958 is 0x42652ee0 (not the nearest float 0x42652ee1); the 0.1 in
  the special launch TTP is 0x3dcccccc while the one in the ledge test is 0x3dcccccd.
- 19:44 UpdateMotion exit direction (0x13ab400 steps 1-5 and the press timer) and SetExitDir 0x13a0630 in
  `port/launch/motion.cpp`; `launch_motion` on `dev/launch-1`: 136 calls, 28 with the window open, 10
  steered, 2 presses, 816 checks, 0 mismatches. The clamp and back-exit branches are not covered.
- 19:46 `docs/re/pointlaunch.md` split from webzip-pointlaunch.md (exact formulas, level data: launch points
  are LedgePath entity components, not SwingVolumes).
- 19:50 ZipSpeedSetup 0x139f910 and the flight step 0x13a4b10 in `port/launch/flight.cpp`; `launch_flight`
  on `dev/launch-1`: 4 setups, 96 flight steps, 684 checks, 0 mismatches. 19:51 intercept clamp
  (0x139e910 caller) added; the `pl_intercept` hook is in `data/tmp/launch.spec` pending a recording.
- 20:00 `dev/launch-2` (my dev pad, all testset specs, 1.1 GB): no launches; HeroPerchTargeting had no
  target (+0xf9d = 0) in every LT+RT window. Deleted. The input dump was also too small (slot 0xe is at
  +0x310 from +0xba80); fixed to 0x320.
- 20:20 TM_TransitionPointLaunch 0x111cb10, 0x139e3a0, 0x13a08d0, 0x13a0740 ported
  (`port/include/msm2/launch_tm.h`, `port/launch/tm.cpp`; world queries behind `TmQueries`), test
  `tests/launch/tm_test.cpp` (`launch_tm`), docs section 6 rewritten. Hooks for the replay in
  `data/tmp/launch.spec` (TM state dumps, gate 0x1139300, button 0x1048c50, trigger 0x1056720, entity
  transforms 0x3535fd0 / 0x3536b80, second handle 0x13a0700, custom launch getters). New dev pad
  `data/tmp/launch_dirs.pad`: 22 attempts of camera turn, LT+RT, neutral zip, steer direction around A,
  no swings between attempts.
- 20:35 `dev/launch-3` (pad `data/tmp/launch_dirs.pad`, specs frame + dev launch.spec, 3262 frames, 115 MB):
  one zip-to-point (normal TM path), no launch jump. `launch_tm`: 3187 calls, 15941 checks, 0 mismatches
  (1 transition data compare, 25 button checks). Mutation: one bit of the default +0x78 anim hash gives 1
  mismatch; doubling the 1e-4 moving threshold gives none (tracker speeds are far from it). The launch went
  through the gate 0x1139300; 0x1048c50 was false on all 25 calls, so 0x1056720 was never called from the
  TM. 0x1056720 is ~43 calls per frame (65 MB of the 115), so it stays out of the test set spec.
- 20:40 `launch_velocity` skips sessions without launches (0 checks is not a failure there). TM hooks
  (with the input dump fixed to 0x320 and entity handles) committed to `testset/launch.spec`; union with
  the other testset specs validated by `msm2.merge_specs`.
- 20:30 `dev/launch-4` (pad `data/tmp/launch_steer.pad`: point_launch pad with the stick varied around each
  A press; specs frame + dev launch.spec): 4 launches, 3 of them back exits (stick -1). velocity 104,
  flight 1569, tm 17171 checks (4 transition data compares, 525 button checks), all 0 mismatches.
  `launch_motion` 12 mismatches at frames 3732-3743 (exit dir +0x318): the game clamps to 35 deg from the
  base dir, the port did not.
- 20:36 Cause: `msm2::BasisFromDir` returns zero side/up rows when SmallestAxis is 1 or 2 (clang drops
  the `(&e.x)[i] = 1` store), so the angle came out 0. `motion.cpp` now uses a local copy of 0x311d2f0 with
  `float e[3]` (c432685). `launch_motion` launch-4: 2130 checks, 0 mismatches (12 clamped, 38 back).
- 20:52 Test set run (testset.new, spec union frozen before 5cba009): `point_launch` 3502 frames, 5
  launches: velocity 130, motion 2706 (42 steer), flight 2120 checks, 0 mismatches; TM skipped (no TM
  hooks). The six other finished sessions have no launches; motion and flight now skip such sessions
  like velocity does. Mutation: flipping the clamp rotation sign gives 12 mismatches on launch-4.
- 22:30 Test set (9 sessions): point_launch and swing_jump_chain pass velocity/motion/flight, 0 mismatches
  (numbers in the Handoff). Removed the local BasisFromDirection copy after the math fix (720e28d); all
  dev results unchanged. Renamed the 0x3535fd0 hook to `anim_tolocal` to fix the union conflict (93062f7).
- 22:50 Test set run by port-attach failed on abilities_ground (not a launch session). Recorded
  `dev/launch-5` myself (test set point_launch pad, frame.spec + committed launch.spec; 3 launches).
- 23:00-23:30 OnEnter 0x13a5300, vf28 0x13a8aa0 and 0x13abe50 (entity world matrices and inverses,
  not a path builder) ported (`port/include/msm2/launch_enter.h`, `port/launch/enter.cpp`); test
  `tests/launch/enter_test.cpp` (`launch_enter`): replays callees from caller-filtered hooks (oe_*),
  compares the whole driver word by word before 0x144c390 and at return, and checks every recorded
  0x13abe50 call separately. First run: 9 mismatches (the sound condition had the LedgePath bit 15 test
  inverted); fixed: launch-5 114702 checks, 0 mismatches. Mutation: skipping the target inverse gives
  1458 mismatches. `tm_trigger` is now in the test set spec, filtered to the TM's call.
- 00:45 Perch targeting resolve ported and verified on dev/launch-6 (launch_select 9442378 checks, 0
  mismatches; mutations: score factor 0.25 -> 0.26 gives 38, ties to the later record 246). First run had
  25761 mismatches: Coll_GetResult releases the handle (0xffff). ZipSpeedSetupAlt 0x139f5f0 ported; the
  velocity test no longer reads the momentum array of sets without entries (low_swings abort).
- 02:10 Run of 00:50: all six launch tests pass on testset.new/point_launch (0 mismatches), including
  launch_enter and launch_select on the test set for the first time.

### 2026-10-02 (launch-port)

- 02:45 HeroMoverManager history (push 0x350e240, speed vf26 0x350bac0) ported, `port/mover/history.cpp`;
  history_oracle 1M speed cases (813,714 past the window, 67,141 zero) and 250k push cases (3,982 wraps), 0
  mismatches; breaking before the accumulation gives 8 mismatch lines. The host pushes from the mover image after
  HostMover::step (actorDelta +0x2d4, pub178 +0x3c4, velocity +0x304; HostMover queues a move every frame, so
  +0x2b8 is set). The launch's moverSpeed is now AverageSpeed(1 s). Offline ground launch
  (ground_launch.pad, 170 -835 31 h200): 258 frames, same path as before (standing start, both speeds ~0).
- 03:20 HeroTraversalCameraShaker hosted (`Ported::shakerFrame`, before HostShakes::update). HostShakes::spawn
  takes 0x1059ff0's stopPrev: stop the shake in HeroCameraManager +0x218 with 0x298a130 (Stop keeping its own
  fadeout), and +0x218 = the new handle when it loops (0x2989f40: 0 > Duration). Spawn args: "Dive Shake"
  (+0x174, stopPrev 0, flag 0), "Dive To Swing" (+0x18c, stopPrev 1, flag 0). Inputs: velocity MoverStandard
  vf16 with r8 = 0 (platform included: moverVel(false)); the swing angle 0x1339460 with keepSign 0 (only the
  tilt depends on it, so the camera's arc is the same); tracker +0x76f bit 5 is the in-traversal bit, field
  renamed Fast -> Traversal. Offline swing run (swing_run.pad from 170 -835 90 h200) vs head 0403d6ca:
  hero path identical (386 frames), rendered camera rotated in swing 0.388 deg max (85 of 98 frames > 0.01)
  and swing jump 0.146 deg; zero in fall, air dive and gta frames. The swing-fail air dive is
  HeroStateAirDive, which does not set the dive flag (only the Fall sites 0x12d2e89 / 0x12d4e4e call
  0xf81160). The player dive (LS in the fall) aborts offline on the unhosted air dodge, in head too.

- 04:50 Processor batch B 0x139e220 ported (`ProcBatchB`, proc_enter.cpp) with IssueAirSlingValidation 0x13a00d0
  (`AirSlingValidation`, proc.cpp). The host ran only batch A, and IntroProbeHit was a STAND-IN false, so the
  intro fly never stopped at an obstacle. `launch_proc_oracle` (new): the original with its query and sweep
  calls patched to loggers vs the port, 300,000 random states (161,524 with the end pulled toward the hero),
  0 mismatches; a mutation of the flat-XZ case gives 29,047 mismatches. HostLaunch::batchB runs ProcBatchB after
  the driver's BatchB (order not measured; both read only the target and phase); SlingSweep = World::sweep;
  IntroProbeHit reads both results and releases the handles. launch_host 1294/1294; offline swr80 timeline
  unchanged. vf36 (sounds) is an engine call, empty on the host. OnExit 0x139a7a0 decoded in the RE doc.

10-02 05:00 Processor OnExit 0x139a7a0 ported (ProcOnExit, port/launch/proc.cpp; ProcExitEngine in launch.h).
  launch_proc_oracle runs the original with its 29 calls patched to loggers (fake [cache] objects present or
  null at random, next state none / HeroStateFall / HeroStateJump, handles that resolve or not) and compares call
  logs, processor bytes, mover 0x800 bytes, [cache+0x2a8] and the message: 300,000 cases, 0 mismatches.
  Mutations (0x40000 bit, F517 inverted, +0x244 not cleared) give 114,407 / 254,641 / 187,231 mismatches.
  The exe does not null-check component 0xbe27550 before passing +0x3bc (the hero always has it).
  HostLaunch::check runs it after the driver OnExit, as swing does (swing-state-machine.md): ExitTo::Fall when
  TmFall took the transition, else Other; up (0, 1, 0) (base vf40). Real: graph Restart(0), SetVarInt(0x4548da6,
  0xfe3ea8d6), tracker +0x13a = 1 (new LaunchHost::TrackerExit, ported.cpp). STAND-IN: mover (the host makes
  none of the enter-side mover writes, so Mover() is null), listener signals, [cache+0xa8]/[cache+0x2a8], the
  exit message. launch_host 1294/1294.

10-02 06:55 GTA ground point launch: launch10 (main f0fcf862) and launch11 (ped settled 120 frames, gamecam pitch +9 ->
  cam_rx -3) give gta -> jump -> gta: the LT+RT chord takes no launch, A gives a stand jump. Offline tse_game at
  170 -835 31.2 h200 with ground_launch.pad launches on the chord frame (target 184,-868.7,42.4), also with the
  follow camera pitched 9 deg down (local build). Not the cause: camera pitch, ped settling, the ignored ped in
  GtaWorld::beginFrame. Open: whether lt reaches the host on the ground and whether the perch target locks (gta-host
  adds lt / perch_lock to status and the log CSV). frameRoot's loop-wrap STAND-IN: no wrap in the offline swing ->
  wall run -> point launch run (31 launch frames); launch_host never calls frameRoot.

10-02 08:45 GTA ground point launch, launch12-20261002-071506 and launch13-20261002-083317 (lt, perch_lock/ready/found/
  count in launch.csv). The LT+RT chord reaches the host (lt 1). HostPerch's PerchTargeting has Count 0 on every
  ground() frame before the host's first entry (launch13 3017-3172, launch12 3150-3293), whatever the camera pitch
  (-0.1 to -12 deg); from the first air step frame on it has 2 (one Found), also on the ground frames after each
  landing (Count 0 only on the reset frame). launch13 (data/scratch/launch-port/reground.py: chord, A hop, landing,
  chord): first chord nothing, second chord point_launch@3360 -> beam_idle 183.8,-868.3,42.1 -> perch jump -> fall
  -> perch_enter -> beam_idle. Offline tse_game (same ground_launch.pad, start z 31.2 and 32.2) runs ground() before
  any step too and launches at frame 40 to the same beam_idle 183.8,-868.3,42.1 at frame 132. So the host matches
  offline once candidates exist; the GTA-only pre-entry difference is not dt (15-18 ms), the camera (in place from the
  first frame), the tuning (both high_swings.tst) or Ported::reset (runs on both sides). Gather reads no world, so it
  is among Gather's inputs: the zip targeting view (+0x14 Facing), the perch hunter's list 3, the hero position.

10-02 09:20 Cause of the pre-entry ground miss: the plugin is enabled from boot, so ground()'s first frame (reset) runs at
  the boot spot 195,-933 h150; demo_launch's tp freezes and moves the ped without an airborne frame, so no second
  reset. reset()'s placeCamera sets camRendered_ (ZipFrame::cameraFinal, the zip targeting's rendered camera), and
  on the ground only cameraFrame (air steps) updated it, so the targeting view stayed 100 m away. 02fac1bd: ground()
  sets camRendered_ = s.camera each frame (walking far in GTA mode had the same staleness). launch14-20261002-091615,
  plain demo_launch.py ground: perch Found 1 / Count 2 from the first logged frame, chord at 3151 -> point_launch ->
  beam_idle 183.82,-868.31,42.06 (offline tse_game: 183.8,-868.3,42.1 at frame 132) -> perch jump -> fall ->
  perch_enter -> beam_idle. demo_launch.py ground now asserts point_launch -> beam_idle.

10-02 10:05 Standing ledge (a596aa7e). 0xf32d30(trk, &ref): vmovups 0x44 bytes ref -> trk +0x54, f64 [0xc10e6e0] (game
  time) -> trk +0x98; ctor 0xf2c980 empties +0x54 (0xfa5480) and zeroes +0x98. 13 call sites (re/rawcalls.py f32d30;
  xref.py callers misses them), every one after a SetRef 0xfaa0a0, none clears it: StartFlying 0x13a12f0 step 4 and
  its copy 0x13a0560 (no direct callers), LedgePath OnEnter 0x12182b0 / 0x1218690 / 0x1218f10 and 0x12065f0,
  0x1206fe0, 0x1382e20, 0x1383430, 0x13b6ce0, 0x13b7950, 0x11ea330, 0x113ed30. Host: msm2::tracker::SetLedge;
  HostLaunch TrackerLedge = SetRef(+0x100, +0x234, 0, null) then SetLedge; Ported's ctor empties the snapshot's
  +0x54 (high_swings.tst holds MSM2 handle 0x81a4d01bafca211a at 182.0,93.7,-26.1); PerchFrame carries it to the
  post filter, OnLedge = ReachesWalking(ref, 0x81, h, 4, true, null) (abilities b617c969). The post filter's
  ground branch tests view +0x1e6 = targeting +0x23a = zip ctx f23a = macro bit 0x100000 (beam), which the host's
  macro() never sets (Perch 0x20 STAND-IN), so the branch is not reached on the host yet. tse_game beam_chord.pad
  (ground chord to the plaza beam, jump off, chord again): identical to main frame for frame; TrackerLedge fires
  once (handle 7150, t 0.5).

10-02 10:57 dev/peter_swing_launch and the webzip TM's point launch. The rt140 opening lands on the lower roof at
  script 135-149 (testset.1002-0256 136, dev 135), so RT at 140 can come after the landing (first dev take: Jump,
  JumpLand, ground jump, two point launches, no swing). RT moved to 120: Fall 118, Swing 123, ZipToPointLaunch 180,
  BeamIdle 230, WebZip 298 (sheet data/scratch/launch-port/psl_msm2_sheet.jpg). tse_game at rt140's spot with its
  takeoff seed: swing 122, point_launch 180, launch_jump 289. answer_diff kind LaunchStart (3aed1e62): MSM2 calls
  0x111cb10 from inside TM_TransitionWebZip 0x111b670 (zip_tm_webzip encloses it at 110 and 125), which calls
  +0x400(edx = its flags, r8 = 0) at 0x111ba0e after +0x450/+0x458/+0x3d8/+0x430/+0x440/+0x3f8 and before the zip
  branch; the host's air, beam, glide and early-swing webzip went straight to HostZip::start. 6198cdab: Ported::
  webZip = webZipLaunch then zipStart, AirHooks::webZip returns None/Zip/PointLaunch. After it the jump (type 0x1c,
  104-122) and fall (333-393) frames call the TM as in MSM2; rt140 and air_zip.pad frames.csv byte-identical to
  head. TM +0x7c4 (MSM2 0x08000200) and +0x7ff (1) are 0 on the host; the port reads +0x7c4 bits 0/1/2/10 and
  +0x7ff bits 2/4, all 0 in both.

10-02 12:05 Verify fb8b7822 on testset.1002-0256 (26 sessions): 18 launch_* tests VERIFIED, launch_post 1/228M on
  low_swings (frame 12316, the hero-bound race; the accept needs `post hero [[@rcx+0x10]] 0x80` on pf_post, not in
  launch.spec yet), launch_wall EMPTY. answer_diff LaunchStart after 91e85fa9 on peter_swing_launch: TM +0x7d0 differs
  at 123 only (host 0x1000 swing, MSM2 0x20 air: MSM2's swing-start webzip call reads last frame's value); the TM
  reads +0x7d0 bits 8/11/16/18/19/20, neither value has them. Flight: MSM2 13.2 m in 40 frames to the beam, host
  26.6 m in 84 frames to its roof edge (0.33 vs 0.32 m per frame); the host's 24-frame hold before launch_jump is
  the launch window waiting for A. testset.1002-1015 has swing_launch (wall-run launch, ZipToPointLaunch at 218,
  BeamIdle 258); dev/swing_launch from the same pad took another path (launch at 258, Jump 289).

10-02 12:40 demo28's 83.5 deg root step at swing -> point_launch (frame 4722, @gta-host): one frame. b0 rx -18.5
  (4721) -> -56.3 (4722, web_swing_sling_high_2h at t 0.0, weights 1|0|0) -> +26.1 (4723), then 3-6 deg per frame.
  The baked class clip's root track (trevorswing@class.ycd.xml) turns 14-27 deg per clip frame over frames 0-4,
  and the class comes from the ported processor OnEnter. demo29, the same transition 3 frames into the flop's
  blend: 21.7. So the spike is GTA's playback on the new clip's first frame while the previous blend runs.

10-02 12:45 Processor mover writes on the host (1c568588). MSM2's hero mover at the processor OnEnter (pe_enter
  m154, testset.1002-1015/swing_launch and dev/peter_swing_launch): +0x154 0x2060000, so 0x119e1c0's +0x77c |= 0xa0
  and TakeMoverBit18 (+0x50f = 1, bit 18 cleared for the flight) both act. The host's swing OnExit clears +0x77c
  0xa0 (SwingProcOnExit And32 0xffffff5f) and HostLaunch wrote nothing, so the flight ran with 0x8000: vf22's own
  fall and the placement's easing were on, and bit 18 bent moves on steep faces. Now LaunchFrame::mover carries the
  image: OnEnter MoverFlags / TakeMoverBit18, IntroAttach (+0x154 |= 1, F504 && F4ff), the hold's SetUp (+0x104
  and 0x3509be0: +0x5f4 = -up, +0x600 and +0x60c = up, from its disassembly), OnExit with the mover (bit 0, 0x200,
  0xa0 cleared, bit 18 restored, up, MoverUp, rider release 0x3533ce0(.., 0) = HostSurfaces::release(false)).
  MoverTimeScales stays a STAND-IN (hero component 0xc22b210). launch_host 1294/1294 with the image checked on
  every launch frame and after the exit. tse_game swing_launch spot (sl.pad, seeded): same state timeline as head
  (point_launch 250, launch_jump 331), z up to 0.19 m off head in the flight (318), 0.03 m after; psl.pad (no
  launch) byte-identical.

10-02 13:10 answer_diff PerchGather (c41be8a3): HostPerch::issue logs the gather's view (0x200), targeting tail
  (+0xf28, 0x98) and target between Gather and IssueSweeps; answer_diff compares them with gt_gather (pre cfg,
  ttail; post tgt) per script frame. The view is the zip context +0x14: Facing = camera forward row, OverrideAngle
  = context fov_deg, Eye = hero position. dev/peter_swing_launch at rt140's spot (tse_game head + branch): from
  the swing on, pitch and FOV follow MSM2 (168: facing y -0.27 vs -0.32, FOV 80.4 vs 80.7; 193: 86.9 vs 87.6);
  frames 93-118 differ because the host still has tse_game's flat ground camera (FOV 79.3). MSM2 holds a kind 2
  perch target from 76 to 198 (33 m ahead, 10 m down at 93; 12 m ahead, 4 m down at 180) and enters
  ZipToPointLaunch at 181; the host has no target until 264 (a ledge at 331,76,117). So no host launch there: GTA
  has no ledge where MSM2's is. sbs_spot.py gets a 'perch' check (GTA LedgePath point at MSM2's launch target)
  to place the launch side-by-side.

10-02 13:35 Launch flight shake outlived the launch (user 13:05 item 12; camera-port's 5b3cf6fa, merged first, does
  the same stop with the camera manager's calls, so mine was dropped). The flight shake
  (ShakePointLaunchFlight, looping) is released in UpdateMotion only in the window phase with +0x3a8 bit 5,
  and by the driver OnExit 0x13a6ba0 through the camera manager: 0x1062330(cm, +0x37c, 0.25). The host's
  ExitFx said no camera manager, so a launch that ends in a perch (TmLedgePerch -> beam_idle) kept the shake until
  the hand-back reset. Offline, demo_video's launch segment (tse_game 170,-835,80 h200, demo_launch.pad):
  beam_idle, jump and fall had 0.047 deg/frame mean camera jitter (second difference of the forward vector),
  as in demo30 (0.08 in GTA); with the stop 0.008 over the 60 frames after beam_idle, then 0.

10-02 13:43 StartFlying with td +0x82 bits 1/2 (from TM +0x7d0 bits 19/20, or TM flags 0x40) aborted tse_game
  ('LS has no BendableLine'), found by sbs_spot at 22.5,-1025.5 h241.9 (peter_swing_launch: point_launch 180,
  beam_idle 223; MSM2 181/230). 0xba40e0 goes to the tracker ledge entity's BendableLine component, which LS
  paths lack: no-op. 0xf32780(hero) = HeroTraversalTracker (0xb1f3990) +0x1bc = 0 (disassembly), now
  LaunchHost::TrackerF32780 (d684bd1e).
10-02 14:50 peter_swing_launch at the json spot (-865.5,-217.5,60 h32.5), tse_game answers vs dev/peter_swing_launch:
  PerchGather outer angles are ~10% wider on the host on 107/137 frames because SetupTargeting scales them by
  max(view FOV / tuning FOV, 1) and the host's FOV is GTA's at the hand-over (79.3 vs 62 deg at 93): camera
  input, not the gather. Host target (-883.6,48.1,190.1) seen from the eye: 3-7 deg lower and ~7 deg further
  left than MSM2's beam (dist within 0.6-1.1 m); selected 94-102 a 3.4 m roof ledge, none 103-149, the beam
  150-191 (MSM2 the beam 76-192). Launch 180 vs 181, dist at launch 15.3 vs 13.2 m.
  Driver OnExit with camera mode 8 and +0x3a5 bit 0: 0xf329e0/0xf32d20 on [cache+0x250] are 1-store setters,
  tracker +0x3ec = 0.1 and +0x3f0 = 0.66; LaunchHost::TrackerPerch (a1f9c9c6) replaces the stand-in.
10-02 15:20 sbs-20261002-144240 peter_swing_launch (GTA): flight frame for frame with Peter (fly phase 206, speed
  24.4 vs 25.9 m/s, arrival 217), then the host enters beam_idle at 217, MSM2 at 230. MSM2 holds the window phase
  (HandPlant_ToPerch 0xa3d840c8) for WindowMinT 0.200 (pr_rate +0x4dc from the OnEnter at 180); the host's
  WindowClipRange finds no AllowEarlyTransition 0x3bff28c9 in peter.tsag's clips 0xd0a85eda / 0x86c51f75 (class
  from MASTER; Miles' own 0x96aaf654 has it at 0.200), so WindowMinT = 0 and WindowEnd takes the ledge perch on
  the first window frame. Forcing 0.2 offline: beam_idle 229. Handed to anim-blend (graph data).
10-02 15:50 The remaining frame (offline beam_idle 229 vs Peter 230, regenerated peter.tsag): the host's window phase
  runs 13 checks, TimeInPhase 0 to 0.203 against WindowMinT 0.200, the same count as MSM2's; it starts one frame
  earlier (first window check 216, MSM2's phase change in 217). Arrival depends on the target distance (15.3 vs
  13.2 m at the launch, different ledge), so this is the spot, not the window logic.
10-02 16:10 Sling over the swing intro (demo28's question), MSM2 reference dev/peter_swing_intro_launch (Peter,
  peter_tower, peter_swing_launch's pad with LT pulses 10 frames after the RT press; pad and json in
  data/scratch/launch-port/peter_swing_intro_launch.*): Web_Swing_Intro_2LH requested at 7615, pl_enter at 7618
  with Web_Swing_Sling_Mid_2H on the same frame. So MSM2 also starts the sling over the intro. Video sheet
  (data/scratch/launch-port/sheet/sheet.jpg, frames 7600-7690): arms-spread fall at 7614/7616, upright arms-up
  sling pose at 7618, knees tucked 7622-7625, flight from 7640. The take ran at ~21 fps (48 ms frames at 7616-7618), so the pose change takes ~0.1 s.
10-02 17:05 answer_diff of sbs-20261002-163023 peter_swing_launch (main 78e2c4b3, old tsag: beam_idle 217), launch
  items: (1) tracker update at the launch frame 180 reads TM +0x7d0 bit 12 (tmNoSpeedMomentum) 1 on the host, 0
  in MSM2: the host's tracker update still sees the swing macro 0x1000, MSM2's already the launch's; speed
  momentum +0x738 grows one frame late (a running max, equal from 181; bit 12 agrees 181-229). Frame order, not
  the launch port. (2) 'frames since tm +0xa28' differs on 4 frames: it only feeds tm.cpp's once-per-frame guard
  (LastFrame == Frame), so any value but 0 acts the same. (3) TM_TransitionPointLaunch called by the host only
  at 218-229: it is in beam_idle there (the old tsag's early exit).
  TrackerFlag (0xf32d80) also sets HeroMoverManager +0xf12 = 1 (0x10baf20); the only reader of it and of tracker
  +0x76f bit 7 is HeroMoverManager 0x10bb420 (from 0x10bbd60), not on the host, so the stand-in has no effect.
10-02 18:35 sbs-20261002-175741 peter_swing_launch (main, new tsag): host in the launch through 229 as Peter. Root
  step 48.7 deg at 217 (feelcheck max; entity heading -13 -> 35 at the window phase start). Cause: the hero faces
  the target direction from its position (FaceTargetForward 0 in MSM2's take too), the intro carries the swing
  velocity, and the plant takes the target orientation. Peter's velocity at the launch points 0.2 deg from his
  target (pr_rate +0x1f4 row 3), so his yaw stays -163 from 180 to 229 (pl_motion xform). Host: 2.4 deg off in
  tse_game, 9.4 deg off in GTA (its swing comes in 1.5 m and 4.5 deg off tse_game's), growing to -23.6 by 198, and
  the plant turns it back in one frame (tse_game 20.5 -> 34.1, GTA -13 -> 35). Test set point_launch: MSM2 turns
  to the target in the intro / approach phases and holds 0 through fly and window on all 6 launches
  (data/scratch/launch-port/yaw_phases.py). So the step is the spot (GTA ledge off the swing's line) and the
  swing's direction, not the launch port.
10-02 19:00 sbs_spot `bearing` reject (45439813, sidebyside OK 18:43): launch_bearing = angle on the launch frame
  from the horizontal velocity to the direction to the arrival; reject when tse_game's differs from Peter's by more
  than 2 deg. peter_swing_launch json spot: tse_game -3.6, Peter 0.1 (also rejected on class and perch).
  GTA vs tse_game on that session (sbs-175741, rows aligned on the takeoff seed, 93 = GTA row 131): jump and fall
  agree to 5 mm. GTA's ped moved 0.125 m before the handover (gta_travel_m), and at the attach (122) the host picks
  an anchor 8.6 m from tse_game's (relative to the hero: GTA -31.3,11.2,27.5; tse_game -22.7,9.2,27.0). tse_game
  started from GTA's placed position (-865.4326,-217.6058) picks GTA's anchor to 1 cm. With that, everything the csvs
  show agrees (anchor, rope length within 1 cm, graph class, per-row dt = pad, stick, RT, camera within 0.1 deg up to
  132, no collision): GTA still leads along the arc, 0.028 m at 130, 0.12 at 140, 0.63 at 160, 1.55 at 180 (about
  3 m/s^2 more), then both arrive on the same perch at 220. The same with 684cb808's tse_game (the session's main).
  Same tuning (high_swings.tst) and volumes. Repro: data/scratch/launch-port/gta_vs_tse (tse_game frames, pad).
10-02 20:05 wallrun_side spot search (lead 18:58; sbs/peter_wallrun_side.json on testset.1002-1507/peter_zip_wings,
  Peter wall rows 218-224 and 261-278, jump 279). --top 200 --refine 16: 0 of 392 passed with the first wall_gap
  (max over rows > 0.7 m). Calibration on wallrun_up's facade (274.5,-49.5 h285, which swing-port found fine): the
  actor holds 0.50 m from the face on the run, 0.7-1.2 on the arrival rows, 1.62 over a ledge, and no wall within 3 m
  above the roof at the crest, so the max always fails; median 0.79. Reject is now median > 1.0 m (27f0fe83).
  --top 200 (data/scratch/launch-port/spot/wrs_all.jsonl, every spot kept by all_spots.py): 15 match all 61 of
  Peter's wall rows within 3 rows; their medians 0.4-0.69. Passing all checks (height err, path err, host states):
  312.5,-127.5,88.16 h343.1 10.0 / 10.6 (wall_run 219, wall_run_jump 277, wall_run 286); -269.5,-741.5,123.0 h281.2
  10.8 / 11.4; -767.5,-289.5,53.0 h78.8 15.6 / 16.1; 466.5,-63.5,87.86 h50.6 19.3 / 20.0; 274.5,-49.5,83.27 h258.8
  20.5 / 22.2. Class only: -59.5,-619.5,82.24 h50.6 3.0 / 3.9 (wall_run 221-279, jump 279); -493.5,-341.5,93.67
  h174.4 4.2 / 5.6. The spot in the config (-975.5,-1283.5 h275): wall_gap 2.1, wall.
10-02 21:00 Launch web lines vf36 0x139cf50 ported (`WebLines`, port/launch/proc.cpp). What was called the phase
  sounds is the launch's hand lines: vf37/38/39 give entity +0x100, Target row 3, joint 0 (so SetFarEntity only);
  +0x244 is the hero's ManualSpaceReservation 0xb262970 (renamed WebLineRelease -> ReservationRelease in OnExit);
  +0x516 WebLinesOn (1 at vf10 0x1399c10, the host's captured processor image has it), +0x518 Lines[2]. Acquire
  kind 3: Lines[0] slot 1 for EventMode 0/1/3, the next slot 0 for 2/3, cfg from the RopeConfig asset ref +0x534
  when negative. Stop: 0x10ebec0 = the manager's delayed pair release when Lines[0] is 0. launch_query_oracle runs
  the real vf36 with the real vf37-39 against the port; patched: TimeInPhase, the reservation resolve and its two
  setters, the asset lookup 0x3093c20 (record table globals 0x9f0c560/568, type descriptor 0x9c3fef8 pointed at
  fakes), the rope calls 0xaac7a0/0xab5230/0xab5290/0xab25e0/0x10ebec0 logged in order. Mutations caught: `>=` on
  EventTime (1187 of 20k), `<= 0` on the asset ref (399 of 20k). Host: WebQ with Ropes() false (STAND-IN until
  webline's host RopeManager), the rope calls unreachable; batch B and OnExit run the ported function.
10-02 21:55 peter_swing_launch second launch (sidebyside 20:43): a world difference. Peter's take: BeamIdle 230,
  BeamMove 0x1204860 (mode 4) at 231 returns 0, SideInput 0xf116a0 returns 1 from 232 (stick -0.29,0,-0.96 toward a
  clear side), walk-off 0x1204a40 type 0x18 at 248 into Run. tse_game on the config (head 76c9854d): beam_idle 225,
  beam_move 226 on the same stick (the GTA ledge runs along it), point_launch 227 to a kind-3 perch 40.7 m ahead.
  zipFrameIn's moverMode 2 -> +0x716 (MSM2 0 on the perch from 216) changes the gather answers from frame 21 but no
  state; proposed to swing-host as a PATCH.
10-02 22:10 Launch web lines on WebRopes: WebQ forwards Acquire/SetFarEntity(local 0)/ReleaseHandle(0, 0)/
  ReleaseDelayed to LaunchFrame::webs; RopeAsset returns 0 (kind 3's +0x448) until lw_acquire (launch.spec, the
  two acquire sites of vf36, cfg [rsp+0x28] 0x1c8 with its sway, asset id rbx+0x534) has recorded the three
  RopeConfig assets. launch_host: 1,294 launches, 15,496 frames holding lines, both handles 0 after every exit.
  tse_game peter_swing_launch: lines held 183-207 and 246-278 (the stand-in drew 149 frames, up to the window);
  Peter's video shows them about 180-198, the release timing gets checked on the 00:05 set's wl_* calls.
  Test set facts for host constants: 0x1464c50 (post filter space reservations) 106,415 calls, all true; chord
  gate 0x1139300 122,164 calls, debug binding 0, 0xbbc910 false, no InputMode 1 query.
10-02 22:50 Row 12, launch part: launch.tpl and perch.tpt items are equal for Peter and Miles on testset.1002-1507
  (launch_tuning.py on 2 Peter + 3 Miles launch sessions, swing_launch has no pl_obstacle; perch_tuning.py on 6
  Peter + 13 Miles sessions); differences are heap pointers and driver runtime leftovers. docs/re/miles.md.
10-02 22:45 Launch line timing on the 22:22 union take of dev/peter_swing_launch (overwritten since; jump 89, fall
  109, no swing, launch 160, BeamIdle 210, BeamMove 211, a second launch 212 without lines): lw_acquire at 164
  (kind 3 slot 1 -> 0x10000, then slot 0 -> 0x10001), wl_release of both at 182. tse_game on the same pad
  (head ffae2cac): launch 160, lines held 163-181, released 182. Not the same launch: that take's Peter launched
  off the ground after JumpLand 150, the host off a swing. MSM2 takes the second launch off BeamMove too, so the
  host's relaunch is not only a GTA world difference.
10-02 23:00 Re-take 22:47 (launch 165 off the swing at 137): EventTime 0.133051 (clip 6b0e4660), RangeTime 0.1
  (clip 9c31e260), LayerTime(0) = 1.65 x the frame's dt from the launch's first frame (pr_ltime, rec dt), lines
  acquired at 169 (first frame with t > EventTime), released at 194 (t 0.116 in the range clip). The host's
  ClipEvents gives the same EventTime and plays the intro at the same 1.65 rate (debug print, not committed).
  WebQ::RopeAsset now calls WebRopes::asset (its STAND-IN is webline's).
10-02 23:20 Row 12, the rest of the per-hero tuning. Suited actors in the asset DAG: hero_spiderman.actor ->
  uniqueheroconfigboxman, hero_milesmorales.actor -> hero_uniqueheroconfig_milesspiderman; neither has UniqueMotion
  or OverrideFreeRunConfig (only the civilian basemiles/peterparker configs do), both reach hero_freerunconfig.
  Tricks: data/gta/tuning/air_tricks.tstrick is Miles' (testset/air_tricks); its 60 clip name hashes (into-pose,
  pose, 4 x name/loop per chain) are crc32_name of hero_trickconfig_miles' strings (name record: char*, u32 length,
  u32 hash). Peter's config differs in ReverseFallChain (absent; peter.tsag has no Reverse_Trick_Mode or
  Reversefall_to_Reverse_Trick_Mode class) and FastFallChain.TransitionIntoPose (''). What MSM2 stores for an empty
  or absent name is not known from the config files, so Peter's snapshot comes from a recording: test set session
  peter_air_tricks (3f3f832d).
10-03 00:10 Hero graph +0x48 bit 1 (read by the facing 0x28c8f30 and 0x28c9eb0, the RootHold of anim/warp.cpp and
  anim/facing.cpp; the host's 5 RootHold() return false). Writers in the exe (.text scan): `or [graph+0x48], 2` in
  0x12e8050 (JumpLocal OnExit; callers 0x1221810 0x12411e9 0x1244da9 0x12bf0fb 0x12c13f9 0x12c3eed 0x12d2f7b (Fall
  OnExit) 0x12e0369 0x12e22fa 0x12f39e2 0x13884f9 (AirDodge OnExit), 5 vtables). `and [graph+0x48], ~2` after
  [cache+0x50]: Run vf10 0x13022e0, Idle/RemoteHack/JumpLandIdle vf10 0x1363310, PlayScriptedAnim vf11 0x1352e60,
  StationaryFire vf11 0x1371fb0, StrafeStand vf11 0x1376700, WallCrawlIdle vf10 0x13e7e60. Set, 0x28ce350(graph, 1),
  clear in 0x11e0a80 0x11e2820 0x1304ba0 (Run phase B) 0x1324490 0x13271e0 0x1353780 0x13649f0 0x13e8960 (crawl
  batch B) 0x13e8b70. Test set (peter_fall_rt140, peter_swing_jump_chain, swing_walls, zip_wall, point_launch;
  state-machine.spec g48): 171 Jump/Fall OnExits, bit 0 before and 1 after in every one. None of the clears is in
  the launch's code, so a launch entered from Jump or Fall should see it set: pr_motion gflags (00:05 set).
10-03 00:35 0x28ccbe0 (67aa3c08): Mul(Mat(clip +0x628), InverseRigid(Mat(pose +0x5b0))) decomposed (MatToQuat,
  row 3), then with arg 1 t + step.t (+0x54c) and QuatMul(q, step.q) (+0x53c). Cache refill 0x28cbe50(layer 0,
  +0x628, 0, 1e6) when the instance id +0x3c8 differs from +0x6a0 (0 stored as -1); identity clip without an
  instance. facing_oracle: 1M cases, 0 mismatches, seeds 1 and 7 (41 % refills, 10 % no clip). The launch's facing
  requests leave F14 at 1e30, so with the bit set every launch facing request takes this path.
10-03 01:05 peter_swing_launch relaunch (tse_game head on the sidebyside spot, --answers PerchGather vs MSM2 gt_gather).
  MSM2: the gather target (the beam, handle e46182cd/c4b2185b = tracker +0x54 after StartFlying) Selected until
  196, 0 from 197; view Ground1e8 from 202, all three from 216; nothing gathered on the beam (perch_target_get 0
  216-236, so no relaunch on the LT press at 221). Host: target dropped at 193, landing 206, at 207 a new target
  (LedgePath 0x4b6, (539.0, 24.2, 882.9) MSM2 space, 38 m), launch at 208. The relaunch is GTA geometry. The
  gather's Standing() 0 is MSM2's too: 0xf2f5b0 returns tracker +0xa0 (a second LedgeRef, ctor 0xfa5480), set
  only by StealthKillPerchPullUp / WebYankEnviroPerch / WebYankStrugglePerch vf11 (0xf32800) and cleared by
  their vf13 (0xf2ed80). The host's launch from the beam plays start class 0x3cdbe66b 208-241 with the hero
  still (line at 226), then 0x32fec5df, flight class 0x7efc1e57 (26-44 m) from 250. MSM2 from standing
  (testset point_launch 1689): still 14 frames, 11 m flight. No MSM2 recording has BeamIdle -> point launch.

## 10-03 02:55 perch lock delay, root hold

- 0x10bfb90(targeting, v): +0xf9d LockReady = !(v > 0) (NaN too), +0xf98 LockDelay = v when v > 0, else -1
  (.rdata 0x1452f5cbc). Ported as launch::SetLockDelay (select.cpp); issue_oracle leaf 200,000 cases, 0 mismatches.
  Launch driver OnExit after a launch jump calls it with min(rise * 0.4, 0.25) (b095e664); swing OnExit with 0.3
  on a jump release, which wrote to an 8-byte dummy in ported.cpp until ea9e42b7. The delay only counts while
  the targeting holds a lock, so tse_game frames are unchanged on peter_swing_launch and high_swings.
- FacingQ::RootHold reads Graph::flags48 bit 1 (a3848b60). tse_game peter_swing_launch vs head: identical to
  242; the host's post-jump relaunch 243-249 turns up to 0.5 deg more (RootToEnd facing). Still to check against
  MSM2: gflags bit 1 on launch frames (roothold.py) in the 00:05 set.
