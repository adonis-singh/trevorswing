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
# Random choices, clip group resolution, the animset stack walk and tag sets against 0x307ebd0, 0x28f80b0, 0x28f7d90,
# 0x28dd0a0, 0x28f70b0, 0x28f87c0, 0x28f3b50, 0x28f3ac0 and 0x28daca0 (needs the game files).
add_executable(graph_select_oracle select_oracle.cpp)
target_link_libraries(graph_select_oracle PRIVATE swingoracle)
add_test(NAME graph_select_oracle COMMAND graph_select_oracle ${PROJECT_SOURCE_DIR}/data/anim/graph)
