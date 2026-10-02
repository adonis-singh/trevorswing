# AimAngleGeneratorLocal ([cache+0x118]) for the head-look port (perch-issue, docs/log/perch-issue.md). Update
# 0xf68eb0(aim, dl): prelude 0xf699f0 (actor +0x50, inverse +0x90, look origin +0x118/+0x124, joint 0x78d9813a
# +0x130/+0x13c, camera matrix +0xb4), then the first source that answers (id to +0x15c; +0x160 masks them,
# +0x1b4 bit 4 disables), yaw/pitch targets +0x184/+0x188 springed into +0x17c/+0x180.
hook aim_upd f68eb0
  pre  regs
  pre  ret    rsp 8
  pre  aim    rcx 0x1c0
  pre  clock  img+0xc10e6e0 0x30
  pre  cache  [rcx+0x48] 0x130
  pre  camst  [[rcx+0x48]+0x128] 0x70
  pre  stk    img+0x99c181c 0xc
  pre  ylim   img+0x99c9898 4
  post aim    @rcx 0x1c0
# State_Dt 0x29ba820 as the update reads it (xmm0).
hook aim_dt 29ba820
  callers f68ef7-f68efd
  post regs
# The prelude's look-origin spring SpringStepV 0x31137f0(out, cur, tgt, vel): the target in actor space.
hook aim_ospring 31137f0
  callers f69c48-f69c4e
  pre  tgt    r8 12
# Source 0x10: the stick's world direction (StickWorldDirection 0x144e060), al = stick past 0x99c181c.
hook aim_stick f684c0
  pre  regs
  post regs
  post dir    @rdx 12
# Source 8: the camera's forward with the pitch limited by +0x194 degrees.
hook aim_cam f68080
  pre  regs
  post regs
  post dir    @rdx 12
# The generator's frame step 0xf69ea0: +0x1bc = 1 when [cache+0xa8] vf+0x60(0x4000) and the up at
# [cache+0xf8]+0x60c is off vertical (0x144eba0 against (0, 1, 0)), else 0.
hook aim_wall f69ea0
  pre  ret    rsp 8
  pre  up     [[rcx+0x48]+0xf8]+0x60c 12
  pre  macro  [[rcx+0x48]+0xa8]+0x4c 4
  post wall   @rcx+0x1bc 2
