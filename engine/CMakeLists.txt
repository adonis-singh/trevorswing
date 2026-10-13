# Standalone engine (Phase 2). Runtime reads the cache written by engine/importer (see docs/engine/ARCHITECTURE.md).
find_package(Vulkan REQUIRED)
find_program(GLSLC glslc REQUIRED)

add_library(tse_core STATIC src/core/cache.cpp src/core/world.cpp src/core/lighting.cpp src/core/lensflare.cpp src/core/cloudhats.cpp src/core/ped.cpp src/core/anim.cpp
            src/core/frame_layout.cpp src/core/lifted/lifted.cpp src/core/lifted/compose.cpp src/core/lifted/teb.cpp src/core/motion_tree.cpp src/core/gta_image.cpp src/core/heightmap.cpp)
target_include_directories(tse_core PUBLIC include)
target_link_libraries(tse_core PUBLIC tse_winemath)

add_library(tse_character STATIC src/character/retarget.cpp)
target_link_libraries(tse_character PUBLIC tse_core msm2port)
add_executable(tse_driving_retarget tests/driving_retarget.cpp)
target_link_libraries(tse_driving_retarget PRIVATE tse_character)

add_library(tse_native_xinput STATIC src/vehicle/native_xinput.cpp)
target_include_directories(tse_native_xinput PUBLIC include)
add_executable(tse_native_xinput_oracle tests/native_xinput_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_native_xinput_oracle PRIVATE tse_native_xinput tse_boot)
set(TSE_XINPUT_DLL "$ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/xinput1_4.dll" CACHE FILEPATH "Installed XInput DLL for the native ABI oracle")
add_test(NAME native_xinput_oracle COMMAND tse_native_xinput_oracle ${TSE_XINPUT_DLL})

add_library(tse_physics STATIC src/physics/collision.cpp)
target_link_libraries(tse_physics PUBLIC tse_core)

add_library(tse_platform_memory STATIC src/render/vk_platform_memory.cpp)
target_include_directories(tse_platform_memory PUBLIC include)
add_library(tse_platform_heap STATIC src/render/vk_platform_heap.cpp)
target_link_libraries(tse_platform_heap PUBLIC tse_platform_memory)
add_library(tse_platform_file STATIC src/render/vk_platform_file.cpp)
target_link_libraries(tse_platform_file PUBLIC tse_platform_memory)
add_library(tse_platform_sync STATIC src/render/vk_platform_sync.cpp)
target_include_directories(tse_platform_sync PUBLIC include)
add_executable(platform_sync_test tests/platform_sync_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(platform_sync_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(platform_sync_test PRIVATE tse_platform_sync)
add_test(NAME platform_sync_test COMMAND platform_sync_test)
add_library(tse_msm2_memory STATIC src/game/msm2_memory.cpp)
target_include_directories(tse_msm2_memory PUBLIC src/game)
target_link_libraries(tse_msm2_memory PUBLIC tse_platform_memory msm2port)
add_executable(msm2_memory_test tests/msm2_memory_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_memory_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_memory_test PRIVATE tse_msm2_memory)
add_test(NAME msm2_memory_test COMMAND msm2_memory_test)

add_library(tse_msm2_permanent STATIC src/game/msm2_permanent.cpp)
target_link_libraries(tse_msm2_permanent PUBLIC tse_msm2_memory)
target_link_libraries(msm2_memory_test PRIVATE tse_msm2_permanent)

add_library(tse_msm2_settings STATIC src/game/msm2_settings.cpp)
target_include_directories(tse_msm2_settings PUBLIC src/game)
target_link_libraries(tse_msm2_settings PUBLIC tse_msm2_heap msm2port)

# This host's processor as Proton reports it (GetLogicalProcessorInformationEx records, processor count).
add_library(tse_msm2_host_cpu STATIC src/game/msm2_host_cpu.cpp)
target_link_libraries(tse_msm2_host_cpu PUBLIC msm2port)
add_library(tse_msm2_settings_host STATIC src/game/msm2_settings_host.cpp src/game/msm2_module_image.cpp src/game/msm2_process.cpp)
target_link_libraries(tse_msm2_settings_host PUBLIC tse_msm2_settings tse_msm2_memory tse_platform_sync tse_msm2_host_cpu)
add_executable(msm2_settings_host_test tests/msm2_settings_host_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_settings_host_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_settings_host_test PRIVATE tse_msm2_settings_host)
add_test(NAME msm2_settings_host_test COMMAND msm2_settings_host_test)
add_executable(msm2_object_allocation_test tests/msm2_object_allocation_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_object_allocation_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_object_allocation_test PRIVATE tse_msm2_settings_host)
add_test(NAME msm2_object_allocation_test COMMAND msm2_object_allocation_test)

add_library(tse_msm2_actor_resources STATIC src/game/msm2_actor_resources.cpp)
target_link_libraries(tse_msm2_actor_resources PUBLIC tse_msm2_actor_scratch)
add_executable(msm2_actor_resources_test tests/msm2_actor_resources_test.cpp)
target_link_libraries(msm2_actor_resources_test PRIVATE tse_msm2_actor_resources)
add_test(NAME msm2_actor_resources_test COMMAND msm2_actor_resources_test)

# The platform IO layer (Nixxes' DirectStorage layer's boundary): DSAR archives through their block table.
add_library(tse_msm2_io STATIC src/game/msm2_io_system.cpp)
target_link_libraries(tse_msm2_io PUBLIC msm2port PRIVATE tse_d3d12)
add_library(tse_msm2_file_system STATIC src/game/msm2_file_system.cpp src/game/msm2_threads.cpp src/game/msm2_platform.cpp src/game/msm2_thread_priority.cpp)
target_link_libraries(tse_msm2_file_system PUBLIC tse_msm2_actor_heaps tse_msm2_io)
# The IO system's DSAR reads against Spider-Man2.exe's own LZ4/GDeflate decoders over the install's archives
# (ctest samples every 97th block; `msm2_dsar_sweep` with no arguments checks every block).
add_executable(msm2_dsar_sweep tests/msm2_dsar_sweep.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_dsar_sweep PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing src/game)
target_link_libraries(msm2_dsar_sweep PRIVATE tse_msm2_file_system)
add_test(NAME msm2_dsar_sweep COMMAND msm2_dsar_sweep --every 97)

add_library(tse_msm2_component_registry STATIC src/game/msm2_component_registry.cpp)
target_link_libraries(tse_msm2_component_registry PUBLIC tse_msm2_actor_heaps)
add_executable(msm2_component_registry_test tests/msm2_component_registry_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_component_registry_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_component_registry_test PRIVATE tse_msm2_component_registry)
add_test(NAME msm2_component_registry_test COMMAND msm2_component_registry_test)

add_library(tse_msm2_actor_scratch STATIC src/game/msm2_actor_scratch.cpp)
target_link_libraries(tse_msm2_actor_scratch PUBLIC tse_msm2_component_registry)
add_executable(msm2_actor_scratch_test tests/msm2_actor_scratch_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_actor_scratch_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_actor_scratch_test PRIVATE tse_msm2_actor_scratch)
add_test(NAME msm2_actor_scratch_test COMMAND msm2_actor_scratch_test)

set(TSE_SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${TSE_SHADER_DIR})
set(TSE_SHADER_INCS)
file(GLOB TSE_SHADER_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.glsl)
foreach(s gbuffer.vert gbuffer.frag fullscreen.vert lighting.frag sky.frag fog.frag fograys.frag tonemap.frag exposure.comp shadow.vert shadow.frag
    shadow_resolve.frag light.vert light.frag distant_lights.vert distant_lights.frag sky.vert perlin.frag bloom.frag cloudhat.vert
    cloudhat.frag skydisc.vert skydisc.frag corona.vert corona.frag billboard.vert billboard_shadow.vert ssdo_downscale.comp ssdo.comp
    ssdo_upscale.comp taa.comp taa_resolve.frag reflection_parab.frag reflection_blur.frag
    reflection_gbuffer.frag reflection_light.frag msm2_skin.comp msm2_composite.comp msm2_gta_shadow.frag
    msm2_gta_environment.comp msm2_gta_light_lookup.comp
    msm2_CS_ApplyGBufferLighting_DualAniso.comp msm2_CS_ApplyGBufferLighting_Skin.comp msm2_CS_ApplyGBufferLighting_Hair.comp
    msm2_CS_ApplyGBufferLighting_Std.comp msm2_CS_SkinSSSBlur.comp)
  # MSM2's lifted programs reach the driver unoptimised, as vkd3d-proton's do: spirv-opt reassociates float multiplies
  # ((x*c)*(x*c) to (c*c)*(x*x)), which MSM2's frame captures do not show.
  if(s MATCHES "^msm2_CS_")
    set(opt -O0)
  else()
    set(opt -O)
  endif()
  add_custom_command(
    OUTPUT ${TSE_SHADER_DIR}/${s}.inc
    COMMAND ${GLSLC} --target-env=vulkan1.3 ${opt} -mfmt=num -I ${CMAKE_CURRENT_SOURCE_DIR}/shaders -o ${TSE_SHADER_DIR}/${s}.inc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${s}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${s} ${TSE_SHADER_HEADERS}
    COMMENT "glslc ${s}")
  list(APPEND TSE_SHADER_INCS ${TSE_SHADER_DIR}/${s}.inc)
endforeach()
add_custom_target(tse_shaders DEPENDS ${TSE_SHADER_INCS})

add_library(tse_render STATIC src/render/vk_renderer.cpp src/render/vk.cpp src/render/vk_device.cpp src/render/vk_gpu_buffer.cpp src/render/vk_gpu_queue.cpp src/render/vk_platform_window.cpp src/render/vk_programs.cpp src/render/msm2_hero.cpp src/render/vk_msm2_hero.cpp src/render/vk_msm2_lighting.cpp src/render/vk_msm2_composite.cpp src/render/vk_msm2_shadow.cpp src/render/vk_msm2_scene.cpp src/render/vk_streamer.cpp src/render/lights.cpp src/render/coronas.cpp src/render/occlusion.cpp)
add_dependencies(tse_render tse_shaders)
target_include_directories(tse_render PRIVATE ${TSE_SHADER_DIR})
# Vulkan create-info structs are initialised with only their sType.
target_compile_options(tse_render PRIVATE -Wno-missing-field-initializers)
target_include_directories(tse_render SYSTEM PRIVATE third_party)
target_link_libraries(tse_render PUBLIC tse_core Vulkan::Vulkan msm2programs)

add_executable(tse_verify tools/verify.cpp)
target_link_libraries(tse_verify tse_core)
add_executable(tse_collision_dump tools/collision_dump.cpp)
target_link_libraries(tse_collision_dump tse_core)
add_executable(tse_tc_dump tools/tc_dump.cpp)
target_link_libraries(tse_tc_dump tse_core)
add_executable(tse_msm2_extract tools/msm2_extract.cpp)
target_link_libraries(tse_msm2_extract msm2port)
add_executable(tse_lensflare_replay tests/lensflare_replay.cpp)
target_link_libraries(tse_lensflare_replay tse_core tsrec)
add_executable(tse_hat_settings tools/hat_settings_check.cpp)
target_link_libraries(tse_hat_settings tse_core)
add_executable(tse_ray tools/ray.cpp)
target_link_libraries(tse_ray tse_physics)
# Capsule cast and sphere overlap against segment queries and sampling, downtown.
add_executable(tse_collision_query tests/collision_query.cpp)
target_link_libraries(tse_collision_query tse_physics)
add_test(NAME collision_query COMMAND tse_collision_query ${CMAKE_SOURCE_DIR}/data/engine/cache
         ${CMAKE_SOURCE_DIR}/data/engine/ipl_active.txt)
add_executable(tse_untyped_props tools/untyped_props.cpp)
target_link_libraries(tse_untyped_props tse_physics)
add_executable(tse_render_views tools/render_views.cpp)
target_link_libraries(tse_render_views tse_render)
add_executable(tse_occlusion_dump tools/occlusion_dump.cpp)
target_link_libraries(tse_occlusion_dump tse_render)
target_include_directories(tse_occlusion_dump PRIVATE src/render)
add_executable(tse_ped_view tools/ped_view.cpp)
target_link_libraries(tse_ped_view tse_render)
add_executable(tse_vehicle_view tools/vehicle_view.cpp)
target_link_libraries(tse_vehicle_view tse_render tse_vehicle)
# Clip evaluation vs GTA5_Enhanced's code (mapped runtime dump): data/engine/cache/clips.tsc, data/gta-re dump.
add_executable(tse_clip_oracle tests/clip_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_clip_oracle tse_core)
add_test(NAME clip_oracle COMMAND tse_clip_oracle ${CMAKE_SOURCE_DIR}/data/engine/cache/clips.tsc
         ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
# Motion-tree compose commands vs GTA5_Enhanced's handlers (mapped runtime dump), random records.
add_executable(tse_compose_oracle tests/compose_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_compose_oracle tse_core)
add_test(NAME compose_oracle COMMAND tse_compose_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
         ${CMAKE_SOURCE_DIR}/data/engine/cache/clips.tsc)

add_library(tse_vehicle STATIC src/vehicle/integrator.cpp src/vehicle/physics.cpp src/vehicle/model.cpp src/vehicle/driving.cpp src/vehicle/handling.cpp src/vehicle/tasks.cpp src/vehicle/control.cpp src/vehicle/boot.cpp)
target_link_libraries(tse_vehicle PUBLIC tse_core tse_winemath tse_traffic tse_simulator msm2port tse_boot)
# Vehicle physics vs GTA5_Enhanced's code: vehicle.spec recordings replayed on the mapped dump (original,
# translation, step loop).
add_executable(tse_vehphys_replay tests/vehicle_physics_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_vehphys_replay tsrec tse_vehicle)
add_executable(tse_driving_task_oracle tests/driving_task_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_driving_task_oracle tse_vehicle)
target_link_options(tse_driving_task_oracle PRIVATE -Wl,--wrap=lift_1634bd0)
add_test(NAME driving_task_oracle COMMAND tse_driving_task_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_vehicle_entry_oracle tests/vehicle_entry_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_vehicle_entry_oracle tse_vehicle tse_ambient tse_traffic_boot)
add_test(NAME vehicle_entry_oracle COMMAND tse_vehicle_entry_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_vehicle_control_oracle tests/vehicle_control_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_vehicle_control_oracle tse_vehicle)
add_test(NAME vehicle_control_oracle COMMAND tse_vehicle_control_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_model_handling_oracle tests/model_handling_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_model_handling_oracle tsrec tse_vehicle)
add_test(NAME model_handling_oracle COMMAND tse_model_handling_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
         200000 ${CMAKE_SOURCE_DIR}/data/engine/vehicles/cache/vehicles.tsc ${CMAKE_SOURCE_DIR}/data/engine/vehicles/live_handling.bin)
add_executable(tse_crt_memory_oracle tests/crt_memory_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_crt_memory_oracle tse_core)
add_test(NAME crt_memory_oracle COMMAND tse_crt_memory_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
# The vehicle translations on an engine-built vehicle (mapGtaImage + tse::GtaCapture), no dump.
add_executable(tse_vehicle_host_replay tests/vehicle_host_replay.cpp src/physics/gta_capture.cpp src/core/gta_image.cpp)
target_include_directories(tse_vehicle_host_replay PRIVATE include)
target_link_libraries(tse_vehicle_host_replay tsrec tse_vehicle)

# Traffic and population: GTA's path nodes (paths.tsc) and the AI over them.
add_library(tse_traffic STATIC src/traffic/paths.cpp src/traffic/lifted.cpp src/traffic/frame.cpp src/traffic/world_process.cpp src/traffic/world_frame.cpp src/traffic/world_entity.cpp)
target_link_libraries(tse_traffic PUBLIC tse_core tse_winemath)
target_compile_options(tse_traffic PRIVATE -msse4.1)
add_executable(tse_frame_oracle tests/frame_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_frame_oracle tse_traffic)
add_test(NAME frame_oracle COMMAND tse_frame_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_world_process_oracle tests/world_process_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_world_process_oracle tse_traffic)
add_test(NAME world_process_oracle COMMAND tse_world_process_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_world_control_oracle tests/world_control_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_world_control_oracle tse_traffic)
add_test(NAME world_control_oracle COMMAND tse_world_control_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME paused_world_control_oracle COMMAND tse_world_control_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe paused)
add_executable(tse_world_control_portable_oracle tests/world_control_oracle.cpp src/traffic/world_process.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_world_control_portable_oracle tse_core)
target_compile_definitions(tse_world_control_portable_oracle PRIVATE TSE_SIMD_PORTABLE)
add_test(NAME world_control_portable_oracle COMMAND tse_world_control_portable_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME paused_world_control_portable_oracle COMMAND tse_world_control_portable_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe paused)
add_executable(tse_entity_update_oracle tests/entity_update_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_entity_update_oracle tse_traffic)
add_test(NAME entity_update_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME entity_borrowed_teb_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe borrowed)
add_test(NAME entity_registration_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe register)
add_test(NAME population_ped_count_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe count)
add_test(NAME world_entity_callbacks_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe proxies)
add_executable(tse_path_junction_oracle tests/path_junction_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_path_junction_oracle tse_traffic)
add_test(NAME path_junction_oracle COMMAND tse_path_junction_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_cycle_oracle tests/population_cycle_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_population_cycle_oracle tse_traffic)
add_test(NAME population_cycle_oracle COMMAND tse_population_cycle_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_post_oracle tests/population_post_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_population_post_oracle tse_traffic)
add_test(NAME population_post_oracle COMMAND tse_population_post_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_results_oracle tests/population_results_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_population_results_oracle tse_traffic)
add_test(NAME population_results_oracle COMMAND tse_population_results_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_results_portable_oracle tests/population_results_oracle.cpp src/traffic/world_process.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_population_results_portable_oracle tse_core)
target_compile_definitions(tse_population_results_portable_oracle PRIVATE TSE_SIMD_PORTABLE)
add_test(NAME population_results_portable_oracle COMMAND tse_population_results_portable_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_pool_oracle tests/population_pool_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_population_pool_oracle tse_traffic)
add_test(NAME population_pool_oracle COMMAND tse_population_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME population_config_oracle COMMAND tse_population_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe config)
add_test(NAME vehicle_intelligence_pool_oracle COMMAND tse_population_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe vehicle)
add_test(NAME population_lod_oracle COMMAND tse_population_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe lod)
# paths.tsc vs the regions a running game holds (gta_paths_probe.py dump).
add_executable(tse_paths_live tests/paths_live.cpp)
target_link_libraries(tse_paths_live tse_traffic)
# GTA's AI and population code on recorded calls; the translation vs the original (--lifted).
add_executable(tse_traffic_replay tests/traffic_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_traffic_replay tse_traffic tsrec tse_vehicle)
# tse_traffic_host_replay: a held population call's translation on engine memory (mapGtaImage + tse::GtaCapture).
add_executable(tse_traffic_host_replay tests/traffic_host_replay.cpp src/physics/gta_capture.cpp src/core/gta_image.cpp)
target_include_directories(tse_traffic_host_replay PRIVATE include)
target_link_libraries(tse_traffic_host_replay tse_traffic tsrec tse_vehicle)

# Game clock, weather, wind field, wanted level (src/ambient) vs the exe's code.
add_library(tse_ambient STATIC src/ambient/clock.cpp src/ambient/weather.cpp src/ambient/weather_load.cpp src/ambient/ambient.cpp src/ambient/wanted.cpp
                               src/ambient/wind.cpp src/ambient/gta_timer.cpp src/ambient/gta_player.cpp)
target_link_libraries(tse_ambient PUBLIC tse_core tse_winemath)
add_executable(tse_timer_oracle tests/timer_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_timer_oracle tse_ambient)
add_test(NAME timer_oracle COMMAND tse_timer_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_wind_oracle tests/wind_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_wind_oracle tse_ambient)
add_test(NAME wind_oracle COMMAND tse_wind_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_clock_oracle tests/clock_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_clock_oracle tse_ambient)
add_test(NAME clock_oracle COMMAND tse_clock_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_weather_oracle tests/weather_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_weather_oracle tse_ambient)
add_test(NAME weather_oracle COMMAND tse_weather_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_wanted_oracle tests/wanted_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_wanted_oracle tse_ambient)
add_test(NAME wanted_oracle COMMAND tse_wanted_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
# Ambient audio zones and rules (src/ambient/ambient_audio.cpp, lift.py translations) vs the exe's code.
add_library(tse_ambient_audio STATIC src/ambient/ambient_audio.cpp src/ambient/engine_audio.cpp)
target_link_libraries(tse_ambient_audio PUBLIC tse_core tse_winemath tse_ambient)
add_executable(tse_ambient_audio_oracle tests/ambient_audio_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_ambient_audio_oracle tse_ambient_audio)
add_test(NAME ambient_audio_oracle COMMAND tse_ambient_audio_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
         ${CMAKE_SOURCE_DIR}/data/engine/audio/rel)
add_executable(tse_ambient_entity_oracle tests/ambient_entity_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_ambient_entity_oracle tse_ambient_audio)
add_test(NAME ambient_entity_oracle COMMAND tse_ambient_entity_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
         ${CMAKE_SOURCE_DIR}/data/engine/audio/rel)
# The translated metadata loader (loadMetadata) vs the exe's 0xa95510, on the audiotool export.
add_executable(tse_audio_metadata_oracle tests/audio_metadata_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_audio_metadata_oracle tse_ambient_audio)
add_test(NAME audio_metadata_oracle COMMAND tse_audio_metadata_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
         ${CMAKE_SOURCE_DIR}/data/engine/audio/rel)
# The entity update translation on gta-re audio.spec recordings (TSE_LIFT_REPLAY, host answered from the recording).
add_executable(tse_ambient_replay tests/ambient_replay.cpp tests/lift_replay.cpp src/ambient/ambient_audio.cpp
                                  src/ambient/engine_audio.cpp src/ambient/wind.cpp)
target_compile_definitions(tse_ambient_replay PRIVATE TSE_LIFT_REPLAY
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_ambient_replay PRIVATE include)
target_link_libraries(tse_ambient_replay tsrec tse_winemath tse_core)
# The wind update translation on gta-re wind.spec recordings.
add_executable(tse_wind_replay tests/wind_replay.cpp tests/lift_replay.cpp src/ambient/wind.cpp)
target_compile_definitions(tse_wind_replay PRIVATE TSE_LIFT_REPLAY
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_wind_replay PRIVATE include)
target_link_libraries(tse_wind_replay tsrec tse_winemath tse_core)
add_executable(tse_timer_replay tests/timer_replay.cpp tests/lift_replay.cpp src/ambient/gta_timer.cpp)
target_compile_definitions(tse_timer_replay PRIVATE TSE_LIFT_REPLAY
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_timer_replay PRIVATE include)
target_link_libraries(tse_timer_replay tsrec tse_winemath)
add_executable(tse_wanted_replay tests/wanted_replay.cpp)
target_link_libraries(tse_wanted_replay tse_ambient tsrec)
add_executable(tse_clock_weather_replay tests/clock_weather_replay.cpp)
target_link_libraries(tse_clock_weather_replay tse_ambient tsrec)
add_executable(tse_ambient_live tests/ambient_live.cpp)
target_link_libraries(tse_ambient_live tse_ambient)
add_test(NAME ambient_live COMMAND tse_ambient_live ${CMAKE_SOURCE_DIR}/data/recordings/gta/weather_peek.json ${CMAKE_SOURCE_DIR}/data/engine/cache/timecycle.tsc)

# Traversal host and game loop: the ported MSM2 traversal (msm2port) behind the plugin's host interface
# (gta/plugin/src/msm2host, the files without GTA natives), over the engine's world.
set(TSE_MSM2HOST ${CMAKE_CURRENT_SOURCE_DIR}/../gta/plugin/src/msm2host)
add_library(tse_traversal STATIC src/traversal/engine_world.cpp ${TSE_MSM2HOST}/volume_index.cpp ${TSE_MSM2HOST}/air.cpp ${TSE_MSM2HOST}/dodge.cpp ${TSE_MSM2HOST}/threat_host.cpp ${TSE_MSM2HOST}/fallproc.cpp ${TSE_MSM2HOST}/predict.cpp ${TSE_MSM2HOST}/airtrick.cpp
                                 ${TSE_MSM2HOST}/ported.cpp ${TSE_MSM2HOST}/webropes.cpp
                                 ${TSE_MSM2HOST}/ground.cpp ${TSE_MSM2HOST}/run.cpp
                                 ${TSE_MSM2HOST}/hunter.cpp ${TSE_MSM2HOST}/dropoff.cpp ${TSE_MSM2HOST}/attach_world.cpp ${TSE_MSM2HOST}/padfile.cpp
                                 ${TSE_MSM2HOST}/zip.cpp ${TSE_MSM2HOST}/wings.cpp ${TSE_MSM2HOST}/perks.cpp
                                 ${TSE_MSM2HOST}/camera.cpp ${TSE_MSM2HOST}/camera_shake.cpp ${TSE_MSM2HOST}/camera_world.cpp ${TSE_MSM2HOST}/tminput.cpp
                                 ${TSE_MSM2HOST}/launch.cpp ${TSE_MSM2HOST}/perch.cpp ${TSE_MSM2HOST}/swing_anim_graph.cpp
                                 ${TSE_MSM2HOST}/wallrun.cpp ${TSE_MSM2HOST}/wallrun_animto.cpp ${TSE_MSM2HOST}/wallrun_animentry.cpp ${TSE_MSM2HOST}/wallrun_leap.cpp
                                 ${TSE_MSM2HOST}/wallrun_cornerhook.cpp ${TSE_MSM2HOST}/wallrun_cornersling.cpp ${TSE_MSM2HOST}/wallrun_rangedentry.cpp ${TSE_MSM2HOST}/wallrun_topmount.cpp
                                 ${TSE_MSM2HOST}/wallprobe.cpp ${TSE_MSM2HOST}/contour.cpp
                                 ${TSE_MSM2HOST}/aim.cpp ${TSE_MSM2HOST}/aimmanager.cpp ${TSE_MSM2HOST}/wallcrawl.cpp ${TSE_MSM2HOST}/wallcorner.cpp ${TSE_MSM2HOST}/overledge.cpp
                                 ${TSE_MSM2HOST}/swingkick.cpp ${TSE_MSM2HOST}/kickcheck.cpp ${TSE_MSM2HOST}/melee.cpp ${TSE_MSM2HOST}/jump_to_air.cpp ${TSE_MSM2HOST}/melee_manager.cpp ${TSE_MSM2HOST}/kickweb.cpp ${TSE_MSM2HOST}/melee_weblines.cpp ${TSE_MSM2HOST}/cineweb.cpp ${TSE_MSM2HOST}/syncedthrow.cpp ${TSE_MSM2HOST}/webwhip.cpp ${TSE_MSM2HOST}/webshooter.cpp ${TSE_MSM2HOST}/webstrike.cpp ${TSE_MSM2HOST}/syncanim_host.cpp ${TSE_MSM2HOST}/wam.cpp ${TSE_MSM2HOST}/finisher_host.cpp ${TSE_MSM2HOST}/dodgewall.cpp ${TSE_MSM2HOST}/anim.cpp ${TSE_MSM2HOST}/answers.cpp ${TSE_MSM2HOST}/mover.cpp ${TSE_MSM2HOST}/rangedtarget.cpp ${TSE_MSM2HOST}/webblanket.cpp
                                 ${TSE_MSM2HOST}/surface.cpp ${TSE_MSM2HOST}/freerun.cpp ${TSE_MSM2HOST}/mount.cpp
                                 ${TSE_MSM2HOST}/sprintmount.cpp ${TSE_MSM2HOST}/pivot_dismount.cpp ${TSE_MSM2HOST}/scaledledge.cpp
                                 ${TSE_MSM2HOST}/ledgegrab.cpp ${TSE_MSM2HOST}/ledgevault.cpp ${TSE_MSM2HOST}/beam.cpp
                                 ${TSE_MSM2HOST}/charge.cpp ${TSE_MSM2HOST}/slingshot.cpp ${TSE_MSM2HOST}/vaultdismount.cpp ${TSE_MSM2HOST}/stairs.cpp)
target_include_directories(tse_traversal PUBLIC src/traversal ${TSE_MSM2HOST} ${CMAKE_CURRENT_SOURCE_DIR}/../volumes/runtime
                                                ${CMAKE_CURRENT_SOURCE_DIR}/../port)
target_link_libraries(tse_traversal PUBLIC tse_physics msm2port)
# MSM2's collision query service answered from GTA's world for the translated program (docs/re/world-queries.md).
add_library(tse_msm2_world_queries STATIC src/msm2/world_queries.cpp src/msm2/attach_volumes.cpp)
target_include_directories(tse_msm2_world_queries PUBLIC src/msm2)
target_link_libraries(tse_msm2_world_queries PUBLIC tse_traversal)
add_executable(tse_world_queries_host_test tests/world_queries_host_test.cpp)
target_link_libraries(tse_world_queries_host_test tse_msm2_world_queries)
add_test(NAME world_queries_host COMMAND tse_world_queries_host_test ${CMAKE_SOURCE_DIR}/data/engine/cache
         ${CMAKE_SOURCE_DIR}/data/engine/ipl_active.txt ${CMAKE_SOURCE_DIR}/data/gta/volumes/gta_swing_volumes_v1.tsvol)
add_executable(tse_world_queries_oracle tests/world_queries_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_world_queries_oracle tse_msm2_world_queries)
add_test(NAME world_queries_oracle COMMAND tse_world_queries_oracle ${CMAKE_SOURCE_DIR}/data/engine/cache
         ${CMAKE_SOURCE_DIR}/data/engine/ipl_active.txt ${CMAKE_SOURCE_DIR}/data/gta/volumes/gta_swing_volumes_v1.tsvol)
add_executable(tse_attach_volumes_oracle tests/attach_volumes_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_attach_volumes_oracle tse_msm2_world_queries)
add_test(NAME attach_volumes_oracle COMMAND tse_attach_volumes_oracle
         ${CMAKE_SOURCE_DIR}/data/gta/volumes/gta_swing_volumes_v1.tsvol)

# GTA's own boot steps translated (src/boot/boot.h): static initializers, files, game config, CPhysics init.
add_library(tse_boot STATIC src/boot/boot.cpp src/boot/lifted.cpp src/boot/window_resources.cpp src/boot/protection.cpp src/boot/shared_time.cpp src/boot/protection_time.cpp src/boot/process_debug.cpp src/boot/mouse_input.cpp src/boot/hardware_message.cpp src/boot/hardware_queue.cpp src/boot/hardware_server.cpp src/boot/hardware_creation.cpp)
target_sources(tse_boot PRIVATE src/boot/window_events.cpp)
target_sources(tse_boot PRIVATE src/boot/input_server.cpp)
target_sources(tse_boot PRIVATE src/boot/input_driver.cpp)
target_sources(tse_boot PRIVATE src/boot/input_kernel.cpp)
target_sources(tse_boot PRIVATE src/boot/input_namespace.cpp src/boot/input_client.cpp)
target_sources(tse_boot PRIVATE src/boot/input_intl.cpp src/boot/input_file.cpp)
target_sources(tse_boot PRIVATE src/boot/input_platform.cpp)
target_link_libraries(tse_boot PUBLIC tse_platform_file)
target_sources(tse_boot PRIVATE src/boot/input_objects.cpp)
target_sources(tse_boot PRIVATE src/boot/input_process.cpp)
target_sources(tse_boot PRIVATE src/boot/input_directory.cpp)
target_sources(tse_boot PRIVATE src/boot/input_names.cpp)
target_sources(tse_boot PRIVATE src/boot/input_directory_startup.cpp)
target_sources(tse_boot PRIVATE src/boot/input_token.cpp)
target_sources(tse_boot PRIVATE src/boot/input_classes.cpp)
target_sources(tse_boot PRIVATE src/boot/input_atoms.cpp)
target_sources(tse_boot PRIVATE src/boot/input_temporary_file.cpp)
target_sources(tse_boot PRIVATE src/boot/input_desktop.cpp)
target_include_directories(tse_boot PUBLIC src/boot)
target_link_libraries(tse_boot PUBLIC tse_core tse_winemath tse_render tse_native_xinput)
add_library(tse_traffic_boot STATIC src/traffic/boot_services.cpp)
target_link_libraries(tse_traffic_boot PUBLIC tse_traffic tse_boot)
add_library(tse_world_boot STATIC src/traffic/world_boot.cpp)
target_link_libraries(tse_world_boot PUBLIC tse_traffic_boot tse_simulator tse_ped_runtime tse_vehicle tse_bounds tse_ambient_audio)
add_executable(tse_entity_boot_update_oracle tests/entity_update_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_entity_boot_update_oracle PRIVATE TSE_BOOT_WORLD_FRAME)
target_link_libraries(tse_entity_boot_update_oracle tse_world_boot)
# The direct callback oracle reuses boot's existing1afe900 getter; it does not recreate that native body.
target_link_libraries(tse_entity_update_oracle tse_world_boot)
add_test(NAME entity_boot_update_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME entity_boot_borrowed_teb_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe borrowed)
add_test(NAME entity_boot_registration_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe register)
add_test(NAME population_ped_count_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe count)
add_test(NAME world_entity_boot_callbacks_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe proxies)
add_test(NAME world_vehicle_ai_registers_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe vehicle-ai)
add_test(NAME world_vehicle_ai_boot_registers_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe vehicle-ai)
add_test(NAME population_tuning_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe tuning)
add_test(NAME population_tuning_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe tuning)
add_test(NAME population_resource_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource)
add_test(NAME population_resource_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource)
add_test(NAME population_model_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-model)
add_test(NAME population_model_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-model)
add_test(NAME population_resource_models_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-models)
add_test(NAME population_resource_models_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-models)
add_test(NAME population_model_state_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-state)
add_test(NAME population_model_state_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-state)
add_test(NAME population_resource_state_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-state)
add_test(NAME population_resource_state_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-state)
add_test(NAME population_parser_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-parser)
add_test(NAME population_parser_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-parser)
add_test(NAME population_resource_parser_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-parser)
add_test(NAME population_resource_parser_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-parser)
add_test(NAME population_parser_context_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-context)
add_test(NAME population_parser_context_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-context)
add_test(NAME population_resource_context_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-context)
add_test(NAME population_resource_context_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-context)
add_test(NAME population_cycle_reset_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-reset)
add_test(NAME population_schedule_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-schedule)
add_test(NAME population_schedule_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-schedule)
add_test(NAME population_zone_bounds_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-bounds)
add_test(NAME population_zone_bounds_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-bounds)
add_test(NAME population_zone_resource_bounds_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-resource-bounds)
add_test(NAME population_zone_resource_bounds_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-resource-bounds)
add_test(NAME population_bounds_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-bounds)
add_test(NAME population_bounds_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-bounds)
add_test(NAME population_phase_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-phase)
add_test(NAME population_phase_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-phase)
add_test(NAME population_guard_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-guard)
add_test(NAME population_guard_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-guard)
add_test(NAME population_zone_phase_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase)
add_test(NAME population_zone_phase_bounds_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-bounds)
add_test(NAME population_zone_phase_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase)
add_test(NAME population_zone_phase_bounds_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-bounds)
add_test(NAME population_zone_phase_arrays_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-arrays)
add_test(NAME population_zone_phase_arrays_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-arrays)
add_test(NAME population_zone_phase_hash_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-hash)
add_test(NAME population_zone_phase_hash_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-phase-hash)
add_test(NAME population_zone_guard_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-guard)
add_test(NAME population_zone_guard_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-guard)
add_test(NAME population_zone_registration_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-registration)
add_test(NAME population_zone_registration_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-registration)
add_test(NAME population_zone_metadata_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-metadata)
add_test(NAME population_zone_metadata_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-metadata)
add_test(NAME population_zone_metadata_global_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-metadata-global)
add_test(NAME population_zone_metadata_global_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-metadata-global)
add_test(NAME population_file_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-file)
add_test(NAME population_file_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-file)
add_test(NAME population_zone_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone)
add_test(NAME population_zone_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone)
add_test(NAME population_zone_resource_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-resource)
add_test(NAME population_zone_resource_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe cycle-zone-resource)
add_test(NAME world_component_creation_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-create)
add_test(NAME world_component_creation_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-create)
add_test(NAME world_entity_model_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entity-model)
add_test(NAME world_entity_model_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entity-model)
add_test(NAME world_component_model_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-model)
add_test(NAME world_component_model_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-model)
add_test(NAME world_component_model_parent_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-model-parent)
add_test(NAME world_component_model_parent_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-model-parent)
add_test(NAME world_component_active_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-active)
add_test(NAME world_component_active_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-active)
add_test(NAME world_component_active_parent_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-active-parent)
add_test(NAME world_component_active_parent_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component-active-parent)
add_test(NAME population_resource_hash_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-hash)
add_test(NAME population_resource_hash_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-hash)
add_test(NAME population_resource_application_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-application)
add_test(NAME population_resource_application_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-application)
add_test(NAME population_resource_cache_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-cache)
add_test(NAME population_resource_cache_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-resource-cache)
add_test(NAME population_cache_hash_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-cache-hash)
add_test(NAME population_cache_hash_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-cache-hash)
add_test(NAME population_cache_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-cache)
add_test(NAME population_cache_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-cache)
add_test(NAME population_reset_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-reset)
add_test(NAME population_lifetime_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-lifetime)
add_test(NAME population_lifetime_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-lifetime)
add_test(NAME population_application_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-application)
add_test(NAME population_application_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe population-application)
add_test(NAME population_entry_flags_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entry-flags)
add_test(NAME population_entry_flags_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entry-flags)
add_test(NAME world_fragment_child_enabled_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entry-enabled)
add_test(NAME world_fragment_child_enabled_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe entry-enabled)
add_test(NAME world_initialize_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe initialize)
add_test(NAME world_initialize_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe initialize)
add_test(NAME world_entity_helpers_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe helpers)
add_test(NAME world_entity_helpers_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe helpers)
add_test(NAME world_component_query_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component)
add_test(NAME world_component_query_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe component)
add_test(NAME world_list_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe lists)
add_test(NAME world_list_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe lists)
add_test(NAME world_manager_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe manager)
add_test(NAME world_manager_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe manager)
add_test(NAME world_linked_list_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe linked)
add_test(NAME world_linked_list_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe linked)
add_test(NAME world_reference_constructor_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe reference)
add_test(NAME world_reference_constructor_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe reference)
add_test(NAME world_reference_storage_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe reference-storage)
add_test(NAME world_reference_storage_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe reference-storage)
add_test(NAME world_construction_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe construction)
add_test(NAME world_construction_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe construction)
add_test(NAME world_initialized_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe initialized)
add_test(NAME world_initialized_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe initialized)
add_test(NAME world_storage_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe storage)
add_test(NAME world_storage_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe storage)
add_test(NAME world_storage_helpers_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe storage-helpers)
add_test(NAME world_storage_helpers_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe storage-helpers)
add_test(NAME world_zone_arrays_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-arrays)
add_test(NAME world_zone_arrays_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone-arrays)
add_test(NAME world_handles_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe handles)
add_test(NAME world_handles_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe handles)
add_test(NAME world_resource_lookup_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe resource-lookup)
add_test(NAME world_resource_lookup_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe resource-lookup)
add_test(NAME world_resource_parent_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe resource-parent)
add_test(NAME world_resource_parent_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe resource-parent)
add_test(NAME world_handle_writers_oracle COMMAND tse_entity_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe handle-writers)
add_test(NAME world_handle_writers_boot_oracle COMMAND tse_entity_boot_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe handle-writers)
add_executable(tse_path_junction_boot_oracle tests/path_junction_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_path_junction_boot_oracle PRIVATE TSE_BOOT_WORLD_FRAME)
target_link_libraries(tse_path_junction_boot_oracle tse_world_boot)
add_test(NAME path_junction_boot_oracle COMMAND tse_path_junction_boot_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_cycle_boot_oracle tests/population_cycle_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_population_cycle_boot_oracle PRIVATE TSE_BOOT_WORLD_FRAME)
target_link_libraries(tse_population_cycle_boot_oracle tse_world_boot)
add_test(NAME population_cycle_boot_oracle COMMAND tse_population_cycle_boot_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_population_boot_pool_oracle tests/population_pool_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_population_boot_pool_oracle PRIVATE TSE_BOOT_WORLD_FRAME)
target_link_libraries(tse_population_boot_pool_oracle tse_world_boot)
add_test(NAME population_boot_pool_oracle COMMAND tse_population_boot_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME population_boot_config_oracle COMMAND tse_population_boot_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe config)
add_test(NAME vehicle_intelligence_boot_pool_oracle COMMAND tse_population_boot_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe vehicle)
add_test(NAME population_boot_lod_oracle COMMAND tse_population_boot_pool_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe lod)
add_executable(tse_traffic_boot_oracle tests/crt_memory_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_traffic_boot_oracle PRIVATE TSE_TRAFFIC_BOOT_ORACLE)
target_link_libraries(tse_traffic_boot_oracle tse_traffic_boot)
add_test(NAME traffic_boot_oracle COMMAND tse_traffic_boot_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_traffic_job_replay tests/traffic_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_traffic_job_replay PRIVATE TSE_BOOT_POPULATION_JOBS)
target_link_libraries(tse_traffic_job_replay tse_traffic_boot tsrec)
# Runs once at startup: -O1 keeps the compile of the 60 MB translation in minutes.
target_compile_options(tse_boot PRIVATE -g -O1)
add_executable(tse_game src/game/main.cpp src/game/game.cpp src/game/ped.cpp)
target_link_libraries(tse_game tse_msm2_file_system tse_traversal tse_render tse_ambient tse_ambient_audio tse_boot tse_msm2_settings_host tse_msm2_actor_resources tse_msm2_actor_scratch)

# The player's gamepad (SDL3) as the traversal's pad.
find_package(SDL3 REQUIRED CONFIG)
target_link_libraries(tse_render PUBLIC SDL3::SDL3)
# The MSM2 program (Spider-Man2.exe translated, on the Win32 platform) for the actor-load path.
target_link_libraries(tse_game tse_msm2_jobs tse_msm2_win32)
add_library(tse_live_pad STATIC src/game/live_pad.cpp)
target_include_directories(tse_live_pad PUBLIC src/game)
target_link_libraries(tse_live_pad PUBLIC tse_traversal tse_native_xinput SDL3::SDL3)
add_executable(tse_live_pad_test tests/live_pad_test.cpp)
target_link_libraries(tse_live_pad_test tse_live_pad tse_boot)
add_test(NAME live_pad COMMAND tse_live_pad_test)
add_executable(tse_play src/game/play.cpp src/game/game.cpp src/game/ped.cpp src/game/suit_menu.cpp)
target_link_libraries(tse_play tse_msm2_file_system tse_msm2_jobs tse_msm2_win32 tse_live_pad tse_render tse_ambient tse_ambient_audio tse_boot tse_msm2_settings_host tse_msm2_actor_resources tse_msm2_actor_scratch)
target_include_directories(tse_play SYSTEM PRIVATE third_party)
add_executable(tse_suit_menu_test tests/suit_menu_test.cpp src/game/suit_menu.cpp)
target_link_libraries(tse_suit_menu_test tse_live_pad)
target_include_directories(tse_suit_menu_test SYSTEM PRIVATE third_party)
add_test(NAME suit_menu COMMAND tse_suit_menu_test)

# GTA on-foot ped physics (src/physics/ped, lift.py translations) replayed on gta-re pedphys.spec recordings with
# the translations' memory mapped to the recorded dumps (TSE_LIFT_REPLAY).
# Wine ucrtbase math of the lifted code (the msm2port sources, without the rest of msm2port).
file(GLOB TSE_WINE_MATH ${CMAKE_CURRENT_SOURCE_DIR}/../port/math/wine/*.c)
add_library(tse_winemath STATIC ${TSE_WINE_MATH} ../port/math/crt.cpp src/core/lifted/crt.cpp)
set_source_files_properties(${TSE_WINE_MATH} PROPERTIES COMPILE_OPTIONS "-fno-builtin;-w")
target_include_directories(tse_winemath PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../port/include ${CMAKE_CURRENT_SOURCE_DIR}/include)
add_executable(tse_ped_replay tests/ped_replay.cpp tests/lift_replay.cpp src/physics/ped/collider_job.cpp
                              src/physics/ped/teb.cpp src/core/lifted/crt.cpp)
target_compile_definitions(tse_ped_replay PRIVATE TSE_LIFT_REPLAY
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_link_libraries(tse_ped_replay tsrec tse_winemath tse_traffic)
target_include_directories(tse_ped_replay PRIVATE include)
target_compile_options(tse_ped_replay PRIVATE -g)
# tse_ped_dump_trace: the original code on recorded calls; --lifted also runs the translations (engine build of the
# lifted runtime, on the natively mapped dump memory) and compares.
add_executable(tse_ped_dump_trace tests/ped_dump_trace.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp
                                  src/ped/motion_task.cpp
                                  src/core/lifted/crt.cpp)
target_link_libraries(tse_ped_dump_trace tsrec tse_ped_runtime)
target_include_directories(tse_ped_dump_trace PRIVATE include)
target_compile_options(tse_ped_dump_trace PRIVATE -g)
# Existing ped trees exposed as full native CPU calls with mandatory guest TLS/services.
add_library(tse_ped_runtime STATIC src/physics/ped/process_physics.cpp src/physics/ped/mover.cpp
            src/physics/ped/collider_job.cpp src/physics/ped/teb.cpp)
target_link_libraries(tse_ped_runtime PUBLIC tse_winemath tse_traffic)
# The simulator step 0x1080ae0 and the ragdoll switch 0x1b44430, one translation (src/physics/simulator), with the
# Euphoria functions it calls (src/euphoria).
add_library(tse_simulator STATIC src/physics/simulator/simulator.cpp src/physics/simulator/update.cpp src/physics/simulator/runtime.cpp src/physics/simulator/entity_pass.cpp src/euphoria/nm.cpp)
target_link_libraries(tse_simulator PUBLIC tse_winemath tse_traffic tse_boot)
target_compile_options(tse_simulator PRIVATE -g)
add_executable(tse_physics_update_oracle tests/physics_update_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_link_libraries(tse_physics_update_oracle tse_simulator)
add_test(NAME physics_update_oracle COMMAND tse_physics_update_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(tse_physics_update_portable_oracle tests/physics_update_oracle.cpp src/physics/simulator/update.cpp src/physics/simulator/runtime.cpp src/physics/simulator/entity_pass.cpp
               ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_physics_update_portable_oracle PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(tse_physics_update_portable_oracle tse_winemath tse_traffic tse_boot)
add_test(NAME physics_update_portable_oracle COMMAND tse_physics_update_portable_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
foreach(kind native portable)
    add_executable(tse_physics_frame_${kind}_oracle tests/physics_frame_oracle.cpp src/physics/simulator/update.cpp
                   ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
    target_link_libraries(tse_physics_frame_${kind}_oracle tse_winemath)
    if(kind STREQUAL portable)
        target_compile_definitions(tse_physics_frame_${kind}_oracle PRIVATE TSE_SIMD_PORTABLE)
    endif()
    add_test(NAME physics_frame_${kind}_oracle COMMAND tse_physics_frame_${kind}_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
endforeach()
foreach(kind native portable)
    add_executable(tse_physics_entity_${kind}_oracle tests/physics_entity_oracle.cpp src/physics/simulator/entity_pass.cpp
                   ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
    target_sources(tse_physics_entity_${kind}_oracle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/site.cpp)
    target_link_libraries(tse_physics_entity_${kind}_oracle tse_simulator tsrec tse_ambient_audio tse_boot)
    if(kind STREQUAL portable)
        target_compile_definitions(tse_physics_entity_${kind}_oracle PRIVATE TSE_SIMD_PORTABLE)
        target_sources(tse_physics_entity_${kind}_oracle PRIVATE src/ambient/ambient_audio.cpp src/traffic/world_entity.cpp)
    endif()
    add_test(NAME physics_entity_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
    # Both wrappers reuse the canonical boot constructor; its body uses the boot library's SIMD mode.
    add_test(NAME physics_contact_construction_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-construction)
    add_test(NAME physics_contact_registry_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry)
    add_test(NAME physics_contact_activation_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-activation)
    add_test(NAME physics_contact_registry_update_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-update)
    add_test(NAME physics_contact_registry_sources_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-sources)
    add_test(NAME physics_contact_registry_leaves_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-leaves)
    add_test(NAME physics_contact_registry_pose_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-pose)
    add_test(NAME physics_contact_registry_records_parent_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-records-parent)
    add_test(NAME physics_contact_registry_records_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-records)
    add_test(NAME physics_contact_registry_banks_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-banks)
    add_test(NAME physics_contact_registry_startup_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --contact-registry-startup)
    add_test(NAME physics_explosion_wave_${kind}_oracle COMMAND tse_physics_entity_${kind}_oracle
             ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe --explosion-wave)
endforeach()
# tse_simulator_replay: the simulator step translation and the original code on a held GTA step.
add_executable(tse_physics_completion_replay tests/physics_completion_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_physics_completion_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_link_libraries(tse_physics_completion_replay tsrec tse_winemath)
add_executable(tse_simulator_replay tests/simulator_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_simulator_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_simulator_replay PRIVATE include)
target_link_libraries(tse_simulator_replay tsrec tse_vehicle)
# tse_ragswitch_replay: the ragdoll switch translation and the original code on a held GTA call.
add_executable(tse_ragswitch_replay tests/ragswitch_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_ragswitch_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_ragswitch_replay PRIVATE include)
target_link_libraries(tse_ragswitch_replay tsrec tse_vehicle)
# tse_nm_replay: the Euphoria translations (src/euphoria, in tse_simulator with the RAGE functions they call) and the
# original code on a held GTA call.
add_executable(tse_nm_replay tests/nm_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_nm_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_nm_replay PRIVATE include)
target_link_libraries(tse_nm_replay tsrec tse_vehicle)
target_compile_options(tse_nm_replay PRIVATE -g)
# tse_camera_replay: the gameplay director's update and the original code on a held GTA call.
add_executable(tse_camera_replay tests/camera_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_camera_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_camera_replay PRIVATE include)
target_link_libraries(tse_camera_replay tsrec tse_winemath)
# CWanted::Update 0x12c8eb0, translated (src/ambient/cwanted.h).
add_library(tse_cwanted STATIC src/ambient/cwanted.cpp)
target_link_libraries(tse_cwanted PUBLIC tse_winemath)
target_compile_options(tse_cwanted PRIVATE -g)
# tse_wanted_step_replay: the CWanted::Update translation and the original code on a held GTA call.
add_executable(tse_wanted_step_replay tests/wanted_step_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_wanted_step_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_wanted_step_replay PRIVATE include)
target_link_libraries(tse_wanted_step_replay tsrec tse_cwanted)
# tse_compose_held: the motion-tree compose job translation and the original code on a held GTA call.
add_executable(tse_compose_held tests/compose_held.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_compose_held PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_compose_held PRIVATE include)
target_link_libraries(tse_compose_held tsrec tse_core)
# tse_frame_layout: the player frame layout from peds.tsc and the clip track maps from clips.tsc against the ones in a
# compose_job_* capture.
add_executable(tse_frame_layout tests/frame_layout_test.cpp)
target_link_libraries(tse_frame_layout tsrec tse_core)
# tse_compose_bridge: the engine's clip objects, track maps, nodes, job objects and task trees against a
# compose_job_* capture's, run by the lifted job.
add_executable(tse_compose_bridge tests/compose_bridge.cpp)
target_link_libraries(tse_compose_bridge tsrec tse_core)
foreach(capture single xfade blend)
  add_test(NAME compose_bridge_${capture} COMMAND tse_compose_bridge
           ${CMAKE_SOURCE_DIR}/data/recordings/gta/compose_job_scripted_${capture} ${CMAKE_SOURCE_DIR}/data/engine/cache)
endforeach()
# tse_ped_held_replay: the ped physics translations (src/physics/ped) and the original code on a held GTA call.
add_executable(tse_ped_held_replay tests/ped_held_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_ped_held_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_ped_held_replay PRIVATE include)
target_link_libraries(tse_ped_held_replay tsrec tse_ped_runtime)
# GTA's collision bounds placed from the raw .ybn resources (src/physics/bounds, lift.py translation).
add_library(tse_bounds STATIC src/physics/bounds/bounds.cpp)
target_link_libraries(tse_bounds PUBLIC tse_winemath tse_traffic)
# tse_bound_place_oracle: the placement translation against the bounds GTA placed (a memory dump's pages).
add_executable(tse_bound_place_oracle tests/bound_place_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_bound_place_oracle PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_bound_place_oracle PRIVATE include)
target_link_libraries(tse_bound_place_oracle tsrec tse_bounds tse_core)
# GTA's FragmentStore resource placement, from raw .yft pages (callback 0x4dac40).
add_library(tse_vehicle_fragment STATIC src/vehicle/fragment.cpp)
target_include_directories(tse_vehicle_fragment PUBLIC include)
target_link_libraries(tse_vehicle_fragment PUBLIC tse_winemath tse_traffic)
add_executable(tse_fragment_place_oracle tests/fragment_place_oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_fragment_place_oracle PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_link_libraries(tse_fragment_place_oracle tsrec tse_vehicle_fragment tse_bounds tse_core)
# tse_bound_held_replay: the static-bounds instancing translation and the original code on a held GTA call.
add_executable(tse_bound_held_replay tests/bound_held_replay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../tests/math/pe.cpp)
target_compile_definitions(tse_bound_held_replay PRIVATE
                           TSE_GTA_DUMP="${CMAKE_CURRENT_SOURCE_DIR}/../data/gta-re/GTA5_Enhanced.dump.exe")
target_include_directories(tse_bound_held_replay PRIVATE include)
target_link_libraries(tse_bound_held_replay tsrec tse_bounds)
# held_step.h runs GTA code on the game's stack: a lazily bound host import would leave the resolver's frame there.
foreach(t tse_simulator_replay tse_ragswitch_replay tse_nm_replay tse_camera_replay tse_wanted_step_replay tse_compose_held
          tse_ped_held_replay tse_bound_held_replay)
    target_link_options(${t} PRIVATE -Wl,-z,now)
endforeach()
target_compile_options(tse_camera_replay PRIVATE -g)
# tse_ped_host_replay: the translations on an engine-built ped (mapGtaImage + tse::GtaCapture), no dump.
add_executable(tse_ped_host_replay tests/ped_host_replay.cpp src/physics/gta_capture.cpp
                                   src/core/lifted/crt.cpp src/core/gta_image.cpp
                                   src/core/cache.cpp)
target_include_directories(tse_ped_host_replay PRIVATE include)
target_link_libraries(tse_ped_host_replay tsrec tse_ped_runtime)
target_compile_options(tse_ped_host_replay PRIVATE -g)

# Actual SettingsHeap callback dispatch for configured Game Actor allocations.
add_library(tse_msm2_heap STATIC src/game/msm2_heap.cpp)
target_include_directories(tse_msm2_heap PUBLIC src/game)
target_link_libraries(tse_msm2_heap PUBLIC tse_msm2_memory msm2port)
add_executable(msm2_heap_test tests/msm2_heap_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_heap_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_heap_test PRIVATE tse_msm2_heap tse_platform_sync)
add_test(NAME msm2_heap_test COMMAND msm2_heap_test)
add_executable(msm2_private_heap_test tests/msm2_private_heap_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_private_heap_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_private_heap_test PRIVATE tse_msm2_settings_host)
add_test(NAME msm2_private_heap_test COMMAND msm2_private_heap_test)

# Actual InitAllocator/DynamicHeap stage required by the Actor resource consumer.
add_library(tse_msm2_actor_heaps STATIC src/game/msm2_actor_heaps.cpp)
target_include_directories(tse_msm2_actor_heaps PUBLIC src/game)
target_link_libraries(tse_msm2_actor_heaps PUBLIC tse_msm2_settings_host tse_msm2_permanent tse_msm2_heap tse_platform_heap)
add_executable(msm2_actor_heaps_test tests/msm2_actor_heaps_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_actor_heaps_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_actor_heaps_test PRIVATE tse_msm2_actor_heaps)
add_test(NAME msm2_actor_heaps_test COMMAND msm2_actor_heaps_test)
add_executable(msm2_asset_heaps_test tests/msm2_asset_heaps_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_asset_heaps_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_asset_heaps_test PRIVATE tse_msm2_actor_heaps tse_platform_sync)
add_test(NAME msm2_asset_heaps_test COMMAND msm2_asset_heaps_test)

add_library(tse_msm2_jobs STATIC src/game/msm2_jobs.cpp)
target_link_libraries(tse_msm2_jobs PUBLIC tse_msm2_file_system tse_msm2_actor_scratch tse_msm2_host_cpu)
add_executable(msm2_jobs_test tests/msm2_jobs_test.cpp ${PROJECT_SOURCE_DIR}/tests/swing/pe.cpp)
target_include_directories(msm2_jobs_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/swing)
target_link_libraries(msm2_jobs_test PRIVATE tse_msm2_jobs)
add_test(NAME msm2_jobs_test COMMAND msm2_jobs_test)



# D3D12/DXGI: the platform boundary under MSM2's ported graphics code (include/tse/d3d12.h, docs/log/claude-d3d.md).
# Provider: vkd3d-proton and DXVK built natively by third_party/d3d12-native/build.sh. Headers: mingw-w64 14's d3d12.h
# (ID3D12Device10, GraphicsCommandList7) over DXVK's native Windows shim and DXGI 1.6 headers.
set(TSE_DXVK_NATIVE "$ENV{HOME}/Games/tools/dxvk/install-native" CACHE PATH "DXVK native install (third_party/d3d12-native/build.sh)")
set(TSE_VKD3D_PROTON_NATIVE "$ENV{HOME}/Games/tools/vkd3d-proton-native/install" CACHE PATH "vkd3d-proton native install")
set(TSE_MINGW_INCLUDE "/usr/x86_64-w64-mingw32/include" CACHE PATH "mingw-w64-headers 14 include directory")
foreach(f ${TSE_DXVK_NATIVE}/lib/libdxvk_dxgi.so.0 ${TSE_VKD3D_PROTON_NATIVE}/lib/libvkd3d-proton-d3d12.so
          ${TSE_VKD3D_PROTON_NATIVE}/lib/libvkd3d-proton-d3d12core.so ${TSE_MINGW_INCLUDE}/d3d12.h)
  if(NOT EXISTS ${f})
    message(FATAL_ERROR "${f} missing: run engine/third_party/d3d12-native/build.sh (and pacman -S mingw-w64-headers)")
  endif()
endforeach()
set(TSE_D3D12_INCLUDE ${CMAKE_CURRENT_BINARY_DIR}/d3d12-include)
foreach(h d3d12.h d3d12sdklayers.h d3dcommon.h)
  configure_file(${TSE_MINGW_INCLUDE}/${h} ${TSE_D3D12_INCLUDE}/${h} COPYONLY)
endforeach()
add_library(tse_d3d12 STATIC src/render/vk_d3d12.cpp)
target_include_directories(tse_d3d12 SYSTEM PUBLIC ${TSE_D3D12_INCLUDE} ${TSE_DXVK_NATIVE}/include/dxvk)
target_include_directories(tse_d3d12 PUBLIC include)
target_compile_definitions(tse_d3d12 PRIVATE TSE_DXVK_DXGI="${TSE_DXVK_NATIVE}/lib/libdxvk_dxgi.so.0"
  TSE_VKD3D_PROTON_D3D12="${TSE_VKD3D_PROTON_NATIVE}/lib/libvkd3d-proton-d3d12.so"
  TSE_VKD3D_PROTON_CORE="${TSE_VKD3D_PROTON_NATIVE}/lib/libvkd3d-proton-d3d12core.so")
target_link_libraries(tse_d3d12 PUBLIC ${CMAKE_DL_LIBS})
add_executable(d3d12_provider_test tests/d3d12_provider_test.cpp)
target_link_libraries(d3d12_provider_test PRIVATE tse_d3d12 SDL3::SDL3 Vulkan::Vulkan)
add_test(NAME d3d12_provider_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/gamescope_test.sh $<TARGET_FILE:d3d12_provider_test>)
# Recording shim for oracles (include/tse/d3d12_recorder.h). Its per-method code, printers and vtables are generated from
# the same headers by tools/d3d12/gen_recorder.py (libclang); recorder_report.txt lists the methods it does not record.
execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-resource-dir OUTPUT_VARIABLE TSE_CLANG_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
set(TSE_D3D12_GEN ${CMAKE_CURRENT_BINARY_DIR}/d3d12-recorder)
add_custom_command(
  OUTPUT ${TSE_D3D12_GEN}/recorder_gen.h ${TSE_D3D12_GEN}/recorder_gen.cpp ${TSE_D3D12_GEN}/recorder_msabi.cpp ${TSE_D3D12_GEN}/recorder_report.txt
         ${TSE_D3D12_GEN}/passthrough_gen.cpp ${TSE_D3D12_GEN}/passthrough_report.txt
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/d3d12/gen_recorder.py ${TSE_D3D12_GEN} ${CMAKE_CURRENT_SOURCE_DIR}/include/tse/d3d12.h
          -isystem ${TSE_CLANG_RESOURCE_DIR}/include -I${TSE_D3D12_INCLUDE} -I${TSE_DXVK_NATIVE}/include/dxvk
  DEPENDS tools/d3d12/gen_recorder.py include/tse/d3d12.h ${TSE_D3D12_INCLUDE}/d3d12.h
  COMMENT "gen_recorder.py")
add_library(tse_d3d12_recorder STATIC src/d3d12/recorder.cpp ${TSE_D3D12_GEN}/recorder_gen.cpp)
# Methods the recorder stops at keep their parameters unused.
set_source_files_properties(${TSE_D3D12_GEN}/recorder_gen.cpp ${TSE_D3D12_GEN}/recorder_msabi.cpp PROPERTIES COMPILE_OPTIONS -Wno-unused-parameter)
target_include_directories(tse_d3d12_recorder PRIVATE src/d3d12 ${TSE_D3D12_GEN})
target_link_libraries(tse_d3d12_recorder PUBLIC tse_d3d12)
# The Microsoft x64 entry points (oracles running Spider-Man2.exe's code; x86-64 only).
add_library(tse_d3d12_msabi STATIC src/d3d12/recorder_msabi_exports.cpp ${TSE_D3D12_GEN}/recorder_msabi.cpp)
target_include_directories(tse_d3d12_msabi PRIVATE src/d3d12 ${TSE_D3D12_GEN})
target_link_libraries(tse_d3d12_msabi PUBLIC tse_d3d12_recorder)
# The passthrough (include/tse/d3d12_msabi.h): Microsoft x64 objects forwarding every method to tse_d3d12, nothing
# recorded; what the MSM2 program uses (the Recorder is for oracles). Generated by the same gen_recorder.py run.
add_library(tse_d3d12_passthrough STATIC src/d3d12/passthrough.cpp ${TSE_D3D12_GEN}/passthrough_gen.cpp)
set_source_files_properties(${TSE_D3D12_GEN}/passthrough_gen.cpp PROPERTIES COMPILE_OPTIONS -Wno-unused-parameter)
target_include_directories(tse_d3d12_passthrough PRIVATE src/d3d12 ${TSE_D3D12_GEN})
target_link_libraries(tse_d3d12_passthrough PUBLIC tse_d3d12)
add_executable(d3d12_recorder_test tests/d3d12_recorder_test.cpp)
target_link_libraries(d3d12_recorder_test PRIVATE tse_d3d12_msabi tse_d3d12_passthrough SDL3::SDL3)
add_test(NAME d3d12_recorder_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/gamescope_test.sh $<TARGET_FILE:d3d12_recorder_test>)

# The MSM2 program: Spider-Man2.exe's translated code (port/lifted) on this host's Win32 platform.
enable_language(ASM)
# The translations as shared libraries, built on request; the platform opens them at run time (msm2::lifted::Library).
foreach(lib msm2lifted ucrtbaselifted vcruntime140lifted msvcp140lifted cfgmgr32lifted setupapilifted gfsdkssaolifted)
  add_library(${lib} SHARED EXCLUDE_FROM_ALL $<TARGET_OBJECTS:${lib}_objects> ${TSE_WINE_MATH} ../port/math/crt.cpp
              src/core/lifted/crt.cpp)
  target_include_directories(${lib} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../port/include ${CMAKE_CURRENT_SOURCE_DIR}/include)
endforeach()
add_library(tse_msm2_win32 STATIC src/game/msm2_program.cpp src/game/msm2_engine_init.cpp src/game/msm2_hero.cpp src/msm2/lifted_loader.cpp src/msm2/win32.cpp src/msm2/win32_objects.cpp src/msm2/win32_handlers.cpp src/msm2/win32_files.cpp src/msm2/win32_modules.cpp src/msm2/win32_system.cpp src/msm2/win32_user.cpp src/msm2/win32_locale.cpp src/msm2/win32_registry.cpp src/msm2/win32_bcrypt.cpp src/msm2/win32_steam.cpp src/msm2/win32_env.cpp src/msm2/win32_storage.cpp src/msm2/win32_version.cpp src/msm2/win32_dll.cpp src/msm2/win32_resources.cpp src/msm2/win32_window.cpp src/msm2/win32_input.cpp src/msm2/win32_winrt.cpp src/msm2/win32_audio.cpp src/msm2/win32_network.cpp src/msm2/win32_timezone.cpp src/msm2/msabi_call.S src/msm2/native_entry.S
            src/msm2/world_queries_program.cpp)
find_package(OpenSSL REQUIRED)
target_link_libraries(tse_msm2_win32 PUBLIC SDL3::SDL3 tse_native_xinput tse_msm2_world_queries Vulkan::Vulkan OpenSSL::Crypto ${CMAKE_DL_LIBS} tse_msm2_jobs tse_msm2_io pulse tse_winenls tse_d3d12_passthrough tse_d3d12_msabi tse_d3d12_recorder tse_winemath tse_msm2_settings_host tse_platform_sync)
target_compile_definitions(tse_msm2_win32 PRIVATE TSE_MSM2_LIFTED_LIB="$<TARGET_FILE:msm2lifted>"
                           TSE_MSM2_MODULE_LIBS="$<TARGET_FILE_DIR:msvcp140lifted>"
                           TSE_WINE_DLL_DIR="${TSE_WINE_DLL_DIR}"
                           TSE_WINE_NLS_DIR="${TSE_WINE_DLL_DIR}/../../../share/wine/nls"
                           TSE_MSM2_MACHINE_REG="${CMAKE_CURRENT_SOURCE_DIR}/config/msm2-machine.reg"
                           TSE_MSM2_USER_REG="${CMAKE_CURRENT_SOURCE_DIR}/config/msm2-user.reg")
target_include_directories(tse_msm2_win32 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../port/include)
# Not part of `all`: the translation is ~3 GB of generated C++; build tse_msm2_program explicitly.
add_executable(tse_msm2_program EXCLUDE_FROM_ALL src/msm2/program_main.cpp ${TSE_MSM2HOST}/padfile.cpp)
target_link_libraries(tse_msm2_program PRIVATE tse_msm2_win32)
target_include_directories(tse_msm2_program PRIVATE ${TSE_MSM2HOST} ${CMAKE_CURRENT_SOURCE_DIR}/../volumes/runtime ${CMAKE_CURRENT_SOURCE_DIR}/../port)
add_executable(tse_msm2_engine_init_oracle EXCLUDE_FROM_ALL src/msm2/engine_init_oracle.cpp)
target_link_libraries(tse_msm2_engine_init_oracle PRIVATE tse_msm2_win32)
add_dependencies(tse_msm2_engine_init_oracle msm2lifted ucrtbaselifted vcruntime140lifted msvcp140lifted cfgmgr32lifted setupapilifted gfsdkssaolifted)
add_executable(tse_msm2_program_oracle EXCLUDE_FROM_ALL src/msm2/program_oracle.cpp)
target_link_libraries(tse_msm2_program_oracle PRIVATE tse_msm2_win32)
target_compile_definitions(tse_msm2_program_oracle PRIVATE TSE_MSM2_LIFT_DIR="${CMAKE_BINARY_DIR}/port/lifted/msm2lifted")
add_executable(tse_msm2_ssao_oracle EXCLUDE_FROM_ALL src/msm2/ssao_oracle.cpp)
target_link_libraries(tse_msm2_ssao_oracle PRIVATE tse_msm2_win32)
target_compile_definitions(tse_msm2_ssao_oracle PRIVATE TSE_MSM2_LIFT_DIR="${CMAKE_BINARY_DIR}/port/lifted/msm2lifted")
add_dependencies(tse_msm2_ssao_oracle msm2lifted ucrtbaselifted vcruntime140lifted msvcp140lifted cfgmgr32lifted setupapilifted gfsdkssaolifted)
add_dependencies(tse_msm2_program msm2lifted ucrtbaselifted vcruntime140lifted msvcp140lifted cfgmgr32lifted setupapilifted gfsdkssaolifted)
add_dependencies(tse_msm2_program_oracle msm2lifted ucrtbaselifted vcruntime140lifted msvcp140lifted cfgmgr32lifted setupapilifted gfsdkssaolifted)
