# Inputs of the move-network parameter computations of the player's on-foot motion task (docs/re-gta/locomotion.md,
# Move network); the outputs are the SetFloat calls recorded by mvparams.spec.
# 0x190afe0: 'moving' state update (Speed, desiredspeed, Direction, DesiredDirection, id 0x47d4f60).
hook mv_moving 190afe0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre task rcx 0x2d0
  pre ped_580 [rcx+0x10]+0x580 0x70
  pre ped_1128 [rcx+0x10]+0x1128 0x20
  pre g_dt img+0x42f3950 4
  pre g_dt2 img+0x2e97274 4
  pre vf330 [rcx]+0x330 8
  post task @rcx 0x2d0
  post ped_580 [@rcx+0x10]+0x580 0x70
  post ped_1128 [@rcx+0x10]+0x1128 0x20
  max_calls_per_frame 4
# vf+0x330 of the task (0x18f1720): desired heading change -> xmm0
hook mv_heading 18f1720
  callers 190b02d-190b02e
  when [rcx+0x10] == [[img+0x434a958]+8]
  post regs
  max_calls_per_frame 4
# 0x190d840(task, dt, heading): called before Direction (task+0x220) is read
hook mv_d840 190d840
  callers 190b073-190b074
  when [rcx+0x10] == [[img+0x434a958]+8]
  post task @rcx 0x2d0
  max_calls_per_frame 4
# 0x190d0f0(task): last call in 0x190ca90 before the clip rate; its post state is the rate's input
hook mv_rate_in 190d0f0
  callers 190ce12-190ce13
  when [rcx+0x10] == [[img+0x434a958]+8]
  post task @rcx 0x2d0
  post ped_5e0 [@rcx+0x10]+0x5e0 0x10
  post ped_10a8 [@rcx+0x10]+0x10a8 8
  post p298 [@rcx+0x298] 4
  max_calls_per_frame 4
# rate factor from ped+0x10a8 (0xd7de60(obj) -> xmm0); every ped, matched by thread order after mv_rate_in
hook mv_d7de60 d7de60
  callers 190ce2c-190ce2d
  post regs
  max_calls_per_frame 64
# 0x1bb0(ped) -> al gates the lean factor; not hooked: 0x1bb0 is an obfuscated jump thunk.
