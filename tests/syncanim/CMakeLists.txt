# SyncedAnimManagerGame (port/syncanim, docs/re/synced-anim-manager.md): oracles against Spider-Man2.exe and replays of the
# recorded manager images (dev/enemyreact-*).
difftest(syncanim_anchor_solve_oracle anchor_solve_oracle.cpp)
target_link_libraries(syncanim_anchor_solve_oracle PRIVATE swingoracle)
difftest(syncanim_participants_oracle participants_oracle.cpp)
target_link_libraries(syncanim_participants_oracle PRIVATE swingoracle)
difftest(syncanim_game_oracle game_oracle.cpp)
target_link_libraries(syncanim_game_oracle PRIVATE swingoracle)
difftest(syncanim_modifier_oracle modifier_oracle.cpp)
target_link_libraries(syncanim_modifier_oracle PRIVATE swingoracle tsrec)
difftest(syncanim_init_oracle init_oracle.cpp)
target_link_libraries(syncanim_init_oracle PRIVATE swingoracle)
# Replay of the anchor solve on the recorded calls of 0x36a25d0 (dev/enemyreact-2, -5, -6; hook sam_solve, and dev/finisher-feel-4: hook cc_solve).
add_executable(syncanim_sam_solve_replay sam_solve_replay.cpp)
target_link_libraries(syncanim_sam_solve_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_solve_replay COMMAND syncanim_sam_solve_replay ${TS_RECORDINGS_DIR} dev/enemyreact-2
         dev/enemyreact-5 dev/enemyreact-6 dev/finisher-feel-4)
# Replay of the manager's creation on the hero Starts of dev/syncanim-host-1 / -2 (the Prius from the recorded AddGuest dump and the state).
add_executable(syncanim_init_replay init_replay.cpp)
target_link_libraries(syncanim_init_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_init_replay COMMAND syncanim_init_replay ${TS_RECORDINGS_DIR} dev/syncanim-host-1 dev/syncanim-host-2)
# Replay of the whole update on dev/syncanim-env-1: the engine's answers are the calls recorded inside each update.
add_executable(syncanim_sam_update_replay sam_update_replay.cpp)
target_link_libraries(syncanim_sam_update_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_update_replay COMMAND syncanim_sam_update_replay ${TS_RECORDINGS_DIR} dev/syncanim-env-1)
# Replay of the participant motion on dev/syncanim-env-1 (the calls whose actor object had a scale of exactly 1).
add_executable(syncanim_sam_motion_replay sam_motion_replay.cpp)
target_link_libraries(syncanim_sam_motion_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sam_motion_replay COMMAND syncanim_sam_motion_replay ${TS_RECORDINGS_DIR} dev/syncanim-env-1)
# The host layer (gta/plugin/src/msm2host/syncanim_host.cpp) against the recorded manager images: needs the MSM2 install and
# data/anim/graph (peter.tsag, hunter.tsag).
if(NOT CMAKE_CROSSCOMPILING)
  add_executable(syncanim_host_sync_test host_sync_test.cpp)
  target_include_directories(syncanim_host_sync_test PRIVATE ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host ${PROJECT_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(syncanim_host_sync_test PRIVATE msm2port tse_traversal tsrec)
  add_test(NAME syncanim_host_sync_test COMMAND syncanim_host_sync_test ${TS_RECORDINGS_DIR} ${PROJECT_SOURCE_DIR}/data/anim/graph
                   $ENV{HOME}/Games/MSM2 dev/syncanim-env-1 dev/enemyreact-2 dev/enemyreact-5 dev/enemyreact-6)
  # The host layer against dev/syncanim-host-1 / -2 (re/specs/enemyreact/syncanim_host.spec): root pose, the sync joint at a start, start path, begin + update + join, update with live guests.
  add_executable(syncanim_host_take_test host_take_test.cpp)
  target_include_directories(syncanim_host_take_test PRIVATE ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host ${PROJECT_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(syncanim_host_take_test PRIVATE msm2port tse_traversal tsrec)
  add_test(NAME syncanim_host_take_test COMMAND syncanim_host_take_test ${TS_RECORDINGS_DIR} ${PROJECT_SOURCE_DIR}/data/anim/graph
                   $ENV{HOME}/Games/MSM2 dev/syncanim-host-1)
  add_test(NAME syncanim_host_take_test_2 COMMAND syncanim_host_take_test ${TS_RECORDINGS_DIR} ${PROJECT_SOURCE_DIR}/data/anim/graph
                   $ENV{HOME}/Games/MSM2 dev/syncanim-host-2)
endif()
# Which moves of Peter's WAM graph name an anchor modifier (the HeroStateType's +0xaf / +0xb8).
add_executable(syncanim_modifier_survey modifier_survey.cpp)
target_link_libraries(syncanim_modifier_survey PRIVATE msm2port)
add_test(NAME syncanim_modifier_survey COMMAND syncanim_modifier_survey ${PROJECT_SOURCE_DIR}/data/gta/tuning/wam_peter.twam)
difftest(syncanim_sync_anchor_oracle sync_anchor_oracle.cpp)
target_link_libraries(syncanim_sync_anchor_oracle PRIVATE swingoracle tsrec)
# Replay of the sync anchor on the finisher camera's calls of 0x36a0340 (dev/finisher-feel-4: cc_solve images and cc_syncanchor results).
add_executable(syncanim_sync_anchor_replay sync_anchor_replay.cpp)
target_link_libraries(syncanim_sync_anchor_replay PRIVATE msm2port tsrec)
add_test(NAME syncanim_sync_anchor_replay COMMAND syncanim_sync_anchor_replay ${TS_RECORDINGS_DIR} dev/finisher-feel-4)
