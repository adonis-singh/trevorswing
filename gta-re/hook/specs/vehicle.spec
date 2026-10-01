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
# .data pages 0xdb8a00 reads (veh-drive-3 snapshot), per call
  pre d2889000 img+0x2889000 0x1000
  pre d28c6000 img+0x28c6000 0x1000
  pre d28c9000 img+0x28c9000 0x1000
  pre d28d4000 img+0x28d4000 0x1000
  pre d29a9000 img+0x29a9000 0x1000
  pre d29aa000 img+0x29aa000 0x1000
  pre d29cb000 img+0x29cb000 0x1000
  pre d2b03000 img+0x2b03000 0x1000
  pre d2e1d000 img+0x2e1d000 0x1000
  pre d2e70000 img+0x2e70000 0x1000
  pre d2e7c000 img+0x2e7c000 0x1000
  pre d2e7d000 img+0x2e7d000 0x1000
  pre d2e7e000 img+0x2e7e000 0x1000
  pre d2e7f000 img+0x2e7f000 0x1000
  pre d2e88000 img+0x2e88000 0x1000
  pre d2e97000 img+0x2e97000 0x1000
  pre d2ed3000 img+0x2ed3000 0x1000
  pre d2fa6000 img+0x2fa6000 0x1000
  pre d2fa8000 img+0x2fa8000 0x1000
  pre d3dd6000 img+0x3dd6000 0x1000
  pre d3dfc000 img+0x3dfc000 0x1000
  pre d3e0a000 img+0x3e0a000 0x1000
  pre d3e31000 img+0x3e31000 0x1000
  pre d3ed6000 img+0x3ed6000 0x1000
  pre d3ed8000 img+0x3ed8000 0x1000
  pre d3ed9000 img+0x3ed9000 0x1000
  pre d434a000 img+0x434a000 0x1000
  pre d4350000 img+0x4350000 0x1000
  pre d4355000 img+0x4355000 0x1000
  pre d43df000 img+0x43df000 0x1000
  pre d444b000 img+0x444b000 0x1000
  pre d444c000 img+0x444c000 0x1000
  pre d444d000 img+0x444d000 0x1000
  pre d444e000 img+0x444e000 0x1000
  pre d4455000 img+0x4455000 0x1000
  pre d4456000 img+0x4456000 0x1000
  pre d4457000 img+0x4457000 0x1000
  pre d4468000 img+0x4468000 0x1000
  pre d4469000 img+0x4469000 0x1000
  pre d4712000 img+0x4712000 0x1000
  pre d4713000 img+0x4713000 0x1000
  pre d4714000 img+0x4714000 0x1000
  pre d47a2000 img+0x47a2000 0x1000
  pre d481d000 img+0x481d000 0x1000
  pre d4ef0000 img+0x4ef0000 0x1000
  post veh @rcx 0x2000
  post w0 [[@rcx+0xc30]] 0x300
  post w1 [[@rcx+0xc30]+8] 0x300
  post w2 [[@rcx+0xc30]+0x10] 0x300
  post w3 [[@rcx+0xc30]+0x18] 0x300
  max_calls_per_frame 1
  sample 4

# Suspension probe per wheel, from 0xddcb90: prepare 0xddd050(wheel, edx), then consume the async shape-test results
# 0xddd700(wheel, results, collider, vehicle matrix copy, 5*dt on the stack).
hook veh_probe_prep ddd050
  when [rcx+0x128] == [[[img+0x434a958]+8]+0xd10]
  max_calls_per_frame 8
  pre regs
  pre wheel rcx 0x300
  post wheel @rcx 0x300

hook veh_probe ddd700
  when [rcx+0x128] == [[[img+0x434a958]+8]+0xd10]
  max_calls_per_frame 8
  pre regs
  pre wheel rcx 0x300
  pre res rdx 0x800
  pre col r8 0x300
  pre mat r9 0x40
  pre arg5 rsp+0x28 8
  pre veh [rcx+0x128] 0x2000
  post wheel @rcx 0x300

# Wheel contact from the simulator's collision step: 0x103e9d0 -> 0xdc2340 -> per wheel 0xea58a0(wheel, rdx = caller
# frame +0xa0 (0x40), r8 = frame +0x190, r9 = frame +0x40 (0x60)); writes wheel +0x160 at 0xea5c2c.
hook veh_contact ea58a0
  when [rcx+0x128] == [[[img+0x434a958]+8]+0xd10]
  max_calls_per_frame 8
  pre regs
  graph creach r8 0x400 2 300
  pre wheel rcx 0x300
  pre a rdx 0x40
  pre b r8 0x400
  pre c r9 0x60
  pre veh [rcx+0x128] 0x2000
  post wheel @rcx 0x300
  post a @rdx 0x40
  post b @r8 0x400
  post c @r9 0x60
