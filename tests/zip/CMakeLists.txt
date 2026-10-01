difftest(zip_motion zip_motion_test.cpp)
difftest(zip_exit zip_exit_test.cpp)
difftest(zip_driver zip_driver_test.cpp)
difftest(zip_enter zip_enter_test.cpp)
difftest(zip_target zip_target_test.cpp)
difftest(zip_probes zip_probes_test.cpp)
difftest(zip_check zip_check_test.cpp)
difftest(zip_td zip_td_test.cpp)
difftest(zip_ctx zip_ctx_test.cpp)

# Oracle: original machine code of pure-math web-zip functions vs the port (needs the game files).
add_executable(zip_oracle zip_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_oracle PRIVATE msm2port)
add_test(NAME zip_oracle COMMAND zip_oracle)
