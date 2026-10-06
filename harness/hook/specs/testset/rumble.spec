# Controller rumble (docs/re/rumble.md). MSM2's rumble is Wwise Motion: the motion bus renders on the audio thread
# into NxInputRumbleSink (vtable 0x812be78), whose base 0x4cf47b0 keeps each channel's peak |sample| x volume ramp
# per audio frame and 0x2d2b370 copies the peaks to img+0x9f6ac18 (left, right). The sound update 0x2d508b0 hands
# them to NxInputImpl vf72 0x31c12f0 (pad, motor, value clamped to [0, 1]); the gamepad update sends them through
# GamepadXInput vf3 0x3222230: XInputSetState(user [rcx+0x11c], trunc(left * 65535), trunc(right * 65535)).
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
hook rumble_consume 4cf47b0
  pre args reg:r8 8
  pre sink rcx 0x18
  pre buf rdx 0x18
  pre samples [rdx] 0x2000
