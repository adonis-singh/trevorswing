# Per-vehicle AI step 0xe12fa0 (owner engine-traffic; replay engine/tests/vehai_replay.cpp with the heap snapshot
# gta_traffic_session.py fetches): rcx vehicle, r8 the caller's out byte. It runs the intelligence update 0xf68200
# (vehicle +0xc10, vf 0x38), the deferred-work drain 0xf7a350 and 0xeb8a00. The graph dump follows pointers from
# the vehicle three hops (intelligence, scanned neighbours, their matrices) so the state that changes every frame
# is recorded per call; everything else comes from the snapshot. Intelligence +0x7c8 task manager: active tree index
# +0x10, task pointers +0x20.
hook veh_ai e12fa0
  sample 997
  pre regs
  pre stack rsp 0x400
  graph veh rcx 0x2000 3 1000
  pre timer img+0x2e97260 0x20
  pre slices img+0x44c14e0 0xc0
  post regs
  post veh @rcx 0x2000
  post intel [@rcx+0xc10] 0x1000
  post out @r8 1
  post task [[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]] 0x600
  post sub [[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20] 0x1b0
  post sub2 [[[[[@rcx+0xc10]+0x7c8]+0x20+0x8*w[[[@rcx+0xc10]+0x7c8]+0x10]]+0x20]+0x20] 0x110
  max_calls_per_frame 1
