# Callers of the two Say wrappers seen in near-miss reactions (docs/re-gta/speech.md), with 0x300 bytes of stack so
# return addresses further up the chain can be read.
# 0x9e10b0: picks a context variation and calls core Say 0x9df090 (GENERIC_FRIGHTENED_HIGH, ret 0x9e12ee).
# 0x9defc0: Say wrapper returning to 0x9df068 (DODGE, GET_UP_FROM_FALL).
hook say_variation 9e10b0
  pre regs
  pre stack rsp 0x300
  max_calls_per_frame 16
hook say_wrap 9defc0
  pre regs
  pre stack rsp 0x300
  max_calls_per_frame 16
