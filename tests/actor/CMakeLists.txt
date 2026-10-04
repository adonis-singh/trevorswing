add_executable(actor_pool_oracle actor_pool_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_pool_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_pool_oracle PRIVATE msm2port)
add_test(NAME actor_pool_oracle COMMAND actor_pool_oracle)
add_executable(actor_storage_oracle actor_storage_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_storage_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_storage_oracle PRIVATE msm2port)
add_test(NAME actor_storage_oracle COMMAND actor_storage_oracle)
add_executable(settings_input_oracle settings_input_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(settings_input_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(settings_input_oracle PRIVATE msm2port)
add_test(NAME settings_input_oracle COMMAND settings_input_oracle)
add_executable(settings_input_portable settings_input_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/settings.cpp ${PROJECT_SOURCE_DIR}/port/settings/assign.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/select.cpp ${PROJECT_SOURCE_DIR}/port/settings/heap.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/arena.cpp)
target_include_directories(settings_input_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing
    ${PROJECT_SOURCE_DIR}/port/include ${PROJECT_SOURCE_DIR}/engine/include)
target_compile_definitions(settings_input_portable PRIVATE TSE_SIMD_PORTABLE=1)
add_test(NAME settings_input_portable COMMAND settings_input_portable)
