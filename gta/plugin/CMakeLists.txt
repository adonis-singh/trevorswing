# TrevorSwing ScriptHookV plugin (Windows only; configured from the top level with cmake/mingw.cmake).
#   TrevorSwing.asi      ScriptHookV-registered stub, loads and hot-reloads the core
#   TrevorSwingCore.dll  all logic: control channel, host adapter (msm2host/), msm2port
set(SHV_SDK $ENV{HOME}/Games/tools/scripthookv/sdk)
set(NATIVEDB $ENV{HOME}/Games/tools/nativedb/natives.json)
if(NOT EXISTS ${NATIVEDB})
  file(DOWNLOAD https://raw.githubusercontent.com/alloc8or/gta5-nativedb-data/master/natives.json ${NATIVEDB}
       STATUS dl)
  list(GET dl 0 dl_code)
  if(NOT dl_code EQUAL 0)
    message(FATAL_ERROR "NativeDB download failed: ${dl}")
  endif()
endif()

set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
add_custom_command(
  OUTPUT ${GEN}/natives.h ${GEN}/native_table.cpp
  COMMAND ${CMAKE_COMMAND} -E make_directory ${GEN}
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/gen_natives.py ${NATIVEDB} ${GEN}/natives.h
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gen_natives.py ${NATIVEDB})
set_source_files_properties(${GEN}/native_table.cpp PROPERTIES COMPILE_OPTIONS -O0)

# Not stripped: gta/harness/fault_sym.py names fault offsets from the symbol table.
set(PLUGIN_LINK -static -static-libgcc -static-libstdc++ -Wl,--kill-at)

add_library(TrevorSwing SHARED src/stub.cpp src/shv.cpp)
set_target_properties(TrevorSwing PROPERTIES PREFIX "" SUFFIX ".asi")

file(GLOB HOST_SOURCES CONFIGURE_DEPENDS src/msm2host/*.cpp)
add_library(TrevorSwingCore SHARED src/main.cpp src/shv.cpp ${GEN}/native_table.cpp ${HOST_SOURCES})
set_target_properties(TrevorSwingCore PROPERTIES PREFIX "")
target_link_libraries(TrevorSwingCore PRIVATE msm2port)

foreach(t TrevorSwing TrevorSwingCore)
  # src/ first so our nativeCaller.h replaces the SDK's; types.h comes from the SDK.
  target_include_directories(${t} PRIVATE src ${GEN} ${PROJECT_SOURCE_DIR}/volumes/runtime ${PROJECT_SOURCE_DIR}/port
                                           ${SHV_SDK}/inc)
  target_compile_options(${t} PRIVATE -Wno-unused-function -Wno-unused-parameter)
  target_link_options(${t} PRIVATE ${PLUGIN_LINK})
  set_target_properties(${t} PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
                                        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
endforeach()
add_custom_target(natives_h DEPENDS ${GEN}/natives.h)
add_dependencies(TrevorSwing natives_h)
add_dependencies(TrevorSwingCore natives_h)
