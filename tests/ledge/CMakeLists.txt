# LedgePath runtime tests (docs/re/ledgepaths.md, README.md). The difftests read the hooks of
# harness/hook/specs/testset/ledge.spec on the sessions of the test set file.
difftest(ledge_build build_test.cpp)
difftest(ledge_curve curve_test.cpp)
difftest(ledge_fill fill_test.cpp)
difftest(ledge_update update_test.cpp)
difftest(ledge_ref ref_test.cpp)

add_executable(ledge_world world_test.cpp)
target_link_libraries(ledge_world PRIVATE msm2port tsrec)
target_include_directories(ledge_world PRIVATE ${PROJECT_SOURCE_DIR}/volumes/runtime)
add_test(NAME ledge_world COMMAND ledge_world ${PROJECT_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp)
difftest(ledge_query_oracle query_oracle.cpp)
target_link_libraries(ledge_query_oracle PRIVATE swingoracle)
difftest(ledge_points_oracle points_oracle.cpp)
target_link_libraries(ledge_points_oracle PRIVATE swingoracle)
