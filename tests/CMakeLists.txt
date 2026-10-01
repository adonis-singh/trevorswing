# Differential tests. Each test executable replays recorded MSM2 calls from data/recordings/ through
# the port and compares outputs bit for bit. Test set sessions are listed in tests/testset.txt.
add_library(tsrec STATIC common/recording.cpp)
target_include_directories(tsrec PUBLIC common ${PROJECT_SOURCE_DIR}/engine/include)

set(TS_RECORDINGS_DIR ${CMAKE_SOURCE_DIR}/data/recordings)
set(TS_TESTSET ${CMAKE_CURRENT_SOURCE_DIR}/testset.txt)

# difftest(<name> <sources...>): builds tests/<name> and registers it with CTest. The executable gets
# the recordings directory and the test set file as arguments.
function(difftest name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE msm2port tsrec)
  add_test(NAME ${name} COMMAND ${name} ${TS_RECORDINGS_DIR} ${TS_TESTSET})
endfunction()

file(GLOB TS_SUBDIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(dir ${TS_SUBDIRS})
  if(IS_DIRECTORY ${dir} AND EXISTS ${dir}/CMakeLists.txt)
    add_subdirectory(${dir})
  endif()
endforeach()
