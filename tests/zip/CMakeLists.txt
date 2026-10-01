difftest(zip_motion zip_motion_test.cpp)
difftest(zip_exit zip_exit_test.cpp)
difftest(zip_driver zip_driver_test.cpp)
difftest(zip_enter zip_enter_test.cpp)
difftest(zip_target zip_target_test.cpp)
difftest(zip_probes zip_probes_test.cpp)
difftest(zip_check zip_check_test.cpp)
difftest(zip_td zip_td_test.cpp)
difftest(zip_ctx zip_ctx_test.cpp)
difftest(zip_ctxnum zip_ctxnum_test.cpp)
difftest(zip_mgr zip_mgr_test.cpp)
difftest(zip_lcrest zip_lcrest_test.cpp)

# Oracle: original machine code of pure-math web-zip functions vs the port (needs the game files).
add_executable(zip_oracle zip_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_oracle PRIVATE msm2port)
add_test(NAME zip_oracle COMMAND zip_oracle)
add_executable(zip_perch_oracle zip_perch_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_perch_oracle PRIVATE msm2port)
add_test(NAME zip_perch_oracle COMMAND zip_perch_oracle)
add_executable(zip_perch_issue_oracle zip_perch_issue_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_perch_issue_oracle PRIVATE msm2port)
add_test(NAME zip_perch_issue_oracle COMMAND zip_perch_issue_oracle)

# GTA host web zip (gta/plugin/src/msm2host/zip.cpp) on Linux, chained over each recorded session against the
# recorded game. Reads the tuning snapshot data/gta/tuning/zip.tzt (gta/plugin/tools/zip_tuning.py).
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(zip_host zip_host_test.cpp ${TS_HOST}/zip.cpp ${TS_HOST}/perks.cpp)
target_include_directories(zip_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
