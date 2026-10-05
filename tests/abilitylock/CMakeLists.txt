difftest(ability_lock lock_test.cpp)

# Oracle: the original 0x1068b10 / 0x106b710 vs MovesMask / ApplyMoves on random cases and on Peter's and Miles'
# MoveAbilities from the install (needs the game files).
add_executable(hero_moves_oracle moves_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(hero_moves_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(hero_moves_oracle PRIVATE msm2port)
add_test(NAME hero_moves_oracle COMMAND hero_moves_oracle)
