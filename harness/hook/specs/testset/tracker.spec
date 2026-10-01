# HeroTraversalTracker (tests/tracker): SetFallMode 0xf329f0, release blend 0xf33110, momentum reward 0xf37ca0,
# FallMomentum 0xf2d8d0 and its component bonus sums 0xf2fe00 / 0xf30000. Hook names are shared with zip.spec,
# state-machine.spec, abilities_*.spec and anim.spec so the merge combines them; these record every caller.

# SetFallMode(trk, int mode, int arg, bool flip): +0x130 mode, +0x134 arg, +0x138..+0x13a, +0x3e8, gate +0x76c.
hook zip_trk_329f0 f329f0
  pre  regs
  pre  trk    rcx+0x130 0xc
  pre  t76c   rcx+0x76c 4
  post trk    @rcx+0x130 0xc
  post t3e8   @rcx+0x3e8 4
# SetFallMode's anim tag on a mode change: 0x28daca0(entity, 0xcf48f8a7, 1), 0x28ce990(anim, 0xcf48f8a7, hash).
hook anim_setvari 28ce990
  callers f32a2b-f32ace
  pre  ret    rsp 8
  pre  regs
hook anim_iflag2 28daca0
  callers f32a2b-f32ace
  pre  ret    rsp 8
  pre  regs
  post regs

# HTT_SetReleaseBlend(trk, xmm1, xmm2): +0x3bc..+0x3cf, flags +0x76c..+0x773.
hook zip_airtime f33110
  pre  regs
  pre  blend  rcx+0x3bc 0x14
  pre  flags  rcx+0x76c 8
  post blend  @rcx+0x3bc 0x14
  post flags  @rcx+0x76c 8

# Momentum reward (trk, Vec3* vin, Vec3* vel) and FallMomentum (trk, xmm1, xmm2, xmm3): +0x338..+0x343.
hook zip_momentum f37ca0
  pre  vin    rdx 12
  pre  vel    r8 12
  pre  m338   rcx+0x338 0xc
  post m338   @rcx+0x338 0xc
hook trk_momentum f2d8d0
  pre  regs
  pre  m338   rcx+0x338 0xc
  post m338   @rcx+0x338 0xc
hook GetHeroSwingConfig 107dd00
  callers f37ca0-f37ece f2d8d0-f2da41
  post mcfg   rax+0xc00 0xd0
# Component data of class .data 0xb6b7910 summed by 0xf2fe00 (+8) and 0xf30000 (+0xc); null when none.
hook trk_bonus 15969b0
  callers f2fe00-f2feda f30000-f300da
  pre  ret    rsp 8
  post comp   rax+8 8
