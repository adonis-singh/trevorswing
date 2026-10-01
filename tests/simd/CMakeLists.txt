# engine/include/tse/simd.h: the portable path against the x86 instructions, bit for bit (no recordings needed).
add_executable(simd_test simd_test.cpp)
target_include_directories(simd_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)
add_test(NAME simd_test COMMAND simd_test)
