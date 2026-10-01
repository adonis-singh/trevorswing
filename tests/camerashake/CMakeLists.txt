# Camera shake reset, init, tick, envelope and apply (port/camerashake) against the originals on random instances.
add_executable(camerashake_oracle shake_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(camerashake_oracle PRIVATE msm2port)
add_test(NAME camerashake_oracle COMMAND camerashake_oracle)
