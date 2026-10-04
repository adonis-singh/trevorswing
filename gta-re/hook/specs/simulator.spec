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

# Explosion-wave event count / response count (writer1827650, EXP_TAG_GRENADE; physics-runtime 2026-10-03).
# Ordinary collision/car drops do not reach these nonempty gates; native explosion discovery does.
# The held replay fetches event/body pages before the original runs, then captures the same pages at return.
hook sim_complete 1828060
  when d[img+0x47cb660] != 0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  post regs
hook sim_response 1828490
  when r8d != 0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  post regs

# Ordinary contact104bc00->1dc1f50;1db8850 constructs manager through109e0+30.
# Held discovery uses these actual inputs and missing-page fetches; no reaction replay claim.
hook contact_response 1dc1f50
  callers 104bc05-104bc06
  when rcx == img+0x499e3e0
  max_calls_per_frame 1
  keep step_thread [teb+0x48]
  pre regs
  pre manager rcx 0x10a10
  pre packet rdx 0xd0
  pre manifold r8 0x100
  pre flag rsp+0x28 1
  pre teb teb 0x60
  pre tls_index img+0x2e97518 4
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x4000
  pre clock img+0x3fa02a0 4
  pre g2943c50 img+0x2943c50 2
  pre g49aedf1 img+0x49aedf1 1
  pre g499df10 img+0x499df10 8
  pre g2943dd4 img+0x2943dd4 1
  pre g2943dcc img+0x2943dcc 4
  pre g2943de8 img+0x2943de8 4
  post regs
  post manager @rcx 0x10a10
  post packet @rdx 0xd0
  post manifold @r8 0x100
  post teb teb 0x60
  post tls_index img+0x2e97518 4
  post tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x4000
  post clock img+0x3fa02a0 4
  post g2943c50 img+0x2943c50 2
  post g49aedf1 img+0x49aedf1 1
  post g499df10 img+0x499df10 8
  post g2943dd4 img+0x2943dd4 1
  post g2943dcc img+0x2943dcc 4
  post g2943de8 img+0x2943de8 4
