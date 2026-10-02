# msm2::assets against the MSM2 install (needs the game files).
add_executable(msm2_assets_test msm2_assets_test.cpp)
target_link_libraries(msm2_assets_test PRIVATE msm2port)
add_test(NAME msm2_assets_test COMMAND msm2_assets_test)

add_executable(msm2_suits_test msm2_suits_test.cpp)
target_link_libraries(msm2_suits_test PRIVATE msm2port)
add_test(NAME msm2_suits_test COMMAND msm2_suits_test)

add_executable(animclip_oracle animclip_oracle.cpp)
target_link_libraries(animclip_oracle PRIVATE swingoracle)
add_test(NAME animclip_oracle COMMAND animclip_oracle)
