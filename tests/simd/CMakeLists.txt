# engine/include/tse/simd.h: the portable path against the x86 instructions, bit for bit (no recordings needed),
# and the native outputs against native_hashes.txt (rewrite it with simd_test --write when the test inputs change).
# On ARM64 (here under qemu) the portable path is checked against the same file:
#   aarch64-linux-gnu-g++ -std=c++20 -O2 -ffp-contract=off -Iengine/include tests/simd/simd_test.cpp -static -pthread \
#     -o /tmp/simd_test_arm && qemu-aarch64 /tmp/simd_test_arm --check tests/simd/native_hashes.txt
add_executable(simd_test simd_test.cpp)
target_include_directories(simd_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)
add_test(NAME simd_test COMMAND simd_test --check ${CMAKE_CURRENT_SOURCE_DIR}/native_hashes.txt)
