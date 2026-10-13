difftest(anim_swing swing_anim_test.cpp)
difftest(anim_zip zip_anim_test.cpp)
difftest(anim_vars vars_test.cpp)
difftest(anim_initanim initanim_test.cpp)

add_executable(pose_oracle pose_oracle.cpp ../math/site.cpp)
target_link_libraries(pose_oracle PRIVATE swingoracle)
add_test(NAME pose_oracle COMMAND pose_oracle)
add_test(NAME pose_oracle_miles COMMAND pose_oracle 2000 miles)
add_test(NAME pose_command_time COMMAND pose_oracle 2000 peter phase)
add_test(NAME pose_command_time_miles COMMAND pose_oracle 2000 miles phase)
add_test(NAME pose_event_query COMMAND pose_oracle 2000 peter queries)
add_test(NAME pose_event_query_miles COMMAND pose_oracle 2000 miles queries)

add_executable(modifier_oracle modifier_oracle.cpp)
target_link_libraries(modifier_oracle PRIVATE swingoracle)
add_test(NAME modifier_oracle COMMAND modifier_oracle)
difftest(anim_modifier modifier_replay.cpp)

add_executable(skin_binding_oracle skin_binding_oracle.cpp)
target_link_libraries(skin_binding_oracle PRIVATE swingoracle)
add_test(NAME skin_binding_oracle COMMAND skin_binding_oracle)
set_tests_properties(skin_binding_oracle PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Oracle: ProceduralJointAlign's job 0x32664b0, blend 0x3265520 / 0x3266290 and pose write 0x2b12ce0 (msm2/prop_align.h) vs the original on
# random components (needs the game files).
add_executable(prop_align_oracle prop_align_oracle.cpp)
target_link_libraries(prop_align_oracle PRIVATE swingoracle)
add_test(NAME prop_align_oracle COMMAND prop_align_oracle)
difftest(anim_rate_window_oracle rate_window_oracle.cpp)
target_link_libraries(anim_rate_window_oracle PRIVATE swingoracle)
