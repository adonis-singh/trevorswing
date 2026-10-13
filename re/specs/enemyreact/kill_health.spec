# A hunter one punch from death: its Health (+0xd0 of the Health component, [[behavior +8] +0xd8]) is put to 1.0 (the
# f32 at .rdata 0x52f5cb8) whenever a synced reaction of its starts, so the NEXT hit on it kills (a punch takes 17 of
# the 437.5 the yard's hunters have). The site is 0x4b1a50 as BotReactSyncedNodeDef's start 0x4ba8e0 calls it (the
# call at 0x4bad0b, after the state change): a start that fails, as the killing hit's on an open-ground combo node is
# read to, does not come here, so the dead bot is not put back to 1.0 before its dead test. A killing hit whose
# synced reaction does start (a node with a follow-up) does revive the bot: keep the take to single punches.
# Changes the game (hook README, `copy`). With re/specs/enemyreact/kill.spec; name it in the take's notes.
hook bot_started 4b1a50
  callers 4bad10-4bad11
  copy [[rcx+8]+0xd8]+0xd0 img+0x52f5cb8 4
  pre  regs
