# Ported MSM2 shaders against MSM2's own programs on the GPU (needs the game install, a discrete GPU and dxil-spirv,
# docs/ENVIRONMENT.md). Native builds only: the shaders are the standalone engine's.
if(CMAKE_CROSSCOMPILING)
  return()
endif()
find_package(Vulkan REQUIRED)
find_library(DXIL_SPIRV dxil-spirv-c-shared PATHS $ENV{HOME}/Games/tools/dxil-spirv/build NO_DEFAULT_PATH REQUIRED)

add_executable(msm2_skin_test msm2_skin_test.cpp vk_compute.cpp)
add_dependencies(msm2_skin_test tse_shaders)
target_include_directories(msm2_skin_test PRIVATE ${CMAKE_BINARY_DIR}/engine/shaders $ENV{HOME}/Games/tools/dxil-spirv)
# Vulkan create-info structs are initialised with only their sType.
target_compile_options(msm2_skin_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_skin_test PRIVATE msm2port Vulkan::Vulkan ${DXIL_SPIRV})
add_test(NAME msm2_skin_test COMMAND msm2_skin_test)
