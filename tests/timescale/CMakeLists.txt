# Oracle: TimeScaleSystem's request / set / resolve and the TimeScaleRamped component (port/timescale) from Spider-Man2.exe on random images (needs the game files).
difftest(timescale_oracle timescale_oracle.cpp)
target_link_libraries(timescale_oracle PRIVATE swingoracle)

# Replay of the component and the resolve on dev/finisher-feel-1 (re/specs/enemyreact/finisher_feel.spec): the three finishers' slow motion.
add_executable(timescale_replay timescale_replay.cpp)
target_link_libraries(timescale_replay PRIVATE msm2port tsrec)
add_test(NAME timescale_replay COMMAND timescale_replay ${TS_RECORDINGS_DIR} ${TS_TESTSET} dev/finisher-feel-1)
