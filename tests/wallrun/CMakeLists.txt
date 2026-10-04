# Recorded checks of port/wallrun on harness/hook/specs/testset/wallrun.spec sessions.
difftest(wallrun_helpers wallrun_helpers.cpp)
difftest(wallrun_replay wallrun_replay.cpp)
difftest(wallrun_jump_replay wallrun_jump_replay.cpp)
difftest(wallrun_toledge_replay wallrun_toledge_replay.cpp)
difftest(wallrun_leap_replay wallrun_leap_replay.cpp)
difftest(wallrun_animto_replay wallrun_animto_replay.cpp)
difftest(wallrun_cornerhook_replay wallrun_cornerhook_replay.cpp)
difftest(wallrun_idle_replay wallrun_idle_replay.cpp)
difftest(wallrun_topmount_replay wallrun_topmount_replay.cpp)
difftest(wallrun_animentry_replay wallrun_animentry_replay.cpp)
difftest(wallrun_cornersling_replay wallrun_cornersling_replay.cpp)
difftest(wallrun_rangedentry_replay wallrun_rangedentry_replay.cpp)

# Oracle: the original helpers from Spider-Man2.exe against the port on random inputs (needs the game files).
difftest(wallrun_oracle wallrun_oracle.cpp)
target_link_libraries(wallrun_oracle PRIVATE swingoracle)
difftest(wallrun_entry_oracle wallrun_entry_oracle.cpp)
target_link_libraries(wallrun_entry_oracle PRIVATE swingoracle)
difftest(wallrun_swingvalid_oracle wallrun_swingvalid_oracle.cpp)
target_link_libraries(wallrun_swingvalid_oracle PRIVATE swingoracle)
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
difftest(wallrun_animto_driver_oracle wallrun_animto_driver_oracle.cpp)
target_link_libraries(wallrun_animto_driver_oracle PRIVATE swingoracle)
difftest(wallrun_cornerhook_oracle wallrun_cornerhook_oracle.cpp)
target_link_libraries(wallrun_cornerhook_oracle PRIVATE swingoracle)
difftest(wallrun_topmount_oracle wallrun_topmount_oracle.cpp)
target_link_libraries(wallrun_topmount_oracle PRIVATE swingoracle)
difftest(wallrun_animentry_oracle wallrun_animentry_oracle.cpp)
target_link_libraries(wallrun_animentry_oracle PRIVATE swingoracle)
difftest(wallrun_basis_oracle wallrun_basis_oracle.cpp)
target_link_libraries(wallrun_basis_oracle PRIVATE swingoracle)
difftest(wallrun_cornersling_oracle wallrun_cornersling_oracle.cpp)
target_link_libraries(wallrun_cornersling_oracle PRIVATE swingoracle)
difftest(wallrun_rangedentry_oracle wallrun_rangedentry_oracle.cpp)
target_link_libraries(wallrun_rangedentry_oracle PRIVATE swingoracle)
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(wallrun_contour_oracle wallrun_contour_oracle.cpp ${TS_HOST}/contour.cpp)
target_link_libraries(wallrun_contour_oracle PRIVATE swingoracle)
target_include_directories(wallrun_contour_oracle PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)

# GTA host wall run (gta/plugin/src/msm2host/wallrun.cpp) on Linux over a box world.
add_executable(wallrun_host wallrun_host.cpp ${TS_HOST}/wallrun.cpp ${TS_HOST}/wallrun_animto.cpp ${TS_HOST}/wallrun_animentry.cpp ${TS_HOST}/wallrun_leap.cpp ${TS_HOST}/wallrun_cornerhook.cpp ${TS_HOST}/wallrun_cornersling.cpp ${TS_HOST}/wallrun_rangedentry.cpp ${TS_HOST}/wallrun_topmount.cpp ${TS_HOST}/wallprobe.cpp ${TS_HOST}/tminput.cpp
               ${TS_HOST}/contour.cpp ${TS_HOST}/predict.cpp ${TS_HOST}/swing_anim_graph.cpp ${TS_HOST}/camera.cpp
               ${TS_HOST}/camera_world.cpp ${TS_HOST}/webropes.cpp)
target_link_libraries(wallrun_host PRIVATE msm2port tsrec)
target_include_directories(wallrun_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/port ${PROJECT_SOURCE_DIR}/volumes/runtime
                                                ${CMAKE_SOURCE_DIR}/tests/camera)
# Shared head snapshots contain tracked files; use the installed fixture interpreter from the common checkout.
execute_process(COMMAND git -C ${PROJECT_SOURCE_DIR} rev-parse --path-format=absolute --git-common-dir
                OUTPUT_VARIABLE WALLRUN_COMMON_GIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
get_filename_component(WALLRUN_REPOSITORY "${WALLRUN_COMMON_GIT}" DIRECTORY)
find_program(WALLRUN_FIXTURE_PYTHON NAMES python python3
             HINTS ${PROJECT_SOURCE_DIR}/volumes/.venv/bin ${WALLRUN_REPOSITORY}/volumes/.venv/bin REQUIRED)
add_test(NAME wallrun_box_ledge COMMAND ${WALLRUN_FIXTURE_PYTHON}
         ${CMAKE_CURRENT_SOURCE_DIR}/gen_box_ledge.py ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(wallrun_box_ledge PROPERTIES FIXTURES_SETUP wallrun_box)
add_test(NAME wallrun_host COMMAND wallrun_host ${PROJECT_SOURCE_DIR}/data/gta/tuning/wallrun.tswr7
         ${PROJECT_SOURCE_DIR}/data/gta/tuning/buttons.tbc ${CMAKE_CURRENT_BINARY_DIR}/wallrun_box.tslp
         ${CMAKE_CURRENT_BINARY_DIR}/wallrun_overhang.tslp ${CMAKE_CURRENT_BINARY_DIR}/wallrun_low.tslp
         ${PROJECT_SOURCE_DIR}/data/anim/graph ${PROJECT_SOURCE_DIR}/data/gta/tuning/camera.tct5
         ${PROJECT_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${PROJECT_SOURCE_DIR}/data/gta/tuning/webline.tswl2)
set_tests_properties(wallrun_host PROPERTIES FIXTURES_REQUIRED wallrun_box)
