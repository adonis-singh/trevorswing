# On the dev take until the daily test set records harness/hook/specs/testset/aim.spec.
add_executable(aim_replay aim_replay.cpp)
target_link_libraries(aim_replay PRIVATE msm2port tsrec)
add_test(NAME aim_replay COMMAND aim_replay ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${TS_RECORDINGS_DIR}/dev/aim-crawl2)
difftest(aim_manager_oracle aim_manager_oracle.cpp)
target_link_libraries(aim_manager_oracle PRIVATE swingoracle)
difftest(aim_mode_replay aim_mode_replay.cpp)
difftest(aim_view_oracle aim_view_oracle.cpp)
target_link_libraries(aim_view_oracle PRIVATE swingoracle)
