# Loaded at DLL attach (TS_SPEC).
# Frames tick on pad-0 polls: nx::Input::GamepadXInput polls XInputGetState once per frame on the main thread
# (measured: exactly 1 poll per frame, and exactly 1 HeroLocal::UpdateA call per tick).
frame_source xinput
# f64 simulation dt in seconds. HeroLocal::UpdateA receives exactly (float) of this value in xmm1 on every
# frame (1289/1289 in data/recordings/swing_spec_midtown). It is smoothed and capped (~25 ms) from the raw
# frame time at img+0xc10e700; see docs/log/msm2-harness.md.
frame_dt img+0xc10e6e8 8
