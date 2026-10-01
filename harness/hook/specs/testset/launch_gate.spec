# Gate 0x1139300(tm rcx, bool dl) and the calls it makes (return addresses inside 0x1139300-0x113969e).
hook gate 1139300
  pre  regs
  post regs
hook gate_dbg 381260
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_down 1056910
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_bbc bbc910
  callers 1139300-113969e
  post regs
hook gate_value 29de7d0
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_query 29decf0
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_pressed 1056720
  callers 1139300-113969e
  pre  regs
  post regs
# HeroTraversalTracker 0xf32450(trk rcx, stick xmm1, power xmm2), from the point launch OnExit 0x13a6ba0, with the
# HeroSwingConfig it reads (GetHeroSwingConfig 0x107dd00 inside it).
hook trk_launch f32450
  pre  regs
  pre  trk  rcx 0x780
  post trk  @rcx 0x780
hook trk_launch_cfg 107dd00
  callers f32450-f32637
  post cfg  rax 0x10a0
