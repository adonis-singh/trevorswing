# SyncedAnimManagerGame (port/syncanim, docs/re/synced-anim-manager.md): oracles against Spider-Man2.exe and replays of the
# recorded manager images (dev/enemyreact-*).
difftest(syncanim_anchor_solve_oracle anchor_solve_oracle.cpp)
target_link_libraries(syncanim_anchor_solve_oracle PRIVATE swingoracle)
difftest(syncanim_participants_oracle participants_oracle.cpp)
target_link_libraries(syncanim_participants_oracle PRIVATE swingoracle)
difftest(syncanim_game_oracle game_oracle.cpp)
target_link_libraries(syncanim_game_oracle PRIVATE swingoracle)
# Replay of the anchor solve on the recorded calls of 0x36a25d0 (dev/enemyreact-2, -5, -6).
add_executable(syncanim_sam_solve_replay sam_solve_replay.cpp)
target_link_libraries(syncanim_sam_solve_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_solve_replay COMMAND syncanim_sam_solve_replay ${TS_RECORDINGS_DIR} dev/enemyreact-2
         dev/enemyreact-5 dev/enemyreact-6)
# Replay of the whole update on dev/syncanim-env-1: the engine's answers are the calls recorded inside each update.
add_executable(syncanim_sam_update_replay sam_update_replay.cpp)
target_link_libraries(syncanim_sam_update_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_update_replay COMMAND syncanim_sam_update_replay ${TS_RECORDINGS_DIR} dev/syncanim-env-1)
# Replay of the participant motion on dev/syncanim-env-1 (the calls whose actor object had a scale of exactly 1).
add_executable(syncanim_sam_motion_replay sam_motion_replay.cpp)
target_link_libraries(syncanim_sam_motion_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_motion_replay COMMAND syncanim_sam_motion_replay ${TS_RECORDINGS_DIR} dev/syncanim-env-1)
