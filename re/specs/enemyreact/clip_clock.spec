# The hero clip's clock through a combo's impact (docs/log/claude-audio-combat.md round three): in dev/hitaudio-1 the hero's clip stands at exactly its
# SyncedAnimImpactEvent's time on the frame a synced guest's impact fires (9 of 9 first impacts; the step of that frame is cut short), while a whiff
# (dev/camera-6 3801) and a target that is no guest (dev/hitpause-1 3571) step over it. What cuts the step is not found: no caller of the layer time
# setter is on the hero's path at an impact and the melee state's rate (0x1248fc0) clamps to 0.66 .. 3. Record a few ground combos on hunters with
# hit_audio.spec, hit_pause.spec, finisher_feel.spec (cc_solve) and fight.spec; plan: fight:12,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3
# What it settles: ai_clip gives the instance the impact manager's fire reads every frame of a move (+0x3e8 the last advance's step, +0x3f4 phase,
# +0x400 duration, +0x404 rate, +4 flags): a step word above the time's change on the impact frame means the advance itself was cut, an equal one means
# the rate was set for it; the three setters with their return addresses say who set a rate or a time on the hero's graph in those frames.
# ai_clip is re/specs/abilities/anim_impact.spec's hook, line for line.
hook ai_clip 28cc1a0
  callers af4000-afa000
  pre  regs
  post regs
  post node   rax 0x408
# 0x28ce590(component, rate (xmm1), 0): the clip rate; 0x28ce660(component, t (xmm1), 0) and 0x28ce770(component, t (xmm1), 0): the layer's clip time.
hook ck_setrate 28ce590
  pre  regs
  pre  ret    rsp 8
hook ck_settime 28ce660
  pre  regs
  pre  ret    rsp 8
hook ck_settime2 28ce770
  pre  regs
  pre  ret    rsp 8
