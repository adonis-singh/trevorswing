# The player's motion-tree compose job (engine/src/core/lifted/22ddad0.inc), held for tse_compose_held by
# engine/tools/gta_compose_session.py.
# 0x15c6d50(rcx = anim director, +8 owner): its motion-tree component for the current phase is
# [D+0x48+8*b[D+0xe1+4*b[0x47a29b8]]], whose +0x2f8 is the tree's root node.
hook ab_director 15c6d50
  when [rcx+8] == [[img+0x434a958]+8]
  keep ab_roots [[rcx+0x48+8*b[rcx+0xe1+4*b[img+0x47a29b8]]]+0x2f8]
  max_calls_per_frame 8
# Emitter 0x22dab30(rcx = compose context on the job's stack, rdx = root node): context +0xfa8 the tree's frame
# state (tree +0x1e0), which the job record holds at +8.
hook ab_emit 22dab30
  when rdx in ab_roots
  keep ab_trees [rcx+0xfa8]
  max_calls_per_frame 8
# Job 0x22ddad0(rcx = job record: +8 frame state, +0x10 frame layout, +0x18 block allocator, +0x20 root node, +0x50
# finish record), on a worker thread.
hook ab_job 22ddad0
  when [rcx+8] in ab_trees
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
