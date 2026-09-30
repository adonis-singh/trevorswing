# Fall task high-fall decision (docs/re-gta/speech.md).
# 0x1943e90(rcx = fall task, rdx = ped): per-frame fall update; task+0x184 f32 time falling, +0xf0 lowest-velocity
# vec, +0x180 flags. 0x1944d80(rcx = ped, dl, r8 = &task+0x184, xmm3, stack) -> al: go to high fall (probe for
# ground below; tunables at img+0x47d5cd8).
hook fall_update 1943e90
  pre regs
  pre task rcx 0x200
  max_calls_per_frame 2
hook high_fall_check 1944d80
  pre regs
  post regs
  max_calls_per_frame 2
# 0xd7e240(ped) -> xmm0: the player's minimum drop height for a high fall (CPlayerInfo+0xff8 override, else a
# stat-driven per-character value).
hook player_fall_height d7e240
  post regs
  max_calls_per_frame 4
