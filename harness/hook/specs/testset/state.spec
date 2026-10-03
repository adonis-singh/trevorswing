# Hero state transitions (docs/re/hooks-for-recorder.md section 3). State::OnEnter is reached from every
# state's OnEnter; vt -> class via data/re/vtables.tsv (slot 0). Filter to the hero with hero_update's actor.
# Reader: python3 harness/states.py data/recordings/<session>
hook state_enter 3673ab0
  pre vt    rcx 8
  pre actor rcx+0x10 8
  pre data  rdx 0x28
hook hero_update f02130
  pre actor rcx+0x10 8
  # Material depth/fade globals initialized by MSM2 startup (native GPU packer 0x2ae7140).
  pre renderMaterialGlobals img+0xc144158 0x88
