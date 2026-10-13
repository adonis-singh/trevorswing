# The web-to-wall's decision with cheap hooks only (round eleven of claude-rangedtarget): which kind the wall trajectory check (WallHitTrajectoryCheck, the "finder")
# gives a stick and what its probe blocks held, the request, the wall state's entry and placement.
# Cost, from dev/webshot-4 / 5 (60 fps with these and many more hooks): webbed_try and wallstuck_request ran once per stick in 3,800 frames, wallstuck_enter once per
# stick, wallstuck_update once a frame per stuck bot, bot_setstate about three times a frame. Not measured: walltype_setup (once per reaction that has a wall type),
# finder_feature (once per query that finds a feature) and finder_query, whose second caller 0x58f1d0 is not read: if the frame rate falls, drop finder_query first
# (finder_feature alone has the blocks at the stick).
hook webbed_try 4b2810
  max_calls_per_frame 4
  pre  regs
  pre  this   rcx 0x500
  post regs
hook walltype_setup 4aecf0
  max_calls_per_frame 4
  pre  regs
  pre  type   r8 0x40
  post regs
  post this   @rcx 0x500
hook finder_query 62c030
  max_calls_per_frame 4
  pre  regs
  pre  finder rcx 0x780
  post regs
hook finder_feature 62b210
  max_calls_per_frame 4
  pre  regs
  pre  finder rcx 0x780
  pre  block  rdx 0x50
hook wallstuck_request 4bd5f0
  max_calls_per_frame 4
  pre  regs
  pre  this   rcx 0x500
  pre  req    rdx 0x100
  post regs
hook wallstuck_enter 896610
  pre  regs
  pre  self rcx 0x300
  pre  request rdx 0x100
  post regs
  post self @rcx 0x300
hook wallstuck_update 897b80
  max_calls_per_frame 4
  pre  regs
  pre  self   rcx 0x300
hook bot_setstate 3675f10
  max_calls_per_frame 16
  pre  regs
  pre  ci     rdx 0x10
