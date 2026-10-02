# Cloth capture for PENDING row 14 (engine-world, docs/log/engine-world.md), suit Arachknight (Peter): model
# hero_spiderman_arachknight, 347 joints, a 165-transform cloth set (the cape). Insomniac's per-frame transform
# fill 0x2be2560(record rcx, model instance rdx, root matrix r8), called by 0x2be1250 per cloth record: before it
# the set holds the last step's output (the cape bones SimpleMeshBoneDeform wrote), after it the inputs it built
# from the joints (rdx +0xd8) and their inverse transposes (0x4555340). Record +0xd0: instances, 0x18 apart, first
# qword the hclClothInstance; instance +0x30: its transform sets. hclWorld::step 0x454e660: dt in xmm3.
hook cl_fill 2be2560
  pre  regs
  pre  record rcx 0xe0
  pre  minst rdx 0x100
  pre  root r8 64
  pre  joints [rdx+0xd8] 22208
# the model (+0x80): its +0xc0 block's u16 transform lists (+0x10, +0x18; read by 0x2b15aa0 / 0x2b15a50 when the
# instance's +0x94 is 0xffff) and the cloth joint remap +0x168 (model section 0x5A39FAB7)
  pre  model [rdx+0x80] 0x180
  pre  mc0 [[rdx+0x80]+0xc0] 0x48
  pre  lista [[[rdx+0x80]+0xc0]+0x10] 0x200
  pre  listb [[[rdx+0x80]+0xc0]+0x18] 0x200
  pre  remap [[rdx+0x80]+0x168] 0x185
  pre  inst [[rcx+0xd0]] 0x180
# the instance's IgWindAction (record instance entry +8, 0x1b8 bytes: its wind sources, which the game writes each
# frame) and its first hclSimClothInstance (instance +0x40 array)
  pre  wind [[rcx+0xd0]+8] 0x1b8
  post wind [[@rcx+0xd0]+8] 0x1b8
  pre  siminst [[[[rcx+0xd0]]+0x40]] 0x300
# the cloth config the setup 0x2bdc220 reads (model instance +0xd0: flags, two counts, the teleport distance) and the
# .data mode word that halves or doubles its counts
  pre  config [rdx+0xd0] 0x10
  pre  gmode  img+0xc0b28e4 4
  pre  set [[[[rcx+0xd0]]+0x30]] 0x38
  pre  xf [[[[[rcx+0xd0]]+0x30]]+0x18] 10560
  post xf [[[[[@rcx+0xd0]]+0x30]]+0x18] 10560
  post itx [[[[[@rcx+0xd0]]+0x30]]+0x28] 10560
hook cl_step 454e660
  pre  regs
# the cloth system's frame 0x2bdec70(system): the record pool and its map (+0x1ea80), the task context (+0x27228),
# the world (+0x277d8), the bitsets (+0x277e0, +0x27808, +0x27830, +0x27858; 0x28 bytes each), the frame scratch
# (+0x27880) and the enable byte (+0x27888)
hook cl_frame 2bdec70
  pre  regs
  pre  pool rcx+0x1ea80 0x300
  pre  sys  rcx+0x27200 0x700
# the cloth record's setup 0x2bdc220, once per suit model instance: a take whose first cl_fill follows it starts at
# the cloth's creation, so a replay from the cloth data's initial state can be exact
hook cl_setup 2bdc220
  pre  regs
# IgWindAction's apply (vtable 0x5d4e318 slot 3): skipped when [rdx+0x18]+0x108 or xmm2 is 0; our replay never
# reaches it, so its caller ([rsp]) and arguments
hook cl_wind 2bd75e0
  pre  regs
  pre  ret    rsp 8
  pre  action rcx 0x1b8
  pre  arg    rdx 0x40
  pre  argd   [rdx+0x18] 0x110
  pre  arg9   r9 0x40
