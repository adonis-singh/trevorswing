# Sample runtime spec (ctl.py load harness/hook/specs/sample_pad_update.spec).
# nx::Input::GamepadXInput::vf5 = per-frame pad update, called for each of the 4 XInput pad objects.
# Object layout seen in its constructor (rva 0x3221880): size 0x120, +0x79 connected flag,
# +0x118 last packet number, +0x11c XInput user index.
hook pad_xinput_update 3221eb0
  pre regs
  pre pad_obj rcx 0x120
  post pad_obj_after @rcx 0x120
