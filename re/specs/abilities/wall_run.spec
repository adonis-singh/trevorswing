# Wall run (docs/re/abilities/wall-run.md).
# Drive: sprint at a building and hold the wall-run input; also swing into a wall.

# TransitionWallRun(HTM, flags edx, ...).
hook TM_TransitionWallRun 1127070
  pre  regs
  pre  tm     rcx+0x780 0x3a0
  pre  mover  [[rcx+0x658]+0xf8] 0x460
  post regs
  max_calls_per_frame 4

# WallHunter::ImmediateWallRunAttachTest (range 3 m).
hook wr_attach f60490
  pre  regs
  post regs
  max_calls_per_frame 4

# WallRunMoveLocal (this, size 0x478).
hook wr_enter 14211e0
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x478
hook wr_update 1428000
  pre  regs
  pre  this   rcx 0x478
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post this   @rcx 0x478
  post mover  [[@rcx+0x128]+0xf8] 0x460
hook wr_check 1422150
  post regs
