# claude-perchik

Workstream: the user's note on the perched-start side-by-side (peter_fall_landing_perch, session
landfix-fall-landing-perch-20261005-092014): "trevor perching with his hands in the air, see if fixable". Scratch:
data/scratch/claude-perchik/.

## 2026-10-05 how MSM2 places the hands on a perch

- No IK. The beam code's chain calls (0x12031f0, 0x1202f20) enable only the leg chains, and 0x12031f0 runs from
  BeamIdle's OnEnter only on a plain perch with holdDist < 0.03; every Peter opening is a charge perch (flags 0x69),
  so nothing (ik.md's roof-edge measurement agrees). Arm chains: wall crawl and 0x11a62b0 only. docs/re/ik.md "Perch".
- The hands are LedgePerch_Idle's, and BeamIdle picks the grip: the hand-pose ray in 0x1209580 (UpdateHandPoses)
  keeps flags bit 5 while a ray 0.15 m ahead of the feet from +0.1 to -0.1 m hits; on a miss vf23 plays
  LedgePerch_ToPointPerch and 0x1209140 writes Perch_Grip 0x67421fec = 1 (crc32 of the name). LedgePerch_Idle blends
  grip_flat (0, hands flat on the ledge, wrists 0.07 m ahead of the ankles) or grip_bend (1, point perch, 0.28 m
  ahead) additives on it; the fidget selects the ledge or point group by it.
- 0x1218a00 (the base update's tail, "hand probe" in beam.cpp) hands the hero's weight to a flexible path component
  0xae9d900 at the hands; LS has none.
- The host never ran the ray (bit 5 stayed set) and the bake held Perch_Grip at 0.5 (half flat, half bend grip: wrists
  0.18 m ahead for Peter, 0.34 m for Trevor).

## Ported and hosted

- `BeamIdleHandPoses` (port/state/beam.cpp, msm2/state_beam.h). `state_beam_hand_oracle`: 1,000,000 cases, 0
  mismatches (flags, handle, call log, ray ends bitwise); mutations 9/9.
- HostBeam: after BeamIdleMotion in BeamIdle / ChargeJump, World::ray through the cast table; macro 0x100 false.
- anim/bake_classes.py: Perch_Grip on the X grid (0, 1); rebaked trevorswing@class (800 classes, 4063 clips, 143 MB):
  ledgeperch_idle, ledge_perch_idle_fidget and aggro_perch_topassive gain _x0 / _x10000; clips.tsc re-imported.
- `perch_takeoff_host` hand pose: street (ray misses) LedgePerch_ToPointPerch on frames 0-46 with Perch_Grip 1, then
  ledgeperch_idle_x10000 (0.99999; the graph clamps the blend input to 1 - 1e-5); roof at the perch height keeps
  ledgeperch_idle_x0 for 80 frames. Host tests 22/22, state_beam* / state_perch_transition 13/13.

## Retarget and the hands

Trevor's poses are Peter's joint rotations; arms for legs match (0.651 / 0.648) but Trevor's hip-to-shoulder is
longer (0.562 m on 0.819 m legs vs 0.491 m on 0.862 m), so in the leaning crouch his hands land 0.17 m further ahead
than Peter's at grip 0 (0.25 vs 0.07 m) and 0.14 m at grip 1. MSM2 runs no hand IK there, so the port has no target to
solve for; keeping Trevor's hands on the surface would be a retarget contact constraint (like retarget.py's web-hand
step 6), a separate decision.

## GTA (10-05 11:37-12:33)

- Every GTA boot from 11:32 hung at the Trevor switch (no reply to `state`). The plugin was not the cause: the last-good
  plugin f1dcf8cf1 (sbs-perch-landing-20261005-103122) hung the same way when rebuilt (perchik-bisect-f1dcf8-20261005-115342).
  The pack was: trevorswing@class.ycd had grown from 133,077,573 to 143,189,016 bytes, past 128 MiB. claude-dodgeaim
  split the class dictionary (c4018832d).
- perchik-perch-20261005-122924 (main c4018832d, peter_fall_landing_perch, the user's lamp post): row 645
  ledgeperch_idle_x0, rows 646-733 ledgeperch_topointperch (the ray misses on the post), rows 734-757
  ledgeperch_idle_x10000 (Perch_Grip 1), jump at 758. sbs_host stopped on capture.py's 30 s stop timeout, so there is
  no render. Frames from the .mkv, contact sheet and note: data/scratch/claude-perchik/out/ (NOTE.txt). On the post the
  hands are curled in front at about foot height: MSM2's point-perch pose, placed further ahead by the retarget (above).
