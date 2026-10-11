# The whip's target side, from the calls HeroStateWebYankAndThrow makes (docs/re/web-yank.md "The Web Whip, call list"): the hero state acts on the
# TARGET ENTITY (+0x308 of the processor) through its WebAttachedMotion component (ClassInfo 0xb21e790, 0x208 bytes: batches 0x102e070 / 0x102e1c0),
# its MeleeInteractable (0xae90a30, 0x318 bytes: batches 0xafcae0 / 0xafcc80) and the messages HeroStateWebYankAndThrowTargetUpdate / Action it sends
# through StateDriver_SendMessageA 0x3678bf0; the target's BotWeapon (0xae07bf0) and WeaponDropHelper (0xae6b390) are only read (0x69a910, the gate).
# The bot's own states did not run (BotStateWebYank / WebYankAndThrow hooks were silent). Record with web_whip.spec, web_whip2.spec,
# web_yank_generic.spec, synced_throw.spec, health.spec and testset/state.spec; the same `whip` plan.
# 1. The component that carries the target during the spin: per frame, the first instance before / after.
hook wam_a 102e070
  pre  list rcx 0x20
  pre  first [rcx] 0x208
  post first [@rcx] 0x208
hook wam_b 102e1c0
  pre  list rcx 0x20
  pre  first [rcx] 0x208
  post first [@rcx] 0x208
# 2. The messages the hero sends to the target during the whip (from the Local's per-frame update 0x12a3070 and the message handler 0x12989c0).
hook wat_send 3678bf0
  callers 12a3070-12a3920 12989c0-1298be3
  pre  regs
  pre  msg rdx 0x120
hook wat_msg 12989c0
  pre  regs
  pre  self rcx 0x3a0
  pre  a_rdx rdx 0x120
  post self @rcx 0x3a0
# 3. The Local's update and exit (the spin's per-frame work and the throw's launch direction: 0x12a3070 / 0x12a2c60).
hook watl_update 12a3070
  pre  regs
  pre  self rcx 0x438
  post self @rcx 0x438
hook watl_exit2 12a2c60
  pre  regs
  pre  self rcx 0x438
  post self @rcx 0x438
# 4. The target's MeleeInteractable (the hero checks its +0x18a and +0x10 flags in CheckTransitions).
hook mi_a afcae0
  pre  list rcx 0x20
  pre  first [rcx] 0x318
hook mi_b afcc80
  pre  list rcx 0x20
  pre  first [rcx] 0x318
# 5. The bot side that may receive the whip: BehaviorWebYankAttached (0x4ae6d0 ctor; vtable 0xad892b0's slots 8 / 10 / 11) and the weapon drop helper's users.
hook bhv_8 327c060
  pre  regs
  pre  self rcx 0x200
hook bhv_10 327c730
  pre  regs
  pre  self rcx 0x200
hook bhv_11 4b0670
  pre  regs
  pre  self rcx 0x200
hook wdh_6b0120 6b0120
  max_calls_per_frame 4
  pre  regs
hook wdh_6b0ed0 6b0ed0
  max_calls_per_frame 4
  pre  regs
hook wdh_6b11a0 6b11a0
  max_calls_per_frame 4
  pre  regs
hook wdh_surrender 5afd90
  max_calls_per_frame 4
  pre  regs
  pre  self rcx 0x200
# 6. (round five) The engine answers the ported Local functions take (docs/log/claude-yankport.md "Round five"), which no take records yet: the launch of the throw
# (0xafea50 on the target's MeleeInteractable: rcx = the component, edx = the hero id, [rsp+0x28] / [rsp+0x30] = the zero vector and the throw direction),
# the update's graph answers (0x425ee0 motion, 0x28cc750 time, 0x28cc700 rate), the processor's 0x129a670, the platform-corrected position and the actor
# matrix the update turns the motion with, the location answers of both OnEnters (0x1160180 / 0x11602a0) and the Direction message the platform step sends.
hook wat_launch afea50
  callers 12a2c60-12a3040
  pre  regs
  pre  melee rcx 0x2b0
  pre  zero  [rsp+0x28] 0xc
  pre  dir   [rsp+0x30] 0xc
hook wat_motion 425ee0
  callers 12a3070-12a3920
  post out @rdx 0x20
hook wat_gtime 28cc750
  callers 12a3070-12a3920 12989c0-1298be3 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  post regs
hook wat_grate 28cc700
  callers 12a3070-12a3920 12989c0-1298be3 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  post regs
hook wat_129a670 129a670
  callers 12a3070-12a3920 12989c0-1298be3
  post regs
hook wat_plat 3533ae0
  callers 12a9050-12a91e0
  pre  pos  r8 0xc
  pre  prev r9 0xc
  post out  @rdx 0xc
hook wat_upd_mat 12a3070
  pre  regs
  pre  mat [[rcx+0x10]] 0x40
hook wat_loc_a 1160180
  callers 12a28c0-12a2a90 1298330-129841b
  post id [rax] 4
hook wat_loc_b 11602a0
  callers 12a28c0-12a2a90 1298330-129841b
  post id [rax] 4
# 7. (round six) The engine answers the phase machine takes (port/state/web_yank_and_throw_phase.cpp; callers = AndThrow's phase functions 0x1299820-0x1299cf9 and
# 0x129aa50-0x129c088 and the yank base's 0x12a5e70-0x12a6b76): the graph's length (0x28cc330), the clip the graph holds for a class (0x28cc1a0) and the clip
# a request made (0x28b6720: +8 flags, +0x1e, +0x3f0, +0x3f4, +0x400 length, +0x404 rate), the entity-config answers (0x3257000 range, 0x3256ed0 value), the hero
# config record (0x10b7370: +0xd14 .. +0xd38 and the array at +0xd08), the held-button answers (0x1056720) and the WAM value (0x102e770).
hook wat_p_len 28cc330
  callers 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  post regs
hook wat_p_clipof 28cc1a0
  callers 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  pre  regs
  post regs
hook wat_p_clip 28b6720
  callers 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  pre  regs
  post clip [rax] 0x420
hook wat_p_range 3257000
  callers 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  pre  regs
  post regs
hook wat_p_value 3256ed0
  callers 1299820-1299cf9 129aa50-129c088 12a5e70-12a6b76
  pre  regs
  post regs
hook wat_p_cfg 10b7370
  callers 1299820-1299cf9 129aa50-129c088
  post cfg [rax+0xd00] 0x60
hook wat_p_pressed 1056720
  callers 1299820-1299cf9 129aa50-129c088
  pre  regs
  post regs
hook wat_p_wam 102e770
  callers 129aa50-129c088
  post regs
