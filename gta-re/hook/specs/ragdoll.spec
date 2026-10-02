# RAGE side of the player's ragdoll (docs/re-gta/ragdoll.md): the switch to the ragdoll inst, the simulator step and
# the articulated body. Player ped [[img+0x434a958]+8]; ped +0x30 the active inst, +0x1430 the ragdoll fragInstNM;
# [inst+0x68]+0x190 its articulated body: +0 type (+0x88 link count), +0x10 links, +0xc8 joints, +0x178 link
# velocities (0x20 per link: angular, linear).
watch rag_active [[img+0x434a958]+8]+0x30 8
watch rag_inst [[[img+0x434a958]+8]+0x1430] 0x100
watch rag_body [[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190] 0x200
watch rag_vel [[[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190]+0x178] 0x300
watch rag_type [[[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190]] 0x100
watch rag_link0 [[[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190]+0x10] 0x100
watch rag_joint0 [[[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190]+0xc8] 0x460
watch rag_joint1 [[[[[[img+0x434a958]+8]+0x1430]+0x68]+0x190]+0xd0] 0x460
# 0x1b44430(ped): the switch to the ragdoll inst (link velocities from the animated velocity, 0x1ca0aa0 / 0x1ca0b10);
# the player's, held by engine/tools/gta_ragdoll_session.py. tls_block: the thread's TLS block address (held_step.h).
hook rag_switch 1b44430
  when rcx == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre crt crt 0x40
  post crt crt 0x40
  pre stack rsp 0x400
  keep switch_thread [teb+0x48]
  max_calls_per_frame 4
# 0x12c880: the timeGetTime thunk (jmp [img+0x5121f0c]) on the switch's thread; the NM agent's random seed (0x2120eeb).
hook switch_time 12c880
  when [teb+0x48] in switch_thread
  post regs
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
# 0x1cada60: the articulated colliders' link velocities before the solve (collider +0x278 body, +0x350 / +0x360).
hook sim_artic_prep 1cada60
  pre regs
  max_calls_per_frame 8
