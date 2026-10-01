# Vehicle physics for the engine's vehicle port (owner engine-vehicle, docs/re-gta/vehicles.md).
# 0xf27cf0 = wheel/body integrator job, run on physics worker threads; job (rcx, built at vehicle+0x14c0 by 0xddbbd0):
# +0 collider, +8 CVehicle, +0x10 output (vehicle+0x14b0, 16 bytes; counter at +0xb0), +0x18 slice dt.
# Player's vehicle only. Wheels: CVehicle +0xc30 array, +0xc38 count; wheel +0x120 handling, +0x128 vehicle.
hook veh_integrate f27cf0
  when [rcx+8] == [[[img+0x434a958]+8]+0xd10]
  pre regs
  pre job rcx 0x20
  pre veh [rcx+8] 0x1600
  pre veh_d0 [[rcx+8]+0xd0] 0x80
  pre minfo [[rcx+8]+0x20] 0x100
  pre inst [[rcx+8]+0x30] 0x100
  pre arch [[[rcx+8]+0x30]+0x10] 0x100
  pre col [rcx] 0x400
  pre wheels [[rcx+8]+0xc30] 0x50
  pre w0 [[[rcx+8]+0xc30]] 0x300
  pre w1 [[[rcx+8]+0xc30]+8] 0x300
  pre w2 [[[rcx+8]+0xc30]+0x10] 0x300
  pre w3 [[[rcx+8]+0xc30]+0x18] 0x300
  pre w0_180 [[[[rcx+8]+0xc30]]+0x180] 0x100
  pre handling [[rcx+8]+0x960] 0x170
  pre subs [[[rcx+8]+0x960]+0x158] 0x20
  pre sub0 [[[[rcx+8]+0x960]+0x158]] 0x100
  pre sub1 [[[[rcx+8]+0x960]+0x158]+8] 0x100
  pre sub2 [[[[rcx+8]+0x960]+0x158]+0x10] 0x100
  pre g_28cae00 img+0x28cae00 0x40
  pre g_2e97260 img+0x2e97260 0x20
  pre g_4356800 img+0x4356800 0x20
  pre g_43dfb20 img+0x43dfb20 0x20
  pre g_44556b0 img+0x44556b0 0x10
  pre g_4469700 img+0x4469700 0x40
  pre g_4714900 img+0x4714900 0x200
  pre g_471d920 img+0x471d920 8
  pre g_481dc00 img+0x481dc00 0x400
  post out [@rcx+0x10] 0x10
  post col [@rcx] 0x400
  post veh [@rcx+8] 0x1600
  post w0 [[[@rcx+8]+0xc30]] 0x300
  post w1 [[[@rcx+8]+0xc30]+8] 0x300
  post w2 [[[@rcx+8]+0xc30]+0x10] 0x300
  post w3 [[[@rcx+8]+0xc30]+0x18] 0x300
  max_calls_per_frame 8

# 0xdb8a00 = CAutomobile::ProcessPhysics(vehicle rcx, dt xmm1, canPostpone r8b, timeslice r9d), per physics slice
# before the simulator update (forces, steering, transmission, suspension inputs). The graph dump holds the pages
# reachable from the vehicle (driver ped, tasks, collider, handling, ...); tse_dump_replay lists what is still missing.
hook veh_physics db8a00
  when rcx == [[[img+0x434a958]+8]+0xd10]
  pre regs
  graph reach rcx 0x2000 3 1500
  pre veh rcx 0x2000
  pre inst [rcx+0x30] 0x100
  pre arch [[rcx+0x30]+0x10] 0x100
  pre wheels [rcx+0xc30] 0x50
  pre w0 [[rcx+0xc30]] 0x300
  pre w1 [[rcx+0xc30]+8] 0x300
  pre w2 [[rcx+0xc30]+0x10] 0x300
  pre w3 [[rcx+0xc30]+0x18] 0x300
  pre handling [rcx+0x960] 0x170
  pre subs [[rcx+0x960]+0x158] 0x20
  pre sub0 [[[rcx+0x960]+0x158]] 0x100
  pre sub1 [[[rcx+0x960]+0x158]+8] 0x100
  pre sub2 [[[rcx+0x960]+0x158]+0x10] 0x100
  post veh [@rcx] 0x2000
  post w0 [[@rcx+0xc30]] 0x300
  post w1 [[@rcx+0xc30]+8] 0x300
  post w2 [[@rcx+0xc30]+0x10] 0x300
  post w3 [[@rcx+0xc30]+0x18] 0x300
  max_calls_per_frame 1
  sample 4
