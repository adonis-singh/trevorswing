# Bot reactions (port/bot, docs/re/enemy-react.md).
# Replay of the bot react graph (port/bot/react_graph.cpp) on the hunter's recorded DamageIncoming / DamageImpact runs
# (sessions.txt; spec data/scratch/claude-enemyreact/take/react4.spec): handler sequence, candidates, the world calls.
add_executable(bot_react_replay react_replay.cpp)
target_link_libraries(bot_react_replay PRIVATE msm2port tsrec)
add_test(NAME bot_react_replay COMMAND bot_react_replay ${TS_RECORDINGS_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/sessions.txt
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
