# Native player driving tasks: aa vtable26b05e0, child ad vtable26b0210 (drive19 task inspection).
# TLS slot at img+2e97518 includes native allocator+5c0 (vehicle.spec); both call boundaries retained.
# Task+10 is its ped; snapshots retain the native clocks/seat state without substituting pose or task logic.
hook drv_aa_vfa8 16d7130
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_aa_vfb0 16df240
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_aa_vff0 16df820
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_aa_vf118 16e0140
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x1a8] 0x2000
  pre xform [[rcx+0x1a8]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_ad_16d43c0 16d43c0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_ad_16d5ba0 16d5ba0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_ad_16d5bf0 16d5bf0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
hook drv_ad_16d5c20 16d5c20
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre task rcx 0x330
  pre ped [rcx+0x10] 0x1a00
  pre timer img+0x2e97240 0x40
  pre vehicle [rcx+0x120] 0x2000
  pre xform [[rcx+0x120]+0x40] 0x40
  post regs
  post tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  post task @rcx 0x330
