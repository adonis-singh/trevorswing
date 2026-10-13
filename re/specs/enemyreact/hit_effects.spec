# What a melee impact does besides the hit pause and the slow motion (docs/re/hit-effects.md; recorded as dev/hitfx-1, section 10): the camera's hit effects (Camera2::CombatCameraHitEffects,
# 0x120 bytes: the lens kick, joint tracking and roll), the impact's vibration event and camera shake, the victim's Conduit sounds and the pad's motors.
# Record together with finisher_feel.spec (cc_start 0x103a570, cc_end 0x103b000, cc_solve 0x36a25d0: the hero clip's time, cam_cm 0x10665a0, cam_lens
# 0x29851a0, ts_update), hit_pause.spec (hp_apply 0x342a450), health.spec, focus.spec and fight.spec (state_enter and the nav hooks; testset/state.spec
# does not merge with fight.spec: its state_enter dump is spelled differently); --video with sound. The union of these six merges (188 hooks).
# ak_post_event and ak_set_switch are testset/hero_audio.spec's hooks, line for line (that spec's ray hooks are not needed here and cost frames); the three
# rumble hooks are testset/rumble.spec's of branch claude-polish (docs/re/rumble.md), line for line.
# Plan (fight.py): fight:70,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,xhold,x@0.35*4,wait:3,finisher,wait:6,fight:25,finisher,wait:6,x@0.7*2
# No hot function is hooked: a first version with 0x3256dd0, 0x29bd7b0, 0x2b15dc0, 0x2b16f20, 0x28da300 (each behind a `callers` range) and 0x2a3eea0 ran the
# fight at about 5 fps (the detour costs on every call). What they were for is in the component's own dumps.
# What it settles:
#  - hfx_move / hfx_arm: which moves start the effects (the take dev/hitpause-1 shows none for a move without a synced guest), the levels and entries
#    0x9d3570 hands 0x9d36c0, the impact time it finds (+0xdc: of a clip with two impacts the first or the last), the FOV entry and blend times (+0xd8 .. +0xf8) and the phase-out factor (+0xfc) with the
#    config the component really holds (cfg +0x58 .. +0x64 FOVDefaultBlendTimes, +0x70 / +0x74 the reset gains, +0x88 .. +0x90 FOVChangePhaseOut: the
#    install's asset leaves BlendOutDuration and both distances out);
#  - hfx_update: the component each frame (the FOV state machine 0x9d4060 and the dampers; xmm1 the dt);
#  - hfx_track / hfx_solve / hfx_turn: joint tracking and roll (0x9d43b0 samples the hero's cameraTarget joint: the joint as read is the component's
#    +0x94, the sample turned by the AnimController's two transforms its +0x88, the hold flag its +0xbc; 0x9d28e0 solves yaw, pitch and roll; 0x9d3e00
#    turns the camera's matrix), for the port's replay;
#  - imp_vib / imp_shake / shake_spawn: the impact's HeroMeleeVibrationEvent (0x6845dc9d: 0xaf6f70 posts it) and camera shake, with the manager's flags;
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
# Mid-function in 0x9d43b0, right after the tracked actor's AnimController resolves (rax; `mov ecx, [rax+0x48]` / `shr ecx, 0xc`, 6 bytes, no branch
# target): reached only while a joint is tracked (1922 times in dev/hitfx-1). Its flags (+0x48 bit 12 is the hold) and the block +0x5b0 .. +0x628 with the
# two transforms the sample goes through (+0x5b4 / +0x5c4, +0x5d4 / +0x5e4). NOT RECORDED YET: added after dev/hitfx-1, whose replay lacks them.
hook hfx_ctl 9d4450
  pre  flags  rax+0x48 4
  pre  xf     rax+0x5b0 0x78
# Mid-function in 0x9d36c0, at the return of its two event lookups 0x3256dd0 (`mov r13, rax` / `test rax, rax`, 6 bytes; rax the found event or 0, r14 the
# clip record): once per start. For Combo_Ender_Railing_v1, whose impact event the lookup does not find in dev/hitfx-1 (+0xdc 0). NOT RECORDED YET.
hook hfx_find_track 9d37b2
  pre  regs
  pre  clip   r14 0x440
hook hfx_find 9d3890
  pre  regs
  pre  clip   r14 0x440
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

# ---- the timed impact (docs/re/just-frame.md) ------------------------------------------------------------------------------------------------------------
# Hero::HeroJustFrameTracker: its start 0xfac120(tracker, move), its update 0xfac310 and tick 0xfac790 (once a frame each) and its AttackFailedEvent
# handler 0xfac0a0(tracker, event). The image holds the three rings of presses (times and judgements). NOT RECORDED YET.
hook jf_start fac120
  pre  regs
  pre  comp   rcx 0x258
  post comp   @rcx 0x258
hook jf_update fac310
  pre  regs
  pre  comp   rcx 0x258
  post comp   @rcx 0x258
hook jf_tick fac790
  pre  regs
  pre  comp   rcx 0x258
hook jf_failed fac0a0
  pre  regs
  pre  msg    rdx 0x140
# Hero::Attitude's phase B 0xf0a370 (component [cache+0x2a8]; once a frame): its words +0x50 .. +0x8c (the mode, the counts, the eight timers, the flags),
# for when the alert stance starts and ends (PENDING 12). NOT RECORDED YET.
hook att_phase_b f0a370
  pre  regs
  post comp   @rcx 0x90

# ---- the combat camera's mover (docs/re/combat-camera.md) -------------------------------------------------------------------------------------------------
# Camera2::CombatCameraMover (vtable 0x5380020; its vf14 is FollowCameraMover's 0x999a50, the hook nav_cam2). NOT RECORDED YET. Expected calls: its
# solve vf23 0x990870 and the framing 0x993100 it calls once a frame while the combat camera is the hero's; the blended context's getter 0x9c9760 up to
# four times a frame (its callers 0x990964, 0x99728f, 0x122f29e, 0x12300cd); the enter vf12 0x990180 and the reset vf10 0x9906a0 at a camera change.
hook ccm_solve 990870
  pre  regs
  pre  self   rcx 0x800
  post regs
  post self   @rcx 0x800
hook ccm_frame 993100
  pre  regs
  post regs
hook ccm_ctx 9c9760
  max_calls_per_frame 4
  pre  regs
  post ctx    rax 0x320
hook ccm_enter 990180
  pre  regs
  post self   @rcx 0x800
hook ccm_reset 9906a0
  pre  regs
  post self   @rcx 0x800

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
