# Recorded checks of port/wallrun on harness/hook/specs/testset/wallrun.spec sessions.
difftest(wallrun_helpers wallrun_helpers.cpp)
difftest(wallrun_replay wallrun_replay.cpp)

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
