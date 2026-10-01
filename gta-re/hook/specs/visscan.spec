# GTA's post-scan lists (fn_310410 calls fn_312f30 with the same object, rcx): the visible entries from +0 (0x18 bytes:
# entity, distance f32, alpha byte and view mask u32, flags u32 with the entity type in bits 27-30; end pointer at
# +0xbb800) and the light entities fn_312f30 collects (type 0xb) at [+0xcb828] (0x10 bytes, u16 count +0xcb830).
# The graph gives the entity objects (position +0x90, u16 LOD distances +0xa8/+0xaa). Read by engine/tools/occlusion_oracle.py.
hook vis_scan 310410
  max_calls_per_frame 1
  pre regs
  pre vis rcx 0xbb808
  graph ents rcx 0xbb800 1 12000
  post light_count @rcx+0xcb830 4
  post lights [@rcx+0xcb828] 0x4000
