# Swing driver tests. The oracle maps the original Spider-Man2.exe and Wine's ucrtbase.dll (needs the game
# files at ~/Games) to check recorded inputs for completeness and to diff the port function by function.
add_library(swingoracle STATIC pe.cpp oracle.cpp physics_case.cpp motion_case.cpp)
target_include_directories(swingoracle PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(swingoracle PUBLIC tsrec msm2port)

difftest(swing_physics_oracle oracle_physics.cpp)
target_link_libraries(swing_physics_oracle PRIVATE swingoracle)

difftest(swing_physics port_physics.cpp)
target_link_libraries(swing_physics PRIVATE swingoracle)

difftest(swing_motion port_motion.cpp)
target_link_libraries(swing_motion PRIVATE swingoracle)
target_include_directories(swing_motion PRIVATE ${PROJECT_SOURCE_DIR}/port/swing)

difftest(swing_motion_variants motion_variants.cpp)
target_link_libraries(swing_motion_variants PRIVATE swingoracle)
target_include_directories(swing_motion_variants PRIVATE ${PROJECT_SOURCE_DIR}/port/swing)

difftest(swing_motion_oracle oracle_motion.cpp)
target_link_libraries(swing_motion_oracle PRIVATE swingoracle)

difftest(swing_motion_shadow motion_shadow.cpp)
target_link_libraries(swing_motion_shadow PRIVATE swingoracle)
target_include_directories(swing_motion_shadow PRIVATE ${PROJECT_SOURCE_DIR}/port/swing)

# shadow_main.cpp plus one shadow_<part>.cpp per port source file (they register themselves).
file(GLOB SWING_SHADOWS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shadow_*.cpp)
difftest(swing_shadow shadow.cpp ${SWING_SHADOWS})
target_link_libraries(swing_shadow PRIVATE swingoracle)
target_include_directories(swing_shadow PRIVATE ${PROJECT_SOURCE_DIR}/port/swing)
