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
  pre  inst [[rcx+0xd0]] 0x180
  pre  set [[[[rcx+0xd0]]+0x30]] 0x38
  pre  xf [[[[[rcx+0xd0]]+0x30]]+0x18] 10560
  post xf [[[[[@rcx+0xd0]]+0x30]]+0x18] 10560
  post itx [[[[[@rcx+0xd0]]+0x30]]+0x28] 10560
hook cl_step 454e660
  pre  regs
