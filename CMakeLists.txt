cmake_minimum_required(VERSION 3.28)
project(trevorswing CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Bit-exact float rules for everything we build: no contraction into FMA, no fast-math,
# AVX scalar code like the original (docs/re/codegen.md).
add_compile_options(-ffp-contract=off -fno-fast-math -mavx2 -mno-fma -O2 -Wall -Wextra)

enable_testing()

add_subdirectory(port)
# TS_WINDOWS_TESTS: build the differential tests with the mingw toolchain too, to run the exact port binary
# code linked into the GTA plugin under Wine (gta/plugin/tools/wintests.sh).
option(TS_WINDOWS_TESTS "Build tests when cross compiling" OFF)
if(NOT CMAKE_CROSSCOMPILING OR TS_WINDOWS_TESTS)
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
