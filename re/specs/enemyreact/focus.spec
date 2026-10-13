# Peter's focus bars held full, so a take can press a finisher without filling them by fighting: each call of
# HeroSpiderAssaultManager's FocusAvailable 0x10f2b60 first copies every bar's max over its fill (four (fill, max) float
# pairs at +0xe8, docs/re/wam-user.md) and the bar count +0x108 over the combo count +0x118 (the finishers available,
# which AddFocus 0x10f1ed0 otherwise only raises on a hit). Changes the game (hook README, `copy`).
hook focus_avail 10f2b60
  copy rcx+0xe8 rcx+0xec 4
  copy rcx+0xf0 rcx+0xf4 4
  copy rcx+0xf8 rcx+0xfc 4
  copy rcx+0x100 rcx+0x104 4
  copy rcx+0x118 rcx+0x108 4
  max_calls_per_frame 1
  pre  mgr rcx 0x120
  post regs
# SpendFocus 0x10f1ed0(manager, amount): a finisher's cost (docs/re/wam-user.md).
hook focus_spend 10f1ed0
  pre  regs
  pre  mgr rcx 0x120
  post mgr @rcx 0x120
