# HeroWAMTargetPicker (port/wamtarget, msm2/wam_target.h): the originals from Spider-Man2.exe on random states
# next to the port (needs the game files).
add_executable(wamtarget_oracle target_oracle.cpp)
target_link_libraries(wamtarget_oracle PRIVATE swingoracle)
add_test(NAME wamtarget_oracle COMMAND wamtarget_oracle)
