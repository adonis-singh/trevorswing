# Point launch tests (docs/log/port-launch.md). Each replays recorded calls from the test set sessions.
difftest(launch_velocity velocity_test.cpp)
difftest(launch_motion motion_test.cpp)
difftest(launch_flight flight_test.cpp)
difftest(launch_tm tm_test.cpp)
difftest(launch_enter enter_test.cpp)
difftest(launch_select select_test.cpp)
difftest(launch_build build_test.cpp)
difftest(launch_insert insert_test.cpp)
difftest(launch_segment segment_test.cpp)
difftest(launch_issue issue_test.cpp)
difftest(launch_frame frame_test.cpp)
difftest(launch_gather gather_test.cpp)
difftest(launch_post post_test.cpp)
difftest(launch_proc proc_test.cpp)
difftest(launch_penter penter_test.cpp)
difftest(launch_warp warp_test.cpp)
difftest(launch_driver driver_test.cpp)
difftest(launch_gate gate_test.cpp)
difftest(launch_tracker tracker_launch_test.cpp)
difftest(launch_wall wall_test.cpp)
difftest(launch_prompt prompt_test.cpp)

# Oracle: original sweep issue, target change update, targeting setup and markup candidates vs
# port/launch/issue.cpp on random states (needs the game files).
add_executable(launch_issue_oracle issue_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_issue_oracle PRIVATE msm2port)
add_test(NAME launch_issue_oracle COMMAND launch_issue_oracle)

# Oracle: original path clear test 0x13a9b50 and aim offset 0x13a8810 vs port/launch/driver.cpp on random
# states (needs the game files).
add_executable(launch_driver_oracle driver_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_driver_oracle PRIVATE msm2port)
add_test(NAME launch_driver_oracle COMMAND launch_driver_oracle)

# Processor queries (port/launch/query.cpp) and the whole UpdateMotion 0x13ab400 against the originals.
add_executable(launch_query_oracle query_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_query_oracle PRIVATE msm2port)
add_test(NAME launch_query_oracle COMMAND launch_query_oracle)

# Ledge snap 0x1457b40 and its LedgeRef walkers (port/launch/ledge_snap.cpp) against the originals over the MSM2
# tile i22 and Los Santos ledge paths.
add_executable(launch_snap_oracle snap_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_snap_oracle PRIVATE msm2port)
add_test(NAME launch_snap_oracle COMMAND launch_snap_oracle 20000 ${PROJECT_SOURCE_DIR})

# GTA host perch targeting (gta/plugin/src/msm2host/perch.cpp) over the LS LedgePaths with the tuning snapshot
# data/gta/tuning/perch.tpt (gta/plugin/tools/perch_tuning.py).
add_executable(perch_host perch_host_test.cpp ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host/perch.cpp
                          ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host/answers.cpp)
target_link_libraries(perch_host PRIVATE msm2port tsrec)
target_include_directories(perch_host PRIVATE ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host
                                              ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME perch_host COMMAND perch_host ${PROJECT_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp
                                            ${PROJECT_SOURCE_DIR}/data/gta/tuning/perch.tpt)

# GTA host point launch (gta/plugin/src/msm2host/launch.cpp) over HostPerch targets with the snapshot
# data/gta/tuning/launch.tpl (gta/plugin/tools/launch_tuning.py) and the hero graph.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(launch_host launch_host_test.cpp ${TS_HOST}/launch.cpp ${TS_HOST}/camera_shake.cpp ${TS_HOST}/perch.cpp ${TS_HOST}/perks.cpp
                           ${TS_HOST}/swing_anim_graph.cpp ${TS_HOST}/answers.cpp ${TS_HOST}/webropes.cpp)
target_link_libraries(launch_host PRIVATE msm2port tsrec)
target_include_directories(launch_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME launch_host COMMAND launch_host ${PROJECT_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp
                                              ${PROJECT_SOURCE_DIR}/data/gta/tuning/perch.tpt
                                              ${PROJECT_SOURCE_DIR}/data/gta/tuning/launch.tpl
                                              ${PROJECT_SOURCE_DIR}/data/anim/graph
                                              ${PROJECT_SOURCE_DIR}/data/gta/tuning/camerashake.tcs
                                              ${PROJECT_SOURCE_DIR}/data/gta/tuning/high_swings.tst
                                              ${PROJECT_SOURCE_DIR}/data/gta/tuning/webline.tswl2)

# Oracle: HeroStateZipToWall processor and driver overrides (port/launch/wall.cpp) and the root motions 0x13a32d0 /
# 0x13a3a90 (port/launch/proc.cpp) against the originals on random states (needs the game files).
add_executable(launch_wall_oracle wall_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_wall_oracle PRIVATE msm2port)
add_test(NAME launch_wall_oracle COMMAND launch_wall_oracle)
# Oracle: processor batch B parts (IssueAirSlingValidation 0x13a00d0, port/launch/proc.cpp) against the originals
# on random states (needs the game files).
add_executable(launch_proc_oracle proc_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_proc_oracle PRIVATE msm2port)
add_test(NAME launch_proc_oracle COMMAND launch_proc_oracle)
# Oracle: HTM vf131 0x111e330 ZipToWall request with its transition data builders (port/launch/wall_request.cpp)
# against the original on random states (needs the game files).
add_executable(launch_wall_request_oracle wall_request_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_wall_request_oracle PRIVATE msm2port)
add_test(NAME launch_wall_request_oracle COMMAND launch_wall_request_oracle)
