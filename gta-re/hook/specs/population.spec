# Vehicle and ped creation (owner engine-traffic): who creates what, from the return addresses in the stack dumps
# (engine/tools/traffic/rec_stacks.py). Vehicle factory vtable 0x2642620 vf 8 0xed0680; ped factory (0x434a958,
# vtable 0x2633250, set by 0xd4ef80) vf 8 0xd4f030, which builds the ped in 0xd514c0 (CPed vtable 0x2703400 stored by
# the ctor 0x1b38fa0). Vehicle population entry 0xf03890 (called from obfuscated code) for the per-frame count.
hook veh_create ed0680
  pre regs
  pre stack rsp 0x400
  post regs
  max_calls_per_frame 4

hook ped_create d4f030
  pre regs
  pre stack rsp 0x400
  post regs
  max_calls_per_frame 4

hook veh_population f03890
  pre regs
  max_calls_per_frame 1
