# HeroWAMTargetPicker (port/wamtarget, msm2/wam_target.h): the originals from Spider-Man2.exe on random states
# next to the port (needs the game files).
add_executable(wamtarget_oracle target_oracle.cpp)
target_link_libraries(wamtarget_oracle PRIVATE swingoracle)
add_test(NAME wamtarget_oracle COMMAND wamtarget_oracle)

# Replay of the target pick 0xfc8320 on dev/wamtgt-3 (data/scratch/claude-wam-targets/take/rp.spec): every engine
# answer the original got is served to the port; picker, target, direction, point, flags and result id compared.
add_executable(wamtarget_replay target_replay.cpp)
target_link_libraries(wamtarget_replay PRIVATE msm2port tsrec)
add_test(NAME wamtarget_replay COMMAND wamtarget_replay ${TS_RECORDINGS_DIR} dev/wamtgt-3)
add_executable(wamtarget_picker_activate_oracle picker_activate_oracle.cpp)
target_link_libraries(wamtarget_picker_activate_oracle PRIVATE swingoracle)
add_test(NAME wamtarget_picker_activate_oracle COMMAND wamtarget_picker_activate_oracle)
