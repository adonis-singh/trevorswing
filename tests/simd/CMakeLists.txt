# engine/include/tse/simd.h: the portable path against the x86 instructions, bit for bit (no recordings needed),
# and the native outputs against native_hashes.txt (rewrite it with simd_test --write when the test inputs change).
# On ARM64 (cmake/aarch64.cmake, run under qemu-aarch64) the portable path is checked against the same file.
add_executable(simd_test simd_test.cpp ops_load_arith.cpp ops_cmp_cvt_logic.cpp ops_shuffle_ps.cpp ops_shuffle_epi.cpp
  ops_blend_insert.cpp ops_int.cpp ops_scalar.cpp live16.cpp plain.cpp)
target_include_directories(simd_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)
add_test(NAME simd_test COMMAND simd_test --check ${CMAKE_CURRENT_SOURCE_DIR}/native_hashes.txt)
add_executable(simd_atomic128 atomic128.cpp)
target_include_directories(simd_atomic128 PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)
add_test(NAME simd_atomic128 COMMAND simd_atomic128)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
  # Match the lifter's PATH interpreter; FindPython3 preferred an unrelated
  # python3.12 installation without its capstone dependency on the build host.
  find_program(TSE_LIFT_PYTHON NAMES python3 REQUIRED)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/stos.inc
    COMMAND ${TSE_LIFT_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/stos_emit.py ${CMAKE_CURRENT_BINARY_DIR}/stos.inc
    DEPENDS stos_emit.py ${CMAKE_SOURCE_DIR}/engine/tools/lift.py)
  add_executable(stos_test stos.cpp ${CMAKE_CURRENT_BINARY_DIR}/stos.inc)
  target_include_directories(stos_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
  add_test(NAME stos_test COMMAND stos_test)
endif()
