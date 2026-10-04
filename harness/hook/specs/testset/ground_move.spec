# Ground locomotion (docs/re/abilities/ground-locomotion.md): HeroStateRun processor (0xb248790, 0x188) and driver
# RunLocal (0xb2488c0, 0x358); HeroStateIdle's own hooks are idle.spec.
# Every state function dumps its object before and after, the actor (matrix and the forward record at +0x78), the
# mover and the graph's root motion block (+0x540..+0x630: platform velocity +0x54c, root record +0x5b0..+0x624);
# the engine callees the motion reads (speed / steering configs, time in state, graph phase, speed approach, goto
# driver, obstacle push) are hooked with callers limited to Run code 0x12ff6f0-0x130a500 and Idle code
# 0x1360320-0x1365000. The rn_* hooks are the rest of the Run driver's engine callees (tests/state/run_test.cpp
# replays RunFrame, the transitions and OnEnter / OnExit on them); run_dmotion / run_dcheck / run_denter dump the
# memory those read: the HeroPointerCache slots, graph +0xa0 run bits, the avoid list (+0x174 flags, +0x178
# points, +0x184 count), [cache+0xb8] +0x800, the tracker (+0x2fc step, +0x32c sprint bonus), the MaryJane id
# ([cache+0x78] +0x98), TM +0x7d0, the alert (+0x68) and combat stance (+0x50) objects, and the globals stick min
# 0x99c1820, walk band and avoid tuning 0x99e8174..0x99e818f, avoid slow 0x99fd418 and crowd mode 0xb2488a4.
hook run_dmotion 1308910
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  pre  ft     img+0xc10e6e8 8
  pre  cache  [rcx+0x128] 0x330
  pre  gflags [[rcx+0x128]+0x50]+0xa0 0x10
  pre  avoid  [[rcx+0x128]+0x2c0]+0x174 0x14
  # 1306df5/1307259: signed count at +184, stride24; preserve raw header and reject >64/unreadable.
  pre  points [[[rcx+0x128]+0x2c0]+0x178] count:d[[[rcx+0x128]+0x2c0]+0x184]:36 0x900
  pre  tm800  [[rcx+0x128]+0xb8]+0x800 1
  pre  tracker [[rcx+0x128]+0x250]+0x2fc 0x34
  pre  mj     [[rcx+0x128]+0x78]+0x98 4
  pre  tm7d0  [rcx+0x110]+0x7d0 4
  pre  stickmin img+0x99c1820 4
  pre  tuning img+0x99e8174 0x1c
  pre  slow   img+0x99fd418 8
  pre  crowd  img+0xb2488a4 4
  post regs
  post drv    @rcx 0x358
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook run_dphaseb 130a1d0
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  clock  img+0xc10e6e0 8
  pre  interval img+0x99e8170 4
  post drv    @rcx 0x358
  post turning [[@rcx+0x128]+0x128]+0xc9a6 1
hook run_dupdate 1307c20
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  ft     img+0xc10e6e8 8
  post regs
  post drv    @rcx 0x358
hook run_speed 1307780
  pre  regs
  pre  drv    rcx 0x358
  pre  inp    r8 0x20
  post regs
  post drv    @rcx 0x358
hook run_facing 1303ab0
  pre  regs
  pre  drv    rcx 0x358
  pre  dir    r8 0xc
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  post regs
  post out    @rdx 0xc
  post drv    @rcx 0x358
hook run_motion 13030c0
  pre  regs
  pre  drv    rcx 0x358
  pre  dir    r8 0xc
  pre  args   rsp+0x28 0x20
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  post regs
  post out    @rdx 0xc
  post drv    @rcx 0x358
hook run_daction 1306c60
  pre  regs
  pre  drv    rcx 0x358
  pre  a      r8 0xc
  pre  b      r9 0xc
  post drv    @rcx 0x358
  post a      @r8 0xc
  post b      @r9 0xc
hook run_paction 12ff8e0
  pre  regs
  pre  proc   rcx 0x188
  pre  msg    rdx 0x420
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  cache  [rcx+0xf0] 0x330
  pre  enums  [[img+0x9e9ba70]+0x20] 0x900
  pre  gaitprefix [[img+0x9e9ba70]+0x20]-4 0x44
  pre  enumn  [img+0x9e9ba70]+0xc 4
  pre  avoid  [[rcx+0xf0]+0x2c0]+0x174 4
  pre  clock  img+0xc10e6e0 8
  pre  fxkeep img+0xb1f1a20 1
  post regs
  post proc   @rcx 0x188
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook run_plean 12ffdb0
  pre  regs
  pre  proc   rcx 0x188
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post regs
  post proc   @rcx 0x188
hook run_penter 12ff7a0
  pre  regs
  pre  proc   rcx 0x188
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  actor  [[rcx+0x10]] 0x80
  pre  cache  [rcx+0xf0] 0x330
  pre  enums  [[img+0x9e9ba70]+0x20] 0x900
  pre  gaitprefix [[img+0x9e9ba70]+0x20]-4 0x44
  pre  avoid  [[rcx+0xf0]+0x2c0]+0x174 4
  pre  clock  img+0xc10e6e0 8
  pre  fxkeep img+0xb1f1a20 1
  post proc   @rcx 0x188
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook run_pexit 12ff6f0
  pre  regs
  pre  proc   rcx 0x188
  pre  cache  [rcx+0xf0] 0x330
  post proc   @rcx 0x188
hook run_denter 13027c0
  pre  regs
  pre  drv    rcx 0x358
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  actor  [[rcx+0x10]] 0x80
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  pre  ft     img+0xc10e6e8 8
  pre  cache  [rcx+0x128] 0x330
  pre  gflags [[rcx+0x128]+0x50]+0xa0 0x10
  pre  avoid  [[rcx+0x128]+0x2c0]+0x174 0x14
  pre  points [[[rcx+0x128]+0x2c0]+0x178] count:d[[[rcx+0x128]+0x2c0]+0x184]:36 0x900
  pre  tm800  [[rcx+0x128]+0xb8]+0x800 1
  pre  tracker [[rcx+0x128]+0x250]+0x2fc 0x34
  pre  mj     [[rcx+0x128]+0x78]+0x98 4
  pre  tm7d0  [rcx+0x110]+0x7d0 4
  pre  stickmin img+0x99c1820 4
  pre  tuning img+0x99e8174 0x1c
  pre  slow   img+0x99fd418 8
  pre  crowd  img+0xb2488a4 4
  post drv    @rcx 0x358
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook run_dcheck 1302b90
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  cache  [rcx+0x128] 0x330
  pre  alert  [[rcx+0x128]+0x128]+0x68 8
  pre  stance [[rcx+0x128]+0x2a8]+0x50 4
  pre  avoid  [[rcx+0x128]+0x2c0]+0x174 0x14
  pre  crowd  img+0xb2488a4 4
  post regs
  post drv    @rcx 0x358
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook run_dexit 1302bf0
  pre  regs
  pre  drv    rcx 0x358
  pre  cache  [rcx+0x128] 0x330
  pre  restart img+0xb248890 0x14
  post drv    @rcx 0x358
  post restart img+0xb248890 0x14
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook gm_speedcfg 107c810
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_walkcfg 107cfb0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_sprintcfg 107ccb0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_steercfg 107c820
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_steerwalk 107cfe0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_steersprint 107ccc0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_timestate 3673d70
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_timephase 3673d20
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_graphphase 28cc750
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_approach 3113e30
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  pre  args   rsp+0x28 8
  post regs
hook gm_goto 10981d0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
hook gm_push f31e30
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  pre  a      rdx 0xc
  pre  b      r8 0xc
  pre  args   rsp+0x28 0x28
  post regs
  post a      @rdx 0xc
  post b      @r8 0xc
  post o1     [@rsp+0x28] 0xc
  post o2     [@rsp+0x30] 0xc
hook rn_tick 29ba030
  callers 12ff6f0-130a500
  pre  regs
hook rn_xform 3967b0
  callers 12ff6f0-130a500
  post m      @rdx 0x40
hook rn_lift 350d190
  callers 12ff6f0-130a500
  pre  lift   rdx 0xc
hook rn_mjid 1069310
  callers 12ff6f0-130a500
  post regs
hook rn_phaseage 3676890
  callers 12ff6f0-130a500
  post regs
hook rn_setphase 3676910
  callers 12ff6f0-130a500
  pre  regs
  # Native RCX is driver+144; the state-value timestamp is timer+4.
  post start  @rcx+4 4
hook rn_findcomp 29bea20
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_findcomp2 29bd860
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_halftest 29de910
  callers 12ff6f0-130a500
  post regs
hook rn_stick 1305460
  callers 12ff6f0-130a500
  pre  regs
  post v      @rdx 0xc
hook rn_stickmag 1136cb0
  callers 12ff6f0-130a500
  post regs
hook rn_stickmod f31670
  callers 12ff6f0-130a500
  pre  dir    rdx 0xc
  pre  stick  r8 4
  post dir    @rdx 0xc
  post stick  @r8 4
hook rn_inputmode 10bac40
  callers 12ff6f0-130a500
  post regs
hook rn_vf150 1305810
  callers 12ff6f0-130a500
  post regs
hook rn_runbtn 1138aa0
  callers 12ff6f0-130a500
  post regs
hook rn_trackstep f33050
  callers 12ff6f0-130a500
  pre  regs
  post step   @rcx+0x2fc 4
hook rn_gate 144ec00
  callers 12ff6f0-130a500
  pre  dir    rdx 0xc
  post regs
hook rn_entity 28a8970
  callers 12ff6f0-130a500
  post regs
  post xf     [rax] 0x40
hook rn_anglemin 1097fd0
  callers 12ff6f0-130a500
  post regs
hook rn_anglemax 1097fc0
  callers 12ff6f0-130a500
  post regs
hook rn_fxblocked 109c240
  callers 12ff6f0-130a500
  post regs
hook rn_bump 418b20
  callers 12ff6f0-130a500
  pre  regs
hook rn_wallok 351f0e0
  callers 12ff6f0-130a500
  post regs
hook rn_wallpoint 351f080
  callers 12ff6f0-130a500
  post p      @rdx 0xc
hook rn_wallended 10917e0
  callers 12ff6f0-130a500
  pre  regs
hook rn_drift f1d0f0
  callers 12ff6f0-130a500
  post v      @rdx 0xc
hook rn_member 3093b20
  callers 12ff6f0-130a500
  pre  regs
  post idx    rax 1
hook rn_write 3505730
  callers 12ff6f0-130a500
  pre  regs
  pre  val    r8 0x10
hook rn_send 3678bf0
  callers 12ff6f0-130a500
  pre  regs
hook rn_sendupd 3678e20
  callers 12ff6f0-130a500
  pre  regs
  # Native gate reads type+1c1/packet+434 before clock-dependent driver+108 writes.
  pre  packet rdx 0x438
  pre  type   [rdx] 0x2c8
  pre  clock  img+0xc10e6e0 8
hook rn_trav 107e070
  callers 12ff6f0-130a500
  post mom    rax+0x1cc0 0x10
hook rn_timers 11a12d0
  callers 12ff6f0-130a500
  pre  regs
hook rn_sprint 1060780
  callers 12ff6f0-130a500
  pre  regs
hook rn_effon 10f8140
  callers 12ff6f0-130a500
  pre  regs
hook rn_effoff 10f7600
  callers 12ff6f0-130a500
  pre  regs
hook rn_effwant 112d700
  callers 12ff6f0-130a500
  post regs
hook rn_movervel 350f0e0
  callers 12ff6f0-130a500
  post v      @rdx 0xc
hook rn_camera 144d8a0
  callers 12ff6f0-130a500
  post regs
  post v      @rdx 0xc
hook rn_request 28c8f30
  callers 12ff6f0-130a500
  pre  req    r8 0x1c
  post regs
  post f      @rdx 0xc
hook rn_tbloverride 1452450
  callers 12ff6f0-130a500
  post regs
  post tbl    rax 0x48
hook rn_tblmgr 10bac20
  callers 12ff6f0-130a500
  post regs
  post tbl    rax 0x48
hook rn_tblbase 107ca30
  callers 12ff6f0-130a500
  post regs
  post tbl    rax 0x48
hook rn_full 10badb0
  callers 12ff6f0-130a500
  post regs
  pre  modes  rcx+0xec4 0xc
hook rn_cut 10a7a00
  callers 12ff6f0-130a500
  post regs
  pre  hits   rcx+0x4c 4
hook rn_nearend 28cb900
  callers 12ff6f0-130a500
  post regs
hook rn_gevent 28cb8c0
  callers 12ff6f0-130a500
  post regs
hook rn_combat 115c720
  callers 12ff6f0-130a500
  post regs
hook rn_avail 32580f0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_gaitidx 30bcfd0
  callers 12ff6f0-130a500
  post regs
hook rn_clipresolve 28ce180
  callers 12ff6f0-130a500
  pre  regs
  post h      @rdx 4
hook rn_cliplookup 28b6720
  callers 12ff6f0-130a500
  post regs
  post inst   rax 0x408
hook rn_cready 28d7b40
  callers 12ff6f0-130a500
  post regs
hook rn_crelease 28cc150
  callers 12ff6f0-130a500
  pre  regs
hook rn_cvar 28f3b50
  callers 12ff6f0-130a500
  pre  regs
hook rn_cenum 28dafe0
  callers 12ff6f0-130a500
  pre  regs
hook rn_evtimes 3256a00
  callers 12ff6f0-130a500
  pre  regs
  post regs
  post out    @r8 0x10
hook rn_evtime 3256ed0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_track 32577b0
  callers 12ff6f0-130a500
  post regs
hook rn_cfg 3256dd0
  callers 12ff6f0-130a500
  post regs
  post rec    rax 0x10
hook rn_decode 30a38f0
  callers 12ff6f0-130a500
  post ev     @rcx+0x144 8
hook rn_ready 115e000
  callers 12ff6f0-130a500
  post regs
hook rn_tmbusy 113b030
  callers 12ff6f0-130a500
  post regs
hook rn_death 112eb90
  callers 12ff6f0-130a500
  post regs
hook rn_swim 112ede0
  callers 12ff6f0-130a500
  post regs
hook rn_drag 11210b0
  callers 12ff6f0-130a500
  post regs
hook rn_fallvel 1137960
  callers 12ff6f0-130a500
  post v      @rdx 0xc
hook rn_fall 1103dc0
  callers 12ff6f0-130a500
  pre  regs
  pre  vel    rdx 0xc
  pre  req    r9+0x98 1
  post regs
hook rn_captured 1119ae0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_tmrun 11035c0
  callers 12ff6f0-130a500
  post regs
hook rn_pickup 112fb30
  callers 12ff6f0-130a500
  post regs
hook rn_tm113b8b0 113b8b0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_place 1130920
  callers 12ff6f0-130a500
  post regs
hook rn_perch 112d740
  callers 12ff6f0-130a500
  post regs
hook rn_tm1c0 110aa60
  callers 12ff6f0-130a500
  post regs
hook rn_parry 11064e0
  callers 12ff6f0-130a500
  post regs
hook rn_tm1f8 110af30
  callers 12ff6f0-130a500
  post regs
hook rn_bot 1121890
  callers 12ff6f0-130a500
  post regs
hook rn_tm170 1108b50
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_tm688 112d0b0
  callers 12ff6f0-130a500
  post regs
hook rn_yank 110dd50
  callers 12ff6f0-130a500
  post regs
hook rn_zip 111b670
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_linefire 110c8a0
  callers 12ff6f0-130a500
  post regs
hook rn_jump 1305920
  callers 12ff6f0-130a500
  post regs
hook rn_roll 11048d0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_tm98 1103c90
  callers 12ff6f0-130a500
  post regs
hook rn_tm720 112f8f0
  callers 12ff6f0-130a500
  post regs
hook rn_beam 112d910
  callers 12ff6f0-130a500
  post regs
hook rn_wallengage 112b6c0
  callers 12ff6f0-130a500
  post regs
hook rn_yankcoll 110c770
  callers 12ff6f0-130a500
  post regs
hook rn_tm330 1114d00
  callers 12ff6f0-130a500
  post regs
hook rn_timepassed 1135fd0
  callers 12ff6f0-130a500
  post regs
hook rn_wallrun 1127070
  callers 12ff6f0-130a500
  post regs
hook rn_strafe 112e790
  callers 12ff6f0-130a500
  post regs
hook rn_strafestand 112e950
  callers 12ff6f0-130a500
  pre  data   rdx 0x16
  post regs
hook rn_aimprefire 110f4e0
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_tm113b4e0 113b4e0
  callers 12ff6f0-130a500
  post regs
hook rn_blocked 1103a90
  callers 12ff6f0-130a500
  post regs
hook rn_idle 1103080
  callers 12ff6f0-130a500
  pre  args   rsp+0x28 0x20
  pre  dir    [rsp+0x38] 0xc
  post regs
hook rn_lookyaw f67540
  callers 12ff6f0-130a500
  post regs
hook rn_lookpitch f67530
  callers 12ff6f0-130a500
  post regs
hook rn_lookrefresh f68eb0
  callers 12ff6f0-130a500
  pre  regs
hook rn_graphupd 28ce350
  callers 12ff6f0-130a500
  pre  regs
hook rn_setcombat 115ca20
  callers 12ff6f0-130a500
  pre  regs
hook rn_tsm 3678de0
  callers 12ff6f0-130a500
  post regs
hook rn_msginit 3536d00
  callers 12ff6f0-130a500
  pre  dir    r8 0xc
hook rn_initdrv 119f2a0
  callers 12ff6f0-130a500
  pre  regs
hook rn_msgtype 3505f00
  callers 12ff6f0-130a500
  post regs
hook rn_drifthandle 28a42c0
  callers 12ff6f0-130a500
  post regs
  post h      rax+0x1c 4
hook rn_subscribe 29b9ef0
  callers 12ff6f0-130a500
  pre  s      rdx 0x30
hook rn_baseenter 3678b70
  callers 12ff6f0-130a500
  pre  regs
hook rn_enterdir 35365e0
  callers 12ff6f0-130a500
  post v      @rcx 0xc
hook rn_timerson 119f570
  callers 12ff6f0-130a500
  pre  regs
hook rn_timerson2 119f540
  callers 12ff6f0-130a500
  pre  regs
hook rn_timertag f1ec90
  callers 12ff6f0-130a500
  pre  regs
hook rn_isa 29ba530
  callers 12ff6f0-130a500
  post regs
hook rn_baseexit 119f330
  callers 12ff6f0-130a500
  pre  regs
hook rn_releasedrift 29bd730
  callers 12ff6f0-130a500
  pre  regs
hook rn_htt1 f33110
  callers 12ff6f0-130a500
  pre  regs
hook rn_htt2 f33280
  callers 12ff6f0-130a500
  pre  regs
hook rn_htt3 f332d0
  callers 12ff6f0-130a500
  pre  regs
hook rn_htt4 f32890
  callers 12ff6f0-130a500
  pre  regs
hook rn_mmexit 350c8e0
  callers 12ff6f0-130a500
  pre  regs
hook rn_graphu 28cc260
  callers 12ff6f0-130a500
  pre  regs
  post regs
hook rn_graphtag 28ce990
  callers 12ff6f0-130a500
  pre  regs
hook rn_graphint 28ceaf0
  callers 12ff6f0-130a500
  pre  regs
hook rn_graphfloat 28cebc0
  callers 12ff6f0-130a500
  pre  regs
hook rn_dt 29ba820
  callers 12ff6f0-130a500
  post regs
hook rn_graphvarf 28d2a10
  callers 12ff6f0-130a500
  pre  regs
  post v      @rdx 4
hook rn_shared 107df40
  callers 12ff6f0-130a500
  post rate   rax+0xd90 4
  post drag   rax+0x8b0 0x18
hook rn_layerdur 28cc330
  callers 12ff6f0-130a500
  post regs
hook rn_layerphase 28cc7a0
  callers 12ff6f0-130a500
  post regs
hook rn_rootspeed 28cc530
  callers 12ff6f0-130a500
  post regs
hook rn_vf31 1301bf0
  callers 12ff6f0-130a500
  pre  regs
  post regs
  post inst   rax 0x408
hook rn_vf32 1301c40
  callers 12ff6f0-130a500
  post regs
  post vc     rax 0x18
hook rn_variant 1eff7d0
  callers 12ff6f0-130a500
  pre  regs
  post v      rax 0x10
hook rn_random 307ec20
  callers 12ff6f0-130a500
  post regs
hook rn_weapon 115c6e0
  callers 12ff6f0-130a500
  post regs
hook rn_instance 28cc1a0
  callers 12ff6f0-130a500
  pre  regs
  post regs
  post inst   rax 0x408
hook rn_pintag 28daca0
  callers 12ff6f0-130a500
  pre  regs
hook rn_pinvalue 28db0d0
  callers 12ff6f0-130a500
  pre  regs
hook rn_release 28cadb0
  callers 12ff6f0-130a500
  pre  regs
hook rn_clipfx f16470
  callers 12ff6f0-130a500
  pre  regs
hook rn_stopdist f8fe00
  callers 12ff6f0-130a500
  post regs
hook rn_setrate 28ce590
  callers 12ff6f0-130a500
  pre  regs
hook rn_read 35051c0
  callers 12ff6f0-130a500
  pre  regs
  post regs
  post v      @r8 0x10
hook rn_movermove 35145b0
  callers 12ff6f0-130a500
  pre  regs
  pre  disp   rdx 0xc
  pre  facing r8 0xc
  post mover  @rcx 0x780
hook rn_local 28a5b60
  callers 12ff6f0-130a500
  post regs
hook rn_headlook 1459690
  callers 12ff6f0-130a500
  pre  regs
  pre  args   rsp+0x28 0x18
  # 0x1459729..0x1459761 overwrite these incoming output-pointer slots with clamp floats.
  post y      entry:[rsp+0x30] 4
  post p      entry:[rsp+0x38] 4
hook rn_fxparam 325e780
  callers 12ff6f0-130a500
  pre  regs
  pre  args   rsp+0x28 0x20
hook rn_fxparamoff 325e720
  callers 12ff6f0-130a500
  pre  regs
hook rn_fxbegin 32607e0
  callers 12ff6f0-130a500
  pre  regs
hook rn_fxend 32607f0
  callers 12ff6f0-130a500
  pre  regs
hook rn_sound 2a3eea0
  callers 12ff6f0-130a500
  pre  regs
  pre  args   rsp+0x50 0x10
hook rn_baseonenter 3673ab0
  callers 12ff6f0-130a500
  pre  regs
hook rn_baseonenter2 3673f60
  callers 12ff6f0-130a500
  pre  regs
hook rn_weapon2 115cb90
  callers 12ff6f0-130a500
  pre  regs
hook rn_herograph fbb0a0
  callers 12ff6f0-130a500
  pre  regs
hook rn_baseonexit 3674a80
  callers 12ff6f0-130a500
  pre  regs
hook rn_fxstop1 325e710
  callers 12ff6f0-130a500
  pre  regs
hook rn_fxstop2 325e700
  callers 12ff6f0-130a500
  pre  regs
hook rn_releasecls 28cae60
  callers 12ff6f0-130a500
  pre  regs
hook rn_restartlayer 28cb150
  callers 12ff6f0-130a500
  pre  regs
