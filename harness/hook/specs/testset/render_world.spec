# Native world uniform writer 2c62bc0, called by 2c662f0 for b6 (0x4a0 bytes).
# Scene inputs are placed view/atmosphere from ctx+650/+658; requested by engine-render 2026-10-03.
hook render_world 2c62bc0
  pre  regs
  pre  ctx rdx 0x1200
  pre  renderCfg img+0xc144158 0x560
  pre  hdrCfg img+0xc0b28e8 0x34
  pre  view [rdx+0x650] 0x1e00
  pre  atmo [rdx+0x658] 0x700
  post world @rcx 0x4a0
# Native b5 writer: 2c66037/2c660f7/2c4ce36 CALLs return +5; R9 is distinct from ctx+650.
# First64B of positive-projection R9 are copied to b5; displayed pass role remains unproved.
hook render_view 2c61a80
  callers 2c6603c-2c6603d 2c660fc-2c660fd 2c4ce3b-2c4ce3c
  max_calls_per_frame 64
  pre regs
  pre ret rsp 8
  pre stack rsp+0x28 0x10
  pre view r9 0x470
  pre ctx_view rdx+0x650 8
  pre prior [rdx+0x650]+0x530 0x40
  post regs
  post uniform @rcx 0x260
# 2c65d60 loads argument6 from entry RSP+30, copies 530B to RCX+40, then calls 2c65fb0.
# Capture the source role separately; only exact context/R9 nesting can identify a per-pass camera.
hook render_context 2c65d60
  max_calls_per_frame 64
  pre regs
  pre ret rsp 8
  pre stack rsp+0x28 0x20
  pre source [rsp+0x30] 0x530
  pre source_role [rsp+0x30]+0xf94 4
  post view @rcx+0x40 0x530
