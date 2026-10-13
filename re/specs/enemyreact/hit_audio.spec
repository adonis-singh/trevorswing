# The sounds and the motors of a melee hit (docs/log/claude-audio-combat.md "Knock-out sound and rumble, round one"; reader gta/harness/hit_audio_ref.py).
# What the takes so far lack (dev/hitfx-1 .. 7, dev/camera-4, dev/camera-6 have the posts, the switches and the motors, not these): the RTPC and state
# setters, the game objects' names, which impact a victim's sounds belong to (ApplySounds with its move, clip and target) and which posts are clip
# SoundEvents (the SoundSource post). And two cases: a launcher that lands and an air combo (the held X whiffed in all four tries of those takes).
# Record with hit_effects.spec, finisher_feel.spec, hit_pause.spec, health.spec and fight.spec's nav hooks and sam_solve (the hero clip's class and time),
# --video with sound. The first seven hooks are hit_effects.spec's and testset/hero_audio.spec's, line for line, so this file merges with both.
# Plan (fight.py): fight:12,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,finisher,wait:6,fight:8,xhold,x@0.3*4,finisher,wait:6
# (xhold holds X 0.5 s; the launcher's impact is 0.4 s into KnockUp_Attack, about 0.62 s after the press, so the hold ends before the hit and the hero does
# not follow the enemy up: a hold of 1 s or more is what the air combo needs.)

# ---- the posts, switches and motors (as recorded so far) --------------------------------------------------------------------------------------------
# Conduit Sound response 0x29cc9a0(component, event, response): the response's event name at +0x148.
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
# The impact's HeroMeleeVibrationEvent 0xaf6f70: once per confirmed impact (the reader's impact frames).
hook imp_vib af6f70
  pre  regs
  pre  flags  rcx+0x1188 2
  pre  move   rcx+0x1160 4

# ---- new in this file ---------------------------------------------------------------------------------------------------------------------------------
# SetState(u32 group, u32 state); SetRTPCValue(u32 rtpc, float value, u64 obj, i32 ms, ...); RegisterGameObj(u64 obj, const char* name): testset/hero_audio.spec's.
hook ak_set_state 4d640e0
  pre args reg:rcx,rdx 16
hook ak_set_rtpc 4d63b20
  pre args reg:rcx,xmm1,r8 32
hook ak_register_obj 4d60390
  pre args reg:rcx 8
  pre name rdx 64
# AnimImpactEventManager::ApplySounds 0xaf6ac0(manager, ...): the manager's target (+0x1154), move (+0x1160), clip (+0x1170) and flags (+0x1188: +0x1189
# bit 3 the component's first sound, which sets Hero_Combo_Depth) at each impact whose sounds it sends.
hook imp_sounds af6ac0
  pre  regs
  pre  target rcx+0x1154 4
  pre  move   rcx+0x1160 4
  pre  clip   rcx+0x1170 4
  pre  flags  rcx+0x1188 2
# The SoundSource post 0x2d37b10 the anim system's clip SoundEvents go through (<- 0x2d38e60 <- 0x29383a0, docs/re/rumble.md): a post of ak_post_event on
# a frame with this call and without cond_sound is a clip's SoundEvent, any other is code's.
hook src_post 2d37b10
  pre  regs
  pre  ret    rsp 8
