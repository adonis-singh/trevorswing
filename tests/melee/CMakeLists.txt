# The melee manager's move start, the hit and the hit packet (port/melee, docs/re/melee-start.md).
# Oracle: the originals from Spider-Man2.exe on random states vs the port (needs the game files).
difftest(melee_oracle melee_oracle.cpp)
target_link_libraries(melee_oracle PRIVATE swingoracle)
