# Swing kick (docs/re/abilities/swing-kick.md). Record together with ground_entry.spec
# (ge_request_state shows which melee state the kick requests and from where).
# Drive: swing toward an enemy and hold the melee button.

# MeleeSwingPointHunter::IssueSwingKickAsync (enemy sweep along the swing arc).
hook sk_issue f3de10
  pre  regs
  post regs
  max_calls_per_frame 4

# HTM +0x168 melee transition used by the Jump-family motion.
hook sk_tm_melee 1108c30
  pre  regs
  post regs
  max_calls_per_frame 4
