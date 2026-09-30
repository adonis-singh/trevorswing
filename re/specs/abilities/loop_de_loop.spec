# Loop-de-loop (docs/re/abilities/loop-de-loop.md). Needs SwingLoopPerk.
# Drive: from a tall building dive (fall-dive input) until vertical speed < -40 m/s, then hold RT.

# TransitionSwing(HTM, SwingParams* rdx). p+0x32 = dive, HTM+0x79c..0x7a4 = loop velocity scale,
# SwingPointHunter (cache+0x280) +0xfbc8/+0xfbc9. rdx may be null for some callers.
hook TM_TransitionSwing 1119d70
  pre  regs
  pre  scale  rcx+0x79c 12
  pre  hunt   [[rcx+0x658]+0x280]+0xfbc8 8
  post regs
  max_calls_per_frame 4

# HeroStateSwingLocal OnEnter: TransitionData flags at td+0x7c (bit 9 = loop, bit 6 = dive)
# -> +0x674 loop active, +0x72b dive.
hook HeroStateSwingLocal_OnEnter 132f260
  pre  td     rdx 0x100
  post flags  @rcx+0x670 8
  post dive   @rcx+0x728 8

# Loop end inside the swing physics: clears +0x674, sets +0x675.
hook ll_loop_end 1332c90
  pre  regs
  pre  flags  rcx+0x670 8
  post flags  @rcx+0x670 8
