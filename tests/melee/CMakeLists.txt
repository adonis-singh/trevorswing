# The melee manager's move start, the hit and the hit packet (port/melee, docs/re/melee-start.md).
# Oracle: the originals from Spider-Man2.exe on random states vs the port (needs the game files).
difftest(melee_oracle melee_oracle.cpp)
target_link_libraries(melee_oracle PRIVATE swingoracle)

# Oracle: the HeroStateMeleeAir processor OnEnter 0x1242f30 and its callback 0x1244140 (port/state/melee_air_enter.cpp).
difftest(melee_air_enter_oracle air_enter_oracle.cpp)
target_link_libraries(melee_air_enter_oracle PRIVATE swingoracle)
