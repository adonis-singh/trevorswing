# Which read answers an RB tap (docs/log/claude-rangedtarget.md "Round sixteen"): WeaponGame's input read 0x1859a30 with the
# "Weapon" debug block (0xc27a000: +8 the tap's max hold, 0 in the image), WeaponWebShooter's own read 0x1886a60 and the
# (weapon_input's 0x700 dump is labelled `whole`: shot_target3.spec has the same hook with `this` at 0x300.) The
# fire function 0x1886dd0 (the burst counter +0x6d8, its limits +0x6dc / +0x6e0). A few calls a frame each.
hook weapon_input 1859a30
  max_calls_per_frame 12
  pre  regs
  pre  whole   rcx 0x700
  pre  mode    [rsp+0x28] 0x40
  pre  weapondbg img+0xc27a000 0x10
  post regs
  post out     @rdx 0x4
hook websh_input 1886a60
  max_calls_per_frame 12
  pre  regs
  pre  this    rcx 0x700
  post regs
  post out     @rdx 0x4
hook weapon_fire 1886dd0
  max_calls_per_frame 4
  pre  regs
  pre  this    rcx 0x700
  post this    @rcx 0x700
