# StickWorldDirection 0x144e060 (docs/re/stick.md).
difftest(input_stick stick_test.cpp)
# Pad -> Input_Axis pipeline (docs/re/input.md).
difftest(input_pad pad_test.cpp)
# Oracle: the exe's helper functions vs the port on random inputs. Needs the game files.
add_executable(input_stick_oracle stick_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(input_stick_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/math)
target_link_libraries(input_stick_oracle PRIVATE msm2port)
add_test(NAME input_stick_oracle COMMAND input_stick_oracle)
# Oracle: 0x29decf0 (bound sources held above a threshold over a window) vs HeldAbove. Needs the game files.
add_executable(input_held_oracle held_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(input_held_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/math)
target_link_libraries(input_held_oracle PRIVATE msm2port)
add_test(NAME input_held_oracle COMMAND input_held_oracle)
