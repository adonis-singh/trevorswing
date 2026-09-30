# Oracle test: original machine code (Spider-Man2.exe, Wine ucrtbase.dll) vs port. Needs the game files.
add_executable(math_oracle oracle.cpp pe.cpp)
target_link_libraries(math_oracle PRIVATE msm2port pthread)
add_test(NAME math_oracle COMMAND math_oracle)
