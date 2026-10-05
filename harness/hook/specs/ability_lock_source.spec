# Dev spec (claude-locks): where the HeroAbilityLock set-0 counted locks present from load come from
# (TM +0x7c4 = 0x08000200: locks 41 and 59, plus 64/71/73/78/80/81 in +0x7c8). Record with --from-load.
# Each hook dumps the raw stack (`stack`) so the call chain can be unwound offline against .pdata.
# Lock add vf10 0x33cf040(lock, index, set, time): every add.
hook src_al_add 33cf040
  pre  args   reg:rcx,rdx,r8 24
  pre  stack  rsp 0x400
# The same function, only the adds made by the mask loop 0x33d0010 (return 0x33d00af): DR0 write watch on the
# first one's set-0 counter byte of lock 41 (+0x1c8 + 41), which unwinds 4 callers of every writer.
hook src_al_add_mask 33cf040
  callers 33d00af-33d00b0
  watch  rcx+0x1f1 1
  pre  args   reg:rcx,rdx,r8 24
# Mask add 0x33d0010(lock, mask, words, set, invert) and mask release 0x33d0330 (same arguments).
hook src_mask_add 33d0010
  pre  args   reg:rcx,rdx,r8,r9 32
  pre  invert rsp+0x28 1
  pre  mask   rdx 0x10
  pre  stack  rsp 0x400
hook src_mask_release 33d0330
  pre  args   reg:rcx,rdx,r8,r9 32
  pre  invert rsp+0x28 1
  pre  mask   rdx 0x10
  pre  stack  rsp 0x400
# Candidate source 1: HeroCharacterManager character apply 0x106a110(hcm): [hcm+0x90] HeroCharacterData list,
# [hcm+0x98] the current character index (fn_1ee77f0: entry = list + index * 0x2a0).
hook src_hcm_apply 106a110
  pre  args   reg:rcx 8
  pre  hcm    rcx 0xa0
  pre  stack  rsp 0x400
# HeroMoveAbilities -> lock mask 0x1068b10(abilities, out): abilities = HeroCharacterData +0x170
# (CharacterOptions +0x148, Abilities +0x8, MoveAbilities +0x20); its bools are at +0x20..+0x5f.
hook src_moves_mask 1068b10
  pre  args   reg:rcx,rdx 16
  pre  moves  rcx 0x60
  pre  charname [rcx-0x168] 0x20
  post mask   @rdx 0x10
  pre  stack  rsp 0x400
# Apply a move mask 0x106b710(actor, mask): locks (static list .rdata 0x54299f0) & ~mask, releases the rest.
hook src_apply_moves 106b710
  pre  args   reg:rcx,rdx 16
  pre  mask   rdx 0x10
  pre  stack  rsp 0x400
# Candidate source 2: ToggleHeroMovesAction::vf10 0x117d9b0(node, pin): mask at node+0x60.
hook src_toggle_moves 117d9b0
  pre  args   reg:rcx,rdx 16
  pre  node   rcx 0x80
  pre  stack  rsp 0x400
