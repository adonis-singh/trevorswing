# Wwise calls (docs/re/hero-audio.md). The exe exports the AK::SoundEngine API (PE export table), so hooking the
# exports records every caller. Ids are Wwise FNV-1 hashes of event/switch/state/RTPC names (data/msm2/wwise_names.tsv);
# game objects are the game's AkGameObjectIDs (RegisterGameObj names the hero's 'Spider-Man').
# Reader: python3 harness/hero_audio.py data/recordings/<session>
# PostEvent(u32 event, u64 obj, u32 flags, callback, ...) -> playing id
hook ak_post_event 4d5d620
  pre args reg:rcx,rdx 16
# SetSwitch(u32 group, u32 state, u64 obj)
hook ak_set_switch 4d642f0
  pre args reg:rcx,rdx,r8 24
# SetState(u32 group, u32 state)
hook ak_set_state 4d640e0
  pre args reg:rcx,rdx 16
# SetRTPCValue(u32 rtpc, float value, u64 obj, i32 ms, ...)
hook ak_set_rtpc 4d63b20
  pre args reg:rcx,xmm1,r8 32
# RegisterGameObj(u64 obj, const char* name)
hook ak_register_obj 4d60390
  pre args reg:rcx 8
  pre name rdx 64
