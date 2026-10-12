# Oracle tests and replays of the bot states (docs/log/claude-webshooter.md, Round seven): the original code from Spider-Man2.exe beside the port.
difftest(botstate_wall_oracle wall_oracle.cpp)
target_link_libraries(botstate_wall_oracle PRIVATE swingoracle)
difftest(botstate_wall_hit_oracle wall_hit_oracle.cpp)
target_link_libraries(botstate_wall_hit_oracle PRIVATE swingoracle)
add_executable(botstate_wall_replay wall_replay.cpp)
target_link_libraries(botstate_wall_replay PRIVATE msm2port tsrec)
add_executable(botstate_wall_enter_replay wall_enter_replay.cpp)
target_link_libraries(botstate_wall_enter_replay PRIVATE msm2port tsrec)
