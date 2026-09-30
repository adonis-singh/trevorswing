# Animation graph drivers (docs/anim.md section 5, port/anim/, tests/anim/).
#
# Driver functions: the object before and after the call plus the inputs they read directly. Graph API calls
# made inside them (hooks below) are replayed by the tests in call order: a port call must match the recorded
# call's arguments and gets its recorded result.
#
# HeroStateSwing processor (0x2f0 bytes) per-frame animation update 0x132daf0(proc, dt) and its parts
# (proc, dt xmm1, graph r8 = [[proc+0xf0]+0x50]). 0x132c290 is also called by the processor's OnEnter.
hook anim_swing_update 132daf0
  pre  regs
  pre  proc   rcx 0x2f0
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  time   img+0xc10e6e0 8
  pre  time2  img+0xc10e6f8 8
  pre  hca0   [[rcx+0xf0]+0x50]+0xa0 16
  pre  hcfl   [[[rcx+0xf0]+0x50]+0x10]+0x10 4
  pre  web    [rcx+0xf0]+0x2e8 8
  pre  vhdr   [[rcx+0xf0]+0x50]+0x70 0x30
  pre  vtab   [[[rcx+0xf0]+0x50]+0x90] 0x1000
  pre  gdirty [[rcx+0xf0]+0x50]+0x6a0 4
  pre  gsub   [[rcx+0xf0]+0x50]+0xcd0 4
  post proc   @rcx 0x2f0
  post vhdr   [[@rcx+0xf0]+0x50]+0x70 0x30
  post vtab   [[[@rcx+0xf0]+0x50]+0x90] 0x1000
  post gdirty [[@rcx+0xf0]+0x50]+0x6a0 4
hook anim_swing_hand 132ea40
  pre  proc   rcx 0x2f0
  pre  actor  [rcx+0x10] 0xb0
  pre  time   img+0xc10e6e0 8
  post proc   @rcx 0x2f0
hook anim_swing_phase 132d2f0
  pre  regs
  pre  proc   rcx 0x2f0
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  time   img+0xc10e6e0 8
  pre  time2  img+0xc10e6f8 8
  pre  hca0   r8+0xa0 16
  pre  atab   img+0xc0bec50 8
  post proc   @rcx 0x2f0
hook anim_swing_request 132e260
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
# 0x99e81d8 byte (velocity override), 0x99e81dc powf exponent, 0x99e81e0/e4 LinearStep range
hook anim_swing_vars 132c290
  pre  regs
  pre  proc   rcx 0x2f0
  pre  xform  [[rcx+0x10]] 64
  pre  actor5f [[rcx+0x10]]+0x5f 1
  pre  g81d8  img+0x99e81d8 16
  pre  hcfl   [r8+0x10]+0x10 4
  post proc   @rcx 0x2f0
hook anim_swing_flop 132dfb0
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
hook anim_swing_bend 132d7d0
  pre  regs
  pre  proc   rcx 0x2f0
  pre  hcfl   [r8+0x10]+0x10 4
  post proc   @rcx 0x2f0
hook anim_swing_rate 132e5f0
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
# rope hand from a HeroSetSwingRopeHandEvent (mode-6 animset request); writes +0x114/+0x118/+0x119
hook anim_swing_ropehand 132aaf0
  pre  regs
  pre  hand   rcx+0x10c 16
  post hand   @rcx+0x10c 16
# chest offset matrix pushed to an actor component at the end of 0x132c290 when +0x2ed is set
hook anim_chestoff 1461840
  pre  regs
  pre  ret    rsp 8
  pre  m      rdx 64
# Web-zip animation driver 0x139caf0(proc, phase edx), vf35 of HeroStateZipTo{PointLaunch,Ground,Wall,WallCrack}
# (target = proc+0x1f4) and ZipToVent (target = proc+0x540). Writes graph variables only.
hook anim_zip_vars 139caf0
  pre  regs
  pre  proc   rcx 0x580
  pre  actor  [[rcx+0x10]] 64
  post regs
# HeroStateAirDive Direction_Pitch from the velocity (pure)
hook anim_dive_pitch 12d2800
  pre  vel    rcx 12
  post regs
hook anim_swing_web 132ee00
  pre  regs
  pre  proc   rcx 0x2f0
  pre  web    [rcx+0xf0]+0x2e8 8
  post proc   @rcx 0x2f0
#
# Graph API (rcx = graph component [cache+0x50] unless noted). `ret` (the return address) lets the tests keep
# only the calls made directly by the driver functions.
# callers: the API hooks with `ret` record only calls returning into the driver range 0x1328000..0x1330000
# (the test's kProcLo/kProcHi; 7704 of 887701 calls in dev/anim2-swing_jump_chain, none nested in an
# out-of-range API call).
# SetVariable(graph, hash edx, float xmm2)
hook anim_setvar 28cebc0
  callers 1328000-1330000 139caf0-139cf48
  pre  ret    rsp 8
  pre  regs
# variable table write (graph+0x70, &value, hash r8d, type r9b); inlined SetVariable in 0x132d7d0 calls it directly
hook anim_varwrite 28d4340
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  pre  val    rdx 8
# GetVariable(graph+0x70, &out, hash r8d, type r9b)
hook anim_getvar 28d2a10
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post val    @rdx 8
# SetVariableInt(graph, hash edx, value r8d)
hook anim_setvari 28ce990
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
# layer queries (graph, layer edx) -> xmm0: time, duration, phase
hook anim_ltime 28cc750
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_ldur 28cc330
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_lphase 28cc7a0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
# NearEnd(graph, seconds xmm1, layer r8d) -> al
hook anim_nearend 28cb900
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
# (graph, layer edx) -> al
hook anim_q28cb8c0 28cb8c0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
# (graph, hash edx) -> eax
hook anim_q28cc260 28cc260
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
# Restart(graph, layer dl)
hook anim_restart 28cb150
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
# SetRate(graph, rate xmm1, layer r8d)
hook anim_setrate 28ce590
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
# Request(graph, &out, hash r8d, r9d, blend [rsp+0x28] (< 0: graph default), [rsp+0x30]) -> handle at out
hook anim_request 28c7080
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x28 16
  post out    @rdx 4
# instance bool parameters (instance, hash edx, bool r8b)
hook anim_iflag 28db0d0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
hook anim_iflag2 28daca0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
# handle -> instance (registry, handle edx); the address of the dump is the instance (0: none)
hook anim_instance 28b6720
  callers 1328000-1330000
  pre  ret    rsp 8
  post inst   rax 0x20
# joint transforms (entity, &out Mat4, hash r8d) and the animated joint (instance, &out, entity, 0, hash, ...)
hook anim_joint_a 2b15dc0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post m      @rdx 64
hook anim_joint_b 2b15fe0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post m      @rdx 64
hook anim_joint_anim 28da620
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x28 8
  post m      @rdx 64
# ToLocal(&out, world, entity) of the web attach object
hook anim_tolocal 3535fd0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  pre  pt     rdx 12
  post out    @rcx 12
# web line visual: (web, &handle, 2, hand, 0, 0, 0) -> al
hook anim_webline 0aac7a0
  callers 1328000-1330000
  pre  ret    rsp 8
  pre  regs
  post regs
  post line   @rdx 4
# Blend-in of a requested instance (instance, seconds xmm1): seconds = T * request blend scale, T = the previous
# instance's transition entry for the new class (0x28d7da0, +4) or the class default +0x41c / +0x420 (no
# previous) / +0x428 (same class). Blend-out of the previous instances (instance, seconds xmm1, 1); `trans` is the
# previous instance's transition table ({u32 class hash, f32 seconds} sorted, count u16 at +0x1c).
hook anim_blendin 28dab40
  pre  ret    rsp 8
  pre  regs
  pre  cls    rcx 4
  pre  bt     rcx+0x41c 16
hook anim_blendout 28daba0
  pre  ret    rsp 8
  pre  regs
  pre  cls    rcx 4
  pre  ntr    rcx+0x1c 2
  pre  trans  [rcx+0x40] 0x200
