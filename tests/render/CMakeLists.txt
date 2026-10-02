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
# Block-coverage copies of the lifted lighting programs, compiled for their test.
set(LIGHTING_COVERAGE)
foreach(program CS_ApplyGBufferLighting_DualAniso CS_ApplyGBufferLighting_Skin CS_ApplyGBufferLighting_Hair
        CS_ApplyGBufferLighting_Std CS_SkinSSSBlur)
  set(p msm2_${program})
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.comp.inc ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.h
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/msm2_coverage.py ${CMAKE_SOURCE_DIR}/engine/shaders/${p}.comp
            ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.comp ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.h
    COMMAND ${GLSLC} --target-env=vulkan1.3 -O0 -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.comp.inc
            ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.comp
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_coverage.py ${CMAKE_SOURCE_DIR}/engine/shaders/${p}.comp
    COMMENT "coverage copy of ${p}")
  list(APPEND LIGHTING_COVERAGE ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.comp.inc ${CMAKE_CURRENT_BINARY_DIR}/${p}.coverage.h)
endforeach()
foreach(t msm2_skin_test msm2_gbuffer_test msm2_lighting_test)
  add_executable(${t} ${t}.cpp msm2_programs.cpp vk_oracle.cpp)
  add_dependencies(${t} tse_shaders)
  target_include_directories(${t} PRIVATE ${CMAKE_BINARY_DIR}/engine/shaders ${CMAKE_CURRENT_BINARY_DIR} $ENV{HOME}/Games/tools/dxil-spirv)
  # Vulkan create-info structs are initialised with only their sType.
  target_compile_options(${t} PRIVATE -Wno-missing-field-initializers)
  target_link_libraries(${t} PRIVATE msm2port Vulkan::Vulkan ${DXIL_SPIRV})
  add_test(NAME ${t} COMMAND ${t})
endforeach()
target_sources(msm2_gbuffer_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_gbuffer_test_varyings.frag.inc)
target_sources(msm2_lighting_test PRIVATE ${LIGHTING_COVERAGE})
