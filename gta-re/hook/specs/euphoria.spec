# Euphoria (NaturalMotion) agents (docs/re-gta/euphoria.md). Engine [img+0x4f45dd8]: +0x1c0 the 32 agent characters by
# id, +0xb0 free-id count, +0xb8 active list (count +0x1b8). Character (0x2880 B, ctor 0x2120b70): +0x262c agent id,
# +0x2718 incoming transforms (+0x2728 status, +0x272c count). Behaviour (vtable slots: vf2 activate, vf3 deactivate,
# vf5 tick, vf6 parameter update): +8 id (0x29490c0 names), +0x20 character. The held hooks dump tls_block, the
# thread's TLS block address (held_step.h).
watch nm_engine [img+0x4f45dd8] 0x340
# 0x2114060 fragInstNM vf32: takes a free agent id (inst +0xd0), builds the character and its behaviours (0x217dd40)
# and seeds the incoming transforms from the skeleton.
hook nm_activate 2114060
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre inst rcx 0x100
  pre stack rsp 0x800
  keep nm_thread [teb+0x48]
  max_calls_per_frame 4
# 0x12c880: the timeGetTime thunk (jmp [img+0x5121f0c]) on the activation's thread; the agent's random seed (0x2120eeb).
hook nm_time 12c880
  when [teb+0x48] in nm_thread
  post regs
# 0x2112cc0(inst, skeleton): the animated pose into the character's incoming transforms (from CPed ProcessPhysics).
hook nm_incoming 2112cc0
  pre regs
  max_calls_per_frame 8
# 0x213f9e0(behaviour): activation, inserted by priority into the character's active list.
hook nm_behaviour_on 213f9e0
  pre regs
  pre behaviour rcx 0x40
  pre stack rsp 0x800
  max_calls_per_frame 64
# 0x2112c50(ragdoll inst, message name, params): GTA's message post (fragInstNM). Hashes the name (h*0x1003f + c),
# takes the character [engine+0x1c0+8*inst+0xd0] and, when character +0x2614 is 1..12, tail-jumps to the dispatcher
# 0x2169fc0(character, hash, params), which calls the handler of the reflection entry with that hash.
hook nm_post 2112c50
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre name rdx 0x40
  pre params r8 0x100
  max_calls_per_frame 64
hook nm_message 2169fc0
  pre regs
  max_calls_per_frame 64
# catchFall vf6: its parameters from a message; the stack gives the path from GTA's NM tasks (0x1711d80-0x175a7d0).
hook nm_params_catchfall 214aef0
  pre regs
  pre stack rsp 0x400
  max_calls_per_frame 8
# 0x2116e00(engine, dt): the pre-step. 0x2116fd0(engine, dt): the step of the active characters (the behaviour
# scheduler 0x217f440, then the character step 0x21275c0 per character).
hook nm_prestep 2116e00
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  max_calls_per_frame 8
hook nm_step 2116fd0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  max_calls_per_frame 8
hook nm_char_step 21275c0
  pre regs
  max_calls_per_frame 16
# Behaviour ticks (vf5, gta-re/nm_tables.py behaviours): which behaviours run, in which order.
hook nm_tick_dynamicbalancer 21bd050
  pre regs
  max_calls_per_frame 4
hook nm_tick_bodybalance 219a7e0
  pre regs
  max_calls_per_frame 4
hook nm_tick_catchfall 21abc00
  pre regs
  max_calls_per_frame 4
hook nm_tick_headlook 21d11a0
  pre regs
  max_calls_per_frame 4
hook nm_tick_staggerfall 2210dc0
  pre regs
  max_calls_per_frame 4
hook nm_tick_rolldownstairs 21f2320
  pre regs
  max_calls_per_frame 4
hook nm_tick_injuredonground 21d8410
  pre regs
  max_calls_per_frame 4
hook nm_tick_bodywrithe 21a0180
  pre regs
  max_calls_per_frame 4
