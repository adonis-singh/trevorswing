# claude-pivot: Trevor stuck on top of a pole in pivot_dismount (live play, 2026-10-05)

Source: data/gta/ctl/play3.csv, frames 48701-53817 (23:31). Scratch: data/scratch/claude-pivot/.

## What happened

- 48701 glide -> swing near (-43,-748,69); 48726 swing kick; RT held, stick left (-1, 0) from 48730.
- 48748 the swing ends on the pole top (-16.1,-735.8,52.5): `jump_land` for one frame (clip land_v14fc1575).
- 48749 `pivot_dismount` (TransitionJumpDownFromLedge's pivot request: RT + stick sideways at a drop),
  clip sprint_vault_pivot_r_x0 at time 0, velocity 0, until `swing_exit` freed him at 53817 (5069 frames).

## Cause

- PivotDismount OnEnter 0x12f63a0 sets the new clip's rate from the previous layer 0 clip (GraphStateRate:
  the part of this frame past that clip's end). After a one-frame landing (or from BeamIdle's loop) that is 0.
- The entity is answered right: MSM2 gives 0 on the same paths. Recordings (ad_rate = every 0x28ce590 call):
  corners_turns 4576 JumpLand -> 4577 pivot: SetRate 0.0 at OnEnter; swing_hang 8509 BeamIdle -> 8510: 0.0;
  zip_fan 6881 SprintMount -> pivot: 0.80 (the mount clip near its end).
- What the host lacked: the processor batch 0x12f65c0 (per processor with +0x25 bit 0 set, bit 1 clear; 0x12f66e0
  for one) sets the hero graph's layer 0 rate to 1 every frame, after the graph advance. Seen in the recordings as
  SetRate(1.0) with rdx = the pivot processor once per frame (corners_turns 4577-4584). So in MSM2 the clip holds
  only on the entry frame: its time at the checks is 0.0, 0.033, 0.064 ... 0.194, and the jump comes on 4585 (8
  frames; swing_hang 9).

## Fix

- port/state/pivot_dismount.cpp `PivotDismountProcUpdate` (SetRate 1); HostPivotDismount runs it after the motion
  in enter() and frame(), the order of the recorded calls (OnEnter 0, advance, batch 1).
- docs: swing-state-machine.md (the batch), abilities/perch.md, claude-perch.md (finding closed).

## Checks

- perch_takeoff_host drop (perch side drop, the claude-perch stall: 52 frames at t 0): pivot_dismount on frame 38,
  jump on frame 45; the test now fails if the pivot lasts more than 15 frames.
- tse_game, pole top (-16.14,-735.77,52.46 h 296.8, --ground 1; data/scratch/claude-pivot/pj_40.pad: A on rows
  30-31, RT + stick left from row 40, 60 Hz): fall, jump_land on 41 (one frame, as live), pivot_dismount 42-54,
  jump on 55. The live path (swing landing on the pole, RT + stick left held) through the same states. A replay of
  play3 rows 40698-43400 (from the last GTA row) stays close for 2560 rows but its last swing does not land on the
  pole, so it does not reach the pivot.
