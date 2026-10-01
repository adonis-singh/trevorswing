# HeroStateScaledAnimToLedge (processor 0xb238de0, 0x2d8; driver Local 0xb2390e0, 0x190; Jump variant 0xb238ee0)
# and TransitionLedgeGrab 0x1110150 (HTM +0x2b0). Every state function with the processor or driver dumped before
# and after, and every engine callee reached from them (callers limited to the state's code) with its registers
# and 0x40 bytes at its rdx and r8 pointers before and after. Ported math (Mat4_Mul, inverses, bases, atan2,
# RotateVector, Distance) is not hooked. Reader: tests/state/scaled_ledge_test.cpp.
hook sal_penter 121bc90
  pre  regs
  pre  proc   rcx 0x2d8
  pre  data   rdx 0x80
  post proc   @rcx 0x2d8
hook sal_pbatch 121c300
  pre  regs
hook sal_pclip 121c520
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_ptarget 121cc80
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
  post out    @rdx 0x40
hook sal_pbasis 121cd20
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
  post out    @rdx 0x40
hook sal_pgrab 121d400
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_plate 121def0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_pearly 121d890
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_pmid 121e530
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_phold 121dcb0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_ptail 121e9b0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_pexit 121c130
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_denter 121f490
  pre  regs
  pre  drv    rcx 0x190
  pre  data   rdx 0x80
  post regs
  post drv    @rcx 0x190
hook sal_dcheck 121f7b0
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dexit 121f740
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dcam 121ff90
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dvf20 1220520
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dphA1 1220ba0
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dland 1220840
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_jenter 121ee30
  pre  regs
  pre  drv    rcx 0x190
  pre  data   rdx 0x80
  post regs
  post drv    @rcx 0x190
hook sal_jcheck 121ee60
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_jhelp 121f240
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_dvf5 121edc0
  pre  regs
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
hook sal_benter 12182b0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_bexit 12183f0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_bdenter 1218fe0
  pre  regs
  pre  drv    rcx 0x190
  post drv    @rcx 0x190
hook sal_bdexit 1219040
  pre  regs
  pre  drv    rcx 0x190
  post drv    @rcx 0x190
hook sal_bphB 12193c0
  pre  regs
  pre  drv    rcx 0x190
  post drv    @rcx 0x190
hook sal_ba00 1218a00
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_grab 1110150
  pre  regs
  pre  stk    rsp 0x40
  post regs
# Engine callees.
hook sal_proc_425ee0 425ee0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_aac7a0 aac7a0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_ab25e0 ab25e0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_ab51d0 ab51d0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_f1be40 f1be40
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_f9b220 f9b220
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_109d720 109d720
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_10a4a60 10a4a60
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_10ebec0 10ebec0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_119e120 119e120
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_119e8f0 119e8f0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_20defa0 20defa0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_20dfc10 20dfc10
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_20ed710 20ed710
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28b6720 28b6720
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28c7080 28c7080
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cb150 28cb150
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cbd40 28cbd40
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cbd60 28cbd60
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cc150 28cc150
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cc330 28cc330
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cc750 28cc750
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28ccbe0 28ccbe0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28ce180 28ce180
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28ce590 28ce590
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28cebc0 28cebc0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28d2480 28d2480
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_28da300 28da300
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29b9ef0 29b9ef0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29ba030 29ba030
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29ba730 29ba730
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29ba760 29ba760
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29bd860 29bd860
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_29bea20 29bea20
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2a3eea0 2a3eea0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2af4760 2af4760
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2bcdee0 2bcdee0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2bd6b90 2bd6b90
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2bd6bc0 2bd6bc0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2bd6cd0 2bd6cd0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2be4170 2be4170
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2beea10 2beea10
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2beead0 2beead0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2bf1a40 2bf1a40
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_2c00900 2c00900
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_3093c20 3093c20
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_309fe10 309fe10
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_30a38f0 30a38f0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_3256630 3256630
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_3256da0 3256da0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_3256e90 3256e90
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_32d1340 32d1340
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_32d1dc0 32d1dc0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_32d21a0 32d21a0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_34d2d20 34d2d20
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_35133c0 35133c0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_35145b0 35145b0
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_proc_3673d20 3673d20
  callers 121bc90-121ed00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f32890 f32890
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f33110 f33110
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f33280 f33280
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f332d0 f332d0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f3b840 f3b840
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f3ba10 f3ba10
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f3ba60 f3ba60
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f7bfc0 f7bfc0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f7df10 f7df10
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f7df50 f7df50
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_f9b220 f9b220
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_105f0e0 105f0e0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_1061090 1061090
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_119fac0 119fac0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_1209010 1209010
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_12189b0 12189b0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_1219c50 1219c50
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_121c460 121c460
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_121cb20 121cb20
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_121cb30 121cb30
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_121d180 121d180
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_121d260 121d260
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_12ded50 12ded50
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_12df2d0 12df2d0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_12f3430 12f3430
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_14543b0 14543b0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28a8970 28a8970
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28b6720 28b6720
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28cc150 28cc150
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28cc1a0 28cc1a0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28cc330 28cc330
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28cc750 28cc750
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28ce180 28ce180
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_28d79e0 28d79e0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29b9e80 29b9e80
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29b9ef0 29b9ef0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29ba760 29ba760
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29bd860 29bd860
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29bea20 29bea20
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29df9b0 29df9b0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29e1050 29e1050
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_29e86d0 29e86d0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2bcdee0 2bcdee0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2bd6b90 2bd6b90
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2bd6bc0 2bd6bc0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2bd6cd0 2bd6cd0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2be4170 2be4170
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2beea10 2beea10
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2beead0 2beead0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2bf1a40 2bf1a40
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2c00900 2c00900
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2ce58f0 2ce58f0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2cf5d60 2cf5d60
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_2cf5f70 2cf5f70
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_3108c00 3108c00
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_310ec80 310ec80
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_310f440 310f440
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_34d2b10 34d2b10
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_34d2d20 34d2d20
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_34d2e50 34d2e50
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_34d2ea0 34d2ea0
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_3673e50 3673e50
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_drv_50672ac 50672ac
  callers 121ed00-1220e00
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_ba40e0 ba40e0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_ba4280 ba4280
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_ba4e20 ba4e20
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_f32d30 f32d30
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_faa0a0 faa0a0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_119f330 119f330
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29ba030 29ba030
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29ba530 29ba530
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29ba730 29ba730
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29bd860 29bd860
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29bea20 29bea20
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_29e7250 29e7250
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_2b15dc0 2b15dc0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_2b15fe0 2b15fe0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_2b16f20 2b16f20
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_2b16f60 2b16f60
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3113120 3113120
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_34d2d20 34d2d20
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_34d2ea0 34d2ea0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_35139d0 35139d0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3533ce0 3533ce0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3534390 3534390
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3673ab0 3673ab0
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3674a80 3674a80
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_base_3678b70 3678b70
  callers 1218200-1219700
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_38a3d0 38a3d0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_44d1e0 44d1e0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_f9b220 f9b220
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_f9ede0 f9ede0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa29b0 fa29b0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa51b0 fa51b0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa54e0 fa54e0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa9000 fa9000
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa90f0 fa90f0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_fa9840 fa9840
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_1056720 1056720
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_1056b90 1056b90
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_107e070 107e070
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_10ba5a0 10ba5a0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_121c460 121c460
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_121ed20 121ed20
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_29becd0 29becd0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2bcdee0 2bcdee0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2bd6b90 2bd6b90
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2bd6bc0 2bd6bc0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2bd6cd0 2bd6cd0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2be4170 2be4170
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2bf1a40 2bf1a40
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_2c00950 2c00950
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_33ddbe0 33ddbe0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_34d2ae0 34d2ae0
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_34d2d20 34d2d20
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_34d2e50 34d2e50
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
hook sal_grab_506fc9b 506fc9b
  callers 1110150-11110a0
  pre  regs
  pre  rdx    rdx 0x40
  pre  r8     r8 0x40
  post regs
  post rdx    @rdx 0x40
  post r8     @r8 0x40
