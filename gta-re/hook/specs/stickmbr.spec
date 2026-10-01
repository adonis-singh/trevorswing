# Inputs of the player stick -> desired MBR driver 0x18c1b90(rcx = task, rdx = ped) (docs/re-gta/locomotion.md), for
# the port gta::StickToDesiredMbr (tests/gta/gta_stick_mbr). Its output is the mbr_set call (mbr.spec) made between
# stick_mbr pre and post with out = ped+0x58c.
# The stick axes are GetNorm of the CControl ioValues +0xa850 (LR) and +0xa898 (UD); the CControl (0x1b806f0 ->
# 0x4f0c30) is the static 0x3d7ec30, or 0x3da71f8 in the cases 0x4f0c30 falls through; both are dumped with their
# input mode +0x285a8.
# Leaf helpers are read as their globals: 0x54eae0 = [0x3dea828] != 0 | byte [0x3de4a94]; 0xd878c0 = byte
# [0x29cb211] != 0 && [0x3dfc2a8] == 1; 0x15f0d0 = [0x2e97778] (byte +0x8eb read).
hook stick_mbr 18c1b90
  pre task rcx 0x100
  pre ped_530 rdx+0x530 0xf8
  pre ped_1090 rdx+0x1090 0x20
  pre ped_1470 rdx+0x1470 0x70
  pre pi_ec0 [rdx+0x10a8]+0xec0 0x20
  pre pi_1050 [rdx+0x10a8]+0x1050 0x18
  pre anim_flags [[rdx+0x50]+0x48]+0x5c 4
  pre ctl0_lr img+0x3d7ec30+0xa850 0x40
  pre ctl0_ud img+0x3d7ec30+0xa898 0x40
  pre ctl0_mode img+0x3d7ec30+0x285a8 4
  pre ctl1_lr img+0x3da71f8+0xa850 0x40
  pre ctl1_ud img+0x3da71f8+0xa898 0x40
  pre ctl1_mode img+0x3da71f8+0x285a8 4
  pre g_47cf780 img+0x47cf780 1
  pre g_29387c8 img+0x29387c8 0x14
  pre g_2631520 img+0x2631520 0x20
  pre g_26312c8 img+0x26312c8 4
  pre g_3dea828 img+0x3dea828 4
  pre g_3de4a94 img+0x3de4a94 1
  pre g_29cb211 img+0x29cb211 1
  pre g_3dfc2a8 img+0x3dfc2a8 4
  pre g_15f0d0_8eb [img+0x2e97778]+0x8eb 1
  post task @rcx 0x100
  max_calls_per_frame 2
# 0x1b806f0(ped) -> rax: the CControl the stick is read from (ctl0 or ctl1 above), at the start of 0x18c1b90
hook sm_1b806f0 1b806f0
  callers 18c1be5-18c1be6
  post regs
# 0x1b5f3d0(ped, 0, 0, 0, 1, 1) -> al, for the player from 0x18c1b90 (ret 0x18c1c97) and from the current MBR update
# 0x19087f0 (ret 0x19088bb, curmbr.spec)
hook sm_1b5f3d0 1b5f3d0
  callers 18c1c97-18c1c98 19088bb-19088bc
  when rcx == [[img+0x434a958]+8]
  pre ret rsp 8
  post regs
# 0xd694a0(ped+0x530, byte ped+0x623) -> al
hook sm_d694a0 d694a0
  callers 18c1cb9-18c1cba
  post regs
# 0x1b6bff0(ped) -> al
hook sm_1b6bff0 1b6bff0
  callers 18c1d5e-18c1d5f
  post regs
# 0xd82b60(playerinfo, edx, r8b = 1) -> xmm0: edx 3 at ret 0x18c1d7f, edx 0 at ret 0x18c21ac
hook sm_d82b60 d82b60
  callers 18c1d7f-18c1d80 18c21ac-18c21ad
  pre ret rsp 8
  post regs
# 0x1b83300(ped) -> al: start threshold at ret 0x18c2360, walk path at ret 0x18c2617
hook sm_1b83300 1b83300
  callers 18c2360-18c2361 18c2617-18c2618
  pre ret rsp 8
  post regs
