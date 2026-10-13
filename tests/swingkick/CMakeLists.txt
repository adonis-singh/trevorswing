# Swing kick (port/abilities/swing_kick.cpp): HeroStateMeleeTweakSync motion against recorded calls.
difftest(swingkick_integrate integrate_test.cpp)

# Oracle: the original phase 1 motion 0x125b330 (integrator, collision avoidance 0x125a3a0, warp position 0x32d2100)
# vs port/abilities/swing_kick.cpp on random states (needs the game files).
add_executable(swingkick_motion_oracle motion_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(swingkick_motion_oracle PRIVATE msm2port)
add_test(NAME swingkick_motion_oracle COMMAND swingkick_motion_oracle)

# Replay of begin vf27, step vf30 and exit vf13 on recordings with re/specs/abilities/swing_kick.spec.
difftest(swingkick_replay replay_test.cpp)

# The GTA host (gta/plugin/src/msm2host/swingkick.cpp) closed loop over the recorded no-target kicks: the
# live-driven dev/swingkick-3/4 (tests/swingkick/sessions.txt) and the test set (testset/swing_kick; the Miles
# TweakSync moves in testset/air_tricks are counted, not hosted).
set(SK_MSM2HOST ${CMAKE_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(swingkick_host host_test.cpp ${SK_MSM2HOST}/swingkick.cpp ${SK_MSM2HOST}/wam.cpp ${SK_MSM2HOST}/finisher_host.cpp)
target_include_directories(swingkick_host PRIVATE ${SK_MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(swingkick_host PRIVATE msm2port tsrec)
add_test(NAME swingkick_host COMMAND swingkick_host ${TS_RECORDINGS_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/sessions.txt
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/swing_kick.tssk)
add_test(NAME swingkick_host_testset COMMAND swingkick_host ${TS_RECORDINGS_DIR} ${TS_TESTSET}
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/swing_kick.tssk)

# Oracle: MeleeSwingPointHunter (port/abilities/swing_kick_hunter.cpp) and the TweakSync web point 0x125af80 vs the
# originals on random states (needs the game files).
add_executable(swingkick_hunter_oracle hunter_oracle.cpp)
target_link_libraries(swingkick_hunter_oracle PRIVATE swingoracle)
add_test(NAME swingkick_hunter_oracle COMMAND swingkick_hunter_oracle)

# Replay of the hunter and the web point on dev/swingkick-web (skw_* hooks, data/scratch/claude-swingkick/take/skweb.spec).
add_executable(swingkick_hunter_replay hunter_replay.cpp)
target_link_libraries(swingkick_hunter_replay PRIVATE msm2port tsrec)
add_test(NAME swingkick_hunter_replay COMMAND swingkick_hunter_replay ${TS_RECORDINGS_DIR} dev/swingkick-web)

# The GTA host's swing kick web line (gta/plugin/src/msm2host/kickweb.cpp) driven by the recorded hunter, manager and
# event calls of dev/swingkick-web2: hunter state, rays, the web point's result, manager, rope calls and lines bit for bit.
add_executable(swingkick_kickweb_replay kickweb_replay.cpp ${SK_MSM2HOST}/kickweb.cpp)
target_include_directories(swingkick_kickweb_replay PRIVATE ${SK_MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(swingkick_kickweb_replay PRIVATE msm2port tsrec)
add_test(NAME swingkick_kickweb_replay COMMAND swingkick_kickweb_replay ${TS_RECORDINGS_DIR} dev/swingkick-web2)
