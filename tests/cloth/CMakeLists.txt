# Oracle: MSM2's suit cloth by the exe against msm2::hcl (needs the game files); ctest runs Peter's plain clothes.
add_executable(cloth_oracle cloth_oracle.cpp take.cpp)
target_link_libraries(cloth_oracle PRIVATE msm2port tsrec swingoracle)
add_test(NAME cloth_oracle COMMAND cloth_oracle --frames 300 --lifted)
# The cloth takes against msm2::cloth::Rig (needs the game files).
difftest(cloth_take cloth_take_test.cpp take.cpp)
difftest(cloth_hero_wind_oracle hero_wind_oracle.cpp)
target_link_libraries(cloth_hero_wind_oracle PRIVATE swingoracle)
difftest(cloth_finish_load_oracle finish_load_oracle.cpp)
target_link_libraries(cloth_finish_load_oracle PRIVATE swingoracle)
foreach(t cloth_oracle cloth_take cloth_finish_load_oracle)
  target_compile_definitions(${t} PRIVATE TS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endforeach()
