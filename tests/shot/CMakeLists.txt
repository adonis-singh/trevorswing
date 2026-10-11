# Oracle tests of the web shot (docs/log/claude-webshooter.md): the original code from Spider-Man2.exe beside the port.
difftest(shot_collision_oracle collision_oracle.cpp)
target_link_libraries(shot_collision_oracle PRIVATE swingoracle)
# Replays of the take data/recordings/dev/webshot-1 (a dev session: not in tests/testset.txt; the tests name it themselves).
add_executable(shot_collision_replay collision_replay.cpp)
target_link_libraries(shot_collision_replay PRIVATE msm2port tsrec)
difftest(shot_homing_oracle homing_oracle.cpp)
target_link_libraries(shot_homing_oracle PRIVATE swingoracle)
difftest(shot_aim_offset_oracle aim_offset_oracle.cpp)
target_link_libraries(shot_aim_offset_oracle PRIVATE swingoracle)
difftest(shot_hit_oracle hit_oracle.cpp)
target_link_libraries(shot_hit_oracle PRIVATE swingoracle)
add_executable(shot_hit_replay hit_replay.cpp)
target_link_libraries(shot_hit_replay PRIVATE msm2port tsrec)
