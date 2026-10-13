# A hit that kills (docs/re/enemy-react.md "A hit that kills"; docs/log/claude-yankport.md round fifteen): what an enemy
# does when an open-ground combo punch takes its last health, and the hero's side of it. Cheap hooks only: every one
# is called at a hit, a reaction's start or a death, except the four marked with their calls per frame.
#   harness/fight.py dev/kill-2 --plan x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6 --save peter_motorpool \
#     --spec re/specs/enemyreact/kill.spec --spec re/specs/enemyreact/kill_health.spec --spec re/specs/enemyreact/health.spec --video
# x@1.2: single taps 1.2 s apart, so every hit is ComboGround1 (the combo has lapsed); each step walks to the nearest
# target again. The yard, away from walls and railings (a wall combo keeps its synced reaction).
# dev/kill-1 (this spec alone, x@1.2*40) has no kill: the hunters have 437.5 Health and a punch takes 17, Peter died
# after five impacts (docs/log/claude-yankport.md round sixteen). kill_health.spec puts a hunter one punch from death
# at its first synced reaction; health.spec keeps Peter alive.

# The synced reaction's start (BotReactSyncedNodeDef): once per synced hit. rcx the behavior, rdx the result's synced
# slot (the packet image, +0x298 the damager, +0x29c the move), r8d the hit, r9 the node def, [rsp+0x28] the out byte.
# Post: al (started) and the out byte (the generic react allowed; entry: keeps the pointer of the entry's stack
# slot, which the callee's frame overwrites). health: the bot's Health component after the damage (+0xd0 the
# health, +0x100 flags; its vf10 0x43e030 is the dead test).
hook bot_syncstart 4ba8e0
  pre  regs
  pre  beh    rcx 0x4a0
  pre  slot   rdx 0x2e8
  pre  node   r9 0xc8
  pre  health [[rcx+8]+0xd8] 0x110
  pre  outp   rsp+0x28 8
  post regs
  post out    entry:[rsp+0x28] 1
# The generic death: once per death that no reaction chain took. rcx the behavior (+0x1d8 the packet's knockback
# level, +0x270 +0x20 its HitDirection, +0x34 the reaction phase, +0x498 flags), dl the "not asked" flag.
hook bot_death 4bc180
  pre  regs
  pre  beh    rcx 0x4a0
  pre  health [[rcx+8]+0xd8] 0x110
  pre  mover  [[rcx+8]+0xf8] 0x780
  post regs
# The death animation it tries first: once per death.
hook bot_deathanim 4b4fa0
  pre  regs
  post regs
# The bot states' entries (each once per entry): what the enemy does.
hook re_syncedhitreact 888980
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0xf0
hook re_hitreactgame 843cf0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0xf8
hook re_knockup 8484f0
  pre  vt     rcx 0x8
  post st     @rcx 0x170
hook re_flung 8341b0
  pre  vt     rcx 0x8
  post st     @rcx 0x300
hook re_wallflop 892850
  pre  vt     rcx 0x8
  post st     @rcx 0x1f8
hook re_groundflop 842f10
  pre  vt     rcx 0x8
  post st     @rcx 0xc8
hook re_ragdollgame 868d50
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x3a0
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
# The hero's hit pause: Apply, a few calls per hit (the hero's, the target's share, a bot state's own). Its place in
# the frame against sam_solve's calls (the records' sequence numbers) is the pause's order.
hook hp_apply 342a450
  pre  regs
  pre  v      r9 12
  pre  now    img+0xa17e880 1
# The synced manager's solve: twice a frame while a synced move runs, none otherwise. The participants' flags
# (slot k at +0x4c + 0x344 k: the handle, +0x340 the flags: bit 1 started) and the anchor +0xc08.
hook sam_solve 36a25d0
  pre  mgr    rcx 0xcb0
  post mgr    @rcx 0xcb0
# The hero's states (one call per state change) and transform (1 per frame).
hook state_enter 3673ab0
  pre  vt     rcx 8
  pre  actor  rcx+0x10 8
  pre  data   rdx 0x28
hook nav_hero f02130
  pre  xf     [[rcx+0x10]] 0x40
# The enemies' places and WAMTarget state: one call per target per frame (16 .. 40 a frame in dev/hitfx-1 and the
# yank takes, which recorded with it). Drop it first if the take stalls: the push shows in re_ragdollgame's params.
hook wt_upd fde4b0
  pre  c      rcx 0x150
  pre  xf     [[rcx+0x10]] 0x40
