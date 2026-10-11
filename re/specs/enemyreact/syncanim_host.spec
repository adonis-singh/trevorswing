# What the host layer's comparison (tests/syncanim/host_sync_test.cpp, docs/log/claude-syncanim.md "Round four") still takes from the
# post image or assumes: the anim component's flags and root blocks, the participants' actor objects, the clip event records.
# Use with re/specs/enemyreact/fight.spec (sam_update, sam_start2 and sam_motion2 are defined there) and syncanim_env.spec.
# A fight with a live guest (dev/enemyreact-2's kind of take: peter_motorpool, several attacks), not the empty-guest take of syncanim-env-1.
# component of a participant: +0x48 the flags (bits 2, 12), +0x538 / +0x5b0 the root blocks, 0x700 bytes
hook hs_comp 29bd7b0
  within sam_update
  pre  regs
  post regs
  post comp rax 0x700
# the entity record and its actor object (the world transform, +0x5f, the scale +0x70)
hook hs_ent 28a8970
  within sam_update
  pre  regs
  post regs
  post ent rax 0x100
  post obj [rax] 0x100
# the clip event records behind the pointers the engine returns (0x20 bytes each; the first call in a start returns 19 for the hero)
hook hs_events 28d7820
  within sam_start2
  pre  regs
  post regs
  post list @rdx 0x10
  post recs [@rdx] 0x800
hook hs_cfg 3256630
  within sam_start2
  pre  regs
  post regs
  post list @rcx 0x10
  post recs [@rcx] 0x800
# the second pair of the root pose 0x28d79e0 returns and the instance it was asked of
hook hs_pose 28d79e0
  within sam_start2
  pre  regs
  pre  owner rcx 0x440
  post regs
  post out @rdx 0x80
# The sync joint matrix the manager asks for inside a start (28da300): the hero's value differs from the graph's instance pose at the same clip time in 8 of
# 12 recorded starts (dev/syncanim-host-1; the first two starts match). The owner instance record (class pointer, flags, phase, rate, duration, sync state)
# and the exact output show which instance and state the engine posed.
hook hs_joint 28da300
  within sam_start2
  pre  regs
  pre  owner rcx 0x440
  post regs
  post out @rdx 0x40
