# port/webmesh/spline_tube.cpp against the exe's 0x2b1c760 + 0x2b17040 on random ropes (needs the game files).
add_executable(spline_tube_oracle spline_tube_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(spline_tube_oracle PRIVATE msm2port)
add_test(NAME spline_tube_oracle COMMAND spline_tube_oracle)
