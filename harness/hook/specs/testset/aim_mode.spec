# Aim mode (docs/re/abilities/slingshot.md "Aim mode", claude-aim): HeroAimManagerLocal's update 0x104c100 with
# the manager words it reads and writes, its globals and components, and its callees' answers (callers limited to
# the update and its helpers 0x10471a0, 0x1047340, 0x104b180, 0x1047450 / 0x1047780); TM +0x298 0x110f3c0 from
# every caller with the bits it tests; HeroStateAimModeIdle's processor / driver overrides with the callees vf21
# reaches. HeroAbilityLock's queries are ability_lock.spec's (all callers). Replay: tests/aim/aim_mode_replay.cpp.
hook aimm_upd 104c100
  pre  regs
  pre  type    rcx+0x68 4
  pre  cut     rcx+0xb9e0 1
  pre  handles rcx+0xba74 12
  pre  words   rcx+0xc988 0x64
  pre  s54     rcx+0xca5c 1
  pre  lockon  rcx+0xca74 4
  pre  dt      img+0xc10e700 8
  pre  control img+0x99e7514 4
  pre  g50cf8  img+0xbb50cf8 1
  pre  gbae    img+0xbae9018 4
  pre  cfg     [[[[rcx+0x48]+0x80]+0x48]+0x900] 0x1e0
  pre  thr     [[rcx+0x48]+0x328]+0xf0 8
  pre  b8      [[rcx+0x48]+0xb8]+0x7f0 4
  pre  macro   [[rcx+0x48]+0xa8]+0x4c 4
  pre  perch   [[rcx+0x48]+0x248]+0xf9c 1
  post type    @rcx+0x68 4
  post handles @rcx+0xba74 12
  post words   @rcx+0xc988 0x64
  post s54     @rcx+0xca5c 1
hook aimm_setting 3603cd0
  callers 104c100-104cad6
  pre  id      rdx 4
  post regs
hook aimm_selector 1069280
  callers 104c100-104cad6 10471a0-1047240
  post regs
hook aimm_held 3362cc0
  callers 104c100-104cad6 1047340-104744d
  pre  regs
  post regs
hook aimm_free 34711b0
  callers 104c100-104cad6 1047340-104744d
  pre  regs
  post regs
hook aimm_camactive 105e270
  callers 104c100-104cad6
  post regs
hook aimm_camidle 105e100
  callers 104c100-104cad6
  post regs
hook aimm_binding 29e1050
  callers 104c100-104cad6
  pre  action  rdx+0x14 4
  post regs
hook aimm_above 29df9b0
  callers 104c100-104cad6
  pre  regs
  pre  thr     r8 4
  post regs
hook aimm_pressed 29df5b0
  callers 104c100-104cad6
  post regs
hook aimm_band 29de910
  callers 104c100-104cad6
  post regs
hook aimm_53 1138610
  callers 104c100-104cad6
  post regs
hook aimm_action 115bac0
  callers 104c100-104cad6 10471a0-1047240 110f3c0-110f4de
  post regs
  post f624    rax+0x624 1
hook aimm_button 1056720
  callers 104c100-104cad6
  pre  regs
  post regs
hook aimm_consume 1056b90
  callers 104c100-104cad6
  pre  regs
hook aimm_resolve 29bd7b0
  callers 104c100-104cad6 104b180-104b2fa
  pre  regs
  post regs
  post quiet   rax+0x48 1
hook aimm_event 2a3eea0
  callers 104c100-104cad6 104b180-104b2fa
  pre  regs
hook aimm_scale 2db0190
  callers 104b180-104b2fa
  pre  regs
hook aimm_cut 105bf70
  callers 104c100-104cad6
  pre  regs
hook aimm_target fc6450
  callers 104c100-104cad6
  pre  regs
hook aimm_tm298 110f3c0
  pre  regs
  pre  ret     rsp 8
  pre  tm84    rcx+0x84 1
  pre  tm7c4   rcx+0x7c4 4
  pre  tm7d4   rcx+0x7d4 4
  pre  tm800   rcx+0x800 2
  pre  aim     [[rcx+0x658]+0x128]+0x68 4
  pre  state   img+0xb223c48 8
  pre  statevt [img+0xb223c48] 8
  pre  typeid  img+0xb24edbc 4
  post regs
hook aimm_penter 1356ed0
  pre  regs
  pre  data    rdx 0x40
  pre  frame   img+0xc10e708 4
  pre  combat  [[rcx+0xf0]+0xd0]+0x87c 0x10
  post combat  [[@rcx+0xf0]+0xd0]+0x87c 0x10
hook aimm_pexit 1356f10
  pre  regs
  pre  frame   img+0xc10e708 4
  pre  combat  [[rcx+0xf0]+0xd0]+0x87c 0x10
  post combat  [[@rcx+0xf0]+0xd0]+0x87c 0x10
hook aimm_panim 1356fd0
  pre  regs
  pre  anim    rcx+0x144 4
  post regs
hook aimm_prate 28ce590
  callers 13570e0-13571c8 1356f10-1356fc1
  pre  regs
hook aimm_denter 13572f0
  pre  regs
  pre  data    rdx 0x40
  pre  drv     rcx 0x188
  pre  combat  [[rcx+0x128]+0xd0]+0x1c 4
  post drv     @rcx 0x188
hook aimm_dvf21 1357640
  pre  regs
  pre  aim     [[rcx+0x128]+0x128]+0x68 4
  pre  stance  [[rcx+0x128]+0x2a8]+0x50 4
  post regs
hook aimm_weapon 115e000
  callers 1357600-1357633 1357640-13577b8
  post regs
hook aimm_drun 1103340
  callers 1357640-13577b8
  pre  regs
  pre  args    rsp+0x28 0x38
  post regs
hook aimm_didle 1103080
  callers 1357640-13577b8
  pre  regs
  pre  args    rsp+0x28 0x48
  post regs
hook aimm_dtime 3673d70
  callers 1357640-13577b8
  post regs
hook aimm_dhas 28cd810
  callers 1357640-13577b8
  pre  regs
  post regs
