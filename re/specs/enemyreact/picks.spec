# The WAM pick's graph runs and move starts alone (from wampick.spec, whose leaf hooks lost their `callers` filters
# and stall the game): the node handlers run (wam_node), the queries and the moves built and started. The graph hooks
# record inside the hero's pick only: in a fight every enemy's graphs run through them (1800 calls a frame).
hook wam_query fc7740
  pre  regs
  pre  picker rcx 0x350
  pre  q      rdx 0x90
  post regs
  post q      @rdx 0x90
  post picker @rcx 0x350
hook wam_pick fc7b30
  pre  regs
  post regs
hook wam_run 2bc4c30
  within wam_pick
  pre  inst   rcx 0x138
  pre  graph  [rcx] 0x180
hook wam_node 2bc5cb0
  within wam_pick
  pre  regs
  pre  task   rcx 0x30
  pre  fns    [rcx+0x18] 0x10
  pre  node   [[rcx+8]+8] 0x80
  pre  def    [[[rcx+8]+8]+0x18] 0x20
hook wam_mkmove fbdc20
  pre  regs
  post move   @rcx 0x1c0
hook wam_start fca200
  pre  regs
  pre  picker rcx 0x350
