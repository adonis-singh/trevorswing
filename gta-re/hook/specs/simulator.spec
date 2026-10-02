# The rage simulator step (docs/re-gta/ragdoll.md), held for tse_simulator_replay and tse_nm_replay (engine/tests/
# sim_step_call.h).
# 0x1080ae0(simulator, dt, last slice): phSimulator::Update's step (vtable 0x2658410 vf1 0x1080dd0).
hook sim_step 1080ae0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  keep step_thread [teb+0x48]
  max_calls_per_frame 8
# 0x12c8a0: the QueryPerformanceCounter wrapper on the step's thread (TEB +0x48 the thread id), for the replay's
# counter reads (the held step's <rec>/run).
hook step_counter 12c8a0
  when [teb+0x48] in step_thread
  post regs
# 0x12d3c0: a timer's start, which reads QueryPerformanceCounter into [this] (returned in rax) without the wrapper.
hook step_timer 12d3c0
  when [teb+0x48] in step_thread
  post regs
  post timer rax 8
