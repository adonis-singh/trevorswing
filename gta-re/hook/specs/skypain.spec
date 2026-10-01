# Who stops a pain sound while the player is in skydive (docs/re-gta/speech.md): 0x9d11d0(speech entity, 0, 1) stops
# the playing pain sound; its callers are all in the speech code (0x971930, 0x9bca10, 0x9d7960, 0x9e37e0, 0x9e4780,
# ...). The return address and the stack give the caller chain. Load with speech.spec.
hook speech_stop 9d11d0
  pre regs
  pre ret rsp 8
  pre stack rsp 0x400
  max_calls_per_frame 16
