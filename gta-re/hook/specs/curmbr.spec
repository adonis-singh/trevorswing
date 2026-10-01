# Current MBR update 0x19087f0(rcx = motion task, ped = [task+0x10]) for the player only (docs/re-gta/locomotion.md),
# for the port gta::UpdateCurrentMbr (tests/gta/gta_cur_mbr). Player ped = [[0x434a958]+8] (read by 0x4f0c30).
# The MBR logic starts after 0x190e310 and 0x190e470, so its inputs are dumped at cm_190e470 post. Its output is
# ped+0x584/+0x588 after the call (written by 0xd692d0 with out = ped+0x584); the player's 0x1b5f3d0 call
# (sm_1b5f3d0, stickmbr.spec, return 0x19088bb) and 0xc6b6f0 / 0x190f570 are answered from their hooks.
hook cur_mbr 19087f0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre ped_5e0 [rcx+0x10]+0x5e0 4
  pre g_dt img+0x42f3950 4
  pre g_rates img+0x47d4ba8 0x18
  pre g_29cb211 img+0x29cb211 1
  pre g_time img+0x2e97268 4
  post ped_584 [@rcx+0x10]+0x584 8
  post ped_5ac [@rcx+0x10]+0x5ac 4
  post ped_5e4 [@rcx+0x10]+0x5e4 4
  post task_254 @rcx+0x254 4
  post task_2c0 @rcx+0x2c0 4
# 0x190e470(ped, task+0x268, task+0x2ac, task+0x120, 0): state after it is the MBR logic's input
hook cm_190e470 190e470
  callers 1908861-1908862
  when rcx == [[img+0x434a958]+8]
  post ped_530 @rcx+0x530 0xc0
  post ped_0c0 @rcx+0xc0 1
  post ped_100 @rcx+0x100 0x10
  post p108_30 [@rcx+0x108]+0x30 8
  post ped_18a @rcx+0x18a 1
  post ped_230 @rcx+0x230 0x1c
  post ped_1090 @rcx+0x1090 0x30
  post ped_1450 @rcx+0x1450 0x60
  post pi_1e4 [@rcx+0x10a8]+0x1e4 4
  post anim_60 [@rcx+0x50]+0x60 4
  post keep_34 [[[@rcx+0x10a0]+0x380]+0x28]+0x34 2
  post task @rdx-0x268 0x2d0
# 0x18623e0([ped+0x10b8]) -> object or 0 (ret 0x19089c0); the chain then tests [object+0x40]+0x901 bit 3, or
# without an object [[ped+0x10b8]+0x68] (else +0x70) +0x901 bit 3
hook cm_18623e0 18623e0
  callers 19089c0-19089c1
  when rcx == [[[img+0x434a958]+8]+0x10b8]
  pre obj rcx 0x78
  post regs
  post f40 [rax+0x40]+0x901 1
  post f68 [@rcx+0x68]+0x901 1
  post f70 [@rcx+0x70]+0x901 1
# 0xc6b6f0([ped+0x108]+0x30) -> al (ret 0x1908bda)
hook cm_c6b6f0 c6b6f0
  callers 1908bda-1908bdb
  post regs
# 0x190f570(task, &current MBR, &target MBR): vector mode, rewrites both pairs (ret 0x190895d)
hook cm_190f570 190f570
  callers 190895d-190895e
  when [rcx+0x10] == [[img+0x434a958]+8]
  post cur @rdx 8
  post target @r8 8
