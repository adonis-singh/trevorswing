# The player's on-foot motion tasks, per frame (owner engine-world; docs/re-gta/locomotion.md, Move network):
# CTaskHumanLocomotion (vtable .rdata 0x26da400, helper task+0x130 -> onfoothuman.mrf) and CTaskMotionPed
# (vtable 0x26da780, helper task+0x160 -> pedmotion.mrf), ped = task+0x10, player ped = [[img+0x434a958]+8].
# For tse_ped_dump_trace (with the session's memory dump) and the held replays; tls_block and crt as in pedphys.spec.
# CTaskHumanLocomotion vf +0xa0 0x1908ef0(rcx task, edx state, r8d event): the state update (moving 0x190afe0, start 0x190a8c0, stop 0x190bd80)
hook tl_fsm 1908ef0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskHumanLocomotion vf +0xa8 0x1908690(rcx task)
hook tl_pre 1908690
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskHumanLocomotion vf +0xb0 0x190ca90(rcx task): the per-frame flags and the clip rate
hook tl_post 190ca90
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskHumanLocomotion vf +0x118 0x19063f0(rcx task): reads the network's output flags
hook tl_signals 19063f0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskMotionPed vf +0xa0 0x1911e30(rcx task, edx state, r8d event)
hook tm_fsm 1911e30
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskMotionPed vf +0xa8 0x1911620(rcx task)
hook tm_pre 1911620
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskMotionPed vf +0xb0 0x1911da0(rcx task)
hook tm_post 1911da0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskMotionPed vf +0xf0 0x1910a20(rcx task)
hook tm_f0 1910a20
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
# CTaskMotionPed vf +0x118 0x19112a0(rcx task)
hook tm_signals 19112a0
  when [rcx+0x10] == [[img+0x434a958]+8]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x640
  pre crt crt 0x40
  pre task rcx 0x400
  pre ped [rcx+0x10] 0x1a00
  post regs
  post crt crt 0x40
  post task @rcx 0x400
  max_calls_per_frame 4
