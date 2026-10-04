# Hero animation graph runtime against recorded graph calls (docs/log/anim-blend.md).
difftest(animgraph graph_test.cpp)
# Graph::InstanceParam against the exe's 0x28d8c00 on every class's bindings (needs the game files).
add_executable(instance_param_oracle instance_param_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(instance_param_oracle PRIVATE msm2port)
add_test(NAME instance_param_oracle COMMAND instance_param_oracle ${PROJECT_SOURCE_DIR}/data/anim/graph)

add_executable(graph_query_oracle query_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/site.cpp)
target_link_libraries(graph_query_oracle PRIVATE swingoracle)
add_test(NAME graph_query_oracle COMMAND graph_query_oracle ${PROJECT_SOURCE_DIR}/data/anim/graph)
add_executable(graph_blend_oracle blend_oracle.cpp)
target_link_libraries(graph_blend_oracle PRIVATE swingoracle)
add_test(NAME graph_blend_oracle COMMAND graph_blend_oracle)
add_executable(graph_binding_oracle binding_oracle.cpp)
target_link_libraries(graph_binding_oracle PRIVATE swingoracle)
add_test(NAME graph_binding_oracle COMMAND graph_binding_oracle)
