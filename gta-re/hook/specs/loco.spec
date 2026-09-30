# Player locomotion state, read at every frame tick (XInput poll at frame start on the game update thread).
# Load after frame.spec. Offsets: docs/re-gta/structures.md.
watch ped_matrix [[img+0x434a958]+8]+0x60 0x40
watch ped_velocity [[img+0x434a958]+8]+0x300 0x20
watch ped_velocity_alt [[img+0x434a958]+8]+0x4d0 0x10
watch ped_heading [[img+0x434a958]+8]+0x560 0x10
watch ped_mbr [[img+0x434a958]+8]+0x588 0x18
watch ped_flags_1090 [[img+0x434a958]+8]+0x1090 0x10
watch anim_velocity [[[img+0x434a958]+8]+0x50] 0x20
watch motion_task [[[img+0x434a958]+8]+0x1898] 0x180
