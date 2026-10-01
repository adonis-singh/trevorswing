# port/anim/facing.cpp against the exe's 0x28c8f30 on random cases (needs the game files).
add_executable(facing_oracle facing_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(facing_oracle PRIVATE msm2port)
add_test(NAME facing_oracle COMMAND facing_oracle)
