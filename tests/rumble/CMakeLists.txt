# The rumble output stage (port/rumble) against the originals on random buffers and values.
add_executable(rumble_sink_oracle sink_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(rumble_sink_oracle PRIVATE msm2port)
add_test(NAME rumble_sink_oracle COMMAND rumble_sink_oracle)
# The same stage on recorded MSM2 frames (data/recordings/dev/rumble_bake: the haptic bake take; dev/rumble_swing: a
# swing take); both carry the sink's input.
add_executable(rumble_sink_replay sink_replay.cpp)
target_link_libraries(rumble_sink_replay PRIVATE msm2port tsrec)
add_test(NAME rumble_sink_replay COMMAND rumble_sink_replay ${TS_RECORDINGS_DIR}/dev/rumble_bake ${TS_RECORDINGS_DIR}/dev/rumble_swing)
