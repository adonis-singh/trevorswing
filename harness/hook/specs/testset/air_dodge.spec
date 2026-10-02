# Air dodge (HeroStateAirDodge processor 0xb2429f0, driver HeroStateAirDodgeLocal vtable 0x5452900) overrides
# (docs/re/abilities/dodge.md). Driver tail +0x3a0..+0x3d8, processor tail +0x430..+0x608.
hook AirDodgeLocal_vf12 12bf100
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf25 12bfa90
  pre  regs
  pre  drv    rcx 0x3d8
  post drv    @rcx 0x3d8
hook AirDodgeLocal_vf27 12bfd30
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf29 12bfb70
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf33 12bfa10
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf39 12bf1a0
  pre  regs
  pre  drv    rcx 0x3d8
  post drv    @rcx 0x3d8
hook AirDodgeLocal_vf41 12bf220
  pre  regs
  pre  drv    rcx 0x3d8
  post drv    @rcx 0x3d8
hook AirDodgeLocal_vf56 12bf7b0
  pre  regs
  pre  drv    rcx 0x3d8
  post drv    @rcx 0x3d8
  post out    @rdx 12
hook AirDodgeLocal_vf57 12bf600
  pre  regs
  pre  drv    rcx 0x3d8
  post out    @rdx 12
hook AirDodgeLocal_vf60 12bf730
  pre  regs
  pre  drv    rcx 0x3d8
  pre  fin    rdx 12
  post drv    @rcx 0x3d8
  post fin    @rdx 12
hook AirDodge_vf13 12be350
  pre  regs
  pre  proc   rcx 0x608
hook AirDodge_vf30 12be6f0
  pre  regs
  pre  proc   rcx 0x608
  post proc   @rcx 0x608
hook AirDodge_vf37 12be590
  pre  regs
  pre  proc   rcx 0x608
  post proc   @rcx 0x608
hook AirDodge_vf38 12be850
  pre  regs
  pre  proc   rcx 0x608
  post proc   @rcx 0x608
