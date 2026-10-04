# Move-network parameters the player's on-foot motion task (functions 0x1906000-0x1910000, helper = task+0x130,
# ped = task+0x10) sends to onfoothuman.mrf, CTaskMotionPed (functions 0x1910000-0x1920000, helper = task+0x160,
# ped = task+0x10) to pedmotion.mrf, its parent network (docs/re-gta/locomotion.md, Move network), CTaskJump
# (functions 0x19d0000-0x19e4000, helper = task+0x128, ped = task+0x10) to taskjump.mrf and CTaskSwapWeapon (vtable
# .rdata 0x2705100, functions 0x1ba9e80-0x1bad180, helper = task+0xa8, ped = task+0x10) to taskswapweapon.mrf.
# id = the joaat hash.
# SetFloat(helper, &id, xmm2 value). Also the network player's clip set variable bindings (getter 0x15c95c0,
# setter 0x15d7850): cs_h = bucket array, u16 bucket count at [helper+0x10]+0x1e0; cs<i> / cs<i>n = first and
# second node {u32 variable, u32 clip set, next} of bucket i (11 buckets seen live).
hook mv_float 162d380
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx-0x118] == [[img+0x434a958]+8]
  when [rcx-0x98] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
  pre regs
  pre ret rsp 8
  pre id rdx 4
  # the network player, to find its network (mvsync.spec mv_state sm +0x48)
  pre npo [rcx+0x10] 0x240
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
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx-0x118] == [[img+0x434a958]+8]
  when [rcx-0x98] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
  pre regs
  pre ret rsp 8
  pre id r8 4
  max_calls_per_frame 64
# SetBool(helper, &id, r8b value): pedmotion only
hook mv_bool 1630be0
  callers 1910000-1920000
  when [rcx-0x150] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id rdx 4
  max_calls_per_frame 16
# SetSubNetwork(helper, rdx child network player, &id) (type 0xd): onfoothuman into pedmotion. CTaskMotionPed's
# 0x1913500 / 0x1914480 call 0x16311f0, which only stores {parent helper, id, blend} in the child; the insert follows
# (0x1631220). cs_h / cs<i> / cs<i>n: the child's clip set bindings, as in mv_float.
hook mv_subnet 1630990
  when [rcx-0x150] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre id r8 4
  pre np rcx+0x10 8
  pre cs_h rdx+0x1e0 0x10
  pre cs0 [[rdx+0x1e0]+0x0] 0x10
  pre cs0n [[[rdx+0x1e0]+0x0]+8] 0x10
  pre cs1 [[rdx+0x1e0]+0x8] 0x10
  pre cs1n [[[rdx+0x1e0]+0x8]+8] 0x10
  pre cs2 [[rdx+0x1e0]+0x10] 0x10
  pre cs2n [[[rdx+0x1e0]+0x10]+8] 0x10
  pre cs3 [[rdx+0x1e0]+0x18] 0x10
  pre cs3n [[[rdx+0x1e0]+0x18]+8] 0x10
  pre cs4 [[rdx+0x1e0]+0x20] 0x10
  pre cs4n [[[rdx+0x1e0]+0x20]+8] 0x10
  pre cs5 [[rdx+0x1e0]+0x28] 0x10
  pre cs5n [[[rdx+0x1e0]+0x28]+8] 0x10
  pre cs6 [[rdx+0x1e0]+0x30] 0x10
  pre cs6n [[[rdx+0x1e0]+0x30]+8] 0x10
  pre cs7 [[rdx+0x1e0]+0x38] 0x10
  pre cs7n [[[rdx+0x1e0]+0x38]+8] 0x10
  pre cs8 [[rdx+0x1e0]+0x40] 0x10
  pre cs8n [[[rdx+0x1e0]+0x40]+8] 0x10
  pre cs9 [[rdx+0x1e0]+0x48] 0x10
  pre cs9n [[[rdx+0x1e0]+0x48]+8] 0x10
  pre cs10 [[rdx+0x1e0]+0x50] 0x10
  pre cs10n [[[rdx+0x1e0]+0x50]+8] 0x10
  max_calls_per_frame 16
# Insert request 0x16311f0(rcx request in the child, rdx parent helper, &wait state id, &id, blend [rsp+0x28]) from
# any ped's task: req = {+0 helper, +8 id, +0xc blend, +0x10 child network player}.
hook mv_request 16311f0
  pre regs
  pre ret rsp 8
  pre req rcx 0x20
  pre wait r8 4
  pre id r9 4
  pre blend rsp+0x28 4
  max_calls_per_frame 16
# The insert 0x1631220(request): 0x15d7d70(child network player, blend), then mv_subnet. ret = the child task's site.
hook mv_insert 1631220
  when [[rcx]-0x150] == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre req rcx 0x20
  max_calls_per_frame 16
# SendTrigger(helper, &id)
hook mv_trig 1615400
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx-0x118] == [[img+0x434a958]+8]
  when [rcx-0x98] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
  pre regs
  pre ret rsp 8
  pre id rdx 4
  max_calls_per_frame 16
# GetFlag(helper, &id) -> al: the network's bool output (state entry/exit params, clip events), read from the
# output buffer [net+0x110]; the on-foot motion task (helper task+0x130) and CTaskMotionPed (task+0x160)
hook mv_getflag 16156b0
  # Native drivingAAPre/Signals helper reads (16d8971/89ee,16e01aa/0a9a).
  callers 1906000-1920000 16d8976-16d8977 16d89f3-16d89f4 16e01af-16e01b0 16e0a9f-16e0aa0
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
  pre regs
  pre ret rsp 8
  pre id rdx 4
  post regs
  max_calls_per_frame 64
# GetFloat(helper, &id) -> xmm0: float output, -1 when absent
hook mv_getfloat 16157e0
  # Native drivingAASignals 16e0aab; helper comes from the current vehicle task.
  callers 1906000-1920000 16e0ab0-16e0ab1
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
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
  when [rcx-0x98] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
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
# Upper body aim pitch subnetwork (upperbodyaimpitch.mrf, definition 0x6bec8ca2). The motion task allocates an aim
# helper at task+0x2b8 ({.., +0x10 network player, +0x20 pitch, +0x24 clip set}) and inserts it with 0x1639720(aimh,
# helper, ped, xmm3 blend duration) from 0x190d827: on the onfoothuman buffer, trigger c69950e0 inline, SubNetwork
# e7d67809 via 0x1630990, float [img+0x47b42a8] = xmm3 inline; clip set variable [img+0x47a06a0] = +0x24 in the new
# player. Each frame 0x1639d30 (call 0x190e2d4) jumps to 0x1639c40: pitch +0x20 smoothed, sent as float
# [img+0x47b42ac] to the aim player. Released by 0x162d110(aimh) from 0x190b807, 0x190c736, 0x190d274.
hook mv_aim_insert 1639720
  callers 190d82c-190d82d
  when r8 == [[img+0x434a958]+8]
  pre regs
  pre ret rsp 8
  pre aimh rcx 0x28
  pre np rdx+0x10 8
  post aimh @rcx 0x28
  max_calls_per_frame 4
hook mv_aim_pitch 1639c40
  callers 190e2d9-190e2da
  when rdx == [[img+0x434a958]+8]
  pre aimh rcx 0x28
  post aimh @rcx 0x28
  max_calls_per_frame 4
hook mv_aim_release 162d110
  callers 190b80c-190b80d 190c73b-190c73c 190d279-190d27a
  pre ret rsp 8
  pre aimh rcx 0x28
  max_calls_per_frame 16
# (helper, &id, &id2)
hook mv_pair 16154b0
  when [rcx-0x120] == [[img+0x434a958]+8]
  when [rcx-0x150] == [[img+0x434a958]+8]
  when [rcx-0x118] == [[img+0x434a958]+8]
  when [rcx-0x98] == [[img+0x434a958]+8]
  when [rcx+0x10] in nps
  pre regs
  pre ret rsp 8
  pre id rdx 4
  pre id2 r8 4
  max_calls_per_frame 16
# The ped's networks in ped.mrf (CMovePed, port-gta move_ped.cpp): rcx move, rdx network player or 0, xmm2 blend
# duration, r9d flags. 0x11707d0 sets the motion network (SubNetwork motiontasks; CTaskMotionPed at 0x191270b),
# 0x1171d60 the task network (slot b9fcbe75, SubNetwork af53ded1; CTaskJump at 0x19dd634, cleared through 0x1172c40)
# and 0x1172cc0 the secondary task network (slot c9b4499c, SubNetwork d6b53085; [rsp+0x28] &filter id; the scripted
# animation task). Every ped's calls are recorded.
hook mv_motionnet 11707d0
  pre regs
  pre ret rsp 8
  max_calls_per_frame 16
hook mv_tasknet 1171d60
  pre regs
  pre ret rsp 8
  max_calls_per_frame 16

# A task's move network helper creates the player ped's network player (helper +0x10) of a network definition
# (id = joaat of the .mrf name): 0x162d250(helper, ped, &id), and 0x162d150(helper, ped, ...) with generictask
# (id at .data 0x44c2374), which then sets it as the ped's task network. The new network players go into the set
# `nps` until their destructor 0x15e1c90 (vtable .rdata 0x2699910) runs: the parameter hooks record every call on a
# helper that holds one, whichever task drives it.
hook mv_create 162d250
  when rdx == [[img+0x434a958]+8]
  keep_post nps [@rcx+0x10]
  pre regs
  pre ret rsp 8
  pre id r8 4
  post np @rcx+0x10 8
  max_calls_per_frame 16
hook mv_create_generic 162d150
  when rdx == [[img+0x434a958]+8]
  keep_post nps [@rcx+0x10]
  pre regs
  pre ret rsp 8
  pre id img+0x44c2374 4
  post np @rcx+0x10 8
  max_calls_per_frame 16
hook mv_np_free 15e1c90
  when rcx in nps
  drop nps rcx
  pre regs
  max_calls_per_frame 16
hook mv_secondarynet 1172cc0
  pre regs
  pre ret rsp 8
  max_calls_per_frame 16
