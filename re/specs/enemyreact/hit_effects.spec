# What a melee impact does besides the hit pause and the slow motion (docs/re/hit-effects.md): the camera's hit effects (Camera2::CombatCameraHitEffects,
# 0x120 bytes: the lens kick, joint tracking and roll), the impact's vibration event and camera shake, the victim's Conduit sounds and the pad's motors.
# Record together with finisher_feel.spec (cc_start 0x103a570, cc_end 0x103b000, cc_solve 0x36a25d0: the hero clip's time, cam_cm 0x10665a0, cam_lens
# 0x29851a0, ts_update), hit_pause.spec (hp_apply 0x342a450), health.spec, focus.spec and fight.spec (state_enter and the nav hooks; testset/state.spec
# does not merge with fight.spec: its state_enter dump is spelled differently); --video with sound. The union of these six merges (188 hooks).
# ak_post_event and ak_set_switch are testset/hero_audio.spec's hooks, line for line (that spec's ray hooks are not needed here and cost frames); the three
# rumble hooks are testset/rumble.spec's of branch claude-polish (docs/re/rumble.md), line for line.
# Plan (fight.py): fight:70,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,xhold,x@0.35*4,wait:3,finisher,wait:6,fight:25,finisher,wait:6,sneak@6
# What it settles:
#  - hfx_move / hfx_arm: which moves start the effects (the take dev/hitpause-1 shows none for a move without a synced guest), the levels and entries
#    0x9d3570 hands 0x9d36c0, the impact time it finds (+0xdc), the FOV entry and blend times (+0xd8 .. +0xf8) and the phase-out factor (+0xfc) with the
#    config the component really holds (cfg +0x58 .. +0x64 FOVDefaultBlendTimes, +0x70 / +0x74 the reset gains, +0x88 .. +0x90 FOVChangePhaseOut: the
#    install's asset leaves BlendOutDuration and both distances out);
#  - hfx_event: which of a clip's events 0x3256dd0 returns to 0x9d36c0 (key in r8: 0x9ea2ec8c MeleeCameraTrackJointEvent, 0x5c8c0ec0
#    SyncedAnimImpactEvent; the returned record's +8 is the event's time): the first or the last impact of a clip with two;
#  - hfx_update: the component each frame (the FOV state machine 0x9d4060 and the dampers; xmm1 the dt);
#  - hfx_track / hfx_solve / hfx_turn with the hfx_t_* dumps: joint tracking and roll (0x9d43b0 samples the hero's cameraTarget joint, 0x9d28e0 solves
#    yaw, pitch and roll, 0x9d3e00 turns the camera's matrix), for the port's replay;
#  - imp_vib / imp_shake / shake_spawn / actor_event: the impact's HeroMeleeVibrationEvent (0x6845dc9d) and camera shake, with the manager's flags;
#  - cond_sound / ak_post_event / ak_set_switch: the victim's Conduit sounds of each hit (the HAP_ haptics, the pan switches, the special impact sounds
#    of a named AudioAttackType);
#  - rumble_send / rumble_motor / rumble_xinput: the motors' levels at a hit (no take has them).

# ---- the camera's hit effects ---------------------------------------------------------------------------------------------------------------------
# 0x9d3570(component, Camera, move): once per main camera at the melee manager's CombatCameraStart, when a target of the move resolves.
hook hfx_move 9d3570
  pre  regs
  pre  comp   rcx 0x120
  pre  cfg    [rcx+0x48] 0x98
  post regs
  post comp   @rcx 0x120
# 0x9d36c0(component, Camera, fovLevel r8, jointLevel r9; stack +0x28 rollLevel, +0x30 the FOV entry, +0x38 the joint entry, +0x40 fromMove).
hook hfx_arm 9d36c0
  pre  regs
  pre  stk    rsp+0x28 0x20
  pre  comp   rcx 0x120
  post regs
  post comp   @rcx 0x120
# The clip event lookup of 0x9d36c0 only (the function is hot: every EntityConfig read of every actor).
hook hfx_event 3256dd0
  callers 9d36c0-9d3de6
  pre  regs
  pre  rec    rdx 0x10
  post regs
  post ev     rax 0x10
# 0x9d4930(component, dt): both main cameras' components, each frame they are on the update list.
hook hfx_update 9d4930
  max_calls_per_frame 4
  pre  regs
  pre  comp   rcx 0x120
  post regs
  post comp   @rcx 0x120
# 0x9d3fe0 at the manager's CombatCameraMoveEnd.
hook hfx_end 9d3fe0
  pre  regs
# Joint tracking. 0x9d43b0(component): the sample of a frame (the pre-update list 0x9d2700).
hook hfx_track 9d43b0
  max_calls_per_frame 4
  pre  comp   rcx 0x120
  post comp   @rcx 0x120
# What 0x9d43b0 reads: the handles it resolves (0x29bd7b0: the tracked actor's AnimController with the four joint blocks at +0x5b4 .. +0x628 and its flags
# +0x48, then the camera node), the hero's matrix (0x2b15dc0 into rdx), the cameraTarget joint (0x2b16f20, hash 0x6fa4e129 in edx) and, for a clip
# flagged +4 bits 20 / 21, the clip's own pose (0x28da300 into rdx).
hook hfx_t_resolve 29bd7b0
  callers 9d43b0-9d4930
  pre  regs
  post regs
  post obj    rax 0x640
hook hfx_t_matrix 2b15dc0
  callers 9d43b0-9d4930
  pre  regs
  post m      @rdx 0x40
hook hfx_t_joint 2b16f20
  callers 9d43b0-9d4930
  pre  regs
  post regs
hook hfx_t_clip 28da300
  callers 9d43b0-9d4930
  pre  regs
  post m      @rdx 0x40
# 0x9d28e0: the solve (called by 0x9d3e00 only), and 0x9d3e00(component, out rdx, dt xmm2, the camera's matrix r9): the turn, for the combat camera
# (0x991060) and the follow camera (0x999a50, 0x99aae0).
hook hfx_solve 9d28e0
  max_calls_per_frame 4
  pre  regs
  pre  stk    rsp+0x28 0x20
  pre  comp   rcx 0x120
  post regs
  post comp   @rcx 0x120
hook hfx_turn 9d3e00
  max_calls_per_frame 4
  pre  regs
  pre  comp   rcx 0x120
  pre  cam    r9 0x40
  post comp   @rcx 0x120
  post out    @rdx 0x40

# ---- the impact manager's words -------------------------------------------------------------------------------------------------------------------
# 0xaf6f70(manager, impact index, target) and 0xaf6870: the flags +0x1188 (bit 5 vibration, bit 4 shake) / +0x1189 (bit 2 the owner is the local hero),
# the move handle +0x1160.
hook imp_vib af6f70
  pre  regs
  pre  flags  rcx+0x1188 2
  pre  move   rcx+0x1160 4
hook imp_shake af6870
  pre  regs
  pre  flags  rcx+0x1188 2
# 0x3361a80(&id, -1, config asset id r8, params r9): every camera shake spawned by asset.
hook shake_spawn 3361a80
  pre  regs
# 0x2a3eea0(event system, key edx, actor handle r8, ..): every actor event's post (filter offline: 0x6845dc9d HeroMeleeVibrationEvent, 0x7b71909e
# ImpactPunchEvent, 0x9387aab9 ImpactKickEvent, 0x9ea2ec8c MeleeCameraTrackJointEvent).
hook actor_event 2a3eea0
  pre  args   reg:rcx,rdx,r8 24

# ---- the sounds and the pad -----------------------------------------------------------------------------------------------------------------------
# Conduit Sound 0x29cc9a0(conduit, event, response): the response's event name at +0x148.
hook cond_sound 29cc9a0
  pre  ev     rdx 0x80
  pre  resp   r8 0x160
  pre  name   [r8+0x148] 64
# PostEvent(u32 event, u64 obj, u32 flags, callback, ...) -> playing id
hook ak_post_event 4d5d620
  pre args reg:rcx,rdx 16
  pre objpos rdx 12
# SetSwitch(u32 group, u32 state, u64 obj)
hook ak_set_switch 4d642f0
  pre args reg:rcx,rdx,r8 24
  pre objpos r8 12
# GamepadXInput vf3 0x3222230: XInputSetState(user [rcx+0x11c], trunc(left * 65535), trunc(right * 65535)); NxInputImpl vf72 0x31c12f0 (pad, motor,
# value); the motion sink's publish 0x2d2b370 (the peaks of the last audio frame).
hook rumble_xinput 3222230
  pre regs
  pre gate_dll img+0xc1dd670 1
  pre gate_on img+0xa027a39 1
  pre user rcx+0x11c 4
hook rumble_motor 31c12f0
  pre args reg:rdx,r8,xmm3 32
hook rumble_send 2d2b370
  pre sink rcx 0x18
  pre peaks [rcx+0x10] 16
