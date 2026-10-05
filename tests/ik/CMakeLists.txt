# Oracle: the original IK solver functions vs port/ik/solve.cpp on random chains (needs the game files).
add_executable(ik_solve_oracle solve_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(ik_solve_oracle PRIVATE msm2port)
add_test(NAME ik_solve_oracle COMMAND ik_solve_oracle)
# Oracle: the chain-target component and IKManager vf12 vs port/ik/component.cpp (needs the game files).
add_executable(ik_targets_oracle targets_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(ik_targets_oracle PRIVATE msm2port)
add_test(NAME ik_targets_oracle COMMAND ik_targets_oracle)
