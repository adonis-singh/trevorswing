cmake_minimum_required(VERSION 3.28)
project(trevorswing CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Bit-exact float rules for everything we build: no contraction into FMA, no fast-math,
# AVX scalar code like the original (docs/re/codegen.md).
add_compile_options(-ffp-contract=off -fno-fast-math)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  add_compile_options(-mavx2 -mno-fma)
endif()
add_compile_options(-O2 -Wall -Wextra)
# Win64 only guarantees 16-byte stack alignment and mingw-gcc does not realign for 32-byte AVX spills
# (GCC PR 54412): an aligned ymm move to the stack faults (#GP, address -1). Encode them as unaligned moves.
if(MINGW)
  add_compile_options(-Wa,-muse-unaligned-vector-move)
endif()

enable_testing()

add_subdirectory(port)
# TS_CROSS_TESTS: build the differential tests with a cross toolchain too: mingw, to run the exact port binary
# code linked into the GTA plugin under Wine (gta/plugin/tools/wintests.sh), or aarch64 under qemu
# (cmake/aarch64.cmake).
option(TS_CROSS_TESTS "Build tests when cross compiling" OFF)
if(NOT CMAKE_CROSSCOMPILING OR TS_CROSS_TESTS)
  add_subdirectory(tests)
endif()
# Standalone engine (Phase 2), Linux only.
if(NOT CMAKE_CROSSCOMPILING)
  add_subdirectory(engine)
endif()
# GTA plugin: cmake -S . -B gta/plugin/build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake
if(WIN32)
  add_subdirectory(gta/plugin)
endif()
