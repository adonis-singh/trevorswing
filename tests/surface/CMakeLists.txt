# Oracle: original machine code of MovingSurfaceRider / MovingSurface vs the port (needs the game files).
add_executable(surface_oracle surface_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(surface_oracle PRIVATE msm2port tsrec)
add_test(NAME surface_oracle COMMAND surface_oracle)
