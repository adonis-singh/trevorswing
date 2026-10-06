# claude-wam log

Owner: claude-wam (Claude), worktree data/worktrees/claude-wam (branch claude-wam), scratch data/scratch/claude-wam.
Workstream: the part of MSM2's WAM combat graph that picks the traversal melee attacks (air punch, swing kick, air
combo, with and without a target), exactly as MSM2 runs it, replacing the host's windup STAND-IN and the recorded
ComboAir1 pick; GTA peds as targets; the kick's target paths and the ped's reaction; the two claude-swingkick
follow-ups. RE notes: docs/re/wam.md.

## Handoff

- Owner since 10-06 12:57: a new claude-wam session (the first died with the session; its helpers' worktrees
  data/worktrees/claude-wam-* hold nothing more: claude-wam-kick's WIP equals what was in claude-wam, claude-wam-impact's
  spec is now re/specs/abilities/anim_impact.spec).
- On branch claude-wam (rebased on main b1a40c3dc): the WIP committed in groups (AnimImpactEventManager, WAMUser attack
  tags, the swing kick OnEnter from its move, melee manager hit window / move end, HostWam and its wiring), plus the
  ComboDepth Name default and the melee ground window's TM +0xc8.
- Works in GTA (melee3-20261006-133138, gta5): X press in a jump = combo_air_1 (HeroStateMeleeAir from the WAM pick),
  held = the swing kick from the MeleeAir check's query; taps = combo_air_1 -> 2 -> 3, landing, idle, hand-back.
- Throws (named, not ported): targeting type 0 on the ground (0xfb0580 / 0xfb0020, with 0xfb7de0, 0xfb7f70 and the
  filter flag 0x80 test): an air combo tap while the hero is below kInAir height; the kick into a target (TweakSync
  mode 0: root locator, root joint, target object; HostSwingKick), the air attack into a target (MeleeAir enter
  RateScale 0x1248fc0 and SyncedAnimManagerGame).

## 10-06 03:45-05:00 Recon and the graph runtime

- Recordings (msm2b, testset swing_kick pad, no enemies): dev/wam-1 (call counts), dev/wam-2, dev/wam-3 (node ids,
  action def dumps), dev/wam-4 (data pulls), dev/wam-5 (contexts with the WAMUser, config, actors; moves). Specs in
  data/scratch/claude-wam/take/.
- The pick runs a NodeGraph asset (Peter: spiderman_default.wam.nodegraph 0x8E4A3F4BEA4223DD) on MSM2's generic node
  graph runtime (0x2bc....): a FIFO queue of output signals, each running its primary entry and the handlers of the
  inputs connected to it; data inputs are pulled from their producers. 31 WAM / generic node classes in Peter's graph;
  their handlers come from static registrations (0x2bc6560: node type hash, plug field hash, handler).
- Tool: gta/plugin/tools/wam_graph.py builds data/gta/tuning/wam_peter.twam from the asset as MSM2 loads it: 393
  nodes and 502 connections (the loaded graph's +0x13c / +0x158; 3 nodes of classes without a NodeDef type are not
  loaded), def images in MSM2's layout with defaults from the exe (tests/wam wam_type_defaults: each type's constructor
  and SetDefaults vf11 run in-process), enums and flags by the reflect members' type info (re/enums.py, the loader's
  0x30bcfd0 / 0x30bd4f0 rules: unknown plain names 0xffffffff, unknown flags ignored), the loader's member masks. The 4
  action defs dev/wam-3 dumped match in every non-pointer word except the ids/types of plugs the asset leaves out.
- Port: port/wam/graph.cpp (instance 0x2bc3d90 passes 1/2 and binds, queue, pulls, the WAM run 0xfccf40 / 0xfccc50 with
  the named-insert stack) and port/wam/nodes.cpp (the binds and handlers of the classes the air melee reaches without
  a target; the target-side handlers throw). Output signals start with their def plug's value (dev/wam-4: FloatOut
  3.0, a 15-char StringOut name pulled).
- wam_graph_replay (tests/wam) on dev/wam-5: 372 graph runs, every handler entry (handler and node), the candidates
  and the insert stack: 11,121 checks, 0 mismatches.

## Follow-ups from claude-swingkick

- Dying web line after hand-back (helper claude-wam-webfade, merged e7db2a244, 5c7e0227a): Host::tick ran the rope
  update and drawing only on traversal frames and HostKickWeb::reset dropped stopped lines; now Traversal::handedBack
  keeps the line batch, rope update and drawing running after a hand-back while a line is dying or a rope is
  released, and reset stops lines with the manager's reset vf3 0x1031fd0. kick_host checks the line's 2 s after a
  hand-back; GTA webfade-20261006-041754 (gta5b): the line fades over 62-115 frames after the hand-back in four runs
  (contact sheets data/scratch/claude-wam-webfade/out/sheet_041754_*.jpg).
- melee_air <-> jump_land_idle flip (diagnosed by helper claude-wam-flip, no code change): AirDriver::checkWindup lands
  when Ported::grounded() (0.26 m above ground) without contact; JumpLandIdle then falls, and Fall's TM +0x170
  re-requests MeleeAir every frame because meleeWindup() is a hold time (MSM2's picker takes the X press only once,
  HeroButtonCache_Pressed window 0 in 0xfcb280). MSM2 lands MeleeAir through 0x1244950's window and vf26 0x1245de0
  (contact time >= 0). Both are replaced by the WAM port (picker, MeleeAir check).

## 10-06 13:00-13:40 The WIP committed, HostWam in GTA

- The previous session's 54 uncommitted files read and kept: they build (clang and mingw) and 45 tests pass
  (swingkick_*, melee_*, wam_*, wamuser_*, wamtarget_*, kick_host, air_host, aim_host, anim_impact_replay ...).
  Moved WAMTargetNearGround out of target_picker.cpp's anonymous namespace (was a second namespace block).
- GTA melee1/2 (gta5): two fatal hand-backs, fixed:
  - air combo second tap: `WAMComboDepthNode without its Name input, with a move`. MSM2 binds every def plug; the
    combo depth nodes' Name plug is absent from the asset (4 of 5 nodes), so MSM2 reads the def's default plug value
    (crc 0) and takes the move's depth when its +0xdc is 0. wam_graph_replay on dev/wam-combo-1 (air_combo pad, wam5
    spec): 118 runs, 9171 checks, 0 mismatches with that; added to tests/wam/sessions.txt. wam_nodes_oracle skips the
    unbound-Name-with-a-move case (the original reads address 0x14 there; MSM2 never has it unbound).
  - the kick's ground window after a combat hit: TM +0xc8 (KickHost::groundRoll: HeroStateRoll or the dodge to a
    wall, like the ground states' roll).
- melee3-20261006-133138 (gta5, data/scratch/claude-wam/meleedemo.py, pads kick_ground.pad / combo_ground.pad at the
  Maze Bank spot): kick_mazebank stand_jump -> combo_air_1 -> swingkick -> dodge_towall -> fall -> land -> idle;
  punch_ped combo_air_1 -> combo_air_2 -> combo_air_3 -> land -> idle (the ped was behind Trevor: the jump follows the
  camera, not the spawn heading); combo_mazebank combo_air_1 -> combo_air_2 then the type 0 ground targeting throw.

