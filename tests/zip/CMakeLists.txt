difftest(zip_motion zip_motion_test.cpp)
difftest(zip_up zip_up_test.cpp)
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
difftest(zip_perch zip_perch_test.cpp)
difftest(zip_platform zip_platform_test.cpp)

# Oracle: original machine code of pure-math web-zip functions vs the port (needs the game files).
add_executable(zip_oracle zip_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_oracle PRIVATE msm2port tsrec)
add_test(NAME zip_oracle COMMAND zip_oracle)
add_executable(zip_perch_oracle zip_perch_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_perch_oracle PRIVATE msm2port tsrec)
add_test(NAME zip_perch_oracle COMMAND zip_perch_oracle)
add_executable(zip_perch_issue_oracle zip_perch_issue_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(zip_perch_issue_oracle PRIVATE msm2port tsrec)
add_test(NAME zip_perch_issue_oracle COMMAND zip_perch_issue_oracle)
add_executable(zip_near_ledge_oracle zip_near_ledge_oracle.cpp)
target_link_libraries(zip_near_ledge_oracle PRIVATE swingoracle)
add_test(NAME zip_near_ledge_oracle COMMAND zip_near_ledge_oracle)

# GTA host web zip (gta/plugin/src/msm2host/zip.cpp) on Linux, chained over each recorded session against the
# recorded game. Reads the tuning snapshot data/gta/tuning/zip.tzt (gta/plugin/tools/zip_tuning.py).
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(zip_host zip_host_test.cpp ${TS_HOST}/zip.cpp ${TS_HOST}/answers.cpp ${TS_HOST}/perks.cpp
         ${TS_HOST}/swing_anim_graph.cpp)
target_include_directories(zip_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
difftest(zip_stick_lock zip_stick_lock_test.cpp ${TS_HOST}/zip.cpp ${TS_HOST}/answers.cpp ${TS_HOST}/perks.cpp
         ${TS_HOST}/swing_anim_graph.cpp)
target_include_directories(zip_stick_lock PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)

# GTA host ledge crest and AutoLaunchSling (zip.cpp's crest, the sling zip, HostLedgeCrest) over HostPerch's
# hunter on the LS LedgePaths, with the perch and zip tuning snapshots.
add_executable(crest_host crest_host_test.cpp ${TS_HOST}/zip.cpp ${TS_HOST}/answers.cpp ${TS_HOST}/perks.cpp
                          ${TS_HOST}/perch.cpp ${TS_HOST}/swing_anim_graph.cpp)
target_link_libraries(crest_host PRIVATE msm2port tsrec)
target_include_directories(crest_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME crest_host COMMAND crest_host ${PROJECT_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp
                                            ${PROJECT_SOURCE_DIR}/data/gta/tuning/perch.tpt
                                            ${PROJECT_SOURCE_DIR}/data/gta/tuning/zip.tzt
                                            ${PROJECT_SOURCE_DIR}/data/anim/graph)
