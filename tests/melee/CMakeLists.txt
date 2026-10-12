# The melee manager's move start, the hit and the hit packet (port/melee, docs/re/melee-start.md).
# Oracle: the originals from Spider-Man2.exe on random states vs the port (needs the game files).
difftest(melee_oracle melee_oracle.cpp)
target_link_libraries(melee_oracle PRIVATE swingoracle)

# Oracle: the HeroStateMeleeAir processor OnEnter 0x1242f30 and its callback 0x1244140 (port/state/melee_air_enter.cpp).
difftest(melee_air_enter_oracle air_enter_oracle.cpp)
target_link_libraries(melee_air_enter_oracle PRIVATE swingoracle)

# Replay: the hero's AnimImpactEventManager words (port/melee/anim_impact.cpp) on the anim_impact.spec takes.
add_executable(anim_impact_replay anim_impact_replay.cpp)
target_link_libraries(anim_impact_replay PRIVATE msm2port tsrec)
add_test(NAME anim_impact_replay COMMAND anim_impact_replay ${TS_RECORDINGS_DIR} dev/animimpact-1 dev/animimpact-3 dev/animimpact-4)

# Oracle: the AnimImpactEventManager fire 0xaf8cb0 (no-target hit, impact hits, gate 0xaf9be0, damage request 0xaf55e0, 0xaf7280) from Spider-Man2.exe vs the port (needs the game files).
difftest(anim_impact_oracle anim_impact_oracle.cpp)
target_link_libraries(anim_impact_oracle PRIVATE swingoracle)

# Replay: the fire 0xaf8cb0 and its hits 0xaf9be0 / 0xaf55e0 / 0xaf61f0 on the finisher take (re/specs/enemyreact/finisher_impact.spec).
add_executable(finisher_impact_replay finisher_impact_replay.cpp)
target_link_libraries(finisher_impact_replay PRIVATE msm2port tsrec)
add_test(NAME finisher_impact_replay COMMAND finisher_impact_replay ${TS_RECORDINGS_DIR} dev/finisher-5)

# The HitPause component's words (port/melee/hit_pause.cpp) on a fake actor: frames per duration, real-time clock, Apply's max rule, deferred states.
add_executable(hit_pause_test hit_pause_test.cpp)
target_link_libraries(hit_pause_test PRIVATE msm2port)
add_test(NAME hit_pause_test COMMAND hit_pause_test)
