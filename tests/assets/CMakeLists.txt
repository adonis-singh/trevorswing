# msm2::assets against the MSM2 install (needs the game files).
add_executable(msm2_assets_test msm2_assets_test.cpp)
target_link_libraries(msm2_assets_test PRIVATE msm2port)
add_test(NAME msm2_assets_test COMMAND msm2_assets_test)
