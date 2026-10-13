# The WAMCollisionFinder's BehindTarget pass and HeroStateMeleeIntoCollision (docs/log/claude-combatfix.md "Round three"): the
# finder's issue 0xfbfc60 and read 0xfbed60 with every answer the read takes from the collision service (so that
# port/wam/collision_finder.cpp's BehindTargetRead can be replayed: tests/wam/collision_finder_oracle.cpp has it against the exe on
# random inputs), and the state's own virtuals (the processor is 0x4f8 bytes, vtable 0x5449758). Load with
# data/scratch/claude/fight_min.spec. Drive: a ground fight beside walls and railings (fight:S or x@0.4*N next to a wall); MSM2
# enters the state 5 or 6 times in a 2-minute fight in the motor pool. None of these addresses is hooked by another spec under a
# name used here; the helpers are behind `callers` ranges (0x378800 and Coll_GetResult are called by the whole game).

# ---- the finder (0xde0 bytes; a record is 0x1b0 bytes: +0x10 the sweep handles, +0x60 the directions, +0xa0 the result)
hook cf_issue fbfc60
  pre  fin    rcx 0xde0
  pre  rec    rdx 0x1b0
  post rec    @rdx 0x1b0
hook cf_read fbed60
  pre  fin    rcx 0xde0
  pre  rec    rdx 0x1b0
  post rec    @rdx 0x1b0
# the issue's sweeps: Coll_IssueSweep(world, &out, request r8, &from r9, &to [rsp+0x20], radius [rsp+0x28], 2, name)
hook cf_sweep 2c00900
  callers fbfc60-fc03ad
  pre  regs
  pre  req    r8 0x20
  pre  from   r9 0xc
  pre  to     [rsp+0x20] 0xc
  pre  stk    rsp+0x28 0x10
  post out    @rdx 4
# the positions both halves read: the target's 0x378800 and the hero's 0x29ba760
hook cf_pos 378800
  callers fbed60-fbf893 fbfc60-fc03ad
  post pos    rax 0xc
hook cf_heropos 29ba760
  callers fbfc60-fc03ad
  post pos    rax 0xc
# the read's results: Coll_GetResult(&handle) (rax 0 without), then per result the first hit's fraction, position, normal, body, material
hook cf_result 2beea10
  callers fbed60-fbf893
  pre  handle rcx 4
  post regs
  post res    rax 0x10
  post hit    [rax] 0x40
hook cf_fraction 2bf1a80
  callers fbed60-fbf893
  post regs
hook cf_hitpos 2bf1a40
  callers fbed60-fbf893
  post pos    rax 0xc
hook cf_normal 2bf1960
  callers fbed60-fbf893
  post n      rax 0xc
hook cf_body 2bf1720
  callers fbed60-fbf893
  post regs
  post body   rax 0x10
hook cf_material 2bf1920
  callers fbed60-fbf893
  post regs
# what the target stands on: 0x35135e0(mover) (rax 0 without) and the matrix the read inverts
hook cf_ground 35135e0
  callers fbed60-fbf893
  post regs
  post g      rax 0x10
hook cf_inverse 3117860
  callers fbed60-fbf893
  pre  m      rdx 0x40
  post inv    @rcx 0x40

# ---- the state (HeroStateMeleeIntoCollision, 0x4f8 bytes: +0x458 the manager's handle, +0x45c the location type, +0x460 / +0x464
# the ground's and the body's handles, +0x468 / +0x474 / +0x480 the point, its normal and the move's direction in the world, +0x490
# the ground's transform, +0x4d0 / +0x4dc / +0x4e8 the same three in the ground's frame)
# vf11 0x124c280(state, data): data is the 0x67-byte MeleeIntoCollisionData (the query's record at +0x3f and +0x4b)
hook mic_enter 124c280
  pre  st     rcx 0x4f8
  pre  data   rdx 0x67
  post st     @rcx 0x4f8
# vf25 0x124c4c0(state): the direction, the anchor and the SyncedAnimManagerGame
hook mic_vf25 124c4c0
  pre  st     rcx 0x4f8
  post st     @rcx 0x4f8
# the anchor vf25 writes on the manager (+0xc08, 0x40 bytes) as its start 0x369cc80(manager, clock) sees it
hook mic_start 369cc80
  callers 124c4c0-124cbff
  pre  mgr    rcx 0xcb0
# 0x124d6a0(state): the point, normal and direction from the ground's frame into the world
hook mic_world 124d6a0
  pre  st     rcx 0x4f8
  post st     @rcx 0x4f8
# vf30 0x124cc00(state, &disp, &face, &flag): the frame's motion
hook mic_vf30 124cc00
  pre  regs
  pre  st     rcx 0x4f8
  post disp   @rdx 0xc
  post face   @r8 0xc
  post flag   @r9 1
# 0xfbbbc0(user, &record): the WAM user is told the place; 0xfc2a60(state, cache) after it
hook mic_user fbbbc0
  pre  regs
  pre  rec    rdx 0x28
hook mic_tail fc2a60
  pre  regs
# vf42 0x124cfb0 and the exits vf13 0x124c480 / vf20 0x124c4a0
hook mic_vf42 124cfb0
  pre  st     rcx 0x4f8
hook mic_exit 124c480
  pre  st     rcx 0x4f8
hook mic_vf20 124c4a0
  pre  st     rcx 0x4f8
