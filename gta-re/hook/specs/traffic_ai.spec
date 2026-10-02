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

# Ped AI update 0xd67610(rcx intelligence, dl) from the ped's 0x1b80e70 (ped, dl; intelligence = ped +0x10a0): with
# dl = 1 or when 0xd67680(ped) asks, the task update 0xd66030(intelligence, dl, xmm2 = the dt accumulated at
# intelligence +0x360, then cleared) runs the task tree 0xcd46e0 on the task manager at intelligence +0x368;
# intelligence +0x358 is the ped. gta_traffic_session.py holds some calls (memory dumped at entry, as the population).
hook ped_ai d67610
  sample 31
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x400
  post regs
  post intel @rcx 0x1000
  post ped [@rcx+0x358] 0x2000
  max_calls_per_frame 1
