# HeroStateJumpToAirTarget (ClassInfo 0xb23ab90, 0x118 bytes; its driver HeroStateJumpToAirTargetLocal 0xb23ac90, 0x1a8 bytes): the jump
# up to a launched enemy that HeroStateMeleeSynced asks for (TM +0x138 0x1107fd0) when JUMP is pressed and the target's WAMTarget has
# bit 3 (0xfdd430(target, 8): the component's +0x108 | +0x10c). No take has it (docs/log/claude-combatfix.md "Round three"). Every
# function of the two classes (0x1241840 .. 0x1242c70, from .pdata; which is OnEnter, the motion, the checks is read from the take),
# the two TM slots and the WAMTarget's runtime flags. Load with air_melee_target.spec (the air melee that follows; it has TM +0x140)
# and data/scratch/claude/fight_min.spec. Drive: harness/fight.py `airlaunch@1.2/0.5*4` on an enemy a launcher lifts.
# None of these addresses is hooked by another spec.

# ---- TM +0x138 0x1107fd0(tm, target ...): the request.
hook jta_tm138 1107fd0
  pre  regs
  post regs

# ---- the processor (HeroStateJumpToAirTarget, 0x118 bytes)
hook jta_p1840 1241840
  pre  regs
  pre  obj    rcx 0x118
  post obj    @rcx 0x118
hook jta_p18d0 12418d0
  pre  regs
  pre  obj    rcx 0x118
  pre  data   rdx 0x80
  post obj    @rcx 0x118
hook jta_p1cd0 1241cd0
  pre  regs
  pre  obj    rcx 0x118
  post obj    @rcx 0x118
hook jta_p1d10 1241d10
  pre  regs
  pre  obj    rcx 0x118
  post obj    @rcx 0x118
hook jta_p1e90 1241e90
  pre  regs
  pre  obj    rcx 0x118
  post obj    @rcx 0x118

# ---- the driver (HeroStateJumpToAirTargetLocal, 0x1a8 bytes; 0x1241ed0 is its batch update: list rcx, count edx, dt xmm2)
hook jta_batch 1241ed0
  pre  regs
hook jta_d1f40 1241f40
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
hook jta_d1fd0 1241fd0
  pre  regs
  pre  drv    rcx 0x1a8
  pre  data   rdx 0x80
  post drv    @rcx 0x1a8
hook jta_d2160 1242160
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
hook jta_d2340 1242340
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
hook jta_d2440 1242440
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
hook jta_d2560 1242560
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
  post regs
hook jta_d2b00 1242b00
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
# 0x1242c70(drv): the travel toward the target +0x144 (its position, or its 0xae3caf0 component's +0x6c while that one's +0x5c is set
# and the target has bit 3).
hook jta_d2c70 1242c70
  pre  regs
  pre  drv    rcx 0x1a8
  post drv    @rcx 0x1a8
  post regs

# ---- the WAMTarget's runtime flags +0x10c: 0xfdd410(component, bits) sets them (the launched bit 3 among them).
hook jta_wt_set fdd410
  pre  regs
  pre  wt     rcx 0x118
# 0xfdd430(actor, bits): the test, as HeroStateMeleeBaseLocal's CheckTransitions and 0x1242c70 ask it.
hook jta_wt_test fdd430
  callers 1249e80-124a640 1242c70-1242f00
  pre  regs
  post regs
