add_executable(actor_pool_oracle actor_pool_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_pool_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_pool_oracle PRIVATE msm2port)
add_test(NAME actor_pool_oracle COMMAND actor_pool_oracle)
add_executable(actor_storage_oracle actor_storage_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_storage_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_storage_oracle PRIVATE msm2port)
add_test(NAME actor_storage_oracle COMMAND actor_storage_oracle)
add_executable(actor_storage_portable actor_storage_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/actor/storage.cpp ${PROJECT_SOURCE_DIR}/port/actor/lifecycle.cpp
    ${PROJECT_SOURCE_DIR}/port/actor/uid.cpp)
target_include_directories(actor_storage_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_compile_definitions(actor_storage_portable PRIVATE TSE_SIMD_PORTABLE=1)
target_link_libraries(actor_storage_portable PRIVATE msm2port)
add_test(NAME actor_storage_portable COMMAND actor_storage_portable)
add_executable(actor_uid_oracle actor_uid_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_uid_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_uid_oracle PRIVATE msm2port)
add_test(NAME actor_uid_oracle COMMAND actor_uid_oracle)
add_executable(actor_uid_portable actor_uid_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/actor/uid.cpp)
target_include_directories(actor_uid_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_compile_definitions(actor_uid_portable PRIVATE TSE_SIMD_PORTABLE=1)
target_link_libraries(actor_uid_portable PRIVATE msm2port)
add_test(NAME actor_uid_portable COMMAND actor_uid_portable)
add_executable(actor_resource_oracle actor_resource_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_resource_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_resource_oracle PRIVATE msm2port)
add_test(NAME actor_resource_oracle COMMAND actor_resource_oracle)
add_executable(actor_resource_portable actor_resource_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/actor/resources.cpp ${PROJECT_SOURCE_DIR}/port/actor/uid.cpp)
target_include_directories(actor_resource_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_compile_definitions(actor_resource_portable PRIVATE TSE_SIMD_PORTABLE=1)
target_link_libraries(actor_resource_portable PRIVATE msm2port)
add_test(NAME actor_resource_portable COMMAND actor_resource_portable)
add_executable(actor_scene_oracle actor_scene_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_scene_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_scene_oracle PRIVATE msm2port)
add_test(NAME actor_scene_oracle COMMAND actor_scene_oracle)
add_executable(actor_scene_portable actor_scene_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/actor/scene.cpp ${PROJECT_SOURCE_DIR}/port/ledge/build.cpp)
target_include_directories(actor_scene_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_compile_definitions(actor_scene_portable PRIVATE TSE_SIMD_PORTABLE=1)
target_link_libraries(actor_scene_portable PRIVATE msm2port)
add_test(NAME actor_scene_portable COMMAND actor_scene_portable)
add_executable(settings_input_oracle settings_input_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(settings_input_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(settings_input_oracle PRIVATE msm2port)
add_test(NAME settings_input_oracle COMMAND settings_input_oracle)
add_executable(settings_input_portable settings_input_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/settings.cpp ${PROJECT_SOURCE_DIR}/port/settings/assign.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/select.cpp ${PROJECT_SOURCE_DIR}/port/settings/heap.cpp
    ${PROJECT_SOURCE_DIR}/port/settings/arena.cpp
    ${PROJECT_SOURCE_DIR}/port/assets/installed_image.cpp
    ${PROJECT_SOURCE_DIR}/port/assets/settings_source.cpp)
target_include_directories(settings_input_portable PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing
    ${PROJECT_SOURCE_DIR}/port/include ${PROJECT_SOURCE_DIR}/engine/include)
target_compile_definitions(settings_input_portable PRIVATE TSE_SIMD_PORTABLE=1)
add_test(NAME settings_input_portable COMMAND settings_input_portable)
