# HeroTraversalTracker HeroSetFallModeEvent handler 0xf30d10(trk, ev) (the anim clip events that set the fall mode),
# its entity gate 0x32582c0 and the held-event apply 0xf32640(trk). port/tracker/fall_mode.cpp, test
# tests/tracker/fall_event_test.cpp.
hook fme_event f30d10
  pre  regs
  pre  trk    rcx 0x780
  pre  ev     rdx+0x138 0xc
  post trk    @rcx 0x780
hook fme_gate 32582c0
  callers f30d28-f30d29
  post regs
hook fme_pending f32640
  pre  trk    rcx 0x780
  post trk    @rcx 0x780
