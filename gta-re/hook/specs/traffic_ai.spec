# Vehicle AI update 0xdd2140(rcx vehicle, edx, xmm2 dt) from the vehicle ProcessControl 0xdbbf90 (owner engine-traffic;
# replay engine/tests/vehai_replay.cpp with the heap snapshot gta_traffic_session.py fetches). It runs the
# intelligence update 0xf68200 (vehicle +0xc10, vf 0x38: scanners, junctions, the task tree 0xcd46e0, which queues
# deferred work); the world's control pass 0xc50bf0 drains the queues later with 0xf7a350. The graph dump follows
# pointers from the vehicle three hops (intelligence, tasks, scanned neighbours) so the state that changes every
# frame is recorded per call; everything else comes from the snapshot. Intelligence +0x7c8 task manager: active tree
# index +0x10, task pointers +0x20. dl = 1 is the full update (0xf68200 skips the scanners and task tree with 0);
# traffic_2 had dl = 1 in 144 of 898 calls (about 121 calls per frame).
hook veh_ai dd2140
  sample 131
  pre regs
  pre stack rsp 0x400
  graph veh rcx 0x2000 3 200
  pre timer img+0x2e97260 0x20
  pre slices img+0x44c14e0 0xc0
  post regs
  post veh @rcx 0x2000
  post intel [@rcx+0xc10] 0x1000
  post task [[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]] 0x600
  post sub [[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20] 0x1b0
  post sub2 [[[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20]+0x20] 0x110
  max_calls_per_frame 1
