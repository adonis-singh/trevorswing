difftest(freerun_inputs_oracle inputs_oracle.cpp)
target_link_libraries(freerun_inputs_oracle PRIVATE swingoracle)
difftest(freerun_candidates_oracle candidates_oracle.cpp)
target_link_libraries(freerun_candidates_oracle PRIVATE swingoracle)
target_include_directories(freerun_candidates_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/ledge)
difftest(freerun_score_oracle score_oracle.cpp)
target_link_libraries(freerun_score_oracle PRIVATE swingoracle)
target_include_directories(freerun_score_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/ledge)
difftest(freerun_fit_oracle fit_oracle.cpp)
target_link_libraries(freerun_fit_oracle PRIVATE swingoracle)
difftest(freerun_targets_oracle targets_oracle.cpp)
target_link_libraries(freerun_targets_oracle PRIVATE swingoracle)
difftest(freerun_search_oracle search_oracle.cpp)
target_link_libraries(freerun_search_oracle PRIVATE swingoracle)
target_include_directories(freerun_search_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/ledge)
difftest(freerun_results_oracle results_oracle.cpp)
target_link_libraries(freerun_results_oracle PRIVATE swingoracle)
difftest(freerun_replay free_run_test.cpp)
target_include_directories(freerun_replay PRIVATE ${PROJECT_SOURCE_DIR}/tests/ledge)

# GTA host free-run targeting (gta/plugin/src/msm2host/freerun.cpp) over the LS LedgePaths with the tuning snapshots
# data/gta/tuning/freerun.tsfr (gta/plugin/tools/freerun_tuning.py) and perch.tpt.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(freerun_host host_freerun.cpp ${TS_HOST}/freerun.cpp ${TS_HOST}/perch.cpp ${TS_HOST}/mount.cpp
                            ${TS_HOST}/tminput.cpp ${TS_HOST}/answers.cpp)
target_link_libraries(freerun_host PRIVATE msm2port tsrec)
target_include_directories(freerun_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME freerun_host COMMAND freerun_host ${PROJECT_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp
                                                ${PROJECT_SOURCE_DIR}/data/gta/tuning/perch.tpt
                                                ${PROJECT_SOURCE_DIR}/data/gta/tuning/freerun.tsfr
                                                ${PROJECT_SOURCE_DIR}/data/gta/tuning/buttons.tbc)
