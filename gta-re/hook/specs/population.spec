# Vehicle and ped creation (owner engine-traffic): who creates what, from the return addresses in the stack dumps
# (engine/tools/traffic/rec_stacks.py). Vehicle factory vtable 0x2642620 vf 8 0xed0680; ped factory (0x434a958,
# vtable 0x2633250, set by 0xd4ef80) vf 8 0xd4f030, which builds the ped in 0xd514c0 (CPed vtable 0x2703400 stored by
# the ctor 0x1b38fa0). Vehicle population entry 0xf03890 (no arguments, called from obfuscated code once per frame):
# every 9th call with its stack, for a replay. Both population entries run at rsp 0x4801fcf8, 0x308 bytes below the
# top of the main thread's stack (traffic_4), so their stack dumps are 0x300. The .data pages each population call
# writes (tse_traffic_replay on traffic_12: population state 0x43df000, focus 0x439d8f0, the AI queues' pages
# 0x4440000/0x4445000/0x4449000, ...; 0x3d7a000 holds the enable flag 0x3d7a591) are dumped before and after it.
# Ped population: traffic_3's ped_create stacks reach the ped create 0xd6f0b0 from 0xd6a9d0 (through its callees
# 0xd6e310, 0xd6e980, 0xd6e590; no static references, so called from obfuscated code too) and, for the drivers of
# ambient cars, from the driver setup 0xe8a690 -> 0xe2db20 -> 0xd70120.
# Vehicles are created in the vehicle population 0xf03890 (traffic_15: 228 of 298 through 0xf040cf -> 0xf06c10 ->
# 0xf09550, 69 through 0xf04080 -> 0xe121a0 -> 0xe12410; 0xf09550's 0xbe0-byte frame hides the rest of its stack).
# tls_block: the main thread's TLS block pointer; creation frees and allocates through the thread's current
# allocator at TLS +0x5c0 (0x18d0, from the ped factory create 0xd4f6c8 in traffic_14's held call 4068).
hook veh_create ed0680
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x400
  post regs
  max_calls_per_frame 4

hook ped_create d4f030
  pre regs
  pre stack rsp 0x400
  post regs
  max_calls_per_frame 4

hook veh_population f03890
  sample 9
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x300
  pre d28ca000 img+0x28ca000 0x1000
  pre d3d7a000 img+0x3d7a000 0x1000
  pre d439d000 img+0x439d000 0x1000
  pre d439e000 img+0x439e000 0x1000
  pre d439f000 img+0x439f000 0x1000
  pre d43a0000 img+0x43a0000 0x1000
  pre d43de000 img+0x43de000 0x1000
  pre d43df000 img+0x43df000 0x1000
  pre d4440000 img+0x4440000 0x1000
  pre d4445000 img+0x4445000 0x1000
  pre d4449000 img+0x4449000 0x1000
  pre d4717000 img+0x4717000 0x1000
  post d28ca000 img+0x28ca000 0x1000
  post d3d7a000 img+0x3d7a000 0x1000
  post d439d000 img+0x439d000 0x1000
  post d439e000 img+0x439e000 0x1000
  post d439f000 img+0x439f000 0x1000
  post d43a0000 img+0x43a0000 0x1000
  post d43de000 img+0x43de000 0x1000
  post d43df000 img+0x43df000 0x1000
  post d4440000 img+0x4440000 0x1000
  post d4445000 img+0x4445000 0x1000
  post d4449000 img+0x4449000 0x1000
  post d4717000 img+0x4717000 0x1000
  max_calls_per_frame 1

# The population job's results once it has finished: the world control pass's 0xf03510 waits for the job status
# 0x43df970 and then calls 0xf03640, which reads the result count 0x439d940 and the 0x3c-byte entries from 0x439d980.
# The job runs on a worker, so veh_population's post dumps of these pages are taken while it may still run.
hook veh_population_results f03640
  pre d439d000 img+0x439d000 0x1000
  pre d439e000 img+0x439e000 0x1000
  pre d439f000 img+0x439f000 0x1000
  pre d43a0000 img+0x43a0000 0x1000
  max_calls_per_frame 1

hook ped_population d6a9d0
  pre regs
  pre crt crt 0x40
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
  pre stack rsp 0x300
  pre d434d000 img+0x434d000 0x1000
  pre d434e000 img+0x434e000 0x1000
  pre d4350000 img+0x4350000 0x1000
  pre d4440000 img+0x4440000 0x1000
  pre d4445000 img+0x4445000 0x1000
  pre d4449000 img+0x4449000 0x1000
  pre d4473000 img+0x4473000 0x1000
  post d434d000 img+0x434d000 0x1000
  post d434e000 img+0x434e000 0x1000
  post d4350000 img+0x4350000 0x1000
  post d4440000 img+0x4440000 0x1000
  post d4445000 img+0x4445000 0x1000
  post d4449000 img+0x4449000 0x1000
  post d4473000 img+0x4473000 0x1000
  max_calls_per_frame 1
