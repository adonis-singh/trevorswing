# Wwise calls (docs/re/hero-audio.md). The exe exports the AK::SoundEngine API (PE export table), so hooking the
# exports records every caller. Ids are Wwise FNV-1 hashes of event/switch/state/RTPC names; game objects are
# the game's AkGameObjectIDs (RegisterGameObj names them). Arguments are registers, hence regs dumps.
# PostEvent(u32 event rcx, u64 obj rdx, u32 flags r8, callback r9, ...) -> playing id
hook ak_post_event 4d5d620
  pre regs
# SetSwitch(u32 group rcx, u32 state rdx, u64 obj r8)
hook ak_set_switch 4d642f0
  pre regs
# SetState(u32 group rcx, u32 state rdx)
hook ak_set_state 4d640e0
  pre regs
# SetRTPCValue(u32 rtpc rcx, float xmm1, u64 obj r8, i32 ms r9, ...)
hook ak_set_rtpc 4d63b20
  pre regs
# RegisterGameObj(u64 obj rcx, const char* name rdx)
hook ak_register_obj 4d60390
  pre regs
  pre name rdx 64
