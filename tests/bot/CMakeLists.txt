# Bot reactions (port/bot, docs/re/enemy-react.md).
# Replay of the bot react graph (port/bot/react_graph.cpp) on the hunter's recorded DamageIncoming / DamageImpact runs
# (sessions.txt; spec data/scratch/claude-enemyreact/take/react4.spec): handler sequence, candidates, the world calls.
add_executable(bot_react_replay react_replay.cpp)
target_link_libraries(bot_react_replay PRIVATE msm2port tsrec)
add_test(NAME bot_react_replay COMMAND bot_react_replay ${TS_RECORDINGS_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/sessions.txt
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
# Oracle test of a hit that kills (0x69dae0, 0x4bc180's launch): the original code from Spider-Man2.exe beside the port.
difftest(bot_death_oracle death_oracle.cpp)
target_link_libraries(bot_death_oracle PRIVATE swingoracle)
# Oracle test of the synced reaction's start 0x4ba8e0 (msm2::bot::SyncedStart).
difftest(bot_start_oracle start_oracle.cpp)
target_link_libraries(bot_start_oracle PRIVATE swingoracle)
# Replay of the synced start, the death animation's start and the generic death's dead test on the takes of re/specs/enemyreact/kill.spec (dev/kill-2 has a kill).
add_executable(bot_start_replay start_replay.cpp)
target_link_libraries(bot_start_replay PRIVATE msm2port tsrec)
foreach(take kill-1 kill-2)
  add_test(NAME bot_start_replay_${take} COMMAND bot_start_replay ${TS_RECORDINGS_DIR}/dev/${take} ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam
           ${CMAKE_SOURCE_DIR}/data/anim/graph/hunter_classes.tsv)
endforeach()
# Oracle test of the death animation's start 0x4b4fa0 (msm2::bot::DeathAnim) and the hit direction tag 0x32cf830 (msm2::bot::HitDirection).
difftest(bot_deathanim_oracle deathanim_oracle.cpp)
target_link_libraries(bot_deathanim_oracle PRIVATE swingoracle)
# Oracle test of BotStateDeathAnimGame and BotStateDeathAnimLocal (port/bot/death_state.cpp): the params, OnEnter, vf28, Update, the local state's gate.
difftest(bot_deathstate_oracle deathstate_oracle.cpp)
target_link_libraries(bot_deathstate_oracle PRIVATE swingoracle)
# Oracle test of the fly back's executor 0x4b30c0 (msm2::bot::FlyBack), BotStateFlung's params 0x832d70 and the continue test 0x4b1b70.
difftest(bot_flyback_oracle flyback_oracle.cpp)
target_link_libraries(bot_flyback_oracle PRIVATE swingoracle)
# Oracle test of the generic hit reacts 0x4b1060, 0x4b5c70, 0x4b55e0 and the params constructors 0x843850, 0x847d70 (port/bot/generic_react.cpp).
difftest(bot_genericreact_oracle genericreact_oracle.cpp)
target_link_libraries(bot_genericreact_oracle PRIVATE swingoracle)
# Replay of the ground generic hit react's params on the take that has a 0x4b5c70 call (dev/enemyreact-3, frame 5260).
add_executable(bot_genericreact_replay genericreact_replay.cpp)
target_link_libraries(bot_genericreact_replay PRIVATE msm2port tsrec)
add_test(NAME bot_genericreact_replay_enemyreact-3 COMMAND bot_genericreact_replay ${TS_RECORDINGS_DIR}/dev/enemyreact-3)
# Oracle test of BotStateKnockUp (port/bot/knock_up.cpp): OnEnter 0x8484f0, vf28 0x847f00, the phase 0x84a6b0, the motion 0x849a60, the rate 0x8494b0, Update 0x8497e0.
difftest(bot_knockup_oracle knockup_oracle.cpp)
target_link_libraries(bot_knockup_oracle PRIVATE swingoracle)
# Oracle test of BotStateKnockUpCommunicator's setters 0x848f50, 0x848f20, 0x848ef0 (port/bot/knock_up_comm.cpp).
difftest(bot_knockupcomm_oracle knockupcomm_oracle.cpp)
target_link_libraries(bot_knockupcomm_oracle PRIVATE swingoracle)
# Oracle test of BotReactKnockUpNodeDef's executor 0x4b89b0 (msm2::bot::KnockUpNode).
difftest(bot_knockupnode_oracle knockupnode_oracle.cpp)
target_link_libraries(bot_knockupnode_oracle PRIVATE swingoracle)
# Oracle test of BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0 (msm2::bot::WallFlopNode).
difftest(bot_wallflopnode_oracle wallflopnode_oracle.cpp)
target_link_libraries(bot_wallflopnode_oracle PRIVATE swingoracle)
# Oracle test of BotStateWallFlop's params constructor 0x891ec0 and OnEnter 0x892850 (port/bot/wall_flop.cpp).
difftest(bot_wallflop_oracle wallflop_oracle.cpp)
target_link_libraries(bot_wallflop_oracle PRIVATE swingoracle)
# Replay of BotStateKnockUp's OnEnter and Update on the takes that hold re_knockup / ru_knockup (fight.spec; knockup_env.spec for knockupenv-2).
add_executable(bot_knockup_replay knockup_replay.cpp)
target_link_libraries(bot_knockup_replay PRIVATE msm2port tsrec)
foreach(take enemyreact-2 enemyreact-5 enemyreact-7 knockupenv-2)
  add_test(NAME bot_knockup_replay_${take} COMMAND bot_knockup_replay ${TS_RECORDINGS_DIR}/dev/${take})
endforeach()
# Oracle test of BotStateHitReactGame (port/bot/hit_react.cpp): OnEnter 0x843cf0, vf28 0x843fe0, the markers 0x32e9220, vf31 0x843960, Update 0x3300690, vf12 0x8441b0, vf7 0x843c20.
difftest(bot_hitreact_oracle hitreact_oracle.cpp)
target_link_libraries(bot_hitreact_oracle PRIVATE swingoracle)
# Replay of BotStateHitReactGame's OnEnter and Update on the takes that hold re_hitreactgame / ru_hitreactgame (fight.spec).
add_executable(bot_hitreact_replay hitreact_replay.cpp)
target_link_libraries(bot_hitreact_replay PRIVATE msm2port tsrec)
foreach(take enemyreact-2 enemyreact-3 enemyreact-5 enemyreact-6 enemyreact-7 enemyreact-8)
  add_test(NAME bot_hitreact_replay_${take} COMMAND bot_hitreact_replay ${TS_RECORDINGS_DIR}/dev/${take})
endforeach()
# Replay of BotStateWallFlop's OnEnter on the takes that hold re_wallflop (fight.spec).
add_executable(bot_wallflop_replay wallflop_replay.cpp)
target_link_libraries(bot_wallflop_replay PRIVATE msm2port tsrec)
foreach(take enemyreact-2 enemyreact-3 enemyreact-5 enemyreact-6 enemyreact-7 enemyreact-8)
  add_test(NAME bot_wallflop_replay_${take} COMMAND bot_wallflop_replay ${TS_RECORDINGS_DIR}/dev/${take})
endforeach()
