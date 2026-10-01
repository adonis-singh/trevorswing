# HeroTraversalTracker timers 0xf35280(trk, dt) (port/tracker/timers.cpp, tests/tracker/timers_test.cpp), called
# by the tracker frame update 0xf348e0: blend and lock timers +0x3bc..+0x3e4 and +0x340..+0x36f; an expired timer
# releases its HeroAbilityLock entry (ability_lock.spec al_release, ret in 0xf35280..0xf355cc). [trk+0x48] is the
# HeroPointerCache: +0xa0 must be set, +0x60 the lock, +0xb8 the HTM for TM_Bit802_5 0x1138d20.
hook trk_timers f35280
  pre  regs
  pre  trk    rcx 0x780
  pre  ca0    [rcx+0x48]+0xa0 8
  post trk    @rcx 0x780
hook trk_tim_bit 1138d20
  callers f35280-f355cc
  post regs
# Tracker zip lock time 0xf308e0(trk) (port/tracker/timers.cpp ZipLockTime): lock index 0x1c holders.
hook trk_ziplock f308e0
  pre  regs
  pre  trk    rcx 0x780
  pre  lock   [[rcx+0x48]+0x60]+0x48 0x380
  post regs
