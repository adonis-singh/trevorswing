# BotStateKnockUp's answers that no take holds (docs/re/enemy-react.md "Round twenty-four"; tests/bot/knockup_replay.cpp sets 82 Update frames of
# dev/enemyreact-2 / -7 apart for the first): the AirCombatMotion's height step and the state's impact at a landing. re_knockup / ru_knockup are
# fight.spec's (same labels and sizes): load this file alone, not with the whole fight.spec (its rg_node hooks drop the game to 3 fps).
# ku_airstep and ku_impact are hooked by no other spec.
hook re_knockup 8484f0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x170
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_knockup 8497e0
  pre  regs
  pre  st     rcx 0x170
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0x170
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
# 0xfaa950(AirCombatMotion, f32* dy): true with the frame's height step. Callers: BotStateKnockUp's motion 0x849a60 (params flag bit 6), 0x889560
# (BotStateSyncedHitReact's), 0x8a6a60, 0x1053150: at most once a bot a frame.
hook ku_airstep faa950
  pre  regs
  pre  acm    rcx 0x100
  post regs
  post dy     @rdx 0x4
# 0x849190(state, the touched actor, up, velocity, arg): the knock up's impact (a landing: arg = the mover's +0x420; a touched object at speed: -1).
# Called by 0x849a60 only.
hook ku_impact 849190
  pre  regs
  pre  st     rcx 0x170
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  pre  vel    r9 0xc
  post regs
