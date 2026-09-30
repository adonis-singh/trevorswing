# Physics slices per frame (docs/re-gta/locomotion.md). 0x1049720 runs 1 or 2 slices per frame; each slice calls
# ProcessPhysics for all entities (0x1047ef0: xmm0 slice dt, edx slice index), the simulator (0x1049a80) and the
# post-simulation write-back (0x1049b30: ecx slice index, xmm1 slice dt).
watch frame_time_raw img+0x2e97230 0x10
watch slice_count img+0x28d4b5c 8
hook phys_entities 1047ef0
  pre regs
hook phys_sim 1049a80
  pre regs
hook phys_post 1049b30
  pre regs
