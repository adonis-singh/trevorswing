# HeroStateAirDiveLocal motion batch 0x12bd6e0(drivers, count, dt) (port/airdive/motion.cpp, tests/airdive) and
# the move message 0x119f930(drv, &disp, &forward) it sends per driver. Its anim time read 0x28cc750 is
# abilities_dive.spec's anim_ltime (ret in 0x12bd6e0..0x12bd910).
hook ad_batch 12bd6e0
  pre  regs
hook ad_move 119f930
  callers 12bd6e0-12bd911
  pre  regs
  pre  drv    rcx 0x168
  pre  disp   rdx 12
  pre  fwd    r8 12
