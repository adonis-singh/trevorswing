# Oracle tests of the web shot (docs/log/claude-webshooter.md): the original code from Spider-Man2.exe beside the port.
difftest(shot_collision_oracle collision_oracle.cpp)
target_link_libraries(shot_collision_oracle PRIVATE swingoracle)
