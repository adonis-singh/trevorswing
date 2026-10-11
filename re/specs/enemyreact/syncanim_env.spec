# The engine calls MSM2's SyncedAnimManagerGame makes (docs/log/claude-syncanim.md "Host interface") and its
# unported callees, recorded only inside the manager's update (eu_*), motion (em_*) and start (es_*), each with its
# registers at entry and return and 0x80 bytes behind rdx, r8, r9 and the returned pointer at return (0x344 behind
# rdx for the participant functions), for a replay of sam_update / sam_motion2 / sam_start2 with the engine's answers.
# Use with re/specs/enemyreact/fight.spec (the parents sam_update, sam_motion2, sam_start2 are defined there).
hook eu_28a8970 28a8970
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_29bd7b0 29bd7b0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_29bea20 29bea20
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_29bd860 29bd860
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28d2480 28d2480
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28ce180 28ce180
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28b6720 28b6720
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cc1a0 28cc1a0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cc750 28cc750
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cc330 28cc330
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cc700 28cc700
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28ce660 28ce660
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28ce590 28ce590
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cc150 28cc150
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28d3e60 28d3e60
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28f3b50 28f3b50
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28ce990 28ce990
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cb870 28cb870
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28da300 28da300
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3256630 3256630
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28d7820 28d7820
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28d79e0 28d79e0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3967b0 3967b0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_2afa210 2afa210
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3533c10 3533c10
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3533ae0 3533ae0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3257000 3257000
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_28cbd60 28cbd60
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_16ec510 16ec510
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_16ec580 16ec580
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_16ec2b0 16ec2b0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_36a4530 36a4530
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_369dcf0 369dcf0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_36a1160 36a1160
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_36a18a0 36a18a0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_29be8a0 29be8a0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_29be600 29be600
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3257200 3257200
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_32577b0 32577b0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3256da0 3256da0
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook eu_3257960 3257960
  within sam_update
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28a8970 28a8970
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_29bd7b0 29bd7b0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_29bea20 29bea20
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_29bd860 29bd860
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28d2480 28d2480
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28ce180 28ce180
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28b6720 28b6720
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cc1a0 28cc1a0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cc750 28cc750
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cc330 28cc330
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cc700 28cc700
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28ce660 28ce660
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28ce590 28ce590
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cc150 28cc150
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28d3e60 28d3e60
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28f3b50 28f3b50
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28ce990 28ce990
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cb870 28cb870
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28da300 28da300
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3256630 3256630
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28d7820 28d7820
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28d79e0 28d79e0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3967b0 3967b0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_2afa210 2afa210
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3533c10 3533c10
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3533ae0 3533ae0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3257000 3257000
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_28cbd60 28cbd60
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_16ec510 16ec510
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_16ec580 16ec580
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_16ec2b0 16ec2b0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_36a4530 36a4530
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_369dcf0 369dcf0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_36a1160 36a1160
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_36a18a0 36a18a0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_29be8a0 29be8a0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_29be600 29be600
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3257200 3257200
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_32577b0 32577b0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3256da0 3256da0
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook em_3257960 3257960
  within sam_motion2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28a8970 28a8970
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_29bd7b0 29bd7b0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_29bea20 29bea20
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_29bd860 29bd860
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28d2480 28d2480
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28ce180 28ce180
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28b6720 28b6720
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cc1a0 28cc1a0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cc750 28cc750
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cc330 28cc330
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cc700 28cc700
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28ce660 28ce660
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28ce590 28ce590
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cc150 28cc150
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28d3e60 28d3e60
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28f3b50 28f3b50
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28ce990 28ce990
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cb870 28cb870
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28da300 28da300
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3256630 3256630
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28d7820 28d7820
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28d79e0 28d79e0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3967b0 3967b0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_2afa210 2afa210
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3533c10 3533c10
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3533ae0 3533ae0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3257000 3257000
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_28cbd60 28cbd60
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_16ec510 16ec510
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_16ec580 16ec580
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_16ec2b0 16ec2b0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_36a4530 36a4530
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_369dcf0 369dcf0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_36a1160 36a1160
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_36a18a0 36a18a0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x344
  post regs
  post o_rdx  @rdx 0x344
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_29be8a0 29be8a0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_29be600 29be600
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3257200 3257200
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_32577b0 32577b0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3256da0 3256da0
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
hook es_3257960 3257960
  within sam_start2
  pre  regs
  pre  i_rdx  rdx 0x80
  post regs
  post o_rdx  @rdx 0x80
  post o_r8   @r8 0x80
  post o_r9   @r9 0x80
  post o_rax  rax 0x80
