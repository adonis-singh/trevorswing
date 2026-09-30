# Mover (root) velocity extraction from the blended anim frame (docs/re-gta/locomotion.md).
# 0x15c7340(rcx = extractor with cached mover DOF descriptors at +0x38 translation / +0x44 rotation
# {u32 frame layout signature, u16 byte offset, u16 dof id, u8 track}, xmm1 = anim dt, r8 = out):
# out+0 = translation delta / dt (animated velocity), out+0x60 = yaw(rotation delta) / dt.
hook mover_extract 15c7340
  pre regs
  pre extractor rcx 0x50
  pre frame_table [rcx+0x20] 0x10
  post out @r8 0x70
  max_calls_per_frame 32
