# Air dodge (HeroStateAirDodge processor 0xb2429f0, driver HeroStateAirDodgeLocal vtable 0x5452900) overrides
# (docs/re/abilities/dodge.md). Driver tail +0x3a0..+0x3d8, processor tail +0x430..+0x608. entry: the HeroDodgeAir
# entry (driver +0x3a8, processor +0x498) for tests/state/air_dodge_test.cpp.
hook AirDodgeLocal_vf12 12bf100
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf25 12bfa90
  pre  regs
  pre  drv    rcx 0x3d8
  pre  entry  [rcx+0x3a8] 0xd8
  post regs
  post drv    @rcx 0x3d8
hook AirDodgeLocal_vf27 12bfd30
  pre  regs
  pre  drv    rcx 0x3d8
  pre  entry  [rcx+0x3a8] 0xd8
  pre  mover6dc  [[rcx+0x128]+0xf8]+0x6dc 4
  pre  graphflags  [[rcx+0x128]+0x50]+0xa0 12
  post regs
hook AirDodgeLocal_vf29 12bfb70
  pre  regs
  pre  drv    rcx 0x3d8
hook AirDodgeLocal_vf33 12bfa10
  pre  regs
  pre  drv    rcx 0x3d8
  post regs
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
  pre  entry  [rcx+0x3a8] 0xd8
  pre  dir    r8 12
  pre  stk    rsp 0x48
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
  pre  entry  [rcx+0x498] 0xd8
  post proc   @rcx 0x608
hook AirDodge_vf37 12be590
  pre  regs
  pre  proc   rcx 0x608
  post proc   @rcx 0x608
hook AirDodge_vf38 12be850
  pre  regs
  pre  proc   rcx 0x608
  post proc   @rcx 0x608

# The engine calls the AirDodge driver and processor overrides make (port/include/msm2/state_air_dodge.h Calls
# structs), from the AirDodge code 0x12bde20-0x12bfdb5 only.
hook ad_ltime 28cc750
  callers 12bde20-12bfdb5
  pre  regs
  post regs
hook ad_ldur 28cc330
  callers 12bde20-12bfdb5
  pre  regs
  post regs
hook ad_rate 28ce590
  # 0x12be815 tail-jumps here, so the caller can be outside the AirDodge range.
  pre  regs
  post regs
hook ad_tis 3673d70
  callers 12bde20-12bfdb5
  pre  regs
  post regs
hook ad_tip 3673d20
  callers 12bde20-12bfdb5
  pre  regs
  post regs
hook ad_actval 3256ed0
  callers 12bde20-12bfdb5
  pre  regs
  post regs
hook ad_lroot 28ccad0
  callers 12bde20-12bfdb5
  pre  regs
  post out    @rdx 0x20
hook ad_facing 28c8f30
  callers 12bde20-12bfdb5
  pre  regs
  pre  facing rdx 12
  pre  req    r8 0x1c
  post facing @rdx 12
hook ad_floorclamp 145a970
  callers 12bde20-12bfdb5
  pre  regs
  pre  r      r8 12
  post out    @rcx 12

# HeroTransitionManager vf207 (+0x678), called by AirDodgeLocal vf33.
hook ad_b8 112cac0
  callers 12bfa10-12bfa8a
  pre regs
  post regs
