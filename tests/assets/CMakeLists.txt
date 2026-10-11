# msm2::assets against the MSM2 install (needs the game files).
add_executable(msm2_assets_test msm2_assets_test.cpp)
target_link_libraries(msm2_assets_test PRIVATE msm2port)
add_test(NAME msm2_assets_test COMMAND msm2_assets_test)

add_executable(msm2_suits_test msm2_suits_test.cpp)
target_link_libraries(msm2_suits_test PRIVATE msm2port)
add_test(NAME msm2_suits_test COMMAND msm2_suits_test)

add_executable(suit_pose_test suit_pose_test.cpp)
target_link_libraries(suit_pose_test PRIVATE msm2port)
add_test(NAME suit_pose_test COMMAND suit_pose_test)

add_executable(animclip_oracle animclip_oracle.cpp)
target_link_libraries(animclip_oracle PRIVATE swingoracle)
add_test(NAME animclip_oracle COMMAND animclip_oracle)

add_executable(clip_variable_oracle clip_variable_oracle.cpp)
target_link_libraries(clip_variable_oracle PRIVATE swingoracle)
add_test(NAME clip_variable_oracle COMMAND clip_variable_oracle)

add_executable(clip_events_test clip_events_test.cpp)
target_include_directories(clip_events_test PRIVATE ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host
                                                  ${PROJECT_SOURCE_DIR}/volumes/runtime)
target_link_libraries(clip_events_test PRIVATE msm2port tse_traversal)
add_test(NAME clip_events_test COMMAND clip_events_test ${PROJECT_SOURCE_DIR}/data/anim/graph)
