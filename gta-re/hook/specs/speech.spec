# Ped speech and pain requests (docs/re-gta/speech.md). Speech entity = [ped+0x10e0] (audSpeechAudioEntity).
# `ret` is the return address at entry, which identifies the requesting game code.
# 0x9df090 core Say(entity, u32 context hash, r8 params, r9); 0x9d8400 Say(entity, context hash, params name, r9);
# 0x97f090 Say(entity, const char* context, const char* params, r9) (natives only);
# 0x97a210 pain request(entity, info*): info+8 f32, info+0x10 u32 pain / damage reason (0..0x21).
hook say_core 9df090
  pre regs
  pre ret rsp 8
  pre params r8 0x40
  max_calls_per_frame 16
hook say_hash 9d8400
  pre regs
  pre ret rsp 8
  max_calls_per_frame 16
hook say_str 97f090
  pre regs
  pre ret rsp 8
  pre context rdx 0x40
  max_calls_per_frame 16
hook pain 97a210
  pre regs
  pre ret rsp 8
  pre info rdx 0x40
  max_calls_per_frame 16
# 0x9e37e0(entity, edx = pain reason, r8 = info, xmm3): maps the reason to a pain line index and calls
# 0x9e4780(entity, edx = line index 0x1e..0x30, r8d, r9d), which says table[index] from WAVELOAD_PAIN_<char>.
hook pain_reason 9e37e0
  pre regs
  pre ret rsp 8
  max_calls_per_frame 16
hook pain_line 9e4780
  pre regs
  max_calls_per_frame 16
# Player speech entity state: +0x200/+0x230/+0x238 non-null = speech playing (0x97a590 IsAmbientSpeechPlaying).
watch speech_entity [[[img+0x434a958]+8]+0x10e0] 0x300
