# SyncedAnimManagerGame (port/syncanim, docs/re/synced-anim-manager.md): oracles against Spider-Man2.exe and replays of the
# recorded manager images (dev/enemyreact-*).
difftest(syncanim_anchor_solve_oracle anchor_solve_oracle.cpp)
target_link_libraries(syncanim_anchor_solve_oracle PRIVATE swingoracle)
