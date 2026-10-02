# Ported MSM2 shaders against MSM2's own programs on the GPU (needs the game install, a discrete GPU and dxil-spirv,
# docs/ENVIRONMENT.md). Native builds only: the shaders are the standalone engine's.
if(CMAKE_CROSSCOMPILING)
  return()
endif()
find_package(Vulkan REQUIRED)
find_library(DXIL_SPIRV dxil-spirv-c-shared PATHS $ENV{HOME}/Games/tools/dxil-spirv/build NO_DEFAULT_PATH REQUIRED)

add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_gbuffer_test_varyings.frag.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_gbuffer_test_varyings.frag.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_gbuffer_test_varyings.frag
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_gbuffer_test_varyings.frag
  COMMENT "glslc msm2_gbuffer_test_varyings.frag")
foreach(t msm2_skin_test msm2_gbuffer_test)
  add_executable(${t} ${t}.cpp msm2_programs.cpp vk_oracle.cpp)
  add_dependencies(${t} tse_shaders)
  target_include_directories(${t} PRIVATE ${CMAKE_BINARY_DIR}/engine/shaders ${CMAKE_CURRENT_BINARY_DIR} $ENV{HOME}/Games/tools/dxil-spirv)
  # Vulkan create-info structs are initialised with only their sType.
  target_compile_options(${t} PRIVATE -Wno-missing-field-initializers)
  target_link_libraries(${t} PRIVATE msm2port Vulkan::Vulkan ${DXIL_SPIRV})
  add_test(NAME ${t} COMMAND ${t})
endforeach()
target_sources(msm2_gbuffer_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_gbuffer_test_varyings.frag.inc)
