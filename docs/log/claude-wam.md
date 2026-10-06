# claude-wam log

Owner: claude-wam (Claude), worktree data/worktrees/claude-wam (branch claude-wam), scratch data/scratch/claude-wam.
Workstream: the part of MSM2's WAM combat graph that picks the traversal melee attacks (air punch, swing kick, air
combo, with and without a target), exactly as MSM2 runs it, replacing the host's windup STAND-IN and the recorded
ComboAir1 pick; GTA peds as targets; the kick's target paths and the ped's reaction; the two claude-swingkick
follow-ups. RE notes: docs/re/wam.md.

## Handoff

- Merged: nothing yet from this branch. Merged by a helper: the dying web line after hand-back (below).
- On branch claude-wam: the WAM graph snapshot tool and the graph runtime with the no-target node handlers
  (wam_graph_replay 0 mismatches on dev/wam-5). Helper branches in progress: claude-wam-targets (enemy reference +
  HeroWAMTargetPicker), claude-wam-user (HeroWAMUser and the other user-side context inputs), claude-wam-oracle (exe
  oracle of the node handlers), claude-wam-picker (WAMGraphAttackPicker: update, query, pick, moves), claude-wam-melee
  (MeleeAir CheckTransitions 0x1244950 with vf26 / vf28, HTM +0x168 0x1108c30 complete).
- Next: integrate the picker into the GTA host (TM +0x170, the windows' combat queries, MeleeAir's check, the swing
  kick's move), the target side with GTA peds, the kick's target paths and the ped reaction, GTA sessions and videos.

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
