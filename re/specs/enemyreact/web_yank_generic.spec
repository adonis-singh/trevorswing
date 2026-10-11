# The next yank take: what HTM +0x268 was asked and answered, HeroStateWebYankGeneric (ClassInfo 0xb2418a0, 0x330 bytes) and
# its Local (0xb2419a0, 0x3f8), and the enemy's side (BotStateWebYank, BotStateWebYankMarker). docs/re/web-yank.md. Record with
# synced_throw.spec (HTM +0x268 / +0x480, HeroStateSyncedThrow), health.spec and testset/state.spec. Aim: a hunter that HOLDS A WEAPON
# in an alert / shooting state, and Y held 1.5 s on him in a fight (fight.py's yhold); the unarmed ones took kind 0x5c.
# HTM +0x268's stack arguments (the location pointer and the Local's +0x170 byte); the rest of its hook is in synced_throw.spec.
hook st_tm268 110d4b0
  pre  stack rsp+0x28 0x10
# The yank kind (YankType 0x1460ac0, the kind HTM +0x268 gets) and the reaction manager's side of HTM +0x268.
hook wy_kind 1460ac0
  pre  regs
  post regs
hook wy_resolve 69b000
  pre  regs
  post regs
  post kind @r9 4
hook wy_kindok 69bec0
  pre  regs
  post regs
hook wy_packet 69a3d0
  pre  regs
  post regs
# The reaction record: the two descriptors the choice reads at +0x2b8 / +0x2c8 (their vtable and fields; the AR_* tag test is vf +0x40).
hook wy_record 69ae40
  pre  regs
  post regs
  post rec @rdx 0x2d0
  post desc2b8 [@rdx+0x2b8] 0x100
  post desc2c8 [@rdx+0x2c8] 0x100
# HeroStateWebYankGeneric: the data TM +0x268 built, OnEnter / OnExit, the base's OnEnter and the target markers it creates.
hook wyg_data 12b2110
  pre  regs
  post regs
  post data @rcx 0x90
hook wyg_enter 12b09b0
  pre  regs
  pre  self rcx 0x330
  pre  a_rdx rdx 0x90
  post regs
  post self @rcx 0x330
hook wyg_exit 12b0ea0
  pre  regs
  pre  self rcx 0x330
  post regs
  post self @rcx 0x330
hook wyb_enter 12a4f70
  pre  regs
  pre  self rcx 0x330
  pre  a_rdx rdx 0x90
  post self @rcx 0x330
# One marker per target location: 0x28a42c0(target entity, class 0xae3dbd0, descriptor) from inside OnEnter only.
hook wyg_marker 28a42c0
  callers 12b09b0-12b0ea0
  pre  regs
  pre  target rcx 0x100
  pre  desc r8 0x80
  post regs
  post marker rax 0x160
hook wygl_enter 12b2300
  pre  regs
  pre  self rcx 0x3f8
  pre  a_rdx rdx 0x90
  post regs
  post self @rcx 0x3f8
hook wygl_check 12b2490
  pre  regs
  pre  self rcx 0x3f8
  # the two debug bytes CheckTransitions tests (the whip request is only made when the first is nonzero); and the wam / camera objects of its fc7740 query
  pre  dbg81 img+0x99e8081 0x1
  pre  dbgpull img+0xb23f384 0x1
  pre  cache_objs [rcx+0x128] 0x230
  post regs
  post self @rcx 0x3f8
hook wygl_exit 12b23c0
  pre  regs
  pre  self rcx 0x3f8
  post self @rcx 0x3f8
hook wygl_batch_a 12b2d70
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x3f8
  post first [@rcx] 0x3f8
hook wygl_batch_b 12b2e30
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x3f8
  post first [@rcx] 0x3f8
# The enemy: BotStateWebYank (0xad6fa10, 0x398 bytes; vtable slots 10 / 12 / 13 / 14, ClassInfo batch 0x3eb6f0) and the
# BotStateWebYankMarker (0xae3dbd0, 0x160 bytes; batches 0x8a20a0 / 0x8a2960). The bots' states do not enter through 0x3673ab0
# (state.spec's state_enter saw only the hero), so these are the only enemy-side records until the bot base OnEnter is found.
hook bwy_vf10 8a6580
  pre  regs
  pre  self rcx 0x398
  post self @rcx 0x398
hook bwy_vf12 8a6830
  pre  regs
  pre  self rcx 0x398
  post self @rcx 0x398
hook bwy_vf13 3bd110
  pre  regs
  pre  self rcx 0x398
  post self @rcx 0x398
hook bwy_vf14 3eff80
  pre  regs
  pre  self rcx 0x398
  post self @rcx 0x398
hook bwy_batch 3eb6f0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x398
  post first [@rcx] 0x398
hook bwm_batch_a 8a20a0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x160
hook bwm_batch_b 8a2960
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x160
# The weapon: the objects a yanked weapon would be (SyncedPickupWebYank 0xaeae5e0, ClassInfo +0x00 0xc3f330) and the hero's
# collectible / to-me yank states (HeroStateWebYankCollectible 0xb2407a0: OnEnter via ClassInfo +0x00 0x12a98e0;
# HeroStateSyncedWebYankToMe 0xb23e510: 0x1278660). A weapon grab that spins the weapon would enter one of these.
hook wyc_batch 12a98e0
  pre  regs
  pre  list rcx 0x20
hook wytm_batch 1278660
  pre  regs
  pre  list rcx 0x20
hook spw_batch c3f330
  pre  regs
  pre  list rcx 0x20

# Round seven: the engine answers of HeroStateWebYankGeneric's Local check (0x12b2490), which no take records. Add to the next whip take.
hook wygl_req_init 145fcc0
  callers 12b2490-12b2c61
  post req rcx 0x10
hook wygl_req_fill 1460790
  callers 12b2490-12b2c61
  pre  regs
  pre  req rcx 0x10
  post req @rcx 0x10
hook wygl_whip_kind 1460560
  callers 12b2490-12b2c61
  pre  regs
  post regs
hook wygl_wam_query fc7740
  callers 12b2490-12b2c61
  pre  regs
  pre  q rdx 0x40
  post regs
  post q @rdx 0x40
hook wygl_wam_timing fc9250
  callers 12b2490-12b2c61
  pre  regs
  post regs
  post timing @rdx 0x40
hook wygl_trans 119fb80
  callers 12b2490-12b2c61
  pre  regs
  post regs
