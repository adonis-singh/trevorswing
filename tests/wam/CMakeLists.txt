# WAM combat graph (port/wam, docs/re/wam.md).
# Tool for gta/plugin/tools/wam_graph.py (not a test): default images of reflected config types from the exe.
add_executable(wam_type_defaults type_defaults.cpp)
target_link_libraries(wam_type_defaults PRIVATE swingoracle)

# Replay of the graph runtime (port/wam) on recorded graph runs 0xfca810 of the WAM picker (sessions.txt; spec
# data/scratch/claude-wam/take/wam5.spec): handler sequence, candidates, inserts.
add_executable(wam_graph_replay graph_replay.cpp)
target_link_libraries(wam_graph_replay PRIVATE msm2port tsrec)
add_test(NAME wam_graph_replay COMMAND wam_graph_replay ${TS_RECORDINGS_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/sessions.txt
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam)

# Oracle: the ported node handlers and binds (port/wam/nodes.cpp) against Spider-Man2.exe on Peter's graph and random
# well-formed graphs built from its nodes (needs the game files).
add_executable(wam_nodes_oracle nodes_oracle.cpp)
target_include_directories(wam_nodes_oracle PRIVATE ${PROJECT_SOURCE_DIR}/port/wam)
target_link_libraries(wam_nodes_oracle PRIVATE swingoracle)
add_test(NAME wam_nodes_oracle COMMAND wam_nodes_oracle ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
         ${CMAKE_SOURCE_DIR}/data/re/reflect.tsv)
# Oracle tests of the attack picker (port/wam/picker.cpp, moves.cpp) against Spider-Man2.exe: random states, scripted
# engine answers, the original's engine calls stubbed into the same script.
add_executable(wam_picker_oracle picker_oracle.cpp)
target_link_libraries(wam_picker_oracle PRIVATE msm2port tsrec swingoracle)
foreach(mode update small qsort candidates variety result timing pick query next start)
  add_test(NAME wam_picker_oracle_${mode} COMMAND wam_picker_oracle ${mode} 20000 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam)
endforeach()

# Oracle test of the WAMCollisionFinder's BehindTarget pass (port/wam/collision_finder.cpp) against Spider-Man2.exe.
add_executable(wam_collision_finder_oracle collision_finder_oracle.cpp)
target_link_libraries(wam_collision_finder_oracle PRIVATE msm2port swingoracle)
add_test(NAME wam_collision_finder_oracle COMMAND wam_collision_finder_oracle 1000000)
# Replay of its read 0xfbed60 on the takes of re/specs/enemyreact/melee_into_collision.spec.
add_executable(wam_collision_finder_replay collision_finder_replay.cpp)
target_link_libraries(wam_collision_finder_replay PRIVATE msm2port tsrec)
add_test(NAME wam_collision_finder_replay COMMAND wam_collision_finder_replay ${TS_RECORDINGS_DIR})

# Replay of the attack picker (update 0xfcb280, query 0xfc7740, start 0xfca200) on dev sessions recorded with
# data/scratch/claude-wam-picker/take/wampick1.spec (picker_sessions.txt).
add_executable(wam_picker_replay picker_replay.cpp)
target_link_libraries(wam_picker_replay PRIVATE msm2port tsrec)
add_test(NAME wam_picker_replay COMMAND wam_picker_replay ${TS_RECORDINGS_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/picker_sessions.txt
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam)
