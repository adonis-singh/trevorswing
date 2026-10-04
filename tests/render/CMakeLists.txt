# Ported MSM2 shaders against MSM2's own programs on the GPU (needs the game install, a discrete GPU and dxil-spirv,
# docs/ENVIRONMENT.md). Native builds only: the shaders are the standalone engine's.
if(CMAKE_CROSSCOMPILING)
  return()
endif()
find_package(Vulkan REQUIRED)

add_executable(gpu_device_memory_test gpu_device_memory_test.cpp)
target_link_libraries(gpu_device_memory_test PRIVATE tse_render Vulkan::Vulkan)
add_test(NAME gpu_device_memory_test COMMAND gpu_device_memory_test)

add_executable(platform_memory_test platform_memory_test.cpp)
target_link_libraries(platform_memory_test PRIVATE tse_platform_memory msm2port)
add_test(NAME platform_memory_test COMMAND platform_memory_test)

add_executable(platform_heap_test platform_heap_test.cpp)
target_link_libraries(platform_heap_test PRIVATE tse_platform_heap)
add_test(NAME platform_heap_test COMMAND platform_heap_test "${PROJECT_SOURCE_DIR}/data/scratch/character-audio/private-heap/reference.txt")

add_executable(platform_file_test platform_file_test.cpp)
target_link_libraries(platform_file_test PRIVATE tse_platform_file)
add_test(NAME platform_file_test COMMAND platform_file_test "${PROJECT_SOURCE_DIR}/data/scratch/engine-render/platform-file")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(platform_file_kernel_test platform_file_kernel_test.cpp)
  target_link_libraries(platform_file_kernel_test PRIVATE tse_platform_file)
  add_test(NAME platform_file_kernel_test COMMAND platform_file_kernel_test)
endif()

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
foreach(t msm2_skin_test msm2_lighting_test msm2_programs_test)
  add_executable(${t} ${t}.cpp)
  add_dependencies(${t} tse_shaders)
  target_include_directories(${t} PRIVATE ${CMAKE_BINARY_DIR}/engine/shaders ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_SOURCE_DIR}/engine/src/render)
  # Vulkan create-info structs are initialised with only their sType.
  target_compile_options(${t} PRIVATE -Wno-missing-field-initializers)
  target_link_libraries(${t} PRIVATE msm2programs tse_render)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
target_sources(msm2_lighting_test PRIVATE ${LIGHTING_COVERAGE})
add_test(NAME msm2_lighting_resident COMMAND msm2_lighting_test --resident)
add_test(NAME msm2_lighting_frame COMMAND msm2_lighting_test --frame)
add_test(NAME msm2_hero_frame COMMAND msm2_lighting_test --hero-frame)
target_include_directories(msm2_lighting_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)

add_executable(msm2_subset_oracle msm2_subset_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_subset_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_subset_oracle PRIVATE tse_render)
add_test(NAME msm2_subset_oracle COMMAND msm2_subset_oracle)

add_executable(msm2_material_oracle msm2_material_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_material_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_material_oracle PRIVATE tse_render)
add_test(NAME msm2_material_oracle COMMAND msm2_material_oracle)

add_executable(msm2_fur_oracle msm2_fur_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_fur_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_fur_oracle PRIVATE tse_render)
add_test(NAME msm2_fur_oracle COMMAND msm2_fur_oracle)

# Compile the owned numeric writer with portable SIMD as well; the same original
# PE executes on x86, with portable setcsr updating its actual host FTZ/DAZ too.
add_executable(msm2_fur_oracle_portable msm2_fur_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp
               ${CMAKE_SOURCE_DIR}/engine/src/render/msm2_hero.cpp)
target_include_directories(msm2_fur_oracle_portable PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_compile_definitions(msm2_fur_oracle_portable PRIVATE TSE_SIMD_PORTABLE)
target_compile_options(msm2_fur_oracle_portable PRIVATE -ffp-contract=off)
target_link_libraries(msm2_fur_oracle_portable PRIVATE tse_render)
add_test(NAME msm2_fur_oracle_portable COMMAND msm2_fur_oracle_portable)

add_executable(msm2_fur_test msm2_fur_test.cpp)
target_include_directories(msm2_fur_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_include_directories(msm2_fur_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(msm2_fur_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_fur_test PRIVATE tse_render msm2programs)
add_test(NAME msm2_fur_test COMMAND msm2_fur_test)

add_executable(msm2_geometry_test msm2_geometry_test.cpp)
foreach(reference 0 1)
  if(reference)
    set(geometry_name msm2_geometry_reference)
  else()
    set(geometry_name msm2_geometry_test)
  endif()
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${geometry_name}.vert.inc
    COMMAND ${GLSLC} --target-env=vulkan1.3 -O -DREFERENCE=${reference} -mfmt=num
            -o ${CMAKE_CURRENT_BINARY_DIR}/${geometry_name}.vert.inc
            ${CMAKE_CURRENT_SOURCE_DIR}/msm2_geometry_test.vert
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_geometry_test.vert)
  target_sources(msm2_geometry_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${geometry_name}.vert.inc)
endforeach()
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_geometry_test.frag.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num
          -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_geometry_test.frag.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_geometry_test.frag
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_geometry_test.frag)
target_sources(msm2_geometry_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_geometry_test.frag.inc)
target_include_directories(msm2_geometry_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(msm2_geometry_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(msm2_geometry_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_geometry_test PRIVATE tse_render msm2programs)
add_test(NAME msm2_geometry_test COMMAND msm2_geometry_test)

add_executable(msm2_volume_test msm2_volume_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_null_image_test.comp.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num
          -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_null_image_test.comp.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_null_image_test.comp
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_null_image_test.comp)
target_sources(msm2_volume_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_null_image_test.comp.inc)
target_include_directories(msm2_volume_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(msm2_volume_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(msm2_volume_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_volume_test PRIVATE tse_render msm2programs)
add_test(NAME msm2_volume_test COMMAND msm2_volume_test)

add_executable(msm2_shadow_oracle msm2_shadow_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_shadow_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_shadow_oracle PRIVATE tse_render)
add_test(NAME msm2_shadow_oracle COMMAND msm2_shadow_oracle)
add_executable(msm2_shadow_oracle_portable msm2_shadow_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp
               ${CMAKE_SOURCE_DIR}/engine/src/render/msm2_hero.cpp)
target_include_directories(msm2_shadow_oracle_portable PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_compile_definitions(msm2_shadow_oracle_portable PRIVATE TSE_SIMD_PORTABLE)
target_compile_options(msm2_shadow_oracle_portable PRIVATE -ffp-contract=off)
target_link_libraries(msm2_shadow_oracle_portable PRIVATE tse_render)
add_test(NAME msm2_shadow_oracle_portable COMMAND msm2_shadow_oracle_portable)

add_executable(msm2_object_oracle msm2_object_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_object_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_object_oracle PRIVATE tse_render)
add_test(NAME msm2_object_oracle COMMAND msm2_object_oracle)

add_executable(msm2_world_oracle msm2_world_oracle.cpp ${CMAKE_SOURCE_DIR}/tests/math/pe.cpp)
target_include_directories(msm2_world_oracle PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_world_oracle PRIVATE tse_render)
add_test(NAME msm2_world_oracle COMMAND msm2_world_oracle)

add_executable(msm2_scene_test msm2_scene_test.cpp)
target_include_directories(msm2_scene_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(msm2_scene_test PRIVATE tse_render)
add_test(NAME msm2_scene_test COMMAND msm2_scene_test)

add_executable(msm2_renderer_test msm2_renderer_test.cpp)
target_include_directories(msm2_renderer_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_include_directories(msm2_renderer_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(msm2_renderer_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_renderer_test PRIVATE tse_render)
add_test(NAME msm2_renderer_test COMMAND msm2_renderer_test)

add_executable(msm2_hero_test msm2_hero_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_targets_test.comp.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_targets_test.comp.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_targets_test.comp
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_targets_test.comp)
target_sources(msm2_hero_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_targets_test.comp.inc)
target_include_directories(msm2_hero_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(msm2_hero_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_link_libraries(msm2_hero_test PRIVATE tse_render)
add_test(NAME msm2_hero_test COMMAND msm2_hero_test)

add_executable(msm2_web_test msm2_web_test.cpp)
target_include_directories(msm2_web_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_include_directories(msm2_web_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_link_libraries(msm2_web_test PRIVATE tse_render)
add_test(NAME msm2_web_test COMMAND msm2_web_test)

add_executable(msm2_queue_test msm2_queue_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_queue_test.comp.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_queue_test.comp.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_queue_test.comp
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_queue_test.comp)
target_sources(msm2_queue_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_queue_test.comp.inc)
target_include_directories(msm2_queue_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(msm2_queue_test PRIVATE tse_render)
add_test(NAME msm2_queue_test COMMAND msm2_queue_test)

add_executable(msm2_shadow_test msm2_shadow_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_raster_test.frag.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_raster_test.frag.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_raster_test.frag
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_raster_test.frag)
target_sources(msm2_shadow_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_raster_test.frag.inc)
foreach(stage vert frag)
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_shadow_atlas_test.${stage}.inc
    COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_shadow_atlas_test.${stage}.inc
            ${CMAKE_CURRENT_SOURCE_DIR}/msm2_shadow_atlas_test.${stage}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_shadow_atlas_test.${stage})
  target_sources(msm2_shadow_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_shadow_atlas_test.${stage}.inc)
endforeach()
add_dependencies(msm2_shadow_test tse_shaders)
target_include_directories(msm2_shadow_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_BINARY_DIR}/engine/shaders ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(msm2_shadow_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_link_libraries(msm2_shadow_test PRIVATE tse_render)
add_test(NAME msm2_shadow_test COMMAND msm2_shadow_test)

add_executable(msm2_sampler_test msm2_sampler_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/msm2_sampler_test.frag.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/msm2_sampler_test.frag.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/msm2_sampler_test.frag
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/msm2_sampler_test.frag)
target_sources(msm2_sampler_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/msm2_sampler_test.frag.inc)
add_dependencies(msm2_sampler_test tse_shaders)
target_include_directories(msm2_sampler_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_BINARY_DIR}/engine/shaders ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(msm2_sampler_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(msm2_sampler_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(msm2_sampler_test PRIVATE tse_render)
add_test(NAME msm2_sampler_test COMMAND msm2_sampler_test)

add_executable(gpu_buffer_test gpu_buffer_test.cpp)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/gpu_buffer_test.comp.inc
  COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o ${CMAKE_CURRENT_BINARY_DIR}/gpu_buffer_test.comp.inc
          ${CMAKE_CURRENT_SOURCE_DIR}/gpu_buffer_test.comp
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gpu_buffer_test.comp)
target_sources(gpu_buffer_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gpu_buffer_test.comp.inc)
target_include_directories(gpu_buffer_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(gpu_buffer_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(gpu_buffer_test PRIVATE tse_render)
add_test(NAME gpu_buffer_test COMMAND gpu_buffer_test)
add_executable(gpu_queue_test gpu_queue_test.cpp)
target_link_libraries(gpu_queue_test PRIVATE tse_render)
add_test(NAME gpu_queue_test COMMAND gpu_queue_test)
set_tests_properties(gpu_queue_test PROPERTIES TIMEOUT 60)
add_executable(gpu_buffer_clear_test gpu_buffer_clear_test.cpp)
target_link_libraries(gpu_buffer_clear_test PRIVATE tse_render)
add_test(NAME gpu_buffer_clear_test COMMAND gpu_buffer_clear_test)
set_tests_properties(gpu_buffer_clear_test PROPERTIES TIMEOUT 60)
add_executable(gpu_heap_test gpu_heap_test.cpp)
target_link_libraries(gpu_heap_test PRIVATE tse_render)
add_test(NAME gpu_heap_test COMMAND gpu_heap_test)
set_tests_properties(gpu_heap_test PROPERTIES TIMEOUT 60)

find_package(X11 QUIET)
add_executable(platform_executor_test platform_executor_test.cpp)
target_link_libraries(platform_executor_test PRIVATE tse_render)
add_test(NAME platform_executor_test COMMAND platform_executor_test)
set_tests_properties(platform_executor_test PROPERTIES TIMEOUT 30)
if(X11_FOUND AND X11_Xtst_FOUND)
add_executable(platform_window_test platform_window_test.cpp)
target_include_directories(platform_window_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_include_directories(platform_window_test SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/engine/third_party)
target_compile_options(platform_window_test PRIVATE -Wno-missing-field-initializers)
target_link_libraries(platform_window_test PRIVATE tse_render X11::X11 X11::Xtst)
add_test(NAME platform_window_test COMMAND platform_window_test)
set_tests_properties(platform_window_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Asset caches are rooted at the source tree; headcheck rewrites this to the published snapshot.
get_property(RENDER_TESTS DIRECTORY PROPERTY TESTS)
set_tests_properties(${RENDER_TESTS} PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
