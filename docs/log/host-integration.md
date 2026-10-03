# Host integration

## 2026-10-03 20:06 — Resume and camera entry

Current scope is Phase 1 Trevor hosting. Read the migration and complete gta-host handoff;
its referenced consolidated-handoff.md does not exist. The original handoff and docs/log/gta-host.md
preserve the source context. Both worktrees were clean; no inherited game/render/reset job was alive.
Lead retains run.cpp graph queries, ported.cpp Swing motion/camera and standalone Game; harness retains
all capture/hook/spec work. Reset regression from reset_compare-20261003-110203 remains complete.

GTA host entry read GET_FINAL_RENDERED_CAM_ROT(2), then discarded its roll while building Seed::camera.
This loses the final camera basis on reentry during a rolled hand-back. SET_CAM_ROT handler1bde160
forwards to1bdaec0, which converts degrees with247b52c and calls13d45f0(order2). Its case2 at13d4844
writes GTA right/forward/up. cameraFromGta now follows that algebra and converts to the existing MSM2
left/up/forward convention, including translation. It is finite at vertical views without normalizing
world-up cross forward. No shared traversal physics or standalone renderer code changed.

Commit b1ed2dd8b merged into shared105ac59c323de1117103154a8175885a0529331e; Linux/Windows headcheck PASS.
`camera_seed_oracle`:100025 cases,1600400 words,0 bit mismatches. Includes signed cardinal rotations,
vertical views,arbitrary pitch/roll/yaw and translation/homogeneous lanes. Omitting roll is caught in99757
cases. The original executable matrix builder runs in-process; its cosf/sinf IAT is bound to the same
host libm boundary as coords.h. This verifies coordinate algebra, not a port of GTA CRT trigonometry.
Evidence:data/scratch/host-integration/camera/shared-oracle.log and published build LastTest.log.

Live regression is pending with msm2-harness; no camera Feel fix/READY claimed. Requested sequence:
accepted rt140 regression, grounded hand-back plus GTA walk/car-entry/drive, and rolled camera reentry.
Existing full exit source:data/gta/sessions/exit13-20261002-151258/session.json; script and pad remain
under data/scratch/gta-host/exit. Viewed its historical sheet: Trevor walks,swings,lands near a Tailgater,
then enters and drives. It predates current checks and is reference provenance,not a new passing session.
The latest preserved crawl/jump-zips take sbs-20261003-112601 has path/camera failures per harness.
