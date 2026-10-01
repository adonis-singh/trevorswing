# Wall crawl (port/wallcrawl).

# Recorded check of the move batch 0x13ee5e0 on the test set (engine answers from the wallcrawl.spec hooks).
difftest(wallcrawl_move_replay move_replay.cpp)

# Oracle: the original HeroStateWallCrawlMoveLocal move batch 0x13ee5e0 (motion 0x13eb1f0 with its steer helpers,
# vf28, vf29, the frame message) vs port/wallcrawl on random states (needs the game files).
add_executable(wallcrawl_move_oracle move_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_move_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_move_oracle COMMAND wallcrawl_move_oracle)
