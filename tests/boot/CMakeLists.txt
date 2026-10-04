if(CMAKE_CROSSCOMPILING)
  return()
endif()
add_executable(boot_resource_test resource.cpp)
target_include_directories(boot_resource_test PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/render)
target_link_libraries(boot_resource_test PRIVATE tse_boot tse_render tse_ambient)
add_test(NAME boot_resource_test COMMAND boot_resource_test)
add_executable(boot_commands_test commands.cpp)
target_link_libraries(boot_commands_test PRIVATE tse_boot tse_render)
add_test(NAME boot_commands_test COMMAND boot_commands_test ${CMAKE_SOURCE_DIR}/data/scratch/engine-ambient/boot/commands-cache)
add_executable(boot_callback_test callback.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_callback_test PRIVATE tse_boot tse_ambient tse_ambient_audio)
add_test(NAME boot_callback_test COMMAND boot_callback_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_callback_portable_test callback.cpp ../math/pe.cpp ../math/site.cpp ../../engine/src/ambient/ambient_audio.cpp)
target_compile_definitions(boot_callback_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_callback_portable_test PRIVATE tse_boot tse_ambient tse_ambient_audio)
add_test(NAME boot_callback_portable_test COMMAND boot_callback_portable_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_window_resources_test window_resources.cpp)
target_link_libraries(boot_window_resources_test PRIVATE tse_boot)
add_test(NAME boot_window_resources_test COMMAND boot_window_resources_test $ENV{HOME}/Games/GTAV)
add_executable(boot_window_metadata_test window_metadata.cpp)
target_link_libraries(boot_window_metadata_test PRIVATE tse_boot tse_render)
add_executable(boot_window_dpi_test window_dpi.cpp)
target_link_libraries(boot_window_dpi_test PRIVATE tse_boot tse_render)
add_executable(boot_window_create_test window_create.cpp)
target_link_libraries(boot_window_create_test PRIVATE tse_boot tse_render)
add_executable(boot_random_test random.cpp ../math/pe.cpp)
target_link_libraries(boot_random_test PRIVATE tse_boot)
add_test(NAME boot_random_test COMMAND boot_random_test $ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll)
add_executable(boot_teb_test teb.cpp ../math/pe.cpp)
target_link_libraries(boot_teb_test PRIVATE tse_boot)
add_test(NAME boot_teb_test COMMAND boot_teb_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_thread_context_test thread_context.cpp ../math/pe.cpp)
target_link_libraries(boot_thread_context_test PRIVATE tse_boot)
add_test(NAME boot_thread_context_test COMMAND boot_thread_context_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-windows/kernelbase.dll)
add_executable(boot_process_debug_test process_debug.cpp)
target_link_libraries(boot_process_debug_test PRIVATE tse_boot)
add_test(NAME boot_process_debug_test COMMAND boot_process_debug_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/ntdll.so)
add_executable(boot_process_debug_portable_test process_debug.cpp ../../engine/src/boot/process_debug.cpp)
target_compile_definitions(boot_process_debug_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_process_debug_portable_test PRIVATE tse_boot)
add_test(NAME boot_process_debug_portable_test COMMAND boot_process_debug_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/ntdll.so)
add_executable(boot_mouse_input_test mouse_input.cpp)
target_link_libraries(boot_mouse_input_test PRIVATE tse_boot)
add_test(NAME boot_mouse_input_test COMMAND boot_mouse_input_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_mouse_input_portable_test mouse_input.cpp ../../engine/src/boot/mouse_input.cpp)
target_compile_definitions(boot_mouse_input_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_mouse_input_portable_test PRIVATE tse_boot)
add_test(NAME boot_mouse_input_portable_test COMMAND boot_mouse_input_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_mouse_events_test mouse_events.cpp ../math/site.cpp)
add_executable(boot_window_expose_test window_expose.cpp ../math/site.cpp)
target_link_libraries(boot_window_expose_test PRIVATE tse_boot)
add_test(NAME boot_window_expose_test COMMAND boot_window_expose_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_window_expose_portable_test window_expose.cpp ../math/site.cpp ../../engine/src/boot/window_events.cpp)
target_compile_definitions(boot_window_expose_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_window_expose_portable_test PRIVATE tse_boot)
add_test(NAME boot_window_expose_portable_test COMMAND boot_window_expose_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
target_link_libraries(boot_mouse_events_test PRIVATE tse_boot)
add_test(NAME boot_mouse_events_test COMMAND boot_mouse_events_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_mouse_events_portable_test mouse_events.cpp ../math/site.cpp ../../engine/src/boot/mouse_input.cpp)
target_compile_definitions(boot_mouse_events_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_mouse_events_portable_test PRIVATE tse_boot)
add_test(NAME boot_mouse_events_portable_test COMMAND boot_mouse_events_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_mouse_hardware_test mouse_hardware.cpp)
target_link_libraries(boot_mouse_hardware_test PRIVATE tse_boot)
add_test(NAME boot_mouse_hardware_test COMMAND boot_mouse_hardware_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so)
add_executable(boot_mouse_hardware_portable_test mouse_hardware.cpp ../../engine/src/boot/mouse_input.cpp)
target_compile_definitions(boot_mouse_hardware_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_mouse_hardware_portable_test PRIVATE tse_boot)
add_test(NAME boot_mouse_hardware_portable_test COMMAND boot_mouse_hardware_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so)
add_executable(boot_hardware_message_test hardware_message.cpp)
target_link_libraries(boot_hardware_message_test PRIVATE tse_boot)
add_test(NAME boot_hardware_message_test COMMAND boot_hardware_message_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_message_portable_test hardware_message.cpp ../../engine/src/boot/hardware_message.cpp)
target_compile_definitions(boot_hardware_message_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_message_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_message_portable_test COMMAND boot_hardware_message_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_keys_test hardware_keys.cpp)
target_link_libraries(boot_hardware_keys_test PRIVATE tse_boot)
add_test(NAME boot_hardware_keys_test COMMAND boot_hardware_keys_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_keys_portable_test hardware_keys.cpp ../../engine/src/boot/hardware_message.cpp)
target_compile_definitions(boot_hardware_keys_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_keys_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_keys_portable_test COMMAND boot_hardware_keys_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_coalesce_test hardware_coalesce.cpp)
target_link_libraries(boot_hardware_coalesce_test PRIVATE tse_boot)
add_test(NAME boot_hardware_coalesce_test COMMAND boot_hardware_coalesce_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_coalesce_portable_test hardware_coalesce.cpp ../../engine/src/boot/hardware_message.cpp)
target_compile_definitions(boot_hardware_coalesce_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_coalesce_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_coalesce_portable_test COMMAND boot_hardware_coalesce_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_queue_test hardware_queue.cpp)
target_link_libraries(boot_hardware_queue_test PRIVATE tse_boot)
add_test(NAME boot_hardware_queue_test COMMAND boot_hardware_queue_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_queue_portable_test hardware_queue.cpp ../../engine/src/boot/hardware_queue.cpp ../../engine/src/boot/hardware_message.cpp)
target_compile_definitions(boot_hardware_queue_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_queue_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_queue_portable_test COMMAND boot_hardware_queue_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_test(NAME boot_hardware_window_test COMMAND boot_hardware_queue_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver --window)
add_test(NAME boot_hardware_window_portable_test COMMAND boot_hardware_queue_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver --window)
add_executable(boot_hardware_server_test hardware_server.cpp)
target_link_libraries(boot_hardware_server_test PRIVATE tse_boot)
add_test(NAME boot_hardware_server_test COMMAND boot_hardware_server_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_server_portable_test hardware_server.cpp ../../engine/src/boot/hardware_server.cpp ../../engine/src/boot/hardware_queue.cpp ../../engine/src/boot/hardware_message.cpp)
target_compile_definitions(boot_hardware_server_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_server_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_server_portable_test COMMAND boot_hardware_server_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_creation_test hardware_creation.cpp)
target_link_libraries(boot_hardware_creation_test PRIVATE tse_boot)
add_test(NAME boot_hardware_creation_test COMMAND boot_hardware_creation_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_hardware_creation_portable_test hardware_creation.cpp ../../engine/src/boot/hardware_creation.cpp)
target_compile_definitions(boot_hardware_creation_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_hardware_creation_portable_test PRIVATE tse_boot)
add_test(NAME boot_hardware_creation_portable_test COMMAND boot_hardware_creation_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_server_test input_server.cpp)
target_link_libraries(boot_input_server_test PRIVATE tse_boot)
add_test(NAME boot_input_server_test COMMAND boot_input_server_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_server_portable_test input_server.cpp ../../engine/src/boot/input_server.cpp)
target_compile_definitions(boot_input_server_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_server_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_server_portable_test COMMAND boot_input_server_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_file_test input_file.cpp)
target_link_libraries(boot_input_file_test PRIVATE tse_boot)
add_test(NAME boot_input_file_test COMMAND boot_input_file_test
    "/home/adityas/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver")
add_executable(boot_input_file_portable_test input_file.cpp ../../engine/src/boot/input_file.cpp)
target_compile_definitions(boot_input_file_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_file_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_file_portable_test COMMAND boot_input_file_portable_test
    "/home/adityas/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver")

add_executable(boot_input_intl_test input_intl.cpp)
target_link_libraries(boot_input_intl_test PRIVATE tse_boot)
add_test(NAME boot_input_intl_test COMMAND boot_input_intl_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/share/wine/nls/l_intl.nls)
add_executable(boot_input_intl_portable_test input_intl.cpp ../../engine/src/boot/input_intl.cpp ../../engine/src/boot/input_atoms.cpp)
target_compile_definitions(boot_input_intl_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_intl_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_intl_portable_test COMMAND boot_input_intl_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/share/wine/nls/l_intl.nls)
add_executable(boot_input_client_test input_client.cpp)
target_link_libraries(boot_input_client_test PRIVATE tse_boot)
add_test(NAME boot_input_client_test COMMAND boot_input_client_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so)
add_executable(boot_input_client_portable_test input_client.cpp ../../engine/src/boot/input_client.cpp)
target_compile_definitions(boot_input_client_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_client_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_client_portable_test COMMAND boot_input_client_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so)
add_executable(boot_input_namespace_test input_namespace.cpp)
target_link_libraries(boot_input_namespace_test PRIVATE tse_boot)
add_test(NAME boot_input_namespace_test COMMAND boot_input_namespace_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/ntdll.so)
add_executable(boot_input_namespace_portable_test input_namespace.cpp ../../engine/src/boot/input_namespace.cpp)
target_compile_definitions(boot_input_namespace_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_namespace_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_namespace_portable_test COMMAND boot_input_namespace_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/win32u.so
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/ntdll.so)
add_executable(boot_input_kernel_test input_kernel.cpp)
target_link_libraries(boot_input_kernel_test PRIVATE tse_boot)
add_test(NAME boot_input_kernel_test COMMAND boot_input_kernel_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_kernel_portable_test input_kernel.cpp ../../engine/src/boot/input_kernel.cpp)
target_compile_definitions(boot_input_kernel_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_kernel_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_kernel_portable_test COMMAND boot_input_kernel_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_process_threads_test input_process_threads.cpp)
target_link_libraries(boot_input_process_threads_test PRIVATE tse_boot)
add_test(NAME boot_input_process_threads_test COMMAND boot_input_process_threads_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_process_threads_portable_test input_process_threads.cpp ../../engine/src/boot/input_kernel.cpp)
target_compile_definitions(boot_input_process_threads_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_process_threads_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_process_threads_portable_test COMMAND boot_input_process_threads_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_kernel_fd_test input_kernel_fd.cpp)
target_link_libraries(boot_input_kernel_fd_test PRIVATE tse_boot)
add_test(NAME boot_input_kernel_fd_test COMMAND boot_input_kernel_fd_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_kernel_fd_portable_test input_kernel_fd.cpp ../../engine/src/boot/input_kernel.cpp)
target_compile_definitions(boot_input_kernel_fd_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_kernel_fd_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_kernel_fd_portable_test COMMAND boot_input_kernel_fd_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_fd_lifetime_test input_fd_lifetime.cpp)
target_link_libraries(boot_input_fd_lifetime_test PRIVATE tse_boot)
add_test(NAME boot_input_fd_lifetime_test COMMAND boot_input_fd_lifetime_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_fd_lifetime_portable_test input_fd_lifetime.cpp ../../engine/src/boot/input_kernel.cpp)
target_compile_definitions(boot_input_fd_lifetime_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_fd_lifetime_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_fd_lifetime_portable_test COMMAND boot_input_fd_lifetime_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_driver_test input_driver.cpp)
target_link_libraries(boot_input_driver_test PRIVATE tse_boot)
add_test(NAME boot_input_driver_test COMMAND boot_input_driver_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_input_driver_portable_test input_driver.cpp ../../engine/src/boot/input_driver.cpp)
target_compile_definitions(boot_input_driver_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_driver_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_driver_portable_test COMMAND boot_input_driver_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_input_window_test input_window.cpp)
target_link_libraries(boot_input_window_test PRIVATE tse_boot)
add_test(NAME boot_input_window_test COMMAND boot_input_window_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_window_portable_test input_window.cpp ../../engine/src/boot/input_server.cpp)
target_compile_definitions(boot_input_window_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_window_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_window_portable_test COMMAND boot_input_window_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_objects_test input_objects.cpp)
add_executable(boot_input_token_test input_token.cpp)
target_link_libraries(boot_input_token_test PRIVATE tse_boot ${CMAKE_DL_LIBS})
add_test(NAME boot_input_token_test COMMAND boot_input_token_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_token_portable_test input_token.cpp ../../engine/src/boot/input_token.cpp ../../engine/src/boot/input_objects.cpp)
target_compile_definitions(boot_input_token_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_token_portable_test PRIVATE tse_boot ${CMAKE_DL_LIBS})
add_test(NAME boot_input_token_portable_test COMMAND boot_input_token_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_test(NAME boot_input_token_security_test COMMAND boot_input_token_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver --security)
add_test(NAME boot_input_token_security_portable_test COMMAND boot_input_token_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver --security)
target_link_libraries(boot_input_objects_test PRIVATE tse_boot)
add_test(NAME boot_input_objects_test COMMAND boot_input_objects_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_objects_portable_test input_objects.cpp ../../engine/src/boot/input_objects.cpp)
target_compile_definitions(boot_input_objects_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_objects_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_objects_portable_test COMMAND boot_input_objects_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_classes_test input_classes.cpp)
target_link_libraries(boot_input_classes_test PRIVATE tse_boot)
add_test(NAME boot_input_classes_test COMMAND boot_input_classes_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_classes_portable_test input_classes.cpp ../../engine/src/boot/input_classes.cpp)
target_compile_definitions(boot_input_classes_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_classes_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_classes_portable_test COMMAND boot_input_classes_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_object_cleanup_test input_object_cleanup.cpp)
add_executable(boot_input_process_test input_process.cpp)
add_executable(boot_input_directory_test input_directory.cpp)
add_executable(boot_input_names_test input_names.cpp)
target_link_libraries(boot_input_names_test PRIVATE tse_boot)
add_test(NAME boot_input_names_test COMMAND boot_input_names_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_names_portable_test input_names.cpp ../../engine/src/boot/input_names.cpp ../../engine/src/boot/input_directory.cpp ../../engine/src/boot/input_desktop.cpp ../../engine/src/boot/input_objects.cpp ../../engine/src/boot/input_token.cpp)
target_compile_definitions(boot_input_names_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_names_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_names_portable_test COMMAND boot_input_names_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_directory_startup_test input_directory_startup.cpp)
target_link_libraries(boot_input_directory_startup_test PRIVATE tse_boot)
add_test(NAME boot_input_directory_startup_test COMMAND boot_input_directory_startup_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_directory_startup_portable_test input_directory_startup.cpp ../../engine/src/boot/input_directory_startup.cpp ../../engine/src/boot/input_objects.cpp)
target_compile_definitions(boot_input_directory_startup_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_directory_startup_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_directory_startup_portable_test COMMAND boot_input_directory_startup_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
target_link_libraries(boot_input_directory_test PRIVATE tse_boot)
add_test(NAME boot_input_directory_test COMMAND boot_input_directory_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_directory_portable_test input_directory.cpp ../../engine/src/boot/input_directory.cpp ../../engine/src/boot/input_desktop.cpp ../../engine/src/boot/input_objects.cpp)
target_compile_definitions(boot_input_directory_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_directory_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_directory_portable_test COMMAND boot_input_directory_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
target_link_libraries(boot_input_process_test PRIVATE tse_boot)
add_test(NAME boot_input_process_test COMMAND boot_input_process_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_process_portable_test input_process.cpp ../../engine/src/boot/input_process.cpp)
target_compile_definitions(boot_input_process_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_process_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_process_portable_test COMMAND boot_input_process_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
target_link_libraries(boot_input_object_cleanup_test PRIVATE tse_boot)
add_test(NAME boot_input_object_cleanup_test COMMAND boot_input_object_cleanup_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_object_cleanup_portable_test input_object_cleanup.cpp ../../engine/src/boot/input_objects.cpp)
target_compile_definitions(boot_input_object_cleanup_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_object_cleanup_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_object_cleanup_portable_test COMMAND boot_input_object_cleanup_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_atoms_test input_atoms.cpp)
target_link_libraries(boot_input_atoms_test PRIVATE tse_boot)
add_test(NAME boot_input_atoms_test COMMAND boot_input_atoms_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  $ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/l_intl.nls)
add_executable(boot_input_atoms_portable_test input_atoms.cpp ../../engine/src/boot/input_atoms.cpp)
target_compile_definitions(boot_input_atoms_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_atoms_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_atoms_portable_test COMMAND boot_input_atoms_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  $ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/l_intl.nls)
add_executable(boot_input_temporary_file_test input_temporary_file.cpp)
target_link_libraries(boot_input_temporary_file_test PRIVATE tse_boot tse_platform_file)
add_test(NAME boot_input_temporary_file_test COMMAND boot_input_temporary_file_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  ${CMAKE_SOURCE_DIR}/data/scratch/engine-render/temporary-file)
add_executable(boot_input_temporary_file_portable_test input_temporary_file.cpp ../../engine/src/boot/input_temporary_file.cpp)
target_compile_definitions(boot_input_temporary_file_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_temporary_file_portable_test PRIVATE tse_boot tse_platform_file)
add_test(NAME boot_input_temporary_file_portable_test COMMAND boot_input_temporary_file_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver
  ${CMAKE_SOURCE_DIR}/data/scratch/engine-render/temporary-file)
add_executable(boot_messages_test messages.cpp)
add_executable(boot_input_desktop_test input_desktop.cpp)
target_link_libraries(boot_input_desktop_test PRIVATE tse_boot)
add_test(NAME boot_input_desktop_test COMMAND boot_input_desktop_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_input_desktop_portable_test input_desktop.cpp ../../engine/src/boot/input_desktop.cpp)
target_compile_definitions(boot_input_desktop_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_input_desktop_portable_test PRIVATE tse_boot)
add_test(NAME boot_input_desktop_portable_test COMMAND boot_input_desktop_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
target_link_libraries(boot_messages_test PRIVATE tse_boot)
add_executable(boot_startup_registry_test startup_registry.cpp ../math/pe.cpp)
target_link_libraries(boot_startup_registry_test PRIVATE tse_boot)
add_test(NAME boot_startup_registry_test COMMAND boot_startup_registry_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe $ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll)
add_executable(boot_buffered_flag_test buffered_flag.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_buffered_flag_test PRIVATE tse_boot tse_ambient)
add_test(NAME boot_buffered_flag_test COMMAND boot_buffered_flag_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_clock_test clock.cpp)
target_link_libraries(boot_clock_test PRIVATE tse_boot tse_render)
add_test(NAME boot_clock_conversion_test COMMAND boot_clock_test --conversion
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-unix/winex11.so)
add_executable(boot_shared_time_test shared_time.cpp)
target_link_libraries(boot_shared_time_test PRIVATE tse_boot)
add_test(NAME boot_shared_time_test COMMAND boot_shared_time_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_shared_time_portable_test shared_time.cpp ../../engine/src/boot/shared_time.cpp)
target_compile_definitions(boot_shared_time_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_shared_time_portable_test PRIVATE tse_boot)
add_test(NAME boot_shared_time_portable_test COMMAND boot_shared_time_portable_test
  $ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver)
add_executable(boot_protection_time_test protection_time.cpp)
target_link_libraries(boot_protection_time_test PRIVATE tse_boot tse_render)
find_program(TSE_XVFB_RUN xvfb-run)
if(TSE_XVFB_RUN)
  add_test(NAME boot_protection_time_test COMMAND ${TSE_XVFB_RUN} -a $<TARGET_FILE:boot_protection_time_test>)
endif()
add_executable(boot_startup_registration_test startup_registration.cpp ../math/pe.cpp)
target_link_libraries(boot_startup_registration_test PRIVATE tse_boot)
add_test(NAME boot_startup_registration_test COMMAND boot_startup_registration_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe $ENV{HOME}/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll)
add_executable(boot_startup_phase_test startup_phase.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_startup_phase_test PRIVATE tse_boot)
add_test(NAME boot_startup_phase_test COMMAND boot_startup_phase_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_stream_collectors_test stream_collectors.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_stream_collectors_test PRIVATE tse_boot)
add_test(NAME boot_stream_collectors_test COMMAND boot_stream_collectors_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_file_lines_test file_lines.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_file_lines_test PRIVATE tse_boot)
add_test(NAME boot_file_lines_test COMMAND boot_file_lines_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)

find_package(X11 QUIET)
if(X11_FOUND)
  add_executable(boot_window_context_test window_context.cpp)
  target_link_libraries(boot_window_context_test PRIVATE tse_render X11::X11)
  add_test(NAME boot_window_context_test COMMAND boot_window_context_test)
  set_tests_properties(boot_window_context_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()
if(X11_FOUND AND X11_Xtst_FOUND)
  add_executable(boot_window_events_test window_events.cpp)
  target_link_libraries(boot_window_events_test PRIVATE tse_render X11::X11 X11::Xtst)
  add_test(NAME boot_window_events_test COMMAND boot_window_events_test)
  set_tests_properties(boot_window_events_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()

add_executable(boot_protection_test protection.cpp ../math/pe.cpp ../math/site.cpp)
target_link_libraries(boot_protection_test PRIVATE tse_boot)
add_test(NAME boot_protection_test COMMAND boot_protection_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_executable(boot_protection_portable_test protection.cpp ../math/pe.cpp ../math/site.cpp ../../engine/src/boot/protection.cpp)
target_compile_definitions(boot_protection_portable_test PRIVATE TSE_SIMD_PORTABLE)
target_link_libraries(boot_protection_portable_test PRIVATE tse_boot)
add_test(NAME boot_protection_portable_test COMMAND boot_protection_portable_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe)
add_test(NAME boot_zone_protection_test COMMAND boot_protection_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone)
add_test(NAME boot_zone_protection_portable_test COMMAND boot_protection_portable_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe zone)
add_test(NAME boot_zone_flags_test COMMAND boot_protection_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe flags)
add_test(NAME boot_zone_flags_portable_test COMMAND boot_protection_portable_test ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe flags)
