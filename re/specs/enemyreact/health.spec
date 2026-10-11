# Peter's health put back to 200 (the f32 at .rdata 0x5307e3c) whenever HeroHealth's own handlers run (vtable 0x5412a30:
# vf11 0xee4c00, vf12 0xee5460, vf14 0xee5580), so a take outlives the yard's gunfire. The health is Health +0xd0
# (Health::vf15 0x3470240 reads it against a DamageEvent's Amount). Changes the game (hook README, `copy`).
hook health_vf11 ee4c00
  copy rcx+0xd0 img+0x5307e3c 4
  pre  regs
  pre  self rcx 0x100
hook health_vf12 ee5460
  copy rcx+0xd0 img+0x5307e3c 4
hook health_vf14 ee5580
  copy rcx+0xd0 img+0x5307e3c 4
