# Frame ticks on pad-0 XInputGetState polls; FRAME dt = fwTimer time step (f32, GET_FRAME_TIME handler reads it).
frame_source xinput
frame_dt img+0x2e97274 4
# GET_FRAME_COUNT handler reads this u32.
watch frame_count img+0x2e9726c 4
