# Translated modules (engine/tools/lift.py at build time), split into units that compile in parallel; nothing
# generated is committed. Each is an OBJECT library <name>_objects that engine/CMakeLists.txt links into a shared
# library the platform opens at run time (msm2::lifted::Library).
#   msm2lifted     Spider-Man2.exe (port/lifted/program.sh), namespace f5067fd4 (its entry point)
#   ucrtbaselifted, vcruntime140lifted, msvcp140lifted: Wine's builtin C/C++ runtime DLLs the shipped game loads
#                  under GE-Proton (port/lifted/module.sh)
set(TSE_WINE_DLL_DIR "$ENV{HOME}/.local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/lib/wine/x86_64-windows"
    CACHE PATH "GE-Proton's builtin Windows DLLs (msvcp140.dll is translated from there)")
function(tse_lift_module name namespace parts comment)
  set(dir ${CMAKE_CURRENT_BINARY_DIR}/${name})
  set(outputs ${dir}/decls.inc ${dir}/main.inc)
  set(units)
  math(EXPR last "${parts} - 1")
  foreach(k RANGE ${last})
    list(APPEND outputs ${dir}/part${k}.inc)
    set(unit ${CMAKE_CURRENT_BINARY_DIR}/${name}_unit${k}.cpp)
    file(WRITE ${unit}.in "#include \"unit.h\"\nnamespace msm2::lifted::code::${namespace} {\n#include \"decls.inc\"\n#include \"part${k}.inc\"\n}\n")
    configure_file(${unit}.in ${unit} COPYONLY)
    list(APPEND units ${unit})
  endforeach()
  set(unit ${CMAKE_CURRENT_BINARY_DIR}/${name}_unit_main.cpp)
  file(WRITE ${unit}.in "#include \"unit.h\"\nnamespace msm2::lifted::code::${namespace} {\n#include \"decls.inc\"\n#include \"main.inc\"\n}\n")
  configure_file(${unit}.in ${unit} COPYONLY)
  list(APPEND units ${unit})
  add_custom_command(OUTPUT ${outputs}
    COMMAND ${ARGN} ${dir} ${parts}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/program.sh ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${PROJECT_SOURCE_DIR}/engine/tools/lift.py
            ${PROJECT_SOURCE_DIR}/re/lift_msm2.py ${PROJECT_SOURCE_DIR}/re/lift_pe.py ${PROJECT_SOURCE_DIR}/re/msm2.py
            ${PROJECT_SOURCE_DIR}/re/split_lift.py ${PROJECT_SOURCE_DIR}/re/data_roots.py
    COMMENT "${comment}" VERBATIM)
  set_source_files_properties(${units} PROPERTIES OBJECT_DEPENDS "${outputs}")
  add_library(${name}_objects OBJECT EXCLUDE_FROM_ALL runtime.cpp ${units})
  set_target_properties(${name}_objects PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
  target_include_directories(${name}_objects PUBLIC ${PROJECT_SOURCE_DIR}/port/include ${PROJECT_SOURCE_DIR}/engine/include
                             PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${dir})
  target_compile_definitions(${name}_objects PRIVATE LIFT_NAMESPACE=${namespace})
  target_compile_options(${name}_objects PRIVATE -O1 -w)
endfunction()
tse_lift_module(msm2lifted f5067fd4 256 "Translating Spider-Man2.exe (lift.py)" ${CMAKE_CURRENT_SOURCE_DIR}/program.sh)
# Wine's C and C++ runtime as GE-Proton ships it (the namespace is each DLL's entry point)
tse_lift_module(ucrtbaselifted f185c0 8 "Translating ucrtbase.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_WINE_DLL_DIR}/ucrtbase.dll)
tse_lift_module(vcruntime140lifted f1570 1 "Translating vcruntime140.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_WINE_DLL_DIR}/vcruntime140.dll)
tse_lift_module(msvcp140lifted feb00 8 "Translating msvcp140.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_WINE_DLL_DIR}/msvcp140.dll)
# Wine's device installation API (the GPU driver query in graphics PreInit) and the configuration manager it uses
tse_lift_module(cfgmgr32lifted fafa0 2 "Translating cfgmgr32.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_WINE_DLL_DIR}/cfgmgr32.dll)
tse_lift_module(setupapilifted f8110 4 "Translating setupapi.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_WINE_DLL_DIR}/setupapi.dll)
# The install's HBAO+ (GFSDK_SSAO_D3D11.win64.dll, a static import of Spider-Man2.exe that render init calls;
# MSVC-built, imports only KERNEL32; coordinator 2026-10-05: translated as a module)
set(TSE_MSM2_GAME_DIR "$ENV{HOME}/Games/MSM2" CACHE PATH "Marvel's Spider-Man 2 install (Spider-Man2.exe and its DLLs)")
tse_lift_module(gfsdkssaolifted f10eb 2 "Translating GFSDK_SSAO_D3D11.win64.dll (lift.py)"
                ${CMAKE_CURRENT_SOURCE_DIR}/module.sh ${TSE_MSM2_GAME_DIR}/GFSDK_SSAO_D3D11.win64.dll)
