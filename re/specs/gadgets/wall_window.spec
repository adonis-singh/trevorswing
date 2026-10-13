# The webbed bot's wall window frame by frame (docs/log/claude-rangedtarget.md "Round twenty"): BehaviorBotReactGraph's update 0x4a84d0 (the window's countdown) and
# its reaction kind's update 0x4bfa40 (vf12 0x4a8e00: the pending reaction first, then the wall check 0x4b2810), next to the bot's WallHitTrajectoryCheck: the
# per-frame call 0x62d9a0, the default seed 0x62d5d0 it makes when no reaction seeded the frame, IssueCollision 0x62cb00, the result reader 0x62dbc0 and the query
# 0x62c030. For the order of these in a frame and the seed of every check of a window that finds no wall on its first. Record with gadgets/shot_target3.spec,
# shot_target2.spec and shot_target.spec (react_pick, react_exec, webbed_try, tracker_effect, the bot states' enters, hitreact_event).
# Cost: the two behavior hooks run once a frame per reacting bot, the component's per bot that has the component (made by a reaction's wall type).
hook react_graph_update 4a84d0
  max_calls_per_frame 8
  pre  regs
  pre  this   rcx 0x500
  pre  simdt  img+0xc10e6e8 8
  post this   @rcx 0x500
hook react_update 4bfa40
  max_calls_per_frame 8
  pre  regs
  pre  this   rcx 0x500
  post this   @rcx 0x500
hook traj_update 62d9a0
  max_calls_per_frame 8
  pre  regs
  pre  comp   rcx 0x748
  post comp   @rcx 0x748
hook traj_default 62d5d0
  max_calls_per_frame 8
  pre  regs
  pre  comp   rcx 0x748
  post comp   @rcx 0x748
hook traj_issue 62cb00
  max_calls_per_frame 8
  pre  regs
  pre  comp   rcx 0x748
hook traj_results 62dbc0
  max_calls_per_frame 8
  pre  regs
  pre  comp   rcx 0x748
  post comp   @rcx 0x748
hook traj_query 62c030
  max_calls_per_frame 8
  pre  regs
  pre  comp   rcx 0x748
  post regs
