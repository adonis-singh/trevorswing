# Native player driving tasks: aa vtable26b05e0, child ad vtable26b0210 (drive19 task inspection).
# TLS slot at img+2e97518 includes native allocator+5c0 (vehicle.spec); both call boundaries retained.
# Live collider links are removed after driving; capture them with the task, not only in the final memory dump.
# Task+10 is its ped; snapshots retain the native clocks/seat state without substituting pose or task logic.
# Player exit decision 164fa10 -> 1b806f0 returns CControl; io75 is +b4f8,
# and its +40 pointer owns 64 native 20-byte history rows (6d58b0/6d6340).
hook drv_exit_decision 164fa10
  when rdx == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x160
  pre ped rdx 0x1a00
  # 164fa10 native exit reads component +81c/+be4 before nested input queries.
  pre ped10a8 [rdx+0x10a8] 0x900
  pre ped10a0 [rdx+0x10a0] 0xc00
  pre ped1530 [rdx+0x1530] 0x2000
  pre timer img+0x2e97240 0x40
  pre stk rsp 0x40
  post regs
  post task @rcx 0x160
  max_calls_per_frame 8
hook drv_exit_control 1b806f0
  callers 164fa5f-164fa60
  when rcx == [[img+0x434a958]+8]
  keep_post drv_y_io rax+0xb4f8
  pre regs
  post regs
  post io75 rax+0xb4f8 0x48
  post history75 [rax+0xb538] 0x500
hook drv_y_set 4e92d0
  when rdx == 75
  pre regs
  pre stk rsp 0x40
  pre io75 rcx+0xb4f8 0x48
  pre history75 [rcx+0xb538] 0x500
  post regs
  post io75 @rcx+0xb4f8 0x48
  post history75 [@rcx+0xb538] 0x500
  max_calls_per_frame 16
hook drv_y_update 6d58b0
  when rcx in drv_y_io
  when rcx == img+0x3d7ec30+0xb4f8
  when rcx == img+0x3da71f8+0xb4f8
  pre regs
  pre io75 rcx 0x48
  pre history75 [rcx+0x40] 0x500
  post regs
  post io75 @rcx 0x48
  post history75 [@rcx+0x40] 0x500
  max_calls_per_frame 16
hook drv_y_edge 6d74d0
  callers 164fa10-16509ca
  pre regs
  pre io rcx 0x48
  pre history [rcx+0x40] 0x500
  pre options r8 8
  post regs
hook drv_y_held 6d6340
  callers 164fa10-16509ca
  pre regs
  pre io rcx 0x48
  pre history [rcx+0x40] 0x500
  pre options r9 8
  post regs
hook drv_y_timed_edge 6d7a20
  callers 164fa10-16509ca
  pre regs
  pre io rcx 0x48
  pre history [rcx+0x40] 0x500
  pre stk rsp 0x30
  pre options [rsp+0x28] 8
  post regs
hook drv_aa_vfa8 16d7130
  pre crt crt 0x40
  post crt crt 0x40
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AA task+1a0 owns helper+10 network (162d445); final dumps can outlive it.
  pre helper [rcx+0x1a0] 0x28
  pre np [[rcx+0x1a0]+0x10] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  pre v50 [[rcx+0x1a8]+0x50] 0x100
  pre col [[rcx+0x1a8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post helper [@rcx+0x1a0] 0x28
  post np [[@rcx+0x1a0]+0x10] 0x240
hook drv_aa_vfb0 16df240
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AA task+1a0 owns helper+10 network (162d445); final dumps can outlive it.
  pre helper [rcx+0x1a0] 0x28
  pre np [[rcx+0x1a0]+0x10] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  pre v50 [[rcx+0x1a8]+0x50] 0x100
  pre col [[rcx+0x1a8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post helper [@rcx+0x1a0] 0x28
  post np [[@rcx+0x1a0]+0x10] 0x240
hook drv_aa_vff0 16df820
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AA task+1a0 owns helper+10 network (162d445); final dumps can outlive it.
  pre helper [rcx+0x1a0] 0x28
  pre np [[rcx+0x1a0]+0x10] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  pre v50 [[rcx+0x1a8]+0x50] 0x100
  pre col [[rcx+0x1a8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post helper [@rcx+0x1a0] 0x28
  post np [[@rcx+0x1a0]+0x10] 0x240
hook drv_aa_vf118 16e0140
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AA task+1a0 owns helper+10 network (162d445); final dumps can outlive it.
  pre helper [rcx+0x1a0] 0x28
  pre np [[rcx+0x1a0]+0x10] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  pre v50 [[rcx+0x1a8]+0x50] 0x100
  pre col [[rcx+0x1a8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post helper [@rcx+0x1a0] 0x28
  post np [[@rcx+0x1a0]+0x10] 0x240
hook drv_ad_16d43c0 16d43c0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AD task+168 is its live network player (vehicle-runtime replay audit).
  pre np [rcx+0x168] 0x240
  pre ped [rcx+0x10] 0x1a00
  # Native 16d4437/4449/4456 reads ped+50 -> child+48 -> flags+5c before AD updates.
  pre ped50 [[rcx+0x10]+0x50] 0x100
  pre child [[[rcx+0x10]+0x50]+0x48] 0x100
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  pre v50 [[rcx+0x120]+0x50] 0x100
  pre col [[rcx+0x120]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post np [@rcx+0x168] 0x240
hook drv_ad_16d5ba0 16d5ba0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AD task+168 is its live network player (vehicle-runtime replay audit).
  pre np [rcx+0x168] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  pre v50 [[rcx+0x120]+0x50] 0x100
  pre col [[rcx+0x120]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post np [@rcx+0x168] 0x240
hook drv_ad_16d5bf0 16d5bf0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AD task+168 is its live network player (vehicle-runtime replay audit).
  pre np [rcx+0x168] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  pre v50 [[rcx+0x120]+0x50] 0x100
  pre col [[rcx+0x120]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post np [@rcx+0x168] 0x240
hook drv_ad_16d5c20 16d5c20
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  # Native AD task+168 is its live network player (vehicle-runtime replay audit).
  pre np [rcx+0x168] 0x240
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  pre v50 [[rcx+0x120]+0x50] 0x100
  pre col [[rcx+0x120]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
  post np [@rcx+0x168] 0x240

# Native entry/exit task constructors and callback tables: docs/re-gta/vehicles.md (vehicle-runtime).
hook drv_enter_pre 165d590
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x280
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x280
hook drv_enter_post 166e2f0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x280
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x280
hook drv_enter_frame 1670b10
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x280
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x280
hook drv_enter_signals 1670bd0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x280
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x280
hook drv_exit_pre 168e950
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x1f0
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x1f0
hook drv_exit_post 16952f0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x1f0
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x1f0
hook drv_exit_signals 1695d20
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x1f0
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0xb8] 0x2000
  pre xform [[rcx+0xb8]+0x40] 0x40
  pre v50 [[rcx+0xb8]+0x50] 0x100
  pre col [[rcx+0xb8]+0x14c0] 0x400
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post crt crt 0x40
  post task @rcx 0x1f0
