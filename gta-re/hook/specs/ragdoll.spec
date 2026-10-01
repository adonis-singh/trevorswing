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
# 0x1b44430(ped): the switch to the ragdoll inst (link velocities from the animated velocity, 0x1ca0aa0 / 0x1ca0b10).
hook rag_switch 1b44430
  pre regs
  pre stack rsp 0x400
  max_calls_per_frame 4
# 0x1080ae0(simulator, dt, last slice): phSimulator::Update's step (vtable 0x2658410 vf1 0x1080dd0).
hook sim_step 1080ae0
  pre regs
  max_calls_per_frame 8
# 0x1cada60: the articulated colliders' link velocities before the solve (collider +0x278 body, +0x350 / +0x360).
hook sim_artic_prep 1cada60
  pre regs
  max_calls_per_frame 8
# 0x1f164c0(solver, manifolds, dt): the contact solver (prepare 0x1f16870, iterate 0x1f17f00, push passes 0x1f18010).
hook sim_solve 1f164c0
  pre regs
  max_calls_per_frame 16
# 0x107eef0(simulator): the step's next call after the first solve (0x1080b55); held there, memory is that solve's
# result (engine/tools/gta_ragdoll_session.py).
hook sim_after_solve 107eef0
  pre regs
  max_calls_per_frame 8
