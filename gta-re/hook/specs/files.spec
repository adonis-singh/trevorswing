# Every file path GTA resolves to a device (owner engine-traffic): fiDevice::GetDevice 0x10caf0 (path rcx, read-only
# edx; returns the device), called by the stream open 0x102620 (then device vf1 Open) under the fopen-style 0x4f8450
# ('common:/data/version.txt' reader 0x31110). The returned device's vtable tells local file, packfile or mount alias.
hook file_device 10caf0
  pre path rcx 128
  post regs
  post device rax 8
