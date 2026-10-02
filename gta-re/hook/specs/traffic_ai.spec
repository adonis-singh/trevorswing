# Vehicle AI update 0xdd2140(rcx vehicle, edx, xmm2 dt) from the vehicle ProcessControl 0xdbbf90 (owner engine-traffic;
# replay engine/tests/traffic_replay.cpp with the heap snapshot gta_traffic_session.py fetches). It runs the
# intelligence update 0xf68200 (vehicle +0xc10, vf 0x38: scanners, junctions, the task tree 0xcd46e0, which queues
# deferred work); the world's control pass 0xc50bf0 drains the queues later with 0xf7a350. The graph dumps follow
# pointers one hop from the vehicle and from its intelligence and two hops from the active task (intelligence
# +0x820: the task, +0x10 its driver, +0x20 the subtask, +0x108 the route node list), so the state that changes every
# frame is recorded per call; everything else comes from the snapshot. One deep graph from the vehicle filled its
# 200 pages one or two hops out in every traffic_3 call (tse_traffic_replay --touched + snap_paths.py). Intelligence
# +0x20/+0x28/+0x30/+0x2b0 are other vehicles; 0xf68200 writes [[+0x2b0]+0xc10]+0x768. Intelligence +0x7c8 task
# manager: active tree index +0x10, task pointers +0x20. dl = 1 is the full update (0xf68200 skips the scanners and
# task tree with 0); traffic_3 had dl = 1 in 284 of 2640 calls. The dumps after slices are the objects traffic_4's
# faulting calls read only from the snapshot (snap_paths.py --faulted), by pointer path: vehicle +0x960/+0x570
# (+0x150), +0x50 (+0x48), +0x30 (+0x10, +0x20), the driver [veh+0xca8] +0x20, intelligence +0x28/+0x8d0 (+0x20),
# and the objects behind 0x434a958, 0x435f238, 0x435f760, 0x2e97700 and 0x4816998.
hook veh_ai dd2140
  sample 131
  pre regs
  pre crt crt 0x40
  pre stack rsp 0x400
  graph veh rcx 0x2000 1 160
  graph intel [rcx+0xc10] 0x1000 1 100
  graph task [[rcx+0xc10]+0x820] 0x600 2 200
  pre near_intel [[[rcx+0xc10]+0x2b0]+0xc10] 0x1000
  pre timer img+0x2e97260 0x20
  pre slices img+0x44c14e0 0xc0
  pre v960 [[rcx+0x960]+0x150] 0x1000
  pre v570 [[rcx+0x570]+0x150] 0x1000
  pre v50 [[rcx+0x50]+0x48] 0x1000
  pre v30 [[rcx+0x30]+0x10] 0x1000
  pre v30_20 [[[rcx+0x30]+0x10]+0x20] 0x1000
  pre driver20 [[rcx+0xca8]+0x20] 0x1000
  pre intel28 [[[rcx+0xc10]+0x28]+0x20] 0x1000
  pre intel8d0 [[[rcx+0xc10]+0x8d0]+0x20] 0x1000
  pre g434a958 [img+0x434a958] 0x1000
  pre g435f238 [img+0x435f238] 0x1000
  pre g435f238_38 [[img+0x435f238]+0x38] 0x1000
  pre g435f238_8 [[img+0x435f238]+0x8] 0x1000
  pre g435f760 [img+0x435f760] 0x1000
  pre g435f760_28 [[img+0x435f760]+0x28] 0x1000
  pre g435f760_30 [[img+0x435f760]+0x30] 0x1000
  pre g2e97700 [img+0x2e97700] 0x1000
  pre g2e97700_50 [[img+0x2e97700]+0x50] 0x1000
  pre g4816998_28 [[img+0x4816998]+0x28] 0x1000
  post regs
  post veh @rcx 0x2000
  post intel [@rcx+0xc10] 0x1000
  post task [[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]] 0x600
  post sub [[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20] 0x1b0
  post sub2 [[[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20]+0x20] 0x110
  max_calls_per_frame 1

# Ped AI update 0x1b64bf0(rcx ped, dl, xmm2 dt), from CPed vf +0x1e8 0x1b654f0 (at 0x1b656bd) and from 0x1b80e70(ped,
# dl) (its tail jump 0x1b80f32 with dl = 1 or the time slice 0xd67680(ped), dt 0; 0x1b80e70's other branch, through
# 0xd67610, had no call in 10 min of traffic_16). It runs 0x1b80710(ped, 1) and the intelligence (ped +0x10a0) update
# 0xd65400(intelligence, dl, dt) -> 0xd66030, the task tree 0xcd46e0 on the task manager at intelligence +0x368.
# Only full updates (dl = 1): with dl = 0, 0xd66030 returns before the task tree (577 instructions, traffic_17).
# Only ambient peds: [ped+0x10a8] is the player info, 0 for every other ped (the player's tree is CTaskPlayerOnFoot).
# gta_traffic_session.py holds some calls (memory dumped at entry, as the population).
hook ped_ai 1b64bf0
  when dl+1*q[rcx+0x10a8] == 1
  sample 31
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x400
  post regs
  post ped @rcx 0x2000
  post intel [@rcx+0x10a0] 0x1000
  max_calls_per_frame 1

# Driving controls step 0xf79a50(rcx task, rdx queue item {task, vehicle, dt}) of CTaskVehicleGoToPointAutomobile
# (0x1cb), from the deferred drain 0xf7a350 -> 0xf798b0 (queue 0x4440828, on a job worker in the game): heading
# error, CalculateControls 0xfabbd0, HumaniseControls 0xfac350, which write vehicle +0x9dc steer, +0x9e4 throttle,
# +0x9e8 brake, +0x9ec handbrake (+0x9f0 its time). gta_traffic_session.py holds some calls.
hook veh_controls f79a50
  sample 7
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x400
  post regs
  post task @rcx 0x200
  post veh [@rdx+8] 0x2000
  post intel [[@rdx+8]+0xc10] 0x1000
  max_calls_per_frame 1
