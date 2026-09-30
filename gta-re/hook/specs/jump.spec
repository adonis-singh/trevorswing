# Player jump input check 0x18be520 (reads INPUT_JUMP at control+0xa610; docs/re-gta/locomotion.md).
# rcx = ped, rdx, r8b, r9b = caller arguments; al at return.
hook jump_check 18be520
  pre regs
  post regs
  max_calls_per_frame 4
