# What round six (docs/re/web-shooter.md, "Round six") could not read from dev/webshot-4. Record with shot_target2.spec + shot_target.spec + shot.spec + enemyreact/health.spec. Same plan as webshot-4
# (three plain taps at a hunter that stands in front of a wall; three taps at one with no wall; rbhold steps are useless until the charge input is understood: see weapon_input below, then retry one
# hold with these hooks, and note the pad: which button a hold is, and whether the hunter in front was in range).
# 1. The react graph's run, whole: the context (0xbe0 bytes) after 0x4c8df0, its candidates (+0x8d8, count +0xbd8) and the result slots the behavior executes.
hook react_ctx_full 4c8df0
  max_calls_per_frame 8
  pre  regs
  pre  event   r9 0x2b0
  post regs
  post ctx     @rdx 0xbe0
  post slots   [@rdx+0x2e8] 0x80
# 2. The packer of that context (BotReactGraphComponent vf12 0x4c58c0 and its two helpers): arguments and the context before / after.
hook ctx_pack 4c58c0
  max_calls_per_frame 8
  pre  regs
  pre  this    rcx 0x400
  pre  ctx     rdx 0x300
  pre  event   r8 0x2b0
  post ctx     @rdx 0xbe0
hook ctx_pose 4ca7f0
  max_calls_per_frame 8
  pre  regs
  post regs
hook ctx_flags 4cb4a0
  max_calls_per_frame 8
  pre  regs
  post regs
# 3. The bot behavior's choice (BehaviorBotReactGraph vf15 0x4a9080 is hooked as react_exec): the node the graph picked is in the result slot of react_exec's rdx; dump it wider.
hook react_pick 4a9030
  max_calls_per_frame 8
  pre  regs
  pre  this    rcx 0x500
  post regs
  post this    @rcx 0x500
# 4. The anim requests the web related states make (class hash in the register dump: r8d or the stack argument), restricted to the states' own code.
hook anim_request_bot 28c7080
  callers 843000-845000 896000-899000 4b0000-4c2000 16c0000-16c8000
  max_calls_per_frame 16
  pre  regs
  pre  stk     rsp 0x40
# 5. BotStateWallStuck: the probes (0x8970c0 / 0x8971c0 issue them), the exit and the corpse after the kill.
hook wall_probe_a 8970c0
  max_calls_per_frame 4
  pre  regs
  pre  self    rcx 0x1e0
  post self    @rcx 0x1e0
hook wall_probe_b 8971c0
  max_calls_per_frame 4
  pre  regs
  pre  self    rcx 0x1e0
  post self    @rcx 0x1e0
hook wallstuck_exit 3bc780
  pre  regs
  pre  vt      rcx 0x8
hook wallstuck_probe_query 4c1640
  max_calls_per_frame 8
  pre  regs
  post regs
# 6. The web effect: StatusEffectWebbed's own virtuals (vtable 0x54b8ff8), what it asks of the bot while it lasts and when it ends.
hook effect_vf1 16c62a0
  max_calls_per_frame 8
  pre  regs
  pre  self    rcx 0x300
hook effect_vf3 16c6660
  max_calls_per_frame 8
  pre  regs
  pre  self    rcx 0x300
  post self    @rcx 0x300
hook effect_vf5 16c67d0
  max_calls_per_frame 8
  pre  regs
  pre  self    rcx 0x300
hook effect_vf11 16aed20
  max_calls_per_frame 8
  pre  regs
  pre  self    rcx 0x300
# 7. The weapon input: WeaponGame vf92 (the fire input word), the can-fire / charge tests WeaponBase vf22 calls, per trigger.
hook weapon_input 1859a30
  max_calls_per_frame 12
  pre  regs
  pre  this    rcx 0x300
  post regs
hook weapon_canfire 1857a80
  max_calls_per_frame 12
  pre  regs
  post regs
hook weapon_chargetest 1857c40
  max_calls_per_frame 12
  pre  regs
  post regs
