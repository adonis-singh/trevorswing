# The whip's enemy / weapon side and the hero's per-frame whip state (docs/re/web-yank.md "The Web Whip, one run"). dev/whip-1 showed that the
# whip is HeroStateWebYankGeneric (marker created, 1 frame) -> HeroStateWebYankAndThrow (127 / 131 / 76 frames), that BotStateWebYank never ran
# in those runs (its hooks fired only for the plain pulls) and that the marker lives ~75 frames. Record with web_whip.spec, web_yank_generic.spec,
# synced_throw.spec, health.spec and testset/state.spec; the same `whip` plan on an armed hunter.
# 1. The bot state of the whip: BotStateWebYankAndThrow (0xad859f0, 0x210 bytes, vtable 0x531a4a8): its own slots 10 / 12 / 14 and the shared exit 13.
hook bwat_vf10 8aa3d0
  pre  regs
  pre  self rcx 0x210
  post self @rcx 0x210
hook bwat_vf12 3bd560
  pre  regs
  pre  self rcx 0x210
  post self @rcx 0x210
hook bwat_vf14 4940f0
  max_calls_per_frame 4
  pre  regs
  pre  self rcx 0x210
  post self @rcx 0x210
hook bwat_exit 3bd110
  pre  regs
  pre  self rcx 0x398
# 2. The weapon the whip takes: 0x69a910 returns the target's BotWeapon (out[0]); dump it, its owner's WeaponDropHelper and the out record.
hook ww_weapon 69a910
  callers 1460360-14605e0
  post bw [[@rdx]] 0x4b0
# 3. The hero's per-frame whip: HeroStateWebYankAndThrow's batch (ClassInfo +0x00 0x1299db0: the processor, first instance) and the Local's batches.
hook wat_batch 1299db0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x3a0
  post first [@rcx] 0x3a0
hook watl_first_a 12a3920
  pre  list rcx 0x20
  pre  first [rcx] 0x438
  post first [@rcx] 0x438
hook watl_first_b 12a3ae0
  pre  list rcx 0x20
  pre  first [rcx] 0x438
  post first [@rcx] 0x438
# 4. The hero's clip requests and the components the whip creates, only from inside the whip's states (AndThrow, the base and their Locals):
# AnimGraph_Request(comp, &h, class, 0, blend, 0): r8d = the clip class; 0x28a42c0(actor, class, desc): the thrown object / modifier.
hook wat_anim 28c7080
  callers 1295a00-1299f00 12a4f70-12a5c10 12a27e0-12a3f40 12a7a40-12a8800
  pre  regs
hook wat_create 28a42c0
  callers 1295a00-1299f00 12a4f70-12a5c10 12a27e0-12a3f40 12a7a40-12a8800
  pre  regs
  pre  desc r8 0x80
  post regs
  post obj rax 0x200
# 5. The marker (BotStateWebYankMarker) each frame, for what it carries during the spin.
hook bwm_obj 8a20a0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x160
  post first [@rcx] 0x160
