# Wall run survey: which WallRunMoveLocal helpers run per frame (docs/re/wallrun.md). Not a test set spec.
# WallRunMoveLocal per-frame motion 0x1428000(this, dt) from batch A 0x14231c0.
hook wr_motion 1428000
  pre  regs
  pre  this   rcx 0x478
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post this   @rcx 0x478
  post mover  [[@rcx+0x128]+0xf8] 0x460
hook wr_onenter 14211e0
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
hook wr_ct 1422150
  post regs
hook wr_onexit 1422f60
  pre  regs
hook wr_batchb 1423230
  pre  regs
hook wr_upd 1415710
  pre  regs
hook wr_1413b90 1413b90
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1414020 1414020
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_14233c0 14233c0
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_14237c0 14237c0
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1423940 1423940
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1423c00 1423c00
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_14249a0 14249a0
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1424b40 1424b40
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1424d10 1424d10
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1425510 1425510
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1426590 1426590
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1426cc0 1426cc0
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1427500 1427500
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1427620 1427620
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1427ce0 1427ce0
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1429030 1429030
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1429b30 1429b30
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_1429e50 1429e50
  pre  regs
  post regs
  max_calls_per_frame 16
hook wr_142a110 142a110
  pre  regs
  post regs
  max_calls_per_frame 16
