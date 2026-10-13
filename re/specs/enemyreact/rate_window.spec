# The hero's AnimRateWindowController (port/anim/rate_window.cpp, docs/log/claude-audio-combat.md rounds six and seven): the move start's request and the
# controller before and after each update. With clip_clock.spec's ck_setrate (the rate set, with its return address: 0x3b70d3 the update, 0x3b6cce the second
# pass, the melee state's hold) and sam_solve (the hero clip's time) this replays the update frame by frame, where round six could only fit dev/clipclock-1.
# Record with clip_clock.spec and the minimal fight spec (state_enter, hero_update, sam_solve, nav_hero); never with the whole fight.spec.
# Plan (fight.py): fight:10,launch@0.9*4,wait:3,x@0.4*4,wait:3,launch@0.9*4,wait:3,airlaunch@0.9/0.45*4,wait:3,x@0.4*4,wait:3
# What it settles: a move without timing (the launcher) leaves the actor without the component (rw_update is not called again until the next request, and
# the next rw_request's controller starts with count 0, rate 1); the air moves' three sections; the request of each move against LockOnRequest's.
# 0x3b5da0(actor, request): the 0x108-byte request (the anim class, the count, eight sections of 0x20 bytes).
hook rw_request 3b5da0
  pre  regs
  pre  req    rdx 0x108
# 0x3b6e00(controller, dt (xmm1)): the component's 0x160 bytes (+0x4c the class, +0x50 the count, +0x54 the sections, +0x154 the rate, +0x158 hold).
hook rw_update 3b6e00
  pre  regs
  pre  ctl    rcx 0x160
  post ctl    @rcx 0x160
