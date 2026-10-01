# Oracle test: original machine code (Spider-Man2.exe, Wine ucrtbase.dll) vs port. Needs the game files.
# Results only hold for the compiler that builds the port: a gcc build hid the basis_core UB that clang
# miscompiles.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "tests/math: configure with -DCMAKE_CXX_COMPILER=clang++ (docs/AGENT_BRIEF.md)")
endif()
add_executable(math_oracle oracle.cpp pe.cpp site.cpp)
target_link_libraries(math_oracle PRIVATE msm2port pthread)
target_include_directories(math_oracle PRIVATE ${PROJECT_SOURCE_DIR}/port/math)
add_test(NAME math_oracle COMMAND math_oracle)

# Recorded check: calls captured with harness/hook/specs/testset/math.spec replayed through the port.
difftest(math_rec math_rec.cpp)

difftest(math_qsort_oracle qsort_oracle.cpp)
target_link_libraries(math_qsort_oracle PRIVATE swingoracle)
