# Static map collision (owner engine-world, docs/re-gta/bounds.md). fwStaticBoundsStore (.data 0x3ed8d80, vtable
# 0x2612820) vf 44 0x93a450(rcx store, edx index, r8 root) after a .ybn's placement (vf 12 0x9513d0): the slot's box
# (store +0xd8), then 0x93b0e0 per composite child the instance factory [store+0x1c0] (.data 0x28d4b48) vf1 0x1055050:
# archetype 0x1081960, phInst (vtable 0x2656870), simulator insert 0x107f1b0, game entity 0xc0b9a0.
hook sb_set 93a450
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre store rcx 0x220
  pre root r8 0x100
  post regs
  max_calls_per_frame 64
