# Swing kick (port/abilities/swing_kick.cpp): HeroStateMeleeTweakSync motion against recorded calls.
difftest(swingkick_integrate integrate_test.cpp)

# Oracle: the original phase 1 motion 0x125b330 (integrator, collision avoidance 0x125a3a0, warp position 0x32d2100)
# vs port/abilities/swing_kick.cpp on random states (needs the game files).
add_executable(swingkick_motion_oracle motion_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(swingkick_motion_oracle PRIVATE msm2port)
add_test(NAME swingkick_motion_oracle COMMAND swingkick_motion_oracle)

# Replay of begin vf27, step vf30 and exit vf13 on recordings with re/specs/abilities/swing_kick.spec.
difftest(swingkick_replay replay_test.cpp)
