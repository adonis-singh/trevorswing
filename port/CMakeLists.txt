# msm2port: the ported MSM2 traversal code. Portable C++20, no OS dependencies.
# Each system lives in its own subdirectory (math/, swing/, attach/, zip/, launch/, camera/, state/)
# and adds its sources to this one library with target_sources.
add_library(msm2port STATIC)
target_include_directories(msm2port PUBLIC include ${PROJECT_SOURCE_DIR}/engine/include)  # tse/simd.h

file(GLOB MSM2PORT_SUBDIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(dir ${MSM2PORT_SUBDIRS})
  if(IS_DIRECTORY ${dir} AND EXISTS ${dir}/CMakeLists.txt)
    add_subdirectory(${dir})
  endif()
endforeach()
