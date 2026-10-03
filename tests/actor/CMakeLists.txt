add_executable(actor_pool_oracle actor_pool_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(actor_pool_oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(actor_pool_oracle PRIVATE msm2port)
add_test(NAME actor_pool_oracle COMMAND actor_pool_oracle)
