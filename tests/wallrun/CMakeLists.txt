# Recorded checks of port/wallrun on harness/hook/specs/testset/wallrun.spec sessions.
difftest(wallrun_helpers wallrun_helpers.cpp)
difftest(wallrun_replay wallrun_replay.cpp)
difftest(wallrun_jump_replay wallrun_jump_replay.cpp)
difftest(wallrun_toledge_replay wallrun_toledge_replay.cpp)
difftest(wallrun_leap_replay wallrun_leap_replay.cpp)

# Oracle: the original helpers from Spider-Man2.exe against the port on random inputs (needs the game files).
difftest(wallrun_oracle wallrun_oracle.cpp)
target_link_libraries(wallrun_oracle PRIVATE swingoracle)
difftest(wallrun_entry_oracle wallrun_entry_oracle.cpp)
target_link_libraries(wallrun_entry_oracle PRIVATE swingoracle)
difftest(wallrun_lane_oracle wallrun_lane_oracle.cpp)
target_link_libraries(wallrun_lane_oracle PRIVATE swingoracle)
difftest(wallrun_jump_oracle wallrun_jump_oracle.cpp)
target_link_libraries(wallrun_jump_oracle PRIVATE swingoracle)
difftest(wallrun_recv_oracle wallrun_recv_oracle.cpp)
target_link_libraries(wallrun_recv_oracle PRIVATE swingoracle)
difftest(wallrun_recv_anim_oracle wallrun_recv_anim_oracle.cpp)
target_link_libraries(wallrun_recv_anim_oracle PRIVATE swingoracle)
difftest(wallrun_wrjump_oracle wallrun_wrjump_oracle.cpp)
target_link_libraries(wallrun_wrjump_oracle PRIVATE swingoracle)
difftest(wallrun_jumpstate_oracle wallrun_jumpstate_oracle.cpp)
target_link_libraries(wallrun_jumpstate_oracle PRIVATE swingoracle)
difftest(wallrun_toledge_oracle wallrun_toledge_oracle.cpp)
target_link_libraries(wallrun_toledge_oracle PRIVATE swingoracle)
difftest(wallrun_idle_oracle wallrun_idle_oracle.cpp)
target_link_libraries(wallrun_idle_oracle PRIVATE swingoracle)
difftest(wallrun_leap_oracle wallrun_leap_oracle.cpp)
target_link_libraries(wallrun_leap_oracle PRIVATE swingoracle)
difftest(wallrun_animto_oracle wallrun_animto_oracle.cpp)
target_link_libraries(wallrun_animto_oracle PRIVATE swingoracle)
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(wallrun_contour_oracle wallrun_contour_oracle.cpp ${TS_HOST}/contour.cpp)
target_link_libraries(wallrun_contour_oracle PRIVATE swingoracle)
target_include_directories(wallrun_contour_oracle PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)

# GTA host wall run (gta/plugin/src/msm2host/wallrun.cpp) on Linux over a box world.
add_executable(wallrun_host wallrun_host.cpp ${TS_HOST}/wallrun.cpp ${TS_HOST}/wallprobe.cpp ${TS_HOST}/tminput.cpp
               ${TS_HOST}/contour.cpp ${TS_HOST}/predict.cpp ${TS_HOST}/swing_anim_graph.cpp)
target_link_libraries(wallrun_host PRIVATE msm2port tsrec)
target_include_directories(wallrun_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME wallrun_box_ledge COMMAND ${PROJECT_SOURCE_DIR}/volumes/.venv/bin/python
         ${CMAKE_CURRENT_SOURCE_DIR}/gen_box_ledge.py ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(wallrun_box_ledge PROPERTIES FIXTURES_SETUP wallrun_box)
add_test(NAME wallrun_host COMMAND wallrun_host ${PROJECT_SOURCE_DIR}/data/gta/tuning/wallrun.tswr5
         ${PROJECT_SOURCE_DIR}/data/gta/tuning/buttons.tbc ${CMAKE_CURRENT_BINARY_DIR}/wallrun_box.tslp
         ${CMAKE_CURRENT_BINARY_DIR}/wallrun_overhang.tslp ${PROJECT_SOURCE_DIR}/data/anim/graph)
set_tests_properties(wallrun_host PROPERTIES FIXTURES_REQUIRED wallrun_box)
