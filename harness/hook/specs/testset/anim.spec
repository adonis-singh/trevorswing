# Animation graph drivers (docs/anim.md section 5, port/anim/, tests/anim/).
# Partial definition merges with state-machine.spec; keep the owner and consumer usable together.
hook HeroStateSwingLocal_OnEnter 132f260
  keep hero_runtime [[rcx+0x128]+0x50]+0x70 12
  pre regs
# f02225 reads HeroLocal+108 as HeroPointerCache (+b8 is TM; graph component is +50).
# Refresh only this actual hero's owner each tick; retain a separate bounded budget from anim_emit.
hook hero_update f02130
  keep retained_runtime [[rcx+0x108]+0x50]+0x70 12
  keep hero_emit_runtime [[rcx+0x108]+0x50]+0x70 12
  keep hero_graph [[rcx+0x108]+0x50]+0x70 65535
  pre retained_cache rcx+0x108 8
  pre retained_graph [rcx+0x108]+0x50 8
  pre retained_tm [rcx+0x108]+0xb8 8
# 28d45f5/28d463b read resident header at runtime+408; PRE precedes native clear/time shifting.
# Cold-start calls before the first hero tick remain unowned, not complete retained coverage.
hook anim_retained 28d4560
  when rcx in retained_runtime
  pre regs
  pre runtime rcx 0x470
  pre commands_header [rcx+0x408] 0x40
  pre commands [[rcx+0x408]+0x10] bytes:w[[rcx+0x408]+4] capacity:w[[rcx+0x408]+6] 0x2000
  pre slots [rcx+0x50] 0x40
  post regs
# 28d46c9 CALL/return28d46ce resolves actual layer instances before retained clock291f4a0.
# Preserve header used/cap/blob length for explicit truncation; null lookup stays unreadable.
hook anim_retained_instance 28b6720
  callers 28d46ce-28d46cf
  within anim_retained
  max_calls_per_frame 96
  pre regs
  post regs
  post inst rax 0x470
  post blob [rax+0x20] bytes:w[rax+0xe] 0x1000
# Native28d463b retains the post-binding resident header in R15 through lookup28d46c9.
  post commands_header @r15 0x40
  post commands [@r15+0x10] bytes:w[@r15+4] capacity:w[@r15+6] 0x2000
# Binding refresh28d2b60 resolves handles at28d2c19 before Ready; preserve that actual old instance.
hook anim_binding_instance 28b6720
  callers 28d2c1e-28d2c1f
  within anim_retained
  max_calls_per_frame 96
  pre regs
  pre ret rsp 8
  post regs
  post inst rax 0x470
  post blob [rax+0x20] bytes:w[rax+0xe] 0x1000
# Native28d2c57 Ready may re-resolve/clone bindings; POST keeps the original entry instance.
hook anim_binding_ready 28d7b40
  callers 28d2c5c-28d2c5d
  within anim_retained
  max_calls_per_frame 96
  pre regs
  pre ret rsp 8
  pre inst rcx 0x470
  pre blob [rcx+0x20] bytes:w[rcx+0xe] 0x1000
  post regs
  post inst @rcx 0x470
  post blob [@rcx+0x20] bytes:w[@rcx+0xe] 0x1000
# 28d4b80 uses the actual HeroLocal graph each tick; later classes outlive Swing entry's first12 calls.
hook anim_emit 28d4b80
  when rcx in hero_emit_runtime
  pre regs
  pre runtime rcx 0x470
  pre entries r8 count:r9d:16 0x300
  pre stk rsp 0x40
  post regs
  post commands_header @rdx 0x40
  post commands [@rdx+0x10] bytes:w[@rdx+4] capacity:w[@rdx+6] 0x2000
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
# variable table write (graph+0x70, &value, hash r8d, type r9b), called by SetVariable and the other typed setters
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
# Request(graph, &out, hash r8d, r9d, blend [rsp+0x28] (< 0: graph default), [rsp+0x30]) -> handle at out.
# From every caller: other states request on the hero graph's layers too.
hook anim_request 28c7080
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x28 16
  post out    @rdx 4
# Graph advance 0x28d4560(graph rcx, dt xmm1, flags r8w): UpdateBlends 0x28d5050, then every instance's clock
# 0x28db140. Every graph's (pedestrians too); the dump address is the graph. It marks where in the frame the hero's
# graph advances: requests made before it (state OnEnter, e.g. the trick processor's first clip) are clocked
# in the same frame.
hook anim_advance 28d4560
  pre  regs
  pre  g      rcx 4
# The generator requested instances draw from (runtime +0x410, xorshift128 0x307ebd0; 28d0620 passes it to
# 28d8ef0): random select nodes 0x28dd0a0 and clip group picks 0x28f70b0 (tests/animgraph/graph_test.cpp).
  pre  rng    rcx+0x410 16
# RootDelta 0x28cbdd0(comp, instance rdx, &out r8, t0 xmm3, t1 [rsp+0x28]) from the motion warp (point launch,
# pedestrians) and the wall crawl; the instance dump gives its class (+0), tag set (+0x58) and duration (+0x400);
# blob is its node blob (+0x20, 0x28d8fb0; the largest hero class blob is 6016 bytes) with the bound variables
# and the blend nodes' state.
hook anim_root 28cbdd0
  callers 32d1bd0-32d1bd1 32d0fbe-32d0fbf 32d1619-32d161a 13da000-13f4000
  pre  regs
  pre  stk    rsp 0x30
  pre  ent    rdx 0x470
  pre  blob   [rdx+0x20] 0x1800
  post d      @r8 0x20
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

# SwingProc_InitAnim 0x132b040 (port/anim/swing_initanim.cpp, tests/anim/initanim_test.cpp). Same hook as
# state-machine.spec's fn_132b040 (merged): the inputs it reads besides the processor. cache dump +0x78..+0xbf
# ([cache+0x78] character, +0x80 config, +0xa0 input, +0xb8 component); gsel = call counter 0xb24b668 and the
# per-item last-pick frames 0xb24b670; rng = Xorshift128 state 0xc149df8; sal = SwingAnimList header
# (0x107dca0: [[cfg+0x48]+0x638]), sai = its 15 items (0xf8), sc<i>_<j> / sm<i>_<j> = condition / weight
# modifier objects of item i (array refs at item +0xc8 / +0xe0, 0x20 per entry, object at +8).
hook fn_132b040 132b040
  callers 1328600-1328ec0
  pre  regs
  # Exact native graph bindings at InitAnim; setters omit resets such as high_swings AirTwist.
  pre  ia_vhdr [[rcx+0xf0]+0x50]+0x70 0x30
  pre  ia_vtab [[[rcx+0xf0]+0x50]+0x90] 0x1000
  pre  ia_tags [[rcx+0xf0]+0x50]+0x158 0x10c
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
  pre  xform  [[rcx+0x10]] 64
  pre  actor  [rcx+0x10] 0xb0
  pre  time   img+0xc10e6e0 8
  pre  time2  img+0xc10e6f8 8
  pre  trk130 [[rcx+0xf0]+0x250]+0x130 4
  pre  trk700 [[rcx+0xf0]+0x250]+0x700 1
  pre  cache  [rcx+0xf0]+0x78 0x48
  pre  g631   img+0xb24b631 1
  pre  gsel   img+0xb24b668 0x88
  post gsel   img+0xb24b668 0x88
  pre  rng    img+0xc149df8 16
  post rng    img+0xc149df8 16
  pre  sal    [[[[rcx+0xf0]+0x80]+0x48]+0x638] 0x40
  pre  sai    [[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30] 0xe88
  pre  sc4_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x4a8]+0x8] 0x28
  pre  sc4_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x4a8]+0x28] 0x28
  pre  sm4_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x4c0]+0x8] 0x28
  pre  sm4_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x4c0]+0x28] 0x28
  pre  sc5_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x5a0]+0x8] 0x28
  pre  sc5_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x5a0]+0x28] 0x28
  pre  sm5_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x5b8]+0x8] 0x28
  pre  sm5_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x5b8]+0x28] 0x28
  pre  sc6_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x698]+0x8] 0x28
  pre  sc6_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x698]+0x28] 0x28
  pre  sc6_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x698]+0x48] 0x28
  pre  sm6_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x6b0]+0x8] 0x28
  pre  sc7_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x790]+0x8] 0x28
  pre  sc7_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x790]+0x28] 0x28
  pre  sc7_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x790]+0x48] 0x28
  pre  sc8_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x888]+0x8] 0x28
  pre  sc8_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x888]+0x28] 0x28
  pre  sc8_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x888]+0x48] 0x28
  pre  sc9_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x980]+0x8] 0x28
  pre  sc9_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x980]+0x28] 0x28
  pre  sc9_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x980]+0x48] 0x28
  pre  sm9_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x998]+0x8] 0x28
  pre  sm9_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0x998]+0x28] 0x28
  pre  sc10_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xa78]+0x8] 0x28
  pre  sc10_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xa78]+0x28] 0x28
  pre  sc10_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xa78]+0x48] 0x28
  pre  sm10_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xa90]+0x8] 0x28
  pre  sm10_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xa90]+0x28] 0x28
  pre  sc11_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xb70]+0x8] 0x28
  pre  sc11_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xb70]+0x28] 0x28
  pre  sc11_2 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xb70]+0x48] 0x28
  pre  sm11_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xb88]+0x8] 0x28
  pre  sm11_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xb88]+0x28] 0x28
  pre  sc12_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xc68]+0x8] 0x28
  pre  sc12_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xc68]+0x28] 0x28
  pre  sc13_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xd60]+0x8] 0x28
  pre  sc13_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xd60]+0x28] 0x28
  pre  sc14_0 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xe58]+0x8] 0x28
  pre  sc14_1 [[[[[[[rcx+0xf0]+0x80]+0x48]+0x638]+0x30]+0xe58]+0x28] 0x28
# InitAnim's and 0x1329a90's engine queries (InitAnim 132b040-132c017, 0x1329a90 1329a90-1329d6c).
hook anim_ia_chase 1138450
  callers 132b040-132c017
  post regs
hook anim_ia_indoor 11389b0
  callers 132b040-132c017
  post regs
hook anim_ia_axis 348aad0
  callers 132b040-132c017
  post regs
hook anim_ia_char 1069260
  callers 132b040-132c017
  post regs
# instance of a class (graph, &handle, class r8d, 0)
hook anim_ia_inst 28ce180
  callers 132b040-132c017 1329a90-1329d6c
  pre  regs
  post out    @rdx 4
# EntityConfig_Range(actor, instance, hash r8d) -> xmm0; ent = instance (class +0, tag set +0x58, duration
# +0x400). Merged with state-machine.spec's fn_3257000 (0x3257000 already has 4 hook names).
hook fn_3257000 3257000
  callers 132b040-132c017 1329a90-1329d6c
  pre  ret    rsp 8
  pre  regs
  pre  ent    rdx 0x404
  post regs
# EntityConfig_FindWingsuit(actor, instance, hash r8d) -> rax {payload | 1, f32 time}
hook anim_ia_wing 3256dd0
  callers 1329a90-1329d6c
  pre  regs
  pre  icls   rdx 4
  pre  itags  rdx+0x58 0x10c
  pre  blob   [rdx+0x20] 0x340
  post regs
  post ev     rax 16
  post pl     [rax]+7 0x40
# HasClass(graph, class edx) -> al (the loop class of the 0xa5e6644e payload)
hook anim_ia_hascls 28cd810
  callers 1329a90-1329d6c
  pre  regs
  post regs
# Pose/root interpreter resolves nonzero modifier IDs via 0x28b6680 (callers 0x2921f73/0x2937568).
hook anim_modifier 28b6680
  callers 2921f73-2921f74 2937568-2937569
  pre id rcx 4
  post obj rax 0x90
hook anim_modifier_init 2940780
  pre obj rcx 0x90
  post obj @rcx 0x90
#
# The hero graph's inputs from every caller (tests/animgraph/graph_test.cpp replays them; the caller-filtered hooks
# above miss states outside their ranges, e.g. a Restart from the wall run's entry). hero_graph is graph +0x70.
hook anim_hero_setvar 28cebc0
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_tag 28ce990
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_varint 28ceaf0
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_rate 28ce590
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_restart 28cb150
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_layertime 28ce660
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_release 28cadb0
  when rcx+0x70 in hero_graph
  pre  regs
hook anim_hero_releasecls 28cae60
  when rcx+0x70 in hero_graph
  pre  regs
# VarWrite(graph+0x70, &value, hash r8d, type r9b): direct callers (SetVariable's own call returns to 28cec..).
hook anim_hero_varwrite 28d4340
  when rcx in hero_graph
  pre  ret    rsp 8
  pre  regs
  pre  val    rdx 8
# Instance calls (rcx = instance; +0x48 = graph+0xf8): bool parameter 0x28db0d0, tag pin 0x28daca0.
hook anim_hero_iflag 28db0d0
  when [rcx+0x48]-0x88 in hero_graph
  pre  regs
hook anim_hero_pin 28daca0
  when [rcx+0x48]-0x88 in hero_graph
  pre  regs
# Clip group variant picks 0x28f7d90(flags cl, weights rdx, stride r8d, count r9d, sum [rsp+0x28], last pick
# [rsp+0x30], generator [rsp+0x38], noCommit [rsp+0x40]) -> eax with the hero graph's generator: the group record's
# last pick (+0xb, shared with every graph of the animset) and the generator before the pick.
hook anim_variant 28f7d90
  when [rsp+0x38]-0x410 in hero_graph
  pre  regs
  pre  stk    rsp+0x28 0x20
  pre  rng    [rsp+0x38] 16
  post regs
