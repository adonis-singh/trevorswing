# The hit pause of a melee impact (docs/re/hit-pause.md): the HitPause component's apply, tick and end, and the event it
# posts to the actor. Record with a combo on a hunter (fight.py plan x@0.4*4,wait:3 a few times) together with
# finisher_feel.spec (cc_solve: the synced manager with both participants' clip times per frame; ts_update: the global
# scale), health.spec, focus.spec and testset/state.spec. All hooks are cold except hp_tick (one call a frame per
# paused actor).
# What it settles: which actors get a pause and for how long (hp_apply: rdx the actor, xmm2 the duration, r9 the shake
# vector, the freeze flag on the stack), whether the apply is immediate (the byte 0xa17e880) or disabled (0xc279cf1), the
# countdown on real time (hp_tick: +0x60 before and after, xmm1 the dt), and with cc_solve whether the hero's and the
# guest's clip times stand still while a pause runs.
hook hp_apply 342a450
  pre regs
  pre v r9 12
  pre stack rsp 0x30
  pre now img+0xa17e880 1
  pre off img+0xc279cf1 1
hook hp_now 342a3a0
  pre regs
  pre c rcx 0x70
  post c @rcx 0x70
hook hp_tick 342a220
  pre regs
  pre c rcx 0x70
  post c @rcx 0x70
hook hp_end 342a070
  pre c rcx 0x70
hook hp_post 342a000
  pre regs
