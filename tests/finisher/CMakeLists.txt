# The decision side of the active finisher (port/finisher, docs/re/finisher.md).
# Oracle: WAMFinisherStateTracker's functions from Spider-Man2.exe on random fake objects vs the port (needs the game files).
difftest(finisher_tracker_oracle tracker_oracle.cpp)
target_link_libraries(finisher_tracker_oracle PRIVATE swingoracle)

# Replay of CanFinish / the level on dev/finisher-4 (re/specs/enemyreact/finisher_gates.spec): 10099 calls of the target pick and the graph node.
add_executable(finisher_tracker_replay tracker_replay.cpp)
target_link_libraries(finisher_tracker_replay PRIVATE msm2port tsrec)
add_test(NAME finisher_tracker_replay COMMAND finisher_tracker_replay ${TS_RECORDINGS_DIR} ${TS_TESTSET} dev/finisher-4)

# The loaders of the finisher's config values against the install (needs the game files).
add_executable(finisher_config_check config_check.cpp)
target_link_libraries(finisher_config_check PRIVATE msm2port tsrec)
add_test(NAME finisher_config_check COMMAND finisher_config_check)

# Oracle: HeroSpiderAssaultManager's AddFocus / SpendFocus, bar counts and resets from Spider-Man2.exe vs the port (needs the game files).
difftest(finisher_focus_oracle focus_oracle.cpp)
target_link_libraries(finisher_focus_oracle PRIVATE swingoracle)

# Replay of AddFocus / SpendFocus on dev/finisher-4: the manager's bars before and after each call (needs the game files for the config).
add_executable(finisher_focus_replay focus_replay.cpp)
target_link_libraries(finisher_focus_replay PRIVATE msm2port tsrec)
add_test(NAME finisher_focus_replay COMMAND finisher_focus_replay ${TS_RECORDINGS_DIR} ${TS_TESTSET} dev/finisher-4)
