# State machine tests (docs/log/port-state.md). Each replays recorded calls from the test set sessions.
difftest(state_release release_test.cpp)
difftest(state_swing_exit exit_test.cpp)
difftest(state_swing_start start_test.cpp)
difftest(state_swing_jump jump_test.cpp)
difftest(state_swing_update update_test.cpp)
difftest(state_swing_enter enter_test.cpp)
difftest(state_air_exit air_exit_test.cpp)
difftest(state_init_vel init_vel_test.cpp)
