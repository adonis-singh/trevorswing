# Player on-foot ped physics, per timeslice (owner engine-world; docs/re-gta/locomotion.md steps 3-5, port in
# engine/src/physics). Player ped = [[img+0x434a958]+8]; motion task methods get the task in rcx, ped = task+0x10.
# CPed::ProcessPhysics pre-step 0x1b62070(rcx ped, xmm1 dt, r8b desired velocity, r9b desired angular velocity):
# matrix from heading/pitch +0x560/+0x56c, task vf +0x2c0 -> ped+0x310, vf +0x248 -> ped+0x300.
hook pp_prestep 1b62070
  when rcx == [[img+0x434a958]+8]
  pre regs
  pre ped rcx 0x1a00
  pre mode img+0x3e31acc 4
  pre skip img+0x3e31b2e 1
  pre ped_matrix [rcx+0x180] 0x40
  pre motion_task [rcx+0x1898] 0x400
  pre ped_50 [rcx+0x50] 0x80
  pre ped_50_48 [[rcx+0x50]+0x48] 0x80
  pre ped_50_50 [[rcx+0x50]+0x50] 0x100
  post ped @rcx 0x1a00
  max_calls_per_frame 4
# CTaskMotionPed CalcDesiredAngularVelocity 0x18f2590(rcx task, rdx out, r8 matrix, xmm3 dt)
hook pp_angvel 18f2590
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre anim_velocity [[rcx+0x10]+0x50] 0x80
  pre mover_40 [[[rcx+0x10]+0x50]+0x40] 0x200
  pre mover_50 [[[rcx+0x10]+0x50]+0x50] 0x100
  pre ped [rcx+0x10] 0x1a00
  pre ped_d0 [[rcx+0x10]+0xd0] 0x100
  pre ped_10a0 [[rcx+0x10]+0x10a0] 0x400
  pre ped_10a0_370 [[[rcx+0x10]+0x10a0]+0x370] 0x100
  pre ped_1298 [[rcx+0x10]+0x1298] 0x100
  pre g2e97268 img+0x2e97268 0x10
  pre g2e97518 img+0x2e97518 4
  pre g3d7ec30 img+0x3d7ec30 8
  pre g3da71f8 img+0x3da71f8 8
  pre g3dfea10 img+0x3dfea10 0x18
  pre g3e0a768 img+0x3e0a768 8
  pre g434a958 img+0x434a958 8
  pre g4359470 img+0x4359470 8
  pre g4360254 img+0x4360254 0x10
  pre g442b9f6 img+0x442b9f6 1
  pre g4714374 img+0x4714374 4
  pre g47a2ac8 img+0x47a2ac8 4
  pre g47a3000 img+0x47a3000 0x18
  pre g481dd50 img+0x481dd50 0x10
  pre g4829760 img+0x4829760 8
  pre task rcx 0x400
  post task @rcx 0x400
  pre matrix r8 0x40
  post out @rdx 0x10
  max_calls_per_frame 4
# CTaskMotionPed CalcDesiredVelocity 0x18eff30(rcx task, rdx out, r8 matrix, xmm3 dt)
hook pp_desvel 18eff30
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre mover_40 [[[rcx+0x10]+0x50]+0x40] 0x200
  pre mover_50 [[[rcx+0x10]+0x50]+0x50] 0x100
  pre ctl_3da71f8 img+0x3da71f8+0xa800 0x100
  pre ctl_3d7ec30 img+0x3d7ec30+0xa800 0x100
  pre ped [rcx+0x10] 0x1a00
  pre ped_d0 [[rcx+0x10]+0xd0] 0x100
  pre ped_10a0 [[rcx+0x10]+0x10a0] 0x400
  pre ped_10a0_370 [[[rcx+0x10]+0x10a0]+0x370] 0x100
  pre ped_1298 [[rcx+0x10]+0x1298] 0x100
  pre g2e97268 img+0x2e97268 0x10
  pre g2e97518 img+0x2e97518 4
  pre g3d7ec30 img+0x3d7ec30 8
  pre g3da71f8 img+0x3da71f8 8
  pre g3dfea10 img+0x3dfea10 0x18
  pre g3e0a768 img+0x3e0a768 8
  pre g434a958 img+0x434a958 8
  pre g4359470 img+0x4359470 8
  pre g4360254 img+0x4360254 0x10
  pre g442b9f6 img+0x442b9f6 1
  pre g4714374 img+0x4714374 4
  pre g47a2ac8 img+0x47a2ac8 4
  pre g47a3000 img+0x47a3000 0x18
  pre g481dd50 img+0x481dd50 0x10
  pre g4829760 img+0x4829760 8
  pre task rcx 0x400
  post task @rcx 0x400
  pre matrix r8 0x40
  pre anim_velocity [[rcx+0x10]+0x50] 0x80
  post out @rdx 0x10
  max_calls_per_frame 4
# 0x1b610b0(rcx ped, xmm1 dt, r8 collider): the desired velocity reaches the physics body
hook pp_apply 1b610b0
  when rcx == [[img+0x434a958]+8]
  pre regs
  pre ped rcx 0x1a00
  pre collider r8 0x400
  pre motion_task [rcx+0x1898] 0x400
  pre ped_inst [rcx+0x30] 0x200
  pre ped_archetype [[rcx+0x30]+0x10] 0x100
  pre ped_1298 [rcx+0x1298] 0x100
  pre ped_ef0_130 [rcx+0xef0+0x130] 0x40
  pre g4816b50 img+0x4816b50 0x40
  pre ped_50 [rcx+0x50] 0x100
  pre ef0_obj [[rcx+0xef0+0x130]+0x18] 0x110
  pre ef0_ent [[[rcx+0xef0+0x130]+0x18]+0x100] 0x1a00
  pre ef0_ent_50 [[[[rcx+0xef0+0x130]+0x18]+0x100]+0x50] 0x60
  pre ef0_ent_50_48 [[[[[rcx+0xef0+0x130]+0x18]+0x100]+0x50]+0x48] 0x60
  pre ef0_ent_col [[[[[rcx+0xef0+0x130]+0x18]+0x100]+0x50]+0x50] 0x100
  pre phlevel [img+0x44696b8] 0x60
  pre g29389b0 img+0x29389b0 0x10
  pre g2e97268 img+0x2e97268 0x10
  pre g3e31b2e img+0x3e31b20 0x10
  pre g4353a87 img+0x4353a80 0x10
  pre g44696b8 img+0x44696b8 0x10
  pre g4469f20 img+0x4469f20 0x10
  pre g471c470 img+0x471c470 0x10
  pre g47d4518 img+0x47d4518 0x10
  pre g481dd50 img+0x481dd50 0x20
  pre g481dee0 img+0x481dee0 0x10
  post ped @rcx 0x1a00
  post collider @r8 0x400
  post motion_task [@rcx+0x1898] 0x400
  max_calls_per_frame 4
# CPed vf +0x3b8 ProcessPhysics 0x1b67620(ped, dt, r8b, r9): calls the pre-step and 0x1b610b0
hook pp_process 1b67620
  when rcx == [[img+0x434a958]+8]
  pre regs
  pre ped rcx 0x1a00
  pre ped_50 [rcx+0x50] 0x100
  pre collider [[rcx+0x50]+0x50] 0x400
  pre ped_inst [rcx+0x30] 0x200
  pre motion_task [rcx+0x1898] 0x400
  pre ped_1430 [rcx+0x1430] 0x200
  post regs
  post ped @rcx 0x1a00
  post collider [[@rcx+0x50]+0x50] 0x400
  post motion_task [@rcx+0x1898] 0x400
  max_calls_per_frame 4
# post-simulation write-back CPed vf +0x370 0x1b42d00 (heading +0x560, SetMatrix 0xc435e0)
hook pp_post 1b42d00
  when rcx == [[img+0x434a958]+8]
  pre regs
  pre ped rcx 0x1a00
  pre ped_50 [rcx+0x50] 0x100
  pre ped_inst [rcx+0x30] 0x200
  pre collider [[rcx+0x50]+0x50] 0x400
  post ped @rcx 0x1a00
  max_calls_per_frame 4
# camera headings that CalcDesiredVelocity 0x18eff30 reads (camera manager [img+0x2e97778] +0x3c0), xmm0 at return
hook pp_camheading 15f120
  when rcx == [[img+0x434a958]+8]
  pre regs
  post regs
  callers 18f0a6f-18f0a70
  max_calls_per_frame 8
hook pp_camheading2 15f480
  when rcx == [[img+0x434a958]+8]
  pre regs
  post regs
  callers 18f0cc9-18f0cca
  max_calls_per_frame 8
# player camera-mode query 0x1b5f3d0(ped, 0, 1, 1, 1, 1) and player control object 0x1b806f0(ped) of CalcDesiredVelocity
hook pp_q1b5f3d0 1b5f3d0
  when rcx == [[img+0x434a958]+8]
  pre regs
  post regs
  callers 18f0219-18f021a 1b6c00f-1b6c010
  max_calls_per_frame 64
hook pp_q1b806f0 1b806f0
  when rcx == [[img+0x434a958]+8]
  pre regs
  post regs
  callers 18f09ea-18f09eb 18f0bc4-18f0bc5
  max_calls_per_frame 64
# ProcessPhysics 0x1b67620 callees, call counts only (which paths the player takes)
hook pc_1b43ae0 1b43ae0
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b68500 1b68500
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b6b5e0 1b6b5e0
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b6b760 1b6b760
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b62870 1b62870
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b623b0 1b623b0
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b461a0 1b461a0
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_1b41700 1b41700
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_c44ef0 c44ef0
  when rcx == [[img+0x434a958]+8]
  pre regs
  max_calls_per_frame 8
hook pc_d661d0 d661d0
  when rcx == [[[img+0x434a958]+8]+0x10a0]
  pre regs
  max_calls_per_frame 8
# collider integration job 0x1077ec0(job): mode +0x88, work counter [+0x90], count +0x98, u16 index list +0xa0,
# collider array +0xa8, dt +0xb0; per collider (mode 1) velocity update 0x10768f0, position += velocity * dt,
# orientation 0x1075d30, matrix 0x1076ce0
hook pj_job 1077ec0
  pre regs
  pre job rcx 0x110
  pre g28d51c0 img+0x28d51c0 0x10
  pre g2943500 img+0x2943500 0x10
  pre g481dd60 img+0x481dd60 0x10
  pre g481fac0 img+0x481fac0 0x20
  pre g4f06e50 img+0x4f06e50 0x10
  post regs
  post col [[[[img+0x434a958]+8]+0x50]+0x50] 0x320
  post inst [[[[[img+0x434a958]+8]+0x50]+0x50]+0x18] 0x60
  post sleep [[[[[img+0x434a958]+8]+0x50]+0x50]+0x20] 0x80
  max_calls_per_frame 128
hook pj_vel 10768f0
  when rcx == [[[[img+0x434a958]+8]+0x50]+0x50]
  pre regs
  pre col rcx 0x320
  pre dtv rdx 0x10
  pre inst [rcx+0x18] 0x60
  pre arch [[rcx+0x18]+0x10] 0x100
  pre sleep [rcx+0x20] 0x80
  pre bound [[[rcx+0x18]+0x10]+0x20] 0x100
  post col @rcx 0x320
  max_calls_per_frame 8
hook pj_mat 1076ce0
  when rcx == [[[[img+0x434a958]+8]+0x50]+0x50]
  pre regs
  pre col rcx 0x320
  pre inst [rcx+0x18] 0x60
  post col @rcx 0x320
  max_calls_per_frame 8
