# Move-network parameters the player's on-foot motion task (functions 0x1906000-0x1910000, helper = task+0x130,
# ped = task+0x10) sends to onfoothuman.mrf (docs/re-gta/locomotion.md, Move network). id = the joaat hash.
# SetFloat(helper, &id, xmm2 value)
hook mv_float 162d380
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  max_calls_per_frame 64
# SetFlag(helper, dl value, &id)
hook mv_flag 162d430
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id r8 4
  max_calls_per_frame 64
# SendTrigger(helper, &id)
hook mv_trig 1615400
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  max_calls_per_frame 16
# GetFlag(helper, &id) -> al: the network's bool output (state entry/exit params, clip events), read from the
# output buffer [net+0x110]
hook mv_getflag 16156b0
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  post regs
  max_calls_per_frame 64
# GetFloat(helper, &id) -> xmm0: float output, -1 when absent
hook mv_getfloat 16157e0
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  post regs
  max_calls_per_frame 32
# (helper, &id, &id2)
hook mv_pair 16154b0
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  pre id2 r8 4
  max_calls_per_frame 16
