# World population

## 2026-10-03: ten-owner migration and frame scheduler

- Read full world-population migration/source handoffs and preserved engine-traffic log. Both worktrees clean;
  no inherited traffic/init/re-lift process alive. Latest traffic_22/23/24 checks already passed on shared
  a3f6bb6e (45 held calls, 225 engine-memory output checks); retained, not repeated or recreated.
- Native frame scheduler `156fe0`, group `15c260`, element `15c200` now in `tse/frame.h` and
  `engine/src/traffic/frame.cpp`. Live boot-created pointers in, explicit translated callback dispatch out.
  Next links are read after callbacks; first exact mode wins; native child stack slots/return addresses retained.
- Commit b54d71712 published as bc88c8605, Linux/Windows headcheck PASS. Pinned shared command:
  `data/build-head/bc88c8605e64857f20ccff593a2f7a481f5989e4/build/engine/tse_frame_oracle data/gta-re/GTA5_Enhanced.dump.exe`
  gives 100000 trees / 1329388 callbacks / 200000 checks / 0 mismatches; 34596 absent modes,16918 empty modes.
  Callback order/RCX/depth/return slot and all mutated node bytes compared to original scheduler instructions.
  Evidence `data/scratch/world-population/frame-oracle.log`. No game or rendering job; no visual claim.
- Dependency correction: `434d128` is the eight-byte ped-intelligence factory (`3030 -> d69050`), not the
  CPed pool. Its constructor makes a separate stride-db0 pool via `d4e8d0` (encoded at434a940). Existing
  boot d4ef80 makes CPed's stride1980 pool at434a928. Boot currently omits intelligence constructors and
  population session initialization. Coverage table and native sites in `docs/re-gta/skeleton.md`.
- engine-ambient ACKs ownership and startup dependency: no persisted boot state yet. Existing pool ports are
  reused; do not copy held snapshots into runtime. Physics owner supplies simulatorUpdate1080dd0 separately.
- Extended existing init writer report with `--boot`: matches exact generated instruction sites, distinguishes
  an absent function from a present function whose store is missing, and labels coverage separately from execution.
  Current lift names1777 samples (28 added since preserved report); all1749 common sample lines are unchanged.
  init_5 still62 snapshots,937 changed samples. Of3917 distinct static candidate stores,869 instruction sites
  appear in boot.inc and3048 are absent (zero function-only). This includes shutdown/other-phase candidates;
  it is not a count of required missing startup writes. Report `data/scratch/world-population/boot-writers.txt`.
