# Wwise calls (docs/re/hero-audio.md). The exe exports the AK::SoundEngine API (PE export table), so hooking the
# exports records every caller. Ids are Wwise FNV-1 hashes of event/switch/state/RTPC names (data/msm2/wwise_names.tsv);
# game objects are pointers to the game's 0x78-byte emitters (pool of fn 0x2d4ea40), which start with their world
# position (3 floats): objpos next to the hero's xform tells the hero's objects (RegisterGameObj names them
# 'Spider-Man' / 'MilesMoralesHero', but often before the recording starts).
# Reader: python3 harness/hero_audio.py data/recordings/<session>
hook hero_update f02130
  pre xform [[rcx+0x10]] 64
# PostEvent(u32 event, u64 obj, u32 flags, callback, ...) -> playing id
hook ak_post_event 4d5d620
  pre args reg:rcx,rdx 16
  pre objpos rdx 12
# SetSwitch(u32 group, u32 state, u64 obj)
hook ak_set_switch 4d642f0
  pre args reg:rcx,rdx,r8 24
  pre objpos r8 12
# SetState(u32 group, u32 state)
hook ak_set_state 4d640e0
  pre args reg:rcx,rdx 16
# SetRTPCValue(u32 rtpc, float value, u64 obj, i32 ms, ...)
hook ak_set_rtpc 4d63b20
  pre args reg:rcx,xmm1,r8 32
# SetPositionInternal(u64 obj, const AkWorldTransform*, u8 flags); exported SetPosition 0x4d63950 jumps here.
# AkWorldTransform 0x30: front f32[3] +0, top f32[3] +0xc, position f64[3] +0x18 (its isfinite checks read +0x18..+0x28).
# Listeners are game objects too, placed with this call.
hook ak_set_position 4d63970
  pre args reg:rcx,r8 16
  pre transform rdx 0x30
# SetMultiplePositions(u64 obj, const AkChannelEmitter* (0x38 each), u16 n, u8 type, flags): the first 2 of n
hook ak_set_multi_emitters 4d58180
  pre args reg:rcx,r8,r9 24
  pre emitters rdx 0x70
# SetMultiplePositions(u64 obj, const AkWorldTransform*, u16 n, u8 type, flags): the first 2 of n
hook ak_set_multi_positions 4d58430
  pre args reg:rcx,r8,r9 24
  pre positions rdx 0x60
# default listeners (const u64* objs, u32 n, u32 op): op 0 SetDefaultListeners, 1 AddDefaultListener, 2 Remove; first 4
hook ak_default_listeners 4d58cb0
  pre args reg:rcx,rdx,r8 24
  pre objs rcx 32
# an emitter's listeners (u64 obj, const u64* listeners, u32 n, u32 op): op 0 SetListeners, 1 Add, 2 Remove; first 4
hook ak_listeners 4d58db0
  pre args reg:rcx,r8,r9 24
  pre objs rdx 32
# SetScalingFactor(u64 obj, float): scales the object's attenuation distances
hook ak_scaling 4d63ef0
  pre args reg:rcx,xmm1 24
# RegisterGameObj(u64 obj, const char* name)
hook ak_register_obj 4d60390
  pre args reg:rcx 8
  pre name rdx 64
# CAkHdrBus window update 0x4dd3f90 (volume pass 0x4dd3630): level +0x14, peak +0x1c8,
# top +0x1cc, window +0x1d0. Before/after per audio frame checks which voices raise its peak.
hook hdr_window 4dd3f90
  pre hdr rcx 0x1e0
  post hdr @rcx 0x1e0
# Per-ray gain pass 0x4db67e0 and its nested inputs. Sample one call per game frame, retaining every helper
# inside that selected call; the ray dump is the array's first ray. Unbounded short-dev evidence is retained.
hook ak_ray_gain 4db67e0
  max_calls_per_frame 1
  pre regs
  pre ctx rcx 0x1f0
  pre array rdx 0x10
  pre ray [rdx] 0x98
  pre defaults [img+0xc2e9c90] 0x70
  post ctx @rcx 0x1f0
  post ray [@rdx] 0x98
hook ak_ray_atten 4d69ed0
  within ak_ray_gain
  callers 4db685f-4db6864
  post regs
  post atten rax 0x220
# Attached context vf8 obstruction enable query (native attenuation oracle; 0x4db67e0 gain pass).
hook ak_ray_obstruction 4d69170
  within ak_ray_gain
  callers 4db67e0-4db7217
  pre regs
  post regs
# Curve and modulation calls nested in the gain pass; retain the incoming output pointer before stack reuse.
hook ak_ray_curve 4cf34f0
  within ak_ray_gain
  callers 4db67e0-4db7217
  pre regs
  pre table rcx 0x18
  pre points [rcx] 0x100
  pre segment r8 4
  post regs
  post segment @r8 4
hook ak_ray_mod 4d77560
  within ak_ray_gain
  callers 4db67e0-4db7217
  pre regs
  pre stk rsp 0x38
  post regs
  post db entry:[rsp+0x30] 4

# CAk listener/emitter ray positioning 0x4db82a0; one complete geometry input/output per game frame.
hook ak_ray_position 4db82a0
  max_calls_per_frame 1
  pre regs
  pre listener rcx 0xa0
  pre emitter rdx 0x80
  pre ray r8 0x98
  pre listener_owner [rcx+8] 0x60
  pre emitter_owner [rdx+8] 0x60
  pre probe [rcx+0x98] 0x10
  pre probe_owner [[rcx+0x98]+8] 0x40
  pre probe_position [[[rcx+0x98]+8]+0x20] 0x30
  post ray @r8 0x98
  post regs
