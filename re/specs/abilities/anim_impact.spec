# The hero's AnimImpactEventManager (ClassInfo 0xae905c0, vtable 0x539b738, 0x1728 bytes; docs/log/claude-wam.md):
# every call of its own functions with the component before and after, and the answers of the engine calls they
# make (callers restricted to the component's code 0xaf4000-0xafa000), for tests/melee/anim_impact_replay.cpp.
# Drive: air combos (the air_combo pad), the swing kick pad.

# ---- the component's functions
# vf0 Init(init data rdx 0x1c): impacts from the clip's SyncedAnimImpactEvents; d<i>/t<i> the ImpactData objects
# (SyncedAnimImpactDataHero 0xf8 bytes, the type record) of impacts 0..2 (absent when the impact has none).
hook ai_init af44e0
  pre  regs
  pre  comp   rcx 0x1728
  pre  init   rdx 0x1c
  post comp   @rcx 0x1728
  post d0     [@rcx+0x198] 0xf8
  post t0     [@rcx+0x1a0] 0x10
  post d1     [@rcx+0x2f0] 0xf8
  post t1     [@rcx+0x2f8] 0x10
  post d2     [@rcx+0x448] 0xf8
  post t2     [@rcx+0x450] 0x10
# Reload 0xaf80f0 (HeroStateMeleeTweakSync / Synced / Unsynced on a clip change).
hook ai_reload af80f0
  pre  regs
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
  post d0     [@rcx+0x198] 0xf8
  post t0     [@rcx+0x1a0] 0x10
  post d1     [@rcx+0x2f0] 0xf8
  post t1     [@rcx+0x2f8] 0x10
# Batch update (ClassInfo +0x18): list rcx, count edx, dt xmm2.
hook ai_batch af4b70
  pre  regs
  pre  list   rcx count:edx:8 0x100
  pre  c0     [rcx] 0x1728
  post c0     entry:[rcx] 0x1728
hook ai_track af8f30
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_fire af8cb0
  pre  regs
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_dmg af8430
  pre  regs
hook ai_pend af8640
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_hit af55e0
  pre  regs
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_tgt af61f0
  pre  regs
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_gate af9be0
  pre  regs
  post regs
hook ai_near af7280
  pre  regs
  post regs
hook ai_msg1 af7bd0
  pre  regs
  pre  msg    rdx 0x200
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_msg2 af7a10
  pre  regs
  pre  msg    rdx 0x160
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728
hook ai_end af4a70
  pre  regs
  pre  comp   rcx 0x1728
hook ai_remove af6010
  pre  regs
hook ai_kind af7d50
  pre  regs
  pre  comp   rcx 0x1728
  post comp   @rcx 0x1728

# ---- engine calls made by the component (callers 0xaf4000-0xafa000)
hook ai_h 29bd7b0
  callers af4000-afa000
  pre  h      rcx 4
  post regs
hook ai_clip 28cc1a0
  callers af4000-afa000
  pre  regs
  post regs
  post node   rax 0x408
hook ai_gtime 28cc750
  callers af4000-afa000
  pre  regs
  post regs
hook ai_grate 28cc700
  callers af4000-afa000
  pre  regs
  post regs
hook ai_cfgclip 28ce180
  callers af4000-afa000
  pre  regs
  post out    entry:rdx 4
hook ai_res 28b6720
  callers af4000-afa000
  pre  regs
  post regs
hook ai_hget 28d2480
  callers af4000-afa000
  pre  regs
  post out    entry:rdx 4
hook ai_cfg 3256630
  callers af4000-afa000
  pre  regs
  post ctx    @rcx 0x10
  post ents   [@rcx] count:d[@rcx+8]:32 0x400
hook ai_cfgf 3256e90
  callers af4000-afa000
  pre  regs
  post regs
hook ai_move fbe2c0
  callers af4000-afa000
  pre  h      rcx 4
  post regs
  post move   rax 0x1c0
  post def    [rax+0x90] 0x460
hook ai_699 699ec0
  callers af4000-afa000
  pre  regs
  post regs
  post obj    rax 0x30
hook ai_st1 af4e20
  callers af4000-afa000
  post regs
hook ai_st2 af4f20
  callers af4000-afa000
  post regs
hook ai_st3 af4ea0
  callers af4000-afa000
  post regs
hook ai_acc 16eded0
  callers af4000-afa000
  pre  regs
  post regs
hook ai_comp 29bea20
  callers af4000-afa000
  pre  regs
  post regs
hook ai_comp2 29bd860
  callers af4000-afa000
  pre  regs
  post regs
hook ai_actor 28a8970
  callers af4000-afa000
  pre  h      rcx 4
  post regs
hook ai_add 28a42c0
  callers af4000-afa000
  pre  regs
  pre  init   r8 0x80
  post regs
  post hd     rax+0x1c 4
hook ai_pause 342a450
  callers af4000-afa000
  pre  regs
  pre  v      r9 12
hook ai_unpause 342a0e0
  callers af4000-afa000
  pre  regs
hook ai_rootm 28d79e0
  callers af4000-afa000
  pre  regs
  post out    entry:rdx 0x30
hook ai_loc 2b16f60
  callers af4000-afa000
  pre  regs
  post regs
hook ai_jnt 2b16f20
  callers af4000-afa000
  pre  regs
  post regs
hook ai_locm 2b15fe0
  callers af4000-afa000
  pre  regs
  post m      entry:rdx 0x40
hook ai_jntm 2b15c40
  callers af4000-afa000
  pre  regs
  post m      entry:rdx 0x40
hook ai_jntm2 2b15dc0
  callers af4000-afa000
  pre  regs
  post m      entry:rdx 0x40
hook ai_mloc 2afcb10
  callers af4000-afa000
  pre  regs
  post regs
  post rec    rax 0x10
hook ai_mjnt 2afca60
  callers af4000-afa000
  pre  regs
  post regs
  post rec    rax 0x10
hook ai_msg 2a3eea0
  callers af4000-afa000
  pre  regs
  post regs
hook ai_msgb 2a3e920
  callers af4000-afa000
  pre  regs
  post regs
hook ai_sound 3361a80
  callers af4000-afa000
  pre  regs
hook ai_rumble 9cc870
  callers af4000-afa000
  pre  regs
  pre  arg    r8 0x18
hook ai_wamhit fb8d00
  callers af4000-afa000
  pre  regs
hook ai_send 3409b40
  callers af4000-afa000
  pre  regs
