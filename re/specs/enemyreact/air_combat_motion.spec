# The air combo's shape between hits and the jump off an enemy (docs/log/claude-combatfix.md "Round seven").
# (1) AirCombatMotion (ClassInfo 0xb215ce0, 0xf0 bytes, vtable's vf0 0xfaa1b0): a component the hero's air combat helper
#     ([cache+0x228]) adds to the HERO and copies to the TARGET (0xfaa600) with the same three height curves; its update 0xfaacb0
#     writes the frame's height step +0xd8, which HeroStateMeleeAirLocal vf56 (through 0x1053150) and BotStateKnockUp's motion
#     (0xfaa950: knockup_env.spec's ku_airstep) add to their travel.
# (2) The helper's functions (the config entry it picks by the combo's hit count, the params it builds).
# (3) The manager's rate 0x36a0970 as vf56 asks it, and the knock up's communicator setters.
# (4) HeroStateJumpOffTarget (ClassInfo 0xb2472b0, vtable 0x54573e0; TM +0x140 0x1108130 is air_melee_target.spec's ma_jumpoff)
#     and its driver: every function of the two (0x12f1370 .. 0x12f2547 from .pdata; 0x12f1110 before them is a platform transform, not hooked).
# Load with air_melee_target.spec, jump_to_air_target.spec, knockup_env.spec and data/scratch/claude/fight_min.spec; none of
# these addresses is in them. Nothing here runs outside an air combo or a jump off a target but the two batch hooks (regs only,
# once a frame). Left out as engine-wide: LinearStep 0x424bc0 (566 callers), the handle lookups 0x29bd7b0 / 0x28a8970, the
# actor's pause test 0x342a180, 0xfbe2c0.

# ---- the component
# vf0 0xfaa1b0(comp, params): the 0x90-byte params to +0x48, step +0xd8 0, rate +0xdc 1, timer +0xe0 -1, the actor's 0xad6ec60
# and MoverStandard handles to +0xe8 / +0xec.
hook acm_init faa1b0
  pre  regs
  pre  params rdx 0x90
  pre  actor  [rcx+0x10] 0x8
  post comp   @rcx 0xf0
# the update 0xfaacb0(comp, dt xmm1) (the batch 0xfaa310 passes dt * the actor's rate): one call a component a frame.
hook acm_update faacb0
  pre  regs
  pre  comp   rcx 0xf0
  pre  xf     [[rcx+0x10]] 0x40
  post comp   @rcx 0xf0
# 0xfaa600(hero actor, target actor, flags r8d): the hero's params copied to a new component on the target (bit 0: without the
# rate ramp +0xbc .. +0xc4).
hook acm_copy faa600
  pre  regs
# 0xfaa7b0(comp, f32* out, xmm2, xmm3, f32 [rsp+0x28]) -> al: the step blended toward a ballistic one while the end timer runs.
hook acm_blend faa7b0
  pre  regs
  pre  comp   rcx 0xf0
  pre  stk    rsp+0x28 0x8
  post out    @rdx 0x4
  post regs
# 0xfaa380(comp, dt xmm1) -> xmm0: the rate +0xdc by the mover's height.
hook acm_rate faa380
  pre  regs
  pre  comp   rcx 0xf0
  post comp   @rcx 0xf0
  post regs
# 0xfaac60(comp, handle edx): the end timer started. 0xfaac80(comp): ended (+0xe5). 0xfaaca0(comp): curve B's hold +0x95 off.
hook acm_end_begin faac60
  pre  regs
  pre  comp   rcx 0xf0
  post comp   @rcx 0xf0
hook acm_end faac80
  pre  regs
  pre  comp   rcx 0xf0
hook acm_release faaca0
  pre  regs
  pre  comp   rcx 0xf0
# 0x3eeea0(the actor's 0xad6ec60 component) -> al, asked by the update only: the step is then never downward.
hook acm_nodown 3eeea0
  callers faacb0-faaecc
  pre  regs
  post regs
# the curve readers: 0xfaaa00(curve out 0x24, node) (three node types by vf1's hash), 0xfaa960(out 0xc, node).
hook acm_curve faaa00
  pre  regs
  pre  node   rdx 0x28
  post out    @rcx 0x24
hook acm_ramp faa960
  pre  regs
  pre  node   rdx 0x10
  post out    @rcx 0xc

# ---- the hero's helper ([cache+0x228], 0x88 bytes read: +0x50 its component's handle, +0x5c / +0x64 handles, +0x68 the hit
# count, +0x70 / +0x74 picks, +0x78, +0x7c, +0x80, +0x84 flags)
# 0x1052b40(helper, entry, entry2, target r9d, owner [rsp+0x28], flags [rsp+0x30]): builds the params, adds the component, copies.
hook hac_set 1052b40
  pre  regs
  pre  helper rcx 0x90
  pre  stk    rsp+0x28 0x10
  pre  entry  rdx 0x88
  pre  entry2 r8 0x28
  post helper @rcx 0x90
# 0x1053a10(helper, edx, r8d, r9d): the second builder.
hook hac_set2 1053a10
  pre  regs
  pre  helper rcx 0x90
  pre  stk    rsp+0x28 0x10
  post helper @rcx 0x90
# 0x1052f30(helper, predicate, &pick) -> the config entry.
hook hac_pick 1052f30
  pre  regs
  pre  helper rcx 0x90
  post regs
  post entry  rax 0x88
  post e58    [rax+0x58] 0x28
  post e68    [rax+0x68] 0x28
  post e78    [rax+0x78] 0x10
  post e80    [rax+0x80] 0x10
# 0x1053210(helper, target edx) -> al (the helper's flag bit 2); 0x1053dd0(helper, edx).
hook hac_3210 1053210
  pre  regs
  post regs
hook hac_3dd0 1053dd0
  pre  regs
  pre  helper rcx 0x90
  post helper @rcx 0x90
# 0x10533b0(helper, edx, target r8d, r9d, [rsp+0x28] byte): the hit (HeroStateMeleeAirLocal's 0x1246980 calls it).
hook hac_hit 10533b0
  pre  regs
  pre  helper rcx 0x90
  pre  stk    rsp+0x28 0x8
  post helper @rcx 0x90
# 0x1053560(helper, edx, r8b) and 0x10536a0(helper, edx): the air melee processor's OnEnter calls; 0x10537b0(helper): its OnExit
# call (and HeroStateJumpOffTarget's); 0x1053990(helper).
hook hac_enter_a 1053560
  pre  regs
  pre  helper rcx 0x90
  post helper @rcx 0x90
hook hac_enter_b 10536a0
  pre  regs
  pre  helper rcx 0x90
  post helper @rcx 0x90
hook hac_exit 10537b0
  pre  regs
  pre  helper rcx 0x90
  pre  mover  [[rcx+0x48]+0xf8]+0x6c0 0x40
  post helper @rcx 0x90
hook hac_3990 1053990
  pre  regs
  pre  helper rcx 0x90
# 0x1053150(helper, f32* out): vf56's height step (the hero's component's +0xd8).
hook hac_step 1053150
  pre  mover  [[rcx+0x48]+0xf8]+0x6c0 0x40
  post out    @rdx 0x4
# the helper's config: 0x107d240(x) -> the object (+0x34, +0x40 / +0x50 counts, +0x58 a node), 0x1ee2fc0(it, index) -> a list
# entry (+0x18 the hit count it starts at, +0x20 a curve node), Tracker_F154 0xf2fd50(actor) -> xmm0; the helper's calls only.
hook hac_cfg 107d240
  callers 1052b40-1052da3 1053a10-1053cae 10533b0-1053556 1053560-105369d 10536a0-10537a9
  post regs
  post cfg    rax 0x60
  post c58    [rax+0x58] 0x10
hook hac_cfg_at 1ee2fc0
  callers 1053a10-1053cae 10533b0-1053556 1053560-105369d
  pre  regs
  post regs
  post e      rax 0x30
  post e20    [rax+0x20] 0x28
hook hac_f154 f2fd50
  callers 1052b40-1052da3 1053a10-1053cae
  post regs

# ---- the synced manager's rate 0x36a0970 as HeroStateMeleeAirLocal vf56 asks it (the scale of the manager's motion)
hook ma_rate 36a0970
  callers 1245250-1245bd1
  pre  regs
  pre  mgr    rcx 0xcb0
  post regs

# ---- the knock up's communicator (0xae3caf0, 0x90 bytes): 0x848f50(comp, &hero, time xmm2) the hero's arrival, 0x848f20(comp)
# reached, 0x848ef0(comp) released.
hook kuc_arrival 848f50
  pre  regs
  pre  comp   rcx 0x90
  post comp   @rcx 0x90
hook kuc_reached 848f20
  pre  regs
  pre  comp   rcx 0x90
  post comp   @rcx 0x90
hook kuc_release 848ef0
  pre  regs
  pre  comp   rcx 0x90
  post comp   @rcx 0x90

# ---- HeroStateJumpOffTarget, the processor (+0xf0 the cache, +0x100 a handle, +0x174 the target, +0x178 a vector)
hook jot_p1370 12f1370
  pre  regs
  pre  obj    rcx 0x1c0
# vf11 OnEnter 0x12f1390(proc, data)
hook jot_enter 12f1390
  pre  regs
  pre  obj    rcx 0x1c0
  pre  data   rdx 0x80
  post obj    @rcx 0x1c0
# vf13 OnExit 0x12f19b0(proc, next class)
hook jot_exit 12f19b0
  pre  regs
  pre  obj    rcx 0x1c0
# vf15 0x12f1a60(proc, message): HeroStateJumpOffTargetAction
hook jot_msg 12f1a60
  pre  regs
  pre  obj    rcx 0x1c0
  pre  msg    rdx 0x40
  post obj    @rcx 0x1c0
  post regs
hook jot_p1c10 12f1c10
  pre  regs
  pre  obj    rcx 0x1c0
  post regs
# ---- its driver (0x12f1c50 is the batch update: list rcx, count edx, dt xmm2)
hook jot_batch 12f1c50
  pre  regs
hook jot_d1d10 12f1d10
  pre  regs
  pre  drv    rcx 0x200
  post drv    @rcx 0x200
  post regs
hook jot_d1d50 12f1d50
  pre  regs
  pre  drv    rcx 0x200
  pre  data   rdx 0x80
  post drv    @rcx 0x200
  post regs
hook jot_d1e30 12f1e30
  pre  regs
  pre  drv    rcx 0x200
  pre  data   rdx 0x80
  post drv    @rcx 0x200
  post regs
hook jot_d1f50 12f1f50
  pre  regs
  pre  drv    rcx 0x200
  post drv    @rcx 0x200
  post regs
hook jot_d1f90 12f1f90
  pre  regs
  pre  drv    rcx 0x200
  post drv    @rcx 0x200
  post regs
hook jot_d1fd0 12f1fd0
  pre  regs
  pre  drv    rcx 0x200
  post drv    @rcx 0x200
  post regs
hook jot_d22c0 12f22c0
  pre  regs
  pre  drv    rcx 0x200
  post drv    @rcx 0x200
  post regs
