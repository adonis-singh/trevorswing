# What a web hit does to the enemy, the part dev/webshot-3 did not record (docs/re/web-shooter.md, "Round five"). Record with shot_target.spec + shot.spec; take: harness/fight.py with
# "rb*3,wait:1.5" x3 (plain taps: three fill a hunter's web) and TWO charged shots that really fire (the "rbhold" steps of webshot-3 produced no shot: hold RB past the 0.5 s charge delay, release near
# a hunter standing about 2 m from a wall). Wanted: the enemy's own state enters (webshot-3 recorded the hero's only: state_enter 0x3673ab0 is the hero's machine), the damage event's template fields,
# the react graph's run on the event and what it queued, the wall stick's request and the web effect's creation.
# The bot states take their requests through StaticStateMachine::SetState (the class info and the params) and enter through their OnEnter: the web related ones are hooked by name.
hook cd_set 3425e70
  max_calls_per_frame 32
  pre  regs
  pre  event  rcx 0x40
  pre  value  r8 0x20
hook hr_kind be08d0
  max_calls_per_frame 16
  pre  regs
  pre  event  rcx 0x400
  post regs
hook react_event 4c8330
  max_calls_per_frame 8
  pre  regs
  pre  event  rdx 0x400
  post regs
hook react_run 4c8df0
  max_calls_per_frame 8
  pre  regs
  pre  event  r9 0x400
  post regs
  post out    @rdx 0x300
hook react_exec 4a9080
  max_calls_per_frame 8
  pre  regs
  pre  this   rcx 0x400
  pre  result rdx 0x300
  post regs
hook webbed_try 4b2810
  max_calls_per_frame 8
  pre  regs
  pre  this   rcx 0x500
  post regs
hook wallstuck_request 4bd5f0
  max_calls_per_frame 8
  pre  regs
  pre  this   rcx 0x500
  pre  req    rdx 0x100
  post regs
hook tracker_effect 16e6510
  max_calls_per_frame 8
  pre  regs
  pre  self   rcx 0x500
  post regs
  post self   @rcx 0x500
  post effect rax 0x100
hook effect_enter 16c62c0
  max_calls_per_frame 8
  pre  regs
  pre  self   rcx 0x300
  post self   @rcx 0x300
hook shell_create 16e7120
  max_calls_per_frame 8
  pre  regs
  pre  tag    rdx 0x20
hook bot_setstate 3675f10
  max_calls_per_frame 16
  pre  regs
  pre  ci     rdx 0x10
  pre  p      r8 0x100
  pre  owner  [rcx+0x10] 0x100
hook bot_hitreact_enter 843cf0
  pre  regs
  pre  vt     rcx 0x8
  pre  st     rcx 0xf8
hook bot_syncedreact_enter 888980
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
hook bot_knockup_enter 8484f0
  pre  vt     rcx 0x8
hook bot_wallflop_enter 892850
  pre  vt     rcx 0x8
hook bot_stunned_enter 87a060
  pre  vt     rcx 0x8
hook bot_flung_enter 8341b0
  pre  vt     rcx 0x8
hook bot_ragdoll_enter 868d50
  pre  vt     rcx 0x8
hook wallstuck_update 897b80
  max_calls_per_frame 4
  pre  regs
  pre  self   rcx 0x300
