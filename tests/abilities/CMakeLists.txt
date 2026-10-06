# Traversal ability tests (docs/log/re-traversal.md). Each replays recorded calls from the test set sessions.
difftest(abilities_swing_corner swing_corner_test.cpp)
difftest(abilities_slingshot slingshot_test.cpp)
difftest(abilities_charge_jump charge_jump_test.cpp)
difftest(abilities_dive dive_test.cpp)
difftest(abilities_jump_dive jump_dive_test.cpp)
difftest(abilities_web_wings web_wings_test.cpp)
add_executable(abilities_wings_leveling wings_leveling_test.cpp)
target_link_libraries(abilities_wings_leveling PRIVATE msm2port tsrec)
add_test(NAME abilities_wings_leveling COMMAND abilities_wings_leveling ${TS_RECORDINGS_DIR}
                                  ${CMAKE_CURRENT_SOURCE_DIR}/wings_leveling_sessions.txt)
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

# Oracle: the original slingshot driver OnEnter 0x1311330, update 0x1312880 (aim 0x1312420), OnExit 0x1311690, processor
# OnEnter 0x130fab0, update 0x1310b20, OnExit 0x130ff80 and TransitionSlingshot 0x111bd60 vs
# port/abilities/slingshot.cpp on random cases (needs the game files).
add_executable(abilities_slingshot_oracle slingshot_oracle.cpp)
target_link_libraries(abilities_slingshot_oracle PRIVATE msm2port swingoracle)
add_test(NAME abilities_slingshot_oracle COMMAND abilities_slingshot_oracle)
