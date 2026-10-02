# CWanted (owner engine-ambient, docs/re-gta/wanted.md): CWanted::Update 0x12c8eb0 with the object before and after,
# everything it reads, and every callee the port does not run (engine/include/tse/wanted.h WantedHost), so
# tse_wanted_replay can run the port with the recorded callee results and compare the object after each call.
# Calls of the callees made inside Update/0x12c89f0/0x12cb8e0 lie between the enclosing pre and post records.
hook wanted_update 12c8eb0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre args rsp+0x28 8
  pre wanted rcx 0x4f0
  pre pos rdx 0x10
  pre arg_vehicle r8+0x970 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre player_info [[rcx+0x4e0]+0x10a8]+0x270 0x10
  pre ped_vehicle [[rcx+0x4e0]+0x1530]+0xc20 0x10
  pre witnesses [rcx+0xd0] 0x900
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre cooldowns img+0x47107c8 0x18
  pre use_radius img+0x471603e 1
  pre network img+0x29cb211 1
  pre decay_gate img+0x472daa0 1
  pre g4738fbc img+0x4738fbc 4
  pre dispatch img+0x4716040 0x1040
  pre thresholds [img+0x4716f98] 0x18
  pre sp_radius [img+0x4716fa8] 0x18
  pre points_cap img+0x28e27fc 4
  pre speeding_speed img+0x47d930c 4
  pre crime_info [img+0x4716660] 0xc00
  pre crime_mode img+0x4713334 4
  pre max_level img+0x28e1198 4
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre crime_hash img+0x4713270 0xc4
  pre group_ptrs img+0x4473770 0x20
  pre group_player [img+0x4473770] 0x150
  pre group_0 [img+0x4473778] 0x150
  pre group_1 [img+0x4473780] 0x150
  pre group_2 [img+0x4473788] 0x150
  pre ped_counter img+0x4716038 4
  pre evasion_times [img+0x4716fc8] 0x18
  pre evasion_flag img+0x28e2804 1
  pre ped_mbr [rcx+0x4e0]+0x588 4
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900
  post group_player [img+0x4473770] 0x150
  post group_0 [img+0x4473778] 0x150
  post group_1 [img+0x4473780] 0x150
  post group_2 [img+0x4473788] 0x150
  post ped_counter img+0x4716038 4
  max_calls_per_frame 4

# Also called outside Update (natives, REPORT_CRIME), so these record their own inputs.
hook wanted_set_level 12c89f0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre wanted rcx 0x4f0
  pre pos rdx 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre network img+0x29cb211 1
  pre g4738fbc img+0x4738fbc 4
  pre dispatch img+0x4716040 0x1040
  pre thresholds [img+0x4716f98] 0x18
  pre points_cap img+0x28e27fc 4
  pre speeding_speed img+0x47d930c 4
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre witnesses [rcx+0xd0] 0x900
  pre max_level img+0x28e1198 4
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900

hook wanted_spotted 12cb8e0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre args rsp+0x28 0x10
  pre wanted rcx 0x4f0
  pre pos r8 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre dispatch img+0x4716040 0x1040
  pre speeding_speed img+0x47d930c 4
  pre network img+0x29cb211 1
  pre g4738fbc img+0x4738fbc 4
  pre thresholds [img+0x4716f98] 0x18
  pre points_cap img+0x28e27fc 4
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre witnesses [rcx+0xd0] 0x900
  pre max_level img+0x28e1198 4
  pre cop_flags rdx+0x1090 0x10
  pre cop_last rdx+0x11c0 0x10
  pre cop_range [rdx+0x10a0]+0xcf0 0x10
  pre cop_vehicle rdx+0x1440 0x10
  pre cop_vehicle_ptr rdx+0x1530 8
  pre cop_pos rdx+0x90 0x10
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900

hook wanted_9c50 12c9c50
  pre wanted rcx 0x4f0
  post wanted @rcx 0x4f0
hook wanted_9d40 12c9d40
  pre wanted rdx 0x4f0
  post wanted @rdx 0x4f0
hook wanted_a870 12ca870
  pre wanted rcx-0x410 0x4f0
  pre witnesses [rcx-0x340] 0x900
  post wanted @rcx-0x410 0x4f0
  post witnesses [@rcx-0x340] 0x900
hook wanted_a8e0 12ca8e0
  pre wanted rcx 0x4f0
  post wanted @rcx 0x4f0
hook wanted_ab80 12cab80
  pre wanted rdx 0x4f0
  post wanted @rdx 0x4f0
hook wanted_aed0 12caed0
  pre wanted rcx 0x4f0
  pre search_area [rcx+0xc8]+0x62 0x11
  post wanted @rcx 0x4f0
hook wanted_cb100 12cb100
  pre wanted rcx 0x4f0
  post wanted @rcx 0x4f0

# The crime pipeline (raise to a level, set the level, report a crime), also entered from natives and ped events.
hook wanted_crime 12be1b0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre args rsp+0x28 0x18
  pre wanted rcx 0x4f0
  pre pos rdx 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre witnesses [rcx+0xd0] 0x900
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre network img+0x29cb211 1
  pre g4738fbc img+0x4738fbc 4
  pre dispatch img+0x4716040 0x1040
  pre thresholds [img+0x4716f98] 0x18
  pre points_cap img+0x28e27fc 4
  pre speeding_speed img+0x47d930c 4
  pre max_level img+0x28e1198 4
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900
hook wanted_set 12cca70
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre args rsp+0x28 0x18
  pre wanted rcx 0x4f0
  pre pos rdx 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre witnesses [rcx+0xd0] 0x900
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre network img+0x29cb211 1
  pre g4738fbc img+0x4738fbc 4
  pre dispatch img+0x4716040 0x1040
  pre thresholds [img+0x4716f98] 0x18
  pre points_cap img+0x28e27fc 4
  pre speeding_speed img+0x47d930c 4
  pre max_level img+0x28e1198 4
  pre crime_mode img+0x4713334 4
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900
hook wanted_report 12cc6b0
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre args rsp+0x28 0x20
  pre wanted rcx 0x4f0
  pre pos r8 0x10
  pre ped_pos [rcx+0x4e0]+0x90 0x10
  pre ped_flags [rcx+0x4e0]+0x1080 0x4c0
  pre ped_net [rcx+0x4e0]+0xd0 8
  pre timer img+0x2a7dd30 4
  pre frame img+0x2e97238 0x44
  pre network img+0x29cb211 1
  pre g4738fbc img+0x4738fbc 4
  pre dispatch img+0x4716040 0x1040
  pre thresholds [img+0x4716f98] 0x18
  pre points_cap img+0x28e27fc 4
  pre speeding_speed img+0x47d930c 4
  pre crime_info [img+0x4716660] 0xc00
  pre crime_mode img+0x4713334 4
  pre crime_hash img+0x4713270 0xc4
  pre witnesses [rcx+0xd0] 0x900
  pre max_level img+0x28e1198 4
  post wanted @rcx 0x4f0
  post witnesses [@rcx+0xd0] 0x900
# Witness dispatch (the CWanted +0x410 witness manager, not ported): the record before and after.
hook wanted_witness_report 12d32b0
  pre wanted rcx-0x410 0x4f0
  pre record rdx 0x90
  post wanted @rcx-0x410 0x4f0
  post record @rdx 0x90
  callers 12cd760-12cd8e0

# Callees whose results the port takes from the host.
hook wanted_velocity eb6ea0
  post regs
  post velocity rax 0xc
  callers 12caed0-12cb0fc 12cb8e0-12cbd40
hook wanted_attach 163d700
  post regs
  post out @rdx 0x10
  callers 12c8eb0-12c9850 12cb8e0-12cbd40
hook wanted_d3ff30 d3ff30
  post regs
  callers 12c8eb0-12c9850
hook wanted_area_add 12c98a0
  post regs
  post index @r9 4
  post search_pool img+0x471b0b8 0x190
  callers 12c8eb0-12c9850
hook wanted_stats_ready 20e9610
  post regs
  callers 12c8eb0-12c9850
hook wanted_character 1c3a430
  post regs
  callers 12c8eb0-12c9850
hook wanted_create3f8 1a16da0
  post regs
  callers 12c8eb0-12c9850
hook wanted_a0fac0 1a0fac0
  post regs
  callers 12c8eb0-12c9850
hook wanted_dispatch_delay 12cb770
  post regs
  callers 12c89f0-12c8e30
hook wanted_difficulty 12cdd30
  pre wanted rcx 0x4f0
  post regs
  callers 12c8eb0-12c9850
