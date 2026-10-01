# Wall crawl (port/wallcrawl).

# Oracle: the original HeroStateWallCrawlMoveLocal motion 0x13eb1f0 and its steer helpers vs port/wallcrawl/move.cpp
# on random states (needs the game files).
add_executable(wallcrawl_move_oracle move_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_move_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_move_oracle COMMAND wallcrawl_move_oracle)
