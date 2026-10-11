# Oracle tests of the status trackers (docs/log/claude-webshooter.md): the original code from Spider-Man2.exe beside the port.
difftest(status_tracker_oracle tracker_oracle.cpp)
target_link_libraries(status_tracker_oracle PRIVATE swingoracle)
add_executable(status_tracker_replay tracker_replay.cpp)
target_link_libraries(status_tracker_replay PRIVATE msm2port tsrec)
