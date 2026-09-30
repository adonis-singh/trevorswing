# Swing driver tests. The oracle maps the original Spider-Man2.exe and Wine's ucrtbase.dll (needs the game
# files at ~/Games) to check recorded inputs for completeness and to diff the port function by function.
add_library(swingoracle STATIC pe.cpp oracle.cpp physics_case.cpp)
target_include_directories(swingoracle PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(swingoracle PUBLIC tsrec)

difftest(swing_physics_oracle oracle_physics.cpp)
target_link_libraries(swing_physics_oracle PRIVATE swingoracle)
