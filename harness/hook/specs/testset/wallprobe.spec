# WallContourProbe (hero component, docs/re/wall-probe.md, owner attach-port). P = rcx; state dumps skip the
# component header (+0x48..+0x1ca8).
#
# Phase 0: clearance 0xf56700(P, dt xmm1) then collect 0xf4fd90(P) (the wall run also calls the collect).
# MoverStandard radius [[P+0x48]+0xf8]+0x78. A hook without post dumps writes no post record, and the replay
# needs it to bound the calls made inside.
hook wp_clear f56700
  pre  regs
  pre  st   rcx+0x48 0x1c60
  pre  rad  [[rcx+0x48]+0xf8]+0x78 4
  post st   @rcx+0x48 0x1c60
hook wp_collect f4fd90
  pre  st   rcx+0x48 0x1c60
  post st   @rcx+0x48 0x1c60
# Phase 3: 0xf56370(P) = wall state update 0xf56fe0(P, dt xmm1) + issue.
hook wp_wall f56fe0
  pre  regs
  pre  st   rcx+0x48 0x1c60
  post st   @rcx+0x48 0x1c60
hook wp_issue f56370
  post st   @rcx+0x48 0x1c60
# Engine answers inside the probe (callers: return addresses of the probe's own call sites, without the
# contour searches 0xf52650 and the contour collect 0xf55640).
hook pi_ray 2c006d0
  callers f516b0-f52361 f533ea-f53507 f62d70-f63342 f6290d-f62a73 f61836-f61837 f61946-f61947
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
hook pi_sweep 2c00900
  callers f51678-f523c7 f564f2-f56eb4 f62d58-f62e15 f61de5-f61e23
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
# 0x2c007d0(mgr, out, params, a, b, radius, move*).
hook wp_capsule 2c007d0
  callers f51270-f51271
  pre  a      r9 12
  pre  b      [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  pre  move   [rsp+0x38] 12
  post h      rax 4
# 0x2c00950(mgr, params, from, to, radius): answered in the call; HitList* in rax.
hook wp_now 2c00950
  callers f56a31-f56a59 f60b31-f60b32 f60da2-f60da3 f64cd7-f64cd8
  pre  from   r8 12
  pre  to     r9 12
  pre  rad    rsp+0x28 4
  post regs
  post hl     rax 0x10
  post hits   [rax] 0x100
hook sel_result 2beea10
  callers f4fe13-f4ff72 f53ba2-f54cb9 f556eb-f55a28 f55bde-f56c10 f63b15-f63b16 f639d4-f63a12 f63e5a-f63e5b f637ce-f63949
  pre  h      rcx 4
  post regs
  post h      @rcx 4
  post hl     rax 0x10
  post hits   [rax] 0x100
# 0x29bd7b0(&handle) in the contour collect 0xf55640: the object behind contour search +4 (bit 19 of its +0x78).
# Named as in state-machine.spec so the address gets no further hook.
hook fn_29bd7b0 29bd7b0
  callers f55780-f55781
  pre  h      rcx 4
  post regs
  post m78    rax+0x78 4
hook dh_ready 2beead0
  callers f56bfe-f56bff f63b05-f63b06 f63e49-f63e4a f637b8-f63934
  pre  h    rcx 4
  post regs
hook zip_cq_id 2bf17e0
  callers f53fd8-f553be f63be7-f63be8 f63ee8-f63ee9 f60b99-f60b9a
  pre  ret    rsp 8
  post id     @rdx 4
hook wrx_pos 29ba760
  callers f50108-f5680c f60573-f60574 f5fec4-f5fec5 f5de40-f5de41
  post regs
  post pos    rax 12
hook wr_cfg_dd60 107dd60
  callers f51e3a-f5679b
  pre  regs
  post ret    rax 0x100
# 0x1423c00(out, actor, &normal, angle, 0, 0): lane direction.
hook wp_lane 1423c00
  callers f51b8b-f51b8c
  pre  n      r8 12
  post out    @rcx 12

# WallHunter (cache+0x288, 0x2550 bytes; docs/re/wall-probe.md WallHunter). H = rcx; state dumps skip the
# header (+0x48..+0x2550).
# Batch A body 0xf64410(H, dt): collects + input update 0xf5d900. Inputs read from memory: actor transform,
# [cache+0x108] (anim component present), mover +0x2a0..+0x760, tracker +0x104..+0x11c and +0x76f.
hook wh_a f64410
  pre  st     rcx+0x48 0x2508
  pre  xf     [[rcx+0x10]] 0x40
  pre  anim   [rcx+0x48]+0x108 8
  pre  mv     [[rcx+0x48]+0xf8]+0x2a0 0x4c0
  pre  trk    [[rcx+0x48]+0x250]+0x104 0x18
  pre  trk76f [[rcx+0x48]+0x250]+0x76f 1
  post st     @rcx+0x48 0x2508
# Batch B 0xf5d3c0(list, n): issues; the first instance's state.
hook wh_b f5d3c0
  pre  regs
  pre  lst    rcx 0x10
  pre  st     [rcx]+0x48 0x2508
  post st     [@rcx]+0x48 0x2508
# Attach test 0xf60490(H, &point, &normal, &entity, dir*, vel*, range, force) (also in wallrun.spec).
hook tw_attach f60490
  pre  regs
  pre  stk    rsp 0x48
  pre  dir    [rsp+0x28] 12
  pre  vel    [rsp+0x30] 12
  pre  st     rcx+0x48 0x2508
  post regs
  post p      @rdx 12
  post n      @r8 12
  post h      @r9 4
  post st     @rcx+0x48 0x2508
# Engine answers inside WallHunter.
hook wrx_stick 144e060
  callers f5dad3-f5dad4
  post out    @rcx 12
  post mag    @r8 4
hook anim_q28cc260 28cc260
  callers f62033-f62034
  post regs
hook wrx_comp_860 29bd860
  callers f610e6-f61187 f61b6a-f61b6b
hook wrx_comp_a20 29bea20
  callers f610f1-f61192 f61b75-f61b76
# 0x13e21d0(component, out): HeroStateWallCrawlEnter frame.
hook wh_crawlxf 13e21d0
  callers f61b86-f61b87
  post out    @rdx 0x40
# 0x3525f20(actor, out, &p): fan origin through the platform.
hook wh_plat 3525f20
  callers f5d4e5-f5d4e6 f62206-f62207
  pre  p      r8 12
  post out    @rdx 12
# 0xf60c40 ImmediateWallCrawlAttachTest(H, &point, &entity, &origin, &dir, range) and 0xf64b70
# ValidatePointForWallCrawl(H, &pos, &off); 0x2bf1720(result, 0) is the entity record behind the crawl hit.
hook wh_crawl f60c40
  pre  regs
  pre  origin r9 12
  pre  dir    [rsp+0x28] 12
  pre  stk    rsp 0x38
  post regs
  post p      @rdx 12
  post e      @r8 4
hook wh_valid f64b70
  pre  pos    rdx 12
  pre  off    r8 12
  post regs
hook sel_hit 2bf1720
  callers f60dc3-f60dc4
  pre  regs
  post regs
  post info   rax 0x10
# Shape test (crawl clearance box): shape resolve 0x2cf5d60(&handle, handle & 0xffffff) in the create check of
# 0xf64410 and in the issue 0xf61460; hero config 0x107c610([cache+0x80], 6) and shape create
# 0x2ce6290(mgr, out, template, scale*, 0) in 0xf64410; shape cast 0x2c00760(mgr, out, params, shape, 0, xf*, to*,
# 2, name) in 0xf61460.
hook wh_shape 2cf5d60
  callers f64458-f64459 f61556-f61557
  pre  h      rcx 4
  post regs
  post obj    rax 0x100
hook wh_shapecfg 107c610
  callers f64487-f64488
  post regs
  post cfg    rax 0x10
hook wh_shapenew 2ce6290
  callers f6457e-f6457f
  pre  scale  r9 0x40
  post h      @rdx 4
hook wh_shapecast 2c00760
  callers f61721-f61722
  pre  xf     [rsp+0x28] 0x40
  pre  to     [rsp+0x30] 12
  post h      rax 4
# Nearest crawl cylinder 0xf5e050, per ledge path entry with an entity, path object and component:
# 0x29e7250(path rcx, &closest, &pos, &t, 0, 8) with the component in r14 (+0xa0 radius, +0xb0 flags) and the
# entity in rbx (+8 / +0xc the key words), then 0x310f410(path + 0x80, &dir, t).
hook wh_cylcps 29e7250
  callers f5e247-f5e248
  pre  rows   rcx 0x30
  pre  p      r8 12
  pre  comp   r14+0xa0 0x14
  pre  ent    rbx+8 8
  post out    @rdx 12
hook wh_cyltan 310f410
  callers f5e25f-f5e260
  post out    @rdx 12
