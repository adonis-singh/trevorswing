# claude-perch

Workstream: PENDING row "Perch: BeamIdle / BeamMove / BeamEnter / FlyToPerch" and its hosting, so the GTA host's
perched openings take off through the ported BeamIdle states instead of the recorded-request seed (`seed_takeoff`,
plugin `swing_enter_jump`). Scratch: data/scratch/claude-perch/.

## Handoff

- Merged/queued: the side exits (0x1204be0, TM vf99 0x1113e10, TM vf104 0x1114df0) ported with the exe oracle
  `state_beam_side_oracle` and hosted (HostBeam -> BeamHost -> Ported::perchSideExit); `beam_host` side / drop
  scenarios; `perch_takeoff_host` (whole traversal, Seed::perch, box world).
- Open: HostPivotDismount from a perch stalls (rate 0, see below); BeamHop 0x12045f0 / HeroStateBeamHop, NextBeam
  0x1203f70, BeamIdle vfa0 0x12089a0, BeamEnter, FlyToPerch not ported (none taken on the 34-session set); the perched
  start's time-dependent BeamIdle fields (below) are not seeded from the recording.
- No game lock held.

## 2026-10-05 what remained, side exits, perched takeoff

State found: BeamIdle / ChargeJump / BeamMove / PerchEnter, the finder, walk-off and the perched start (Seed::perch,
plugin `swing_enter_perch`, tse_game `--enter-perch`, sbs `start_perch`) were already ported and hosted; the Mode switch
row's "BeamIdle itself not hosted (row 118)" is stale. On run14 (d52d622, 34 sessions) `state_beam_idle` 227,630
checks and `state_perch_transition` 30,682 checks, 0 mismatches, 34/34. Unported calls by recorded use on the 34
sessions (data/scratch/claude-perch/count.py; calls, true): 0x1204be0 side exit 922 calls, true in peter_ground (1)
and swing_launch (1), declined by the host; BeamHop 0x12045f0 1,371 calls, 0 true; NextBeam 0x1203f70 on every BeamIdle check, 0
true; TM vf104 / vf99 2-3 per session, 0 true; BeamIdle vfa0 0 calls. Peter's openings: every Peter test-set session
starts in BeamIdle with mode 4, flags 0x69, the charge loop 0x90f34330; the first HeroStateJumpLocal OnEnter request is
type 0x1c / +0x94 0 in ten, and type 2 / +0x94 0x20 in peter_ground (RT + forward: the side exit and TM vf102).

Ported: `BeamSideExit` (port/state/beam.cpp), `TransitionJumpDownStick` / `TransitionFreeRunLaunchHeld`
(port/state/jump_down.cpp). `state_beam_side_oracle` 1,000,000 cases, 0 mismatches (74,883 side exits reach vf102,
142,277 vf99 reach vf100, 525,102 vf104 reach vf105); mutations 24/24 (side_mut.py; one survivor at first, the d ==
0.8 boundary, caught after adding exact-0.8 cases). Docs: docs/re/abilities/perch.md "Side exits", re/names.tsv.

Hosted: HostBeam's check envs call the ports; BeamHost gained groundFreeRun / jumpDown / freeRunLaunch; Ported
(ported.cpp, ~25 lines) answers them with the ground's TM vf102 (groundFreeRunCheck), TransitionJumpDownFromLedge and
HostMount::freeRunLaunch, and perchSideExit maps the outcome to BeamNext::Jump (ground jump) or BeamNext::Down
(pivot / dismount / SprintMount), entered by downEnter(true). BeamFrame::stickMin carries global 0x99c181c.

Tests: `beam_host` (LS LedgePaths, HostBeam alone) adds side (stick along the hero's forward + free-run button from
frame 30: the free-run launch asked on frame 30 on 1,322 point perches; 95 with over 1.5 m ahead stay) and drop (stick toward the side: vf104 then vf99's
TransitionJumpDownFromLedge {stick, 0.66} on frame 37, once TM +0xaa0 reaches 0.25 s; 1,417 of 1,417). `perch_takeoff_host` (tests/host,
the whole traversal via makePorted over a street plane 20 m below LS point perch path 4528, Seed::perch, camera along
the hero): jump (A on 30-31) jumps on frame 32 with request type 0x1c / +0x94 0, the Peter openings' request; freerun
(RT + forward from 30) jumps on frame 30 with type 2 / +0x94 0x20, peter_ground's request; drop (RT + stick sideways)
enters pivot_dismount on frame 38.

Finding (not fixed, not mine): HostPivotDismount from a perch stalls. PivotDismountProcOnEnter's rate is
GraphStateRate(graph state entity, dt); the host answers the entity with layer 0's current instance
(pivot_dismount.cpp ProcCalls::Entity), here BeamIdle's looping 0x90f34330 mid-loop, so the rate is 0 and the pivot
clip 0x8741b81b never advances (52 frames at t 0). MSM2's 0x28b6720(0xba9da60, Handle_Get([cache+0x50]+0x70)) is not
recorded for a perch drop (vf99 never true on the 34 sessions). Needed: a dev take of RT + stick toward the side on a
point perch with the pivot hooks and the graph +0x70 entity dumped at PivotDismount OnEnter.

Perched opening vs Peter's recorded row 0 (bistart2.py on the 11 Peter sessions): the host's perched start
(TransitionBeamIdle anim 0, flags 0 on an LS type-4 perch) gives the recorded processor flags 0x69, mode 4, anim
0x90f34330 and Local lookDelay 1.5 / look 0.5 / 0.5. Not equal: the anim phase (MSM2 2 or 5 = fidget, entered
0.95-6.35 s before row 0; host 2 at age 0), the fidget timer (MSM2 0.47-5.57 s or 0 in a fidget; host Random(5, 8)),
Local +0x1d4 phase-5 latch (MSM2 1, host 0) and shortTime +0x1c0 (MSM2 22.6-28.4 s; host 0; unread on mode 4). None
of them reaches the takeoff request; they change which BeamIdle clip plays before the takeoff.
