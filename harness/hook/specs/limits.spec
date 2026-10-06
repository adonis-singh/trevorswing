# The hooks gta/harness/msm2limits.py reads, and nothing else, so MSM2 runs at its normal frame rate: the hero's state
# and position (harness/sidebyside.py --export: hero_update, state_enter from testset/state.spec, swing_motion), the
# FollowCameraMover eye (msm2limits.camera: mover_frame_b), the swing actor matrix and the hero graph's requests and
# variables (msm2limits.facing, graph_trace.msm2_graph). Recorded with testset/frame.spec and testset/state.spec into
# data/recordings/limits/<session> (gta/harness/limits_refs.sh).
hook hero_update f02130
  pre xform [[rcx+0x10]] 64
hook swing_motion 133b2b0
  pre attach rcx+0x510 12
hook mover_frame_b 999a50
  pre mv rcx 8
  post cam [[@rcx+0x10]] 0x80
hook anim_swing_update 132daf0
  pre xform [[rcx+0x10]] 64
hook anim_setvar 28cebc0
  callers 12d1540-12d2d80 12db620-12dfcb0 1328000-1330000 139caf0-139cf48
  pre ret rsp 8
  pre regs
hook anim_request 28c7080
  pre ret rsp 8
  pre regs
