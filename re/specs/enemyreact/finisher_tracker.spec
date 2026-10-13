# The inputs the decision code of the active finisher needs and finisher-4 did not record (docs/log/claude-finisher.md "Round one"):
# the tracker's state update (0xfc3c10 -> 0xfc4a40, once per tracker per frame), the configure / activate of a tracker, and
# the focus manager's calls. Load it with finisher_gates.spec + focus.spec (+ the usual picks.spec, state.spec). The update
# hooks run ~40 times a frame: record a short take (a few seconds near hunters), not a fight. Changes nothing in the game.
#
# fc4a40(tracker rcx, HeroWAMUser rdx, dt xmm2): pre / post tracker image (state +0x74, timer +0x60, flags +0x76), the user
# (flags +0xec, the hostility argument +0x10). Every handle the update resolves (0x29bd7b0) and every helper call it makes
# within it is recorded, so a replay can answer the port's TrackerEnv from the take: the resolved component's first 0x200
# bytes carry the health (+0xa0 max, +0xd0 now, +0x100 dying bit, +0x1a1 locked) or the WAMTarget (flags +0x108 / +0x10c,
# part handle +0x68), the helper results are the post rax / xmm0.
hook fin_state fc4a40
  pre  regs
  pre  trk  rcx 0x80
  pre  user rdx 0x190
  post trk  @rcx 0x80
  post regs
hook fin_st_resolve 29bd7b0
  within fin_state
  pre  h    rcx 4
  post regs
  post comp rax 0x200
hook fin_st_hostile 36a60a0
  within fin_state
  pre  regs
  post regs
hook fin_st_near fb5500
  within fin_state
  pre  regs
  post regs
hook fin_st_5ea 5ea5b0
  within fin_state
  pre  regs
  post regs
hook fin_st_4b1 4b1010
  within fin_state
  pre  regs
  post regs
hook fin_st_threshold fb9c50
  within fin_state
  post regs
hook fin_st_part fc35d0
  within fin_state
  pre  regs
  post regs
# The batch around it: how many trackers, dt, the hero's melee config percents (0xf68 / 0xf6c / 0xf70 of the config the
# update reads), and the percent each tracker ends with (post +0x6c) next to the bot kind (vf +0x328) it was derived from.
hook fin_batch fc3c10
  max_calls_per_frame 1
  pre  regs
  pre  list rcx 0x100
  post regs
hook fin_pct_kind 3ef7d0
  within fin_batch
  pre  regs
  post regs
# Configure (0xfc3a10: the setup record at rdx) and OnActivate (0xfc3a80): once per actor; load before the fight starts.
hook fin_cfg fc3a10
  pre  regs
  pre  trk   rcx 0x80
  pre  setup rdx 0x10
  post trk   @rcx 0x80
hook fin_act fc3a80
  pre  trk rcx 0x80
  post trk @rcx 0x80
# AddFocus / SpendFocus (focus.spec records its manager before and after; this adds the clocks, the config and the factors the
# gain used): HeroSpiderAssaultConfig through 0x107dc50 ([[cache+0x80]] of the hero), the two game clocks.
hook fin_focus_cfg 107dc50
  within focus_spend
  post regs
  post cfg rax 0x240
hook fin_focus_clock 10f1ed0
  pre clocks img+0xc10e6e0 8
  pre clock2 img+0xa17ede0 8
# The finisher's hit window 0xfba930 (MeleeManager 0x10b85f0) and end 0xfba8e0 (0x10b81f0), HeroWAMUser at rcx: the user image
# before and after (+0x16c flags bits 2, 3, 5; +0x138 depth; +0x158 targets, +0x160 count), for the replay of
# wamuser::FinisherHit / FinisherEnd. The messages they post (0xfbcbf4a2, 0xe1f35ae4) need the bus 0x2a3eea0 / 0x2a3f080 hooks of
# the combo oracle's stubs (compare the order against the port's PostFinisherHit* calls).
hook fin_hit fba930
  pre  user rcx 0x190
  post user @rcx 0x190
hook fin_end fba8e0
  pre  user rcx 0x190
  post user @rcx 0x190
