# Wall crawl (docs/re/abilities/wall-crawl.md).
# Drive: jump into a wall, crawl up and around a corner, onto a ceiling, jump off.

hook wc_tm 1122ad0
  pre  regs
  post regs
  max_calls_per_frame 4

# WallHunter::ImmediateWallCrawlAttachTest.
hook wc_attach f60c40
  pre  regs
  post regs
  max_calls_per_frame 4

# HeroStateWallCrawlEnter OnEnter(this, TransitionData* rdx).
hook wc_enter 13e0cd0
  pre  regs
  pre  td     rdx 0x100

# WallCrawlMoveLocal vf19: main per-frame move (this, size 0x2a8).
hook wc_move 13eb1f0
  pre  regs
  pre  this   rcx 0x2a8
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post this   @rcx 0x2a8
  post mover  [[@rcx+0x128]+0xf8] 0x460
hook wc_check 13ea460
  post regs

# MoveProcessorGroundWallCrawl::IssueProbes (surface probes).
hook wc_probes 152db90
  pre  regs
  max_calls_per_frame 4
