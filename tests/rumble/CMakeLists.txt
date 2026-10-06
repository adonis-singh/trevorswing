# The rumble output stage (port/rumble) against the originals on random buffers and values.
add_executable(rumble_sink_oracle sink_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(rumble_sink_oracle PRIVATE msm2port)
add_test(NAME rumble_sink_oracle COMMAND rumble_sink_oracle)
