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

# Oracle: the HitPause component's Apply 0x342a450 / Reapply 0x342a3a0 / Tick 0x342a220 / End 0x342a070 and the impact manager's pause words 0xaf64e0 / 0xaf6010
# (port/melee/hit_pause.cpp, docs/re/hit-pause.md) from Spider-Man2.exe vs the port (needs the game files).
difftest(hit_pause_oracle hit_pause_oracle.cpp)
target_link_libraries(hit_pause_oracle PRIVATE swingoracle)

# Replay: the HitPause words on the hit pause take (re/specs/enemyreact/hit_pause.spec): Apply and Tick against the component images, the event posts and Ends in order.
add_executable(hit_pause_replay hit_pause_replay.cpp)
target_link_libraries(hit_pause_replay PRIVATE msm2port tsrec)
add_test(NAME hit_pause_replay COMMAND hit_pause_replay ${TS_RECORDINGS_DIR} dev/hitpause-1)

# Oracle: the impact's vibration event 0xaf6f70 and camera shake 0xaf6870, and CombatCameraHitEffects' start 0x9d3570 / 0x9d36c0, update 0x9d4930 / 0x9d4060,
# reset 0x9d3210, end 0x9d3fe0 and lens 0x9d3df0 (port/melee/hit_effects.cpp, docs/re/hit-effects.md) from Spider-Man2.exe vs the port (needs the game files).
difftest(hit_effects_oracle hit_effects_oracle.cpp)
target_link_libraries(hit_effects_oracle PRIVATE swingoracle)
difftest(just_frame_oracle just_frame_oracle.cpp)
target_link_libraries(just_frame_oracle PRIVATE swingoracle)
