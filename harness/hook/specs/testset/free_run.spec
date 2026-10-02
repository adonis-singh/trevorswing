# HeroFreeRunTargeting (vtable 0x542aea0, 0x6328 bytes, hero cache +0x240): its four batch phases (registered by
# 0x11db80; rcx = component array, edx = count) and the engine calls the port's worlds answer (port/freerun,
# msm2/freerun.h, tests/freerun/free_run_test.cpp, docs/re/abilities/free-run.md). Callee hooks record only calls
# from the hunter (0x109c4f0-0x10a6370) unless noted.
hook fr_inputs 109c800
  pre  n      rdx 0
  pre  hunt   [rcx] 0x6328
  pre  frame  [[[rcx]+0x10]] 0x40
  pre  f7c4   [[[rcx]+0x48]+0xb8]+0x7c4 4
  post hunt   [@rcx] 0x6328
hook fr_search 109c4f0
  pre  n      rdx 0
  pre  hunt   [rcx] 0x6328
  pre  clock  img+0xc10e6f4 4
  post hunt   [@rcx] 0x6328
hook fr_sweeps 109c570
  pre  n      rdx 0
  pre  hunt   [rcx] 0x6328
  post hunt   [@rcx] 0x6328
hook fr_results 109c640
  pre  n      rdx 0
  pre  hunt   [rcx] 0x6328
  post hunt   [@rcx] 0x6328
# StickWorldDirection 0x144e060(out, actor, &mag, null, args) from Inputs 0x109d230.
hook fr_stick 144e060
  callers 109d230-109d660
  post out    @rcx 0xc
  post mag    @r8 4
# Config 0x10a06c0 (and its copy in 0x109f2f0): the FreeRunConfigOverrideVolume (0xb1f7c20) component's +0x48, else
# HeroTraversalConfig 0x107da50; the free-run block at +0x30, +0x158 indoors.
hook fr_ovvol 33ddbe0
  callers 109c4f0-10a6370
  post vol    rax 0x50
  post ov     [rax+0x48]+0x30 0x128
  post ovin   [rax+0x48]+0x158 0x128
hook fr_travcfg 107da50
  callers 109c4f0-10a6370
  post cfg    rax+0x30 0x128
  post cfgin  rax+0x158 0x128
# Bind 0xfa33f0(q, entry): q +0x00 entry, +0x08 LedgePath component, +0x10 curve transform (type 4, else 0); q is
# untouched when 0x34d2d20 does not resolve the entry's handle +0x34. Curves up to 128 points.
hook fr_bind fa33f0
  callers 109c4f0-10a6370
  pre  e      rdx 0
  pre  h      rdx+0x34 8
  pre  q      rcx 0x18
  post q      @rcx 0x18
  post comp   [@rcx+8] 0x90
  post owner  [[[@rcx+8]+0x10]] 0x80
  post R      [@rcx+0x10] 0xc0
  post pts    [[@rcx+0x10]+0x80] 0x600
  post spl    [[@rcx+0x10]+0x90] 0x30
  post coef   [[[@rcx+0x10]+0x90]] 0x1800
  post seg    [[[@rcx+0x10]+0x90]+0x10] 0x400
  post smp    [[@rcx+0x10]+0xa0] 0x400
# Entry refresh 0xfaa060 from Collect 0xfa2a90 and Score 0x10a3a50; its joint offset 0xf9bf20(component, &out),
# called only from 0xfa9d80 (every refresh, any caller).
hook fr_ref faa060
  callers fa2a90-fa2d70 10a3a50-10a41e0
  pre  e      rcx 0x44
  post e      @rcx 0x44
hook fr_joint f9bf20
  callers fa9e07-fa9e08
  post off    @rdx 0xc
# Not from 0x109e049 (melee vault) or 0x109edc0 (step-up): those loops resolve each candidate and drop the result.
hook fr_resolve 34d2d20
  callers 109c4f0-109e04e 109e04f-109edc5 109edc6-10a6370
  pre  h      rcx 8
  post ent    rax 0x10
# Component lookups (ClassInfo in rdx): markup 0xb1f0c00 (+0x1c, +0x12e..+0x133), LedgePath 0xb1f8b70 (+0x78
# flags, +0x87 kind), LedgeRef 0xb215be0 (+0x7c handle).
hook fr_comp 29bd860
  callers 109c4f0-10a6370
  pre  ci     rdx 0
  post comp   rax 0x140
hook fr_comp2 29bea20
  callers 109c4f0-10a6370
  pre  ci     rdx 0
  post comp   rax 0x140
hook fr_hcomp 29bd7b0
  callers 109c4f0-10a6370
  pre  h      rcx 4
  post comp   rax 0x140
hook fr_eid 34d2e50
  callers 109c4f0-10a6370
  pre  h      rcx 8
  post id     rax 4
hook fr_ent 28a8970
  callers 109c4f0-10a6370
  pre  id     rcx 4
  post ent    rax 0x10
  post R      [rax] 0x60
hook fr_pos 378800
  callers 109c4f0-10a6370
  post p      rax 0xc
# MarkupTarget 0x10a0a70 and PostProcessChainTarget 0x10a3150: the tracker's target 0xf2fde0, markup links
# 0xf0f1e0 (count) / 0xf0f150 (entity i, with its kind 4 path curve) / 0xf0f250 (links the id), the entity's handle
# 0x34d2b10 and LedgeRef_Build 0xfa5300(out, handle, t).
hook fr_tracker f2fde0
  callers 109c4f0-10a6370
  post t      rax 0
hook fr_links f0f1e0
  callers 109c4f0-10a6370
  pre  m      rcx 0
  post n      rax 0
hook fr_link f0f150
  callers 109c4f0-10a6370
  pre  m      rcx 0
  pre  i      rdx 0
  post ent    rax 0x10
  post R      [rax] 0xc0
  post pts    [[rax]+0x80] 0x300
  post spl    [[rax]+0x90] 0x30
  post coef   [[[rax]+0x90]] 0xc00
  post seg    [[[rax]+0x90]+0x10] 0x200
hook fr_linked f0f250
  callers 109c4f0-10a6370
  pre  m      rcx 0
  pre  id     rdx 0
  post r      rax 0
hook fr_ehandle 34d2b10
  callers 109c4f0-10a6370
  post h      rax 8
hook fr_lref fa5300
  callers 109c4f0-10a6370
  pre  regs
  post out    @rcx 0x44
# Validations: Coll_IssueSweep / Coll_IssueRay([0x9f57530], &h, query, from, to, radius, 2, name) -> &h; results
# Coll_GetResult 0x2beea10(&h) and CollResult_HitPosition 0x2bf1a40(result, 0) -> Vec3*.
hook fr_sweep 2c00900
  callers 109c4f0-10a6370
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  pre  rad    rsp+0x30 4
  pre  name   [rsp+0x40] 0x50
  post h      rax 4
hook fr_ray 2c006d0
  callers 109c4f0-10a6370
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  pre  name   [rsp+0x40] 0x50
  post h      rax 4
hook fr_result 2beea10
  callers 109c4f0-10a6370
  pre  h      rcx 4
  post r      rax 8
hook fr_hitpos 2bf1a40
  callers 109c4f0-10a6370
  pre  r      rcx 0
  post pos    rax 0xc
hook fr_dropoff f0c150
  callers 109c4f0-10a6370
  post r      rax 0
hook fr_indoor 14543b0
  callers 109c4f0-10a6370
  post r      rax 0
