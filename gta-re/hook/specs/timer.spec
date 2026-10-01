# GTA's timer update 0x158d20 (engine/src/ambient/lifted/158d20.inc, owner engine-ambient, tse/gta_timer.h); replay
# engine/tests/timer_replay.cpp. Regions are the globals the translation reads and writes: the configuration
# 0x286ba40..0x286ba70, the frame statistics 0x2e1da40..0x2e1dac0 (seconds per tick 0x2e1dab8), the timer records
# and pause flags 0x2e97200..0x2e97440, 0x1411bc0's 0x47669a0..0x4766a00 and 0x1c12480's 0x4819938. The counter
# hook records the update's two QueryPerformanceCounter reads (0x12c8a0, return in rax).
hook timer_update 158d20
  pre config img+0x286ba40 0x30
  pre stats img+0x2e1da40 0x80
  pre timers img+0x2e97200 0x240
  pre replay img+0x47669a0 0x60
  pre flag img+0x4819930 0x10
  post config img+0x286ba40 0x30
  post stats img+0x2e1da40 0x80
  post timers img+0x2e97200 0x240
  post replay img+0x47669a0 0x60
  post flag img+0x4819930 0x10
hook timer_counter 12c8a0
  post regs
  callers 158e1c-158e3c
