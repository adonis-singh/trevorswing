difftest(anim_swing swing_anim_test.cpp)
difftest(anim_zip zip_anim_test.cpp)
difftest(anim_vars vars_test.cpp)
difftest(anim_initanim initanim_test.cpp)

add_executable(pose_oracle pose_oracle.cpp)
target_link_libraries(pose_oracle PRIVATE swingoracle)
add_test(NAME pose_oracle COMMAND pose_oracle)
add_test(NAME pose_oracle_miles COMMAND pose_oracle 2000 miles)
