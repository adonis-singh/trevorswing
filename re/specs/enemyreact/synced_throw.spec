# The web yank into the synced throw (hold Y on an armed enemy: his weapon comes off, spins and is thrown back):
# HTM +0x268 / +0x480, HeroStateSyncedThrow (ClassInfo 0xb23e310, 0x148 bytes) and its Local (0xb23e410, 0x188 bytes),
# docs/re/web-yank.md. Record with testset/state.spec (every actor's state enters: the enemy's and the weapon's side);
# enemyreact/fight.spec's react graph hooks drop the game to 5 fps in a fight.
hook st_tm268 110d4b0
  pre  tm rcx 0xc00
  pre  regs
  pre  a_rdx rdx 0x100
  pre  a_r8 r8 0x100
  pre  a_r9 r9 0x100
  post regs
  post o_rdx @rdx 0x100
  post o_r8 @r8 0x100
  post tm @rcx 0xc00
hook st_tm480 1120e60
  pre  tm rcx 0xc00
  pre  regs
  pre  a_rdx rdx 0x100
  pre  a_r8 r8 0x100
  pre  a_r9 r9 0x100
  post regs
  post o_rdx @rdx 0x100
  post o_r8 @r8 0x100
  post tm @rcx 0xc00
hook st_data 12769a0
  pre  regs
  post regs
  post data @rcx 0x80
hook st_manager 1276ab0
  pre  regs
  pre  self rcx 0x148
  post regs
  post self @rcx 0x148
hook st_vf10 1276370
  pre  regs
  pre  self rcx 0x148
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x148
hook st_enter 12763c0
  pre  regs
  pre  self rcx 0x148
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x148
hook st_exit 12765a0
  pre  regs
  pre  self rcx 0x148
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x148
hook st_step 1276d30
  pre  regs
  pre  self rcx 0x148
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x148
hook st_1277180 1277180
  pre  regs
  pre  self rcx 0x148
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x148
hook stl_vf10 1277670
  pre  regs
  pre  self rcx 0x188
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x188
hook stl_enter 12776b0
  pre  regs
  pre  self rcx 0x188
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x188
hook stl_check 1277a40
  pre  regs
  pre  self rcx 0x188
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x188
hook stl_exit 1277a70
  pre  regs
  pre  self rcx 0x188
  pre  a_rdx rdx 0x80
  post regs
  post self @rcx 0x188
hook st_batch_a 1276710
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x148
  post regs
  post first [@rcx] 0x148
hook st_batch_b 12767b0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x148
  post regs
  post first [@rcx] 0x148
hook stl_batch 1277b90
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x188
  post regs
  post first [@rcx] 0x188
hook st_throw_c24e950 369bbf0
  pre  regs
  pre  self rcx 0x200
  pre  a_rdx rdx 0x40
  pre  a_r8 r8 0x40
  post regs
  post self @rcx 0x200
hook st_throw_c24e750 369a930
  pre  regs
  pre  self rcx 0x200
  pre  a_rdx rdx 0x40
  pre  a_r8 r8 0x40
  post regs
  post self @rcx 0x200
