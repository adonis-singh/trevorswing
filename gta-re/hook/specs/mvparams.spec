# Move-network parameters the player's on-foot motion task (functions 0x1906000-0x1910000, helper = task+0x130,
# ped = task+0x10) sends to onfoothuman.mrf (docs/re-gta/locomotion.md, Move network). id = the joaat hash.
# SetFloat(helper, &id, xmm2 value). Also the network player's clip set variable bindings (getter 0x15c95c0,
# setter 0x15d7850): cs_h = bucket array, u16 bucket count at [helper+0x10]+0x1e0; cs<i> / cs<i>n = first and
# second node {u32 variable, u32 clip set, next} of bucket i (11 buckets seen live).
hook mv_float 162d380
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  pre cs_h [rcx+0x10]+0x1e0 0x10
  pre cs0 [[[rcx+0x10]+0x1e0]+0x0] 0x10
  pre cs0n [[[[rcx+0x10]+0x1e0]+0x0]+8] 0x10
  pre cs1 [[[rcx+0x10]+0x1e0]+0x8] 0x10
  pre cs1n [[[[rcx+0x10]+0x1e0]+0x8]+8] 0x10
  pre cs2 [[[rcx+0x10]+0x1e0]+0x10] 0x10
  pre cs2n [[[[rcx+0x10]+0x1e0]+0x10]+8] 0x10
  pre cs3 [[[rcx+0x10]+0x1e0]+0x18] 0x10
  pre cs3n [[[[rcx+0x10]+0x1e0]+0x18]+8] 0x10
  pre cs4 [[[rcx+0x10]+0x1e0]+0x20] 0x10
  pre cs4n [[[[rcx+0x10]+0x1e0]+0x20]+8] 0x10
  pre cs5 [[[rcx+0x10]+0x1e0]+0x28] 0x10
  pre cs5n [[[[rcx+0x10]+0x1e0]+0x28]+8] 0x10
  pre cs6 [[[rcx+0x10]+0x1e0]+0x30] 0x10
  pre cs6n [[[[rcx+0x10]+0x1e0]+0x30]+8] 0x10
  pre cs7 [[[rcx+0x10]+0x1e0]+0x38] 0x10
  pre cs7n [[[[rcx+0x10]+0x1e0]+0x38]+8] 0x10
  pre cs8 [[[rcx+0x10]+0x1e0]+0x40] 0x10
  pre cs8n [[[[rcx+0x10]+0x1e0]+0x40]+8] 0x10
  pre cs9 [[[rcx+0x10]+0x1e0]+0x48] 0x10
  pre cs9n [[[[rcx+0x10]+0x1e0]+0x48]+8] 0x10
  pre cs10 [[[rcx+0x10]+0x1e0]+0x50] 0x10
  pre cs10n [[[[rcx+0x10]+0x1e0]+0x50]+8] 0x10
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
# SetClip(helper, rdx clip, &id) (type 1) and SetNetwork(helper, rdx network, &id) (type 5) from any caller: the
# parameter clips and subnetworks (onfoothuman SubNetwork e7d67809) are set outside the motion task. np = the helper's
# network player, to tell the onfoothuman helper from other tasks' helpers at the same offset.
hook mv_clip 162d2c0
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id r8 4
  pre np rcx+0x10 8
  pre clip rdx 0x60
  pre clipname [rdx+0x10] 0x50
  max_calls_per_frame 16
hook mv_net 1630ef0
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id r8 4
  pre np rcx+0x10 8
  pre net rdx 0x40
  pre net8 [rdx+8] 0x40
  pre net10 [rdx+0x10] 0x40
  max_calls_per_frame 16
# (helper, &id, &id2)
hook mv_pair 16154b0
  callers 1906000-1910000
  when [rcx-0x120] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  pre id2 r8 4
  max_calls_per_frame 16
