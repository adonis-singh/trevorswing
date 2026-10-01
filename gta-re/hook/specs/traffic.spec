# Ambient traffic (owner engine-traffic; docs/re-gta/traffic.md, translation engine/src/traffic/lifted/*.inc, replay
# engine/tests/cruise_replay.cpp). CTaskVehicleCruiseNew (vtable 0x2648950): rcx task, task +0x10 vehicle, vehicle
# +0xc10 intelligence, task +0x20 subtask 0x1cc (+0x20 its 0x1cb), task +0x108 route search. Image globals: every
# range the translation maps (gd<rva> in engine/include/tse/traffic.h); the region table CPathFind +0x1640 is read
# for which regions are loaded (the replay uses paths.tsc's region data).
# state 2 (cruise) OnUpdate
hook cruise_s2 f881d0
  when [rcx] == img+0x2648950
  sample 64
  pre regs
  graph reach rcx 0x600 4 500
  pre task rcx 0x600
  pre veh [rcx+0x10] 0x2000
  pre intel [[rcx+0x10]+0xc10] 0xc00
  pre sub [rcx+0x20] 0x1b0
  pre search [rcx+0x108] 0x160
  pre regions img+0x4428450 0x2000
  pre g4426e10 img+0x4426e10 0xa9e0
  pre g43e18e0 img+0x43e18e0 0x44800
  pre g43dfe90 img+0x43dfe90 0x10
  pre g43e10b0 img+0x43e10b0 0x10
  pre g2a7dd30 img+0x2a7dd30 0x10
  pre g481dc00 img+0x481dc00 0x400
  pre g2e97260 img+0x2e97260 0x300
  pre g47b4130 img+0x47b4130 0x80
  pre g44c14e0 img+0x44c14e0 0xc0
  pre g29cb210 img+0x29cb210 0x10
  pre g2e1db70 img+0x2e1db70 0x10
  pre g3e31ac0 img+0x3e31ac0 0x10
  pre g4a18170 img+0x4a18170 0xc0
  pre g44357c0 img+0x44357c0 0x1ba0
  pre g44c1fc0 img+0x44c1fc0 0x10
  pre g47a0690 img+0x47a0690 0x10
  pre g471d3d0 img+0x471d3d0 0x10
  pre g47ac740 img+0x47ac740 0x10
  pre g435f760 img+0x435f760 0x10
  pre g512292c img+0x512292c 0x10
  pre g29250c0 img+0x29250c0 0x10
  pre g42f3950 img+0x42f3950 0x10
  pre g42e40a0 img+0x42e40a0 0x10
  pre g43de120 img+0x43de120 0x10
  pre g435f240 img+0x435f240 0x10
  pre g4449d10 img+0x4449d10 0x70
  pre g47125b0 img+0x47125b0 0x2e0
  pre g4437470 img+0x4437470 0x10
  pre g47169e0 img+0x47169e0 0x20
  pre g472daa0 img+0x472daa0 0x10
  pre g28d2d60 img+0x28d2d60 0x10
  pre g434a950 img+0x434a950 0x10
  pre g43ddb00 img+0x43ddb00 0x10
  pre g43ddf10 img+0x43ddf10 0x10
  graph p471d3d0 img+0x471d3d0 0x10 1 16
  graph p435f760 img+0x435f760 0x10 1 16
  graph p435f240 img+0x435f240 0x10 1 16
  graph p434a950 img+0x434a950 0x10 1 16
  graph p47169e0 img+0x47169e0 0x20 1 16
  graph p4a18170 img+0x4a18170 0xc0 1 16
  graph p43dfe90 img+0x43dfe90 0x10 1 16
  graph p47ac740 img+0x47ac740 0x10 1 16
  graph p3e31ac0 img+0x3e31ac0 0x10 1 16
  graph p43e10b0 img+0x43e10b0 0x10 1 16
  graph p2a7dd30 img+0x2a7dd30 0x10 1 16
  post regs
  post task @rcx 0x600
  post veh [@rcx+0x10] 0x2000
  post intel [[@rcx+0x10]+0xc10] 0xc00
  post sub [@rcx+0x20] 0x1b0
  post sub2 [[@rcx+0x20]+0x20] 0x110
  post search [@rcx+0x108] 0x160
  post g286ad30 img+0x286ad30 8
  post g47b4130 img+0x47b4130 0x80
  max_calls_per_frame 1

# state 2 OnEnter
hook cruise_s2e f87fb0
  when [rcx] == img+0x2648950
  sample 1
  pre regs
  graph reach rcx 0x600 4 500
  pre task rcx 0x600
  pre veh [rcx+0x10] 0x2000
  pre intel [[rcx+0x10]+0xc10] 0xc00
  pre sub [rcx+0x20] 0x1b0
  pre search [rcx+0x108] 0x160
  pre regions img+0x4428450 0x2000
  pre g4426e10 img+0x4426e10 0xa9e0
  pre g43e18e0 img+0x43e18e0 0x44800
  pre g43dfe90 img+0x43dfe90 0x10
  pre g43e10b0 img+0x43e10b0 0x10
  pre g2a7dd30 img+0x2a7dd30 0x10
  pre g481dc00 img+0x481dc00 0x400
  pre g2e97260 img+0x2e97260 0x300
  pre g47b4130 img+0x47b4130 0x80
  pre g44c14e0 img+0x44c14e0 0xc0
  pre g29cb210 img+0x29cb210 0x10
  pre g2e1db70 img+0x2e1db70 0x10
  pre g3e31ac0 img+0x3e31ac0 0x10
  pre g4a18170 img+0x4a18170 0xc0
  pre g44357c0 img+0x44357c0 0x1ba0
  pre g44c1fc0 img+0x44c1fc0 0x10
  pre g47a0690 img+0x47a0690 0x10
  pre g471d3d0 img+0x471d3d0 0x10
  pre g47ac740 img+0x47ac740 0x10
  pre g435f760 img+0x435f760 0x10
  pre g512292c img+0x512292c 0x10
  pre g29250c0 img+0x29250c0 0x10
  pre g42f3950 img+0x42f3950 0x10
  pre g42e40a0 img+0x42e40a0 0x10
  pre g43de120 img+0x43de120 0x10
  pre g435f240 img+0x435f240 0x10
  pre g4449d10 img+0x4449d10 0x70
  pre g47125b0 img+0x47125b0 0x2e0
  pre g4437470 img+0x4437470 0x10
  pre g47169e0 img+0x47169e0 0x20
  pre g472daa0 img+0x472daa0 0x10
  pre g28d2d60 img+0x28d2d60 0x10
  pre g434a950 img+0x434a950 0x10
  pre g43ddb00 img+0x43ddb00 0x10
  pre g43ddf10 img+0x43ddf10 0x10
  graph p471d3d0 img+0x471d3d0 0x10 1 16
  graph p435f760 img+0x435f760 0x10 1 16
  graph p435f240 img+0x435f240 0x10 1 16
  graph p434a950 img+0x434a950 0x10 1 16
  graph p47169e0 img+0x47169e0 0x20 1 16
  graph p4a18170 img+0x4a18170 0xc0 1 16
  graph p43dfe90 img+0x43dfe90 0x10 1 16
  graph p47ac740 img+0x47ac740 0x10 1 16
  graph p3e31ac0 img+0x3e31ac0 0x10 1 16
  graph p43e10b0 img+0x43e10b0 0x10 1 16
  graph p2a7dd30 img+0x2a7dd30 0x10 1 16
  post regs
  post task @rcx 0x600
  post veh [@rcx+0x10] 0x2000
  post intel [[@rcx+0x10]+0xc10] 0xc00
  post sub [@rcx+0x20] 0x1b0
  post sub2 [[@rcx+0x20]+0x20] 0x110
  post search [@rcx+0x108] 0x160
  post g286ad30 img+0x286ad30 8
  post g47b4130 img+0x47b4130 0x80
  max_calls_per_frame 2

# state 0 (route search) OnUpdate
hook cruise_s0 f87c30
  when [rcx] == img+0x2648950
  sample 2
  pre regs
  graph reach rcx 0x600 4 500
  pre task rcx 0x600
  pre veh [rcx+0x10] 0x2000
  pre intel [[rcx+0x10]+0xc10] 0xc00
  pre sub [rcx+0x20] 0x1b0
  pre search [rcx+0x108] 0x160
  pre regions img+0x4428450 0x2000
  pre g4426e10 img+0x4426e10 0xa9e0
  pre g43e18e0 img+0x43e18e0 0x44800
  pre g43dfe90 img+0x43dfe90 0x10
  pre g43e10b0 img+0x43e10b0 0x10
  pre g2a7dd30 img+0x2a7dd30 0x10
  pre g481dc00 img+0x481dc00 0x400
  pre g2e97260 img+0x2e97260 0x300
  pre g47b4130 img+0x47b4130 0x80
  pre g44c14e0 img+0x44c14e0 0xc0
  pre g29cb210 img+0x29cb210 0x10
  pre g2e1db70 img+0x2e1db70 0x10
  pre g3e31ac0 img+0x3e31ac0 0x10
  pre g4a18170 img+0x4a18170 0xc0
  pre g44357c0 img+0x44357c0 0x1ba0
  pre g44c1fc0 img+0x44c1fc0 0x10
  pre g47a0690 img+0x47a0690 0x10
  pre g471d3d0 img+0x471d3d0 0x10
  pre g47ac740 img+0x47ac740 0x10
  pre g435f760 img+0x435f760 0x10
  pre g512292c img+0x512292c 0x10
  pre g29250c0 img+0x29250c0 0x10
  pre g42f3950 img+0x42f3950 0x10
  pre g42e40a0 img+0x42e40a0 0x10
  pre g43de120 img+0x43de120 0x10
  pre g435f240 img+0x435f240 0x10
  pre g4449d10 img+0x4449d10 0x70
  pre g47125b0 img+0x47125b0 0x2e0
  pre g4437470 img+0x4437470 0x10
  pre g47169e0 img+0x47169e0 0x20
  pre g472daa0 img+0x472daa0 0x10
  pre g28d2d60 img+0x28d2d60 0x10
  pre g434a950 img+0x434a950 0x10
  pre g43ddb00 img+0x43ddb00 0x10
  pre g43ddf10 img+0x43ddf10 0x10
  graph p471d3d0 img+0x471d3d0 0x10 1 16
  graph p435f760 img+0x435f760 0x10 1 16
  graph p435f240 img+0x435f240 0x10 1 16
  graph p434a950 img+0x434a950 0x10 1 16
  graph p47169e0 img+0x47169e0 0x20 1 16
  graph p4a18170 img+0x4a18170 0xc0 1 16
  graph p43dfe90 img+0x43dfe90 0x10 1 16
  graph p47ac740 img+0x47ac740 0x10 1 16
  graph p3e31ac0 img+0x3e31ac0 0x10 1 16
  graph p43e10b0 img+0x43e10b0 0x10 1 16
  graph p2a7dd30 img+0x2a7dd30 0x10 1 16
  post regs
  post task @rcx 0x600
  post veh [@rcx+0x10] 0x2000
  post intel [[@rcx+0x10]+0xc10] 0xc00
  post sub [@rcx+0x20] 0x1b0
  post sub2 [[@rcx+0x20]+0x20] 0x110
  post search [@rcx+0x108] 0x160
  post g286ad30 img+0x286ad30 8
  post g47b4130 img+0x47b4130 0x80
  max_calls_per_frame 1

# state 0 OnEnter
hook cruise_s0e f87830
  when [rcx] == img+0x2648950
  sample 1
  pre regs
  graph reach rcx 0x600 4 500
  pre task rcx 0x600
  pre veh [rcx+0x10] 0x2000
  pre intel [[rcx+0x10]+0xc10] 0xc00
  pre sub [rcx+0x20] 0x1b0
  pre search [rcx+0x108] 0x160
  pre regions img+0x4428450 0x2000
  pre g4426e10 img+0x4426e10 0xa9e0
  pre g43e18e0 img+0x43e18e0 0x44800
  pre g43dfe90 img+0x43dfe90 0x10
  pre g43e10b0 img+0x43e10b0 0x10
  pre g2a7dd30 img+0x2a7dd30 0x10
  pre g481dc00 img+0x481dc00 0x400
  pre g2e97260 img+0x2e97260 0x300
  pre g47b4130 img+0x47b4130 0x80
  pre g44c14e0 img+0x44c14e0 0xc0
  pre g29cb210 img+0x29cb210 0x10
  pre g2e1db70 img+0x2e1db70 0x10
  pre g3e31ac0 img+0x3e31ac0 0x10
  pre g4a18170 img+0x4a18170 0xc0
  pre g44357c0 img+0x44357c0 0x1ba0
  pre g44c1fc0 img+0x44c1fc0 0x10
  pre g47a0690 img+0x47a0690 0x10
  pre g471d3d0 img+0x471d3d0 0x10
  pre g47ac740 img+0x47ac740 0x10
  pre g435f760 img+0x435f760 0x10
  pre g512292c img+0x512292c 0x10
  pre g29250c0 img+0x29250c0 0x10
  pre g42f3950 img+0x42f3950 0x10
  pre g42e40a0 img+0x42e40a0 0x10
  pre g43de120 img+0x43de120 0x10
  pre g435f240 img+0x435f240 0x10
  pre g4449d10 img+0x4449d10 0x70
  pre g47125b0 img+0x47125b0 0x2e0
  pre g4437470 img+0x4437470 0x10
  pre g47169e0 img+0x47169e0 0x20
  pre g472daa0 img+0x472daa0 0x10
  pre g28d2d60 img+0x28d2d60 0x10
  pre g434a950 img+0x434a950 0x10
  pre g43ddb00 img+0x43ddb00 0x10
  pre g43ddf10 img+0x43ddf10 0x10
  graph p471d3d0 img+0x471d3d0 0x10 1 16
  graph p435f760 img+0x435f760 0x10 1 16
  graph p435f240 img+0x435f240 0x10 1 16
  graph p434a950 img+0x434a950 0x10 1 16
  graph p47169e0 img+0x47169e0 0x20 1 16
  graph p4a18170 img+0x4a18170 0xc0 1 16
  graph p43dfe90 img+0x43dfe90 0x10 1 16
  graph p47ac740 img+0x47ac740 0x10 1 16
  graph p3e31ac0 img+0x3e31ac0 0x10 1 16
  graph p43e10b0 img+0x43e10b0 0x10 1 16
  graph p2a7dd30 img+0x2a7dd30 0x10 1 16
  post regs
  post task @rcx 0x600
  post veh [@rcx+0x10] 0x2000
  post intel [[@rcx+0x10]+0xc10] 0xc00
  post sub [@rcx+0x20] 0x1b0
  post sub2 [[@rcx+0x20]+0x20] 0x110
  post search [@rcx+0x108] 0x160
  post g286ad30 img+0x286ad30 8
  post g47b4130 img+0x47b4130 0x80
  max_calls_per_frame 2

# Calls the translation leaves to the host, answered in the replay from these records (same thread, inside the
# recorded task call). Camera frame 0xd6ba20(rcx frame, edx mode) and sphere visibility 0x160e10(rcx pos, xmm1
# radius) from the wander 0x161a390.
hook camera_frame d6ba20
  callers 161a700-161a720
  pre regs
  post frame @rcx 0x100
hook sphere_visible 160e10
  callers 161aa00-161aa20
  pre regs
  post regs
# Navmesh: loaded test 0x11320b0(rcx pos, dl), probe start 0x16195e0(rcx probe, ...), poll 0x1619530(rcx probe,
# rdx status, r8, r9 out), cancel 0x1618860(rcx probe).
hook navmesh_loaded 11320b0
  callers f87d60-f87e50 f8a770-f8ab20
  pre regs
  post regs
hook probe_start 16195e0
  callers f8ab80-f8ab90
  pre regs
  post regs
  post probe @rcx 0x10
hook probe_poll 1619530
  callers f8a9a0-f8a9b0
  pre regs
  post regs
  post probe @rcx 0x10
  post status @rdx 4
  post o1 @r8 0x10
  post o2 @r9 0x10
hook probe_cancel 1618860
  callers f8a850-f8a860
  pre regs
  post probe @rcx 0x10
# Allocations: task pool 0x1392b0 (state 2 OnEnter's subtask), aligned 0x15a7c0 (route search object).
hook task_alloc 1392b0
  callers f880a0-f880b0
  pre regs
  post regs
hook aligned_alloc 15a7c0
  callers f87b00-f87b10 f8c690-f8c6a0
  pre regs
  post regs
# Who updates the vehicle task tree: aiTask update 0xcd5240(rcx tree, rdx task, xmm2 dt) for cruise tasks and the
# cruise UpdateFSM 0xf87540 (vf 0xa0; rcx task, edx state, r8d event), with the stack top for return addresses.
hook task_update cd5240
  when [rdx] == img+0x2648950
  sample 256
  pre regs
  pre stack rsp 0x200
  pre tree rcx 0x80
  max_calls_per_frame 1
hook cruise_fsm f87540
  when [rcx] == img+0x2648950
  sample 512
  pre regs
  pre stack rsp 0x200
  max_calls_per_frame 1
