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

# Oracle: original sweep issue, target change update, targeting setup and markup candidates vs
# port/launch/issue.cpp on random states (needs the game files).
add_executable(launch_issue_oracle issue_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(launch_issue_oracle PRIVATE msm2port)
add_test(NAME launch_issue_oracle COMMAND launch_issue_oracle)
