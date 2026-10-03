difftest(anim_swing swing_anim_test.cpp)
difftest(anim_zip zip_anim_test.cpp)
difftest(anim_vars vars_test.cpp)
difftest(anim_initanim initanim_test.cpp)

add_executable(pose_oracle pose_oracle.cpp ../math/site.cpp)
target_link_libraries(pose_oracle PRIVATE swingoracle)
add_test(NAME pose_oracle COMMAND pose_oracle)
add_test(NAME pose_oracle_miles COMMAND pose_oracle 2000 miles)

add_executable(modifier_oracle modifier_oracle.cpp)
target_link_libraries(modifier_oracle PRIVATE swingoracle)
add_test(NAME modifier_oracle COMMAND modifier_oracle)
difftest(anim_modifier modifier_replay.cpp)

add_executable(skin_binding_oracle skin_binding_oracle.cpp)
target_link_libraries(skin_binding_oracle PRIVATE swingoracle)
add_test(NAME skin_binding_oracle COMMAND skin_binding_oracle)
set_tests_properties(skin_binding_oracle PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
