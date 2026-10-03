# msm2programs: MSM2's shader programs from the install, translated with dxil-spirv (docs/ENVIRONMENT.md). Its own
# library because msm2port has no dependencies; native builds only.
if(CMAKE_CROSSCOMPILING)
  return()
endif()
find_library(DXIL_SPIRV dxil-spirv-c-shared PATHS $ENV{HOME}/Games/tools/dxil-spirv/build NO_DEFAULT_PATH REQUIRED)
add_library(msm2programs STATIC programs.cpp)
target_include_directories(msm2programs PRIVATE $ENV{HOME}/Games/tools/dxil-spirv)
target_link_libraries(msm2programs PUBLIC msm2port ${DXIL_SPIRV})
