# port/anim/warp.cpp against the exe's 0x28c7f70 on random cases (needs the game files).
add_executable(warp_oracle warp_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(warp_oracle PRIVATE msm2port)
add_test(NAME warp_oracle COMMAND warp_oracle)
