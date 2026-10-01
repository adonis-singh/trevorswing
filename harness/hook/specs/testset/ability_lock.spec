# HeroAbilityLock ([cache+0x60], IndexLockComponent): lock add vf10 0x33cf040(lock, index, set, time) (time 0:
# counted lock, byte +0x1c8 + set*0x80 + index; else timed entry, 16 x 0x18 at +0x48: mask, end time +0x10,
# set +0x14), release vf11 0x33cf200(lock, index, set), and the mask query 0x33cf900(lock, out, words) that
# the HTM input update writes to +0x7c0. ret = caller, now = game clock (double .data 0xc10e6e0).
hook al_add 33cf040
  pre  regs
  pre  ret    rsp 8
  pre  now    img+0xc10e6e0 8
  pre  lock   rcx+0x48 0x380
  post lock   @rcx+0x48 0x380
hook al_release 33cf200
  pre  regs
  pre  ret    rsp 8
  pre  lock   rcx+0x48 0x380
  post lock   @rcx+0x48 0x380
hook al_mask 33cf900
  pre  regs
  pre  ret    rsp 8
  pre  now    img+0xc10e6e0 8
  pre  lock   rcx+0x48 0x380
  post mask   @rdx 0x10
hook al_locked 33cf2b0
  pre  regs
  pre  ret    rsp 8
  pre  now    img+0xc10e6e0 8
  pre  lock   rcx+0x48 0x380
  post regs
