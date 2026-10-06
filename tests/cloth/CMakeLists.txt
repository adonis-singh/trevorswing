# Oracle: MSM2's suit cloth by the exe against msm2::hcl (needs the game files); ctest runs Peter's plain clothes.
add_executable(cloth_oracle cloth_oracle.cpp take.cpp)
target_link_libraries(cloth_oracle PRIVATE msm2port tsrec swingoracle)
add_test(NAME cloth_oracle COMMAND cloth_oracle --frames 300 --lifted)
add_test(NAME cloth_lifetime COMMAND cloth_oracle --frames 2 --cycles 32 --warmup --lifted)
# Young Peter builds dependency edges; an uninitialized/unreset task graph grew after frame 3268.
add_test(NAME cloth_task_graph_lifetime COMMAND cloth_oracle --frames 3600 --cycles 2 --warmup --lifted
  characters/hero/hero_peterparker_young/hero_peterparker_young.model)
add_test(NAME cloth_gravity_cycles COMMAND cloth_oracle --frames 300 --warmup --gravity-cycles --lifted)
add_test(NAME suit_part_pose COMMAND cloth_oracle --frames 300 --cycles 3 --gravity-cycles --part-pose)
# The cloth takes against msm2::cloth::Rig (needs the game files).
# The test set records no cloth (cl_fill); dev/cloth_from_load is a take from the save's load (the cloth's creation
# included), re/specs/cloth/arachknight.spec, high_swings pad.
add_executable(cloth_take cloth_take_test.cpp take.cpp)
target_link_libraries(cloth_take PRIVATE msm2port tsrec)
add_test(NAME cloth_take COMMAND cloth_take ${TS_RECORDINGS_DIR}/dev/cloth_from_load)
difftest(cloth_hero_wind_oracle hero_wind_oracle.cpp)
target_link_libraries(cloth_hero_wind_oracle PRIVATE swingoracle)
difftest(cloth_finish_load_oracle finish_load_oracle.cpp)
target_link_libraries(cloth_finish_load_oracle PRIVATE swingoracle)
difftest(cloth_config_oracle cloth_config_oracle.cpp take.cpp)
target_link_libraries(cloth_config_oracle PRIVATE swingoracle)
difftest(cloth_hero_gravity_oracle hero_gravity_oracle.cpp)
target_link_libraries(cloth_hero_gravity_oracle PRIVATE swingoracle)
foreach(t cloth_oracle cloth_take cloth_finish_load_oracle cloth_config_oracle)
  target_compile_definitions(${t} PRIVATE TS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endforeach()
add_executable(bitmap_oracle bitmap_oracle.cpp)
target_link_libraries(bitmap_oracle PRIVATE msm2port swingoracle)
add_test(NAME bitmap_oracle COMMAND bitmap_oracle)
add_executable(bitmap_portable bitmap_oracle.cpp ${PROJECT_SOURCE_DIR}/port/math/bitmap.cpp)
target_compile_definitions(bitmap_portable PRIVATE TSE_SIMD_PORTABLE=1)
target_link_libraries(bitmap_portable PRIVATE msm2port swingoracle)
add_test(NAME bitmap_portable COMMAND bitmap_portable)
