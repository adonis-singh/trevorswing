# Hero animation graph runtime against recorded graph calls (docs/log/anim-blend.md).
difftest(animgraph graph_test.cpp)
# Graph::InstanceParam against the exe's 0x28d8c00 on every class's bindings (needs the game files).
add_executable(instance_param_oracle instance_param_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(instance_param_oracle PRIVATE msm2port)
add_test(NAME instance_param_oracle COMMAND instance_param_oracle ${PROJECT_SOURCE_DIR}/data/anim/graph)
