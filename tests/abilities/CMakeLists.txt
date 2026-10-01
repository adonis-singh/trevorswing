# Traversal ability tests (docs/log/re-traversal.md). Each replays recorded calls from the test set sessions.
difftest(abilities_swing_corner swing_corner_test.cpp)
difftest(abilities_slingshot slingshot_test.cpp)
difftest(abilities_charge_jump charge_jump_test.cpp)
difftest(abilities_dive dive_test.cpp)
difftest(abilities_web_wings web_wings_test.cpp)
difftest(abilities_tm_input tm_input_test.cpp)
difftest(abilities_buttons buttons_test.cpp)

# GTA host web wings (gta/plugin/src/msm2host/wings.cpp) on Linux, chained over each recorded session.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(abilities_wings_host wings_host_test.cpp ${TS_HOST}/wings.cpp ${TS_HOST}/perks.cpp)
target_include_directories(abilities_wings_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
difftest(abilities_air_tricks air_tricks_test.cpp)
difftest(abilities_tminput_host tminput_host_test.cpp ${TS_HOST}/tminput.cpp)
target_include_directories(abilities_tminput_host PRIVATE ${TS_HOST})
