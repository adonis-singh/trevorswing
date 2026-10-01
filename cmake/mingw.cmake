# Cross toolchain for Windows x64 DLLs (the GTA plugin and msm2port linked into it).
# cmake -S . -B gta/plugin/build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

# MinGW GCC does not realign the stack to 32 bytes (GCC PR 54412), so its aligned AVX spills (vmovdqa/vmovaps ymm
# to rsp slots) fault whenever a call path arrives 16- but not 32-byte aligned (demo8-20261001-103258: vmovdqa in
# AirMotion). The assembler emits every aligned vector move as its unaligned form; results are identical.
set(CMAKE_C_FLAGS_INIT "-Wa,-muse-unaligned-vector-move")
set(CMAKE_CXX_FLAGS_INIT "-Wa,-muse-unaligned-vector-move")

set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
