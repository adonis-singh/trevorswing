# Swing kick (docs/re/abilities/swing-kick.md): the WAM-picked melee attack played in HeroStateMeleeTweakSync with a
# web anchor from MeleeSwingPointHunter. Drive: next to enemies (free-roam crime), swing or jump toward one and hold
# melee.

# MeleeSwingPointHunter::IssueSwingKickAsync: flags +0x48 (bit 0 swing kick), target handle +0x90, target point
# +0x94, ray count +0x100 after the call.
hook sk_issue f3de10
  pre  regs
  pre  hunt   rcx 0x1a0
  post hunt   @rcx 0x1a0
  max_calls_per_frame 4

# HTM +0x168 melee transition used by the Jump-family motion.
hook sk_tm_melee 1108c30
  pre  regs
  post regs
  max_calls_per_frame 4

# HeroStateMeleeTweakSync processor OnEnter (vf11, TransitionData rdx) / OnExit (vf13, next ClassInfo rdx).
hook tws_enter 1256340
  pre  regs
  pre  td     rdx 0x100
  post regs
  post this   @rcx 0x5c8
hook tws_exit 1256430
  pre  regs
  pre  this   rcx 0x5c8
  post regs

# HeroStateMeleeTweakSyncLocal (0x1a0) OnEnter / OnExit.
hook twsl_enter 125c0c0
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x1a0
hook twsl_exit 125c100
  pre  regs
  pre  this   rcx 0x1a0

# Every hero state request (ClassInfo rdx): which state requests the kick and what follows it.
hook hero_request_transition 119fac0
  pre  regs
