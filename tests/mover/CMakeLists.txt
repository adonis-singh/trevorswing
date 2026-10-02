# Hero mover (port/mover).

# Oracle: the original MoveProcessorGroundStandard probe issue 0x3529830 (with 0x352b260 and RotateAxisAngle real)
# vs port/mover/ground.cpp on random states (needs the game files).
add_executable(mover_oracle mover_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(mover_oracle PRIVATE msm2port)
add_test(NAME mover_oracle COMMAND mover_oracle)

# Oracle: HeroMoverManager's history push 0x350e240 and speed query vf26 0x350bac0 vs port/mover/history.cpp.
add_executable(history_oracle history_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(history_oracle PRIVATE msm2port)
add_test(NAME history_oracle COMMAND history_oracle)

# Oracle: MoveProcessorBodyStandard vf10 0x35235b0 with the capsule morph 0x3526940 vs port/mover/body.cpp.
add_executable(body_oracle body_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(body_oracle PRIVATE msm2port)
add_test(NAME body_oracle COMMAND body_oracle)

# Oracle: MoverManager's lift setters (0x350d190, 0x350d2f0, 0x350d4b0, 0x350d030 and their zero-target forms) and
# update 0x350daf0 vs port/mover/lift.cpp.
add_executable(lift_oracle lift_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(lift_oracle PRIVATE msm2port)
add_test(NAME lift_oracle COMMAND lift_oracle)

# Replay: the hero manager batch 0x10bbd60's joint lift and update on mover_lift.spec recordings vs port/mover/lift.cpp.
add_executable(lift_replay lift_replay.cpp)
target_link_libraries(lift_replay PRIVATE msm2port tsrec)
