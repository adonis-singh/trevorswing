# msm2lifted: Spider-Man2.exe translated by engine/tools/lift.py at build time (port/lifted/program.sh) from the
# installed exe, split into units that compile in parallel. Nothing generated is committed.
set(MSM2_LIFT_PARTS 256)
set(MSM2_LIFT_DIR ${CMAKE_CURRENT_BINARY_DIR}/program)
set(MSM2_LIFT_OUTPUTS ${MSM2_LIFT_DIR}/decls.inc ${MSM2_LIFT_DIR}/main.inc)
set(MSM2_LIFT_UNITS)
math(EXPR last "${MSM2_LIFT_PARTS} - 1")
foreach(k RANGE ${last})
  list(APPEND MSM2_LIFT_OUTPUTS ${MSM2_LIFT_DIR}/part${k}.inc)
  set(unit ${CMAKE_CURRENT_BINARY_DIR}/unit${k}.cpp)
  file(WRITE ${unit}.in "#include \"unit.h\"\nnamespace msm2::lifted::code::f5067fd4 {\n#include \"decls.inc\"\n#include \"part${k}.inc\"\n}\n")
  configure_file(${unit}.in ${unit} COPYONLY)
  list(APPEND MSM2_LIFT_UNITS ${unit})
endforeach()
set(unit ${CMAKE_CURRENT_BINARY_DIR}/unit_main.cpp)
file(WRITE ${unit}.in "#include \"unit.h\"\nnamespace msm2::lifted::code::f5067fd4 {\n#include \"decls.inc\"\n#include \"main.inc\"\n}\n")
configure_file(${unit}.in ${unit} COPYONLY)
list(APPEND MSM2_LIFT_UNITS ${unit})
add_custom_command(OUTPUT ${MSM2_LIFT_OUTPUTS}
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/program.sh ${MSM2_LIFT_DIR} ${MSM2_LIFT_PARTS}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/program.sh ${PROJECT_SOURCE_DIR}/engine/tools/lift.py
          ${PROJECT_SOURCE_DIR}/re/lift_msm2.py ${PROJECT_SOURCE_DIR}/re/split_lift.py ${PROJECT_SOURCE_DIR}/re/data_roots.py
  COMMENT "Translating Spider-Man2.exe (lift.py)" VERBATIM)
set_source_files_properties(${MSM2_LIFT_UNITS} PROPERTIES OBJECT_DEPENDS "${MSM2_LIFT_OUTPUTS}")
add_library(msm2lifted STATIC EXCLUDE_FROM_ALL runtime.cpp ${MSM2_LIFT_UNITS})
target_include_directories(msm2lifted PUBLIC ${PROJECT_SOURCE_DIR}/port/include ${PROJECT_SOURCE_DIR}/engine/include
                           PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${MSM2_LIFT_DIR})
target_compile_options(msm2lifted PRIVATE -O1 -w)
