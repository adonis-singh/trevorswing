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
