# The air shot's slow motion (docs/log/claude-rangedtarget.md "Round nineteen"): HeroTimeScaleManager's update, start and stop, the melee
# system's air assist, the ActorTimeScaleMatchRealTime component's update and the actor's time scale set, with the time scale system's image
# and the frame's clocks: what a frame-exact replay of port/timescale/hero_timescale.cpp needs (dev/airfire-1 has only the hero's own scale).
# 0x11006d0 starts with a conditional jump and 0x1100b70 / 0x28a6230 / 0x10b9400 have no frame: a hook that cannot be placed is left out, the
# update's dumps show its effect.
hook hts_update 1100c90
  max_calls_per_frame 4
  pre  regs
  pre  mgr     rcx 0x230
  pre  tsys    img+0x9f97420 0x988
  pre  simdt   img+0xc10e6e8 8
  pre  realdt  img+0xc10e700 8
  pre  gscale  img+0xc10e6a0 8
  post mgr     @rcx 0x230
  post tsys    img+0x9f97420 0x988
hook hts_start 1100b70
  max_calls_per_frame 4
  pre  regs
  pre  mgr     rcx 0x230
  pre  req     rdx 0x20
  pre  gscale  img+0x9f97430 4
  post mgr     @rcx 0x230
hook hts_stop 11006d0
  max_calls_per_frame 4
  pre  regs
  pre  mgr     rcx 0x230
  post mgr     @rcx 0x230
hook hts_assist 10b9400
  max_calls_per_frame 4
  pre  regs
  pre  melee   rcx 0x148
  post melee   @rcx 0x148
hook hts_assist_end 10b6c30
  max_calls_per_frame 4
  pre  regs
  pre  melee   rcx 0x148
  post melee   @rcx 0x148
hook hts_match 3367fc0
  max_calls_per_frame 8
  pre  regs
  pre  comp    rcx 0x68
  pre  gscale  img+0xc10e6a0 8
  post comp    @rcx 0x68
hook hts_actor 28a6230
  max_calls_per_frame 16
  pre  regs
  pre  actor   rcx 0x98
  post actor   @rcx 0x98
# The system's resolve, after the manager's set: the global scale it leaves.
hook hts_resolve 2dafaf0
  max_calls_per_frame 2
  pre  tsys    rcx 0x988
  pre  realdt  img+0xc10e700 8
  post tsys    @rcx 0x988
  post gscale  img+0xc10e6a0 8
