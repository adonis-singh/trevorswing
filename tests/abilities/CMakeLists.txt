# Traversal ability tests (docs/log/re-traversal.md). Each replays recorded calls from the test set sessions.
difftest(abilities_swing_corner swing_corner_test.cpp)
difftest(abilities_slingshot slingshot_test.cpp)
difftest(abilities_charge_jump charge_jump_test.cpp)
difftest(abilities_dive dive_test.cpp)
difftest(abilities_jump_dive jump_dive_test.cpp)
difftest(abilities_web_wings web_wings_test.cpp)
difftest(abilities_tm_input tm_input_test.cpp)
difftest(abilities_buttons buttons_test.cpp)
# Oracle: the original ButtonTapped 0x10569d0 vs port/input/buttons.cpp on random caches (needs the game files).
difftest(abilities_buttons_oracle buttons_oracle.cpp)
target_link_libraries(abilities_buttons_oracle PRIVATE swingoracle)

# GTA host web wings (gta/plugin/src/msm2host/wings.cpp) on Linux, chained over each recorded session.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(abilities_wings_host wings_host_test.cpp ${TS_HOST}/wings.cpp ${TS_HOST}/perks.cpp)
target_include_directories(abilities_wings_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
difftest(abilities_air_tricks air_tricks_test.cpp)
difftest(abilities_tminput_host tminput_host_test.cpp ${TS_HOST}/tminput.cpp)
target_include_directories(abilities_tminput_host PRIVATE ${TS_HOST})

# Oracle: the original Jump vf32 trick slot 0x12ea7a0 and AirTrick2 batch 0x12c2840 vs port/abilities/air_tricks.cpp
# (JumpTrickSlot, TrickPoseRate) on random cases (needs the game files).
add_executable(abilities_air_tricks_oracle air_tricks_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(abilities_air_tricks_oracle PRIVATE msm2port)
add_test(NAME abilities_air_tricks_oracle COMMAND abilities_air_tricks_oracle)
