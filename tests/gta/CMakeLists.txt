# GTA V differential tests: recorded GTA calls (data/recordings/gta/) replayed through port-gta/.
# Sessions: tests/gta/testset.txt (paths relative to data/recordings/).
add_library(gtaport STATIC ${CMAKE_SOURCE_DIR}/port-gta/src/input.cpp ${CMAKE_SOURCE_DIR}/port-gta/src/stick_mbr.cpp
            ${CMAKE_SOURCE_DIR}/port-gta/src/cur_mbr.cpp ${CMAKE_SOURCE_DIR}/port-gta/src/mv_params.cpp
            ${CMAKE_SOURCE_DIR}/port-gta/src/mv_network.cpp ${CMAKE_SOURCE_DIR}/port-gta/src/move_ped.cpp)
target_include_directories(gtaport PUBLIC ${CMAKE_SOURCE_DIR}/port-gta/include)

set(GTA_TESTSET ${CMAKE_CURRENT_SOURCE_DIR}/testset.txt)

function(gtatest name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE gtaport tsrec)
  add_test(NAME ${name} COMMAND ${name} ${TS_RECORDINGS_DIR} ${GTA_TESTSET})
endfunction()

gtatest(gta_io_norm gta_io_norm.cpp)
gtatest(gta_mbr_set gta_mbr_set.cpp)
gtatest(gta_stick_mbr gta_stick_mbr.cpp)
gtatest(gta_cur_mbr gta_cur_mbr.cpp)
gtatest(gta_mv_params gta_mv_params.cpp)
gtatest(gta_mv_network gta_mv_network.cpp)
