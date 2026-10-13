# The weapon yank ("Web Whip", the WebWhipPitchPerk 0xb6b9bf0): docs/re/web-yank.md "The weapon disarm". Kind 0x13 of HTM +0x268 comes
# from the directional picker 0x1460790 (direction 4) when the hero owns the perk, kUseGadget (RB, 0x9d43c80f) was pressed since the yank
# state began, the mask 0x1460360 has bit 0x10 and the target holds a weapon (0x69a910). Record with web_yank_generic.spec, synced_throw.spec,
# health.spec and testset/state.spec; plan: a hunter that holds a weapon, line fire on Y, then RB while Y is held (the pad plan needs
# `y+rb` for one second after the line fired).
# The allowed directions: post rax of ww_mask = bits 1 / 2 DirectionalWebYankPerk (0xb6b0fe0), 3 LiftAndSlamWebYankPerk (0xb6b35c0),
# 4 WebWhipPitchPerk with a weapon on the target. A mask without bit 4 while RB is pressed names the missing gate (see the doc).
hook ww_mask 1460360
  pre  regs
  pre  desc rdx 0x58
  post regs
hook ww_weapon 69a910
  callers 1460360-14605e0
  pre  regs
  pre  hitreact rcx 0x340
  post regs
  post out @rdx 0x10
hook ww_pick 1460790
  pre  regs
  post regs
  post dir @rcx 0x10
# The press the pick reads (kUseGadget, then kWebYankLeft / Right): its result is the dir-4 gate.
hook ww_press 1056720
  callers 1460790-1460a9f
  pre  regs
  post regs
# The Local's own kind: +0x164 flags, +0x168 yank type, +0x16c kind, +0x170 direction, +0x1d0 mode.
hook ww_kind 128cde0
  pre  regs
  pre  self rcx 0x3f8
  post regs
  post self @rcx 0x3f8
# The resolver's non-directional weapon branch (only when 0x99e8081 == 0): the perk gate 0x14601f0 and its WeaponDropHelper test.
hook ww_gate 14601f0
  pre  regs
  post regs
# HeroStateWebYankAndThrow (0xb240010, 0x3a0 bytes, vtable 0x544f5a0) and its Local (0xb240360, 0x438, vtable 0x544faf8): the state kind 0x13 requests.
hook wat_data 1299ea0
  post data @rcx 0xb4
hook wat_enter 1298330
  pre  regs
  pre  self rcx 0x3a0
  pre  a_rdx rdx 0xb4
  post self @rcx 0x3a0
hook wat_perk 1298c00
  pre  regs
  pre  self rcx 0x3a0
  post self @rcx 0x3a0
hook wat_exit 12987a0
  pre  regs
  pre  self rcx 0x3a0
  post self @rcx 0x3a0
hook watl_enter 12a28c0
  pre  regs
  pre  self rcx 0x438
  pre  a_rdx rdx 0xb4
  post self @rcx 0x438
hook watl_check 12a2a90
  pre  regs
  pre  self rcx 0x438
  post regs
  post self @rcx 0x438
hook watl_exit 12a2c60
  pre  regs
  pre  self rcx 0x438
  post self @rcx 0x438
hook watl_batch_a 12a3920
  pre  regs
  pre  list rcx 0x20
hook watl_batch_b 12a3ae0
  pre  regs
  pre  list rcx 0x20
# The bot (BotStateWebYankAndThrow 0xad859f0, 0x210 bytes, ClassInfo batch 0x493eb0) and the weapon the target drops.
hook bwat_batch 493eb0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x210
