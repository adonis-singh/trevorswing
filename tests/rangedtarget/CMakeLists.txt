# HeroRangedTargetProcessor / Collider ports (port/rangedtarget, msm2/ranged_target.h): the originals from Spider-Man2.exe
# on random states next to the port (needs the game files). Run: build/tests/rangedtarget/<name> [cases] [seed]
function(rt_oracle name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE swingoracle)
  add_test(NAME ${name} COMMAND ${name} 100000)
endfunction()

rt_oracle(rangedtarget_occlusion_oracle occlusion_oracle.cpp)
rt_oracle(rangedtarget_pick_oracle pick_oracle.cpp)
rt_oracle(rangedtarget_score_oracle score_oracle.cpp)
rt_oracle(rangedtarget_types_oracle types_oracle.cpp)
rt_oracle(rangedtarget_stick_oracle stick_oracle.cpp)
rt_oracle(rangedtarget_regions_oracle regions_oracle.cpp)
rt_oracle(rangedtarget_setup_oracle setup_oracle.cpp)
rt_oracle(rangedtarget_requests_oracle requests_oracle.cpp)
