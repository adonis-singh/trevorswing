# Survey of animation graph driver variables: every SetDriverVariable call (hash edx, value xmm2, graph rcx)
# with its return address, to list which variables traversal code sets and from where.
hook anim_setvar 28cebc0
  pre regs
  pre ret rsp 8
