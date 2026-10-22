# Host-side checks for the GTA plugin's msm2host traversal (swing-host).

# Survey: what MSM2's engine answers inside the air motion vf41 on the test set (not a pass/fail test).
add_executable(air_survey air_survey.cpp)
target_link_libraries(air_survey PRIVATE msm2port tsrec)

set(MSM2HOST ${CMAKE_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(padscript_host padscript_host.cpp ${MSM2HOST}/padscript.cpp ${MSM2HOST}/padfile.cpp)
target_include_directories(padscript_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(padscript_host PRIVATE msm2port)
add_test(NAME padscript_host COMMAND padscript_host ${CMAKE_SOURCE_DIR}/harness/pads/testset/peter_ground.pad)
add_executable(threat_look_host threat_look_host.cpp)
target_include_directories(threat_look_host PRIVATE ${MSM2HOST})
add_test(NAME threat_look_host COMMAND threat_look_host)
add_test(NAME spidersense_fx_check COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/spidersense_fx_check.py)
add_test(NAME webshot_origin_check COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/webshot_origin_check.py)
if(NOT CMAKE_CROSSCOMPILING)
  # The hosted hero's stairs smoothing (stairs.cpp) over synthetic ground, with a mover model that eases onto the ground.
  add_executable(stairs_host stairs_host.cpp)
  target_include_directories(stairs_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(stairs_host PRIVATE tse_traversal)
  add_test(NAME stairs_host COMMAND stairs_host)
  # The host's map queries on a staircase: the tread boxes, or GTA's stair slopes over them with World::stairs (the hero's mover).
  add_executable(stairs_probe_host stairs_probe_host.cpp)
  target_link_libraries(stairs_probe_host PRIVATE tse_traversal tsrec)
  add_test(NAME stairs_probe_host COMMAND stairs_probe_host ${CMAKE_SOURCE_DIR}/data/engine/cache_host_world
                                                            ${CMAKE_SOURCE_DIR}/data/gta/volumes/gta_swing_volumes_world.tsvol)
  # The bot host without a game: the wall stick and a thrown synced guest (enemy_host.cpp).
  add_executable(enemy_host enemy_host.cpp ${MSM2HOST}/enemy.cpp)
  target_include_directories(enemy_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(enemy_host PRIVATE tse_traversal)
  add_test(NAME enemy_host COMMAND enemy_host ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                   ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The hosted melee move's real manager (melee_manager.cpp) over the bot host: the hero's motion and the ped's placement are the manager's.
  add_executable(melee_manager_host melee_manager_host.cpp ${MSM2HOST}/enemy.cpp)
  target_include_directories(melee_manager_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(melee_manager_host PRIVATE tse_traversal)
  add_test(NAME melee_manager_host COMMAND melee_manager_host ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv)
  # The sounds of a melee hit per frame from the impact (the hero clip's SoundEvents, the victim's Conduits at the impact, the victim's reaction clip's
  # SoundEvents) against MSM2's takes (hit_audio_host.cpp; docs/log/claude-audio-combat.md). Needs the install.
  add_executable(hit_audio_host hit_audio_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(hit_audio_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(hit_audio_host PRIVATE tse_traversal)
  add_test(NAME hit_audio_host COMMAND hit_audio_host ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The Web Whip's state pair (webwhip.cpp) over a fake World with the hero's real graph and the skill's config, against the whips of dev/whip-2 .. whip-4, and the web
  # throw of a vehicle and of an unarmed ped (webwhip_host.cpp).
  add_executable(webwhip_host webwhip_host.cpp)
  target_include_directories(webwhip_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(webwhip_host PRIVATE tse_traversal tsrec)
  add_test(NAME webwhip_host COMMAND webwhip_host ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2)
  # The web throw's input paths (Y + RB on an unarmed ped, Y on a vehicle) and its web lines through the whole traversal over a floor world (webthrow_host.cpp).
  add_executable(webthrow_host webthrow_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(webthrow_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(webthrow_host PRIVATE tse_traversal)
  add_test(NAME webthrow_host COMMAND webthrow_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The web throw's vehicle pick (vehiclepick.h): a car's and an aircraft's reach and cone, which of two wins.
  add_executable(vehiclepick_host vehiclepick_host.cpp)
  target_include_directories(vehiclepick_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include)
  add_test(NAME vehiclepick_host COMMAND vehiclepick_host)
  # The grab camera of a far or high vehicle's web throw (grabcam.h): the framing, the springs, the wall, the blend in and the hand back.
  add_executable(grabcam_host grabcam_host.cpp)
  target_include_directories(grabcam_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include)
  target_link_libraries(grabcam_host PRIVATE msm2port)
  add_test(NAME grabcam_host COMMAND grabcam_host)
  # The ground stealth takedown (X toward an unaware ped from behind): the graph's pick, the move's start and its run on the melee manager and the bot host.
  add_executable(takedown_press_host takedown_press_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(takedown_press_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(takedown_press_host PRIVATE tse_traversal msm2port tsrec)
  add_test(NAME takedown_press_host COMMAND takedown_press_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                            ${CMAKE_SOURCE_DIR}/data/anim/graph ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # Every synced melee move the picker can start against a ped: the ped must play its side (synced_guest_host.cpp).
  add_executable(synced_guest_host synced_guest_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(synced_guest_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(synced_guest_host PRIVATE tse_traversal msm2port tsrec)
  add_test(NAME synced_guest_host COMMAND synced_guest_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                            ${CMAKE_SOURCE_DIR}/data/anim/graph ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The clip a hosted melee move plays by its target's range and side (HostMeleeSynced's attack tags with the target), against MSM2's takes.
  add_executable(melee_range_host melee_range_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(melee_range_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(melee_range_host PRIVATE tse_traversal msm2port tsrec)
  add_test(NAME melee_range_host COMMAND melee_range_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                            ${CMAKE_SOURCE_DIR}/data/anim/graph ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The hero's ranged target (rangedtarget.cpp: MSM2's pipeline over a fake world) against hand-derived picks and the nearest-ped stand-in it replaced.
  add_executable(ranged_target_host ranged_target_host.cpp)
  target_include_directories(ranged_target_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(ranged_target_host PRIVATE tse_traversal msm2port)
  add_test(NAME ranged_target_host COMMAND ranged_target_host $ENV{HOME}/Games/MSM2)
  # The Y web strike through the whole traversal over a fake world with peds and the real bot host: tapped, held (the yank's kick throw and the whip), no target.
  add_executable(webstrike_host webstrike_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(webstrike_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(webstrike_host PRIVATE tse_traversal)
  add_test(NAME webstrike_host COMMAND webstrike_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                       ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # Where the web grab's lines end (on the ped, not on the floor beside it): the same rig with the web drawer's assets, so the ropes cast their end sweeps.
  add_executable(weblineend_host weblineend_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(weblineend_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(weblineend_host PRIVATE tse_traversal)
  add_test(NAME weblineend_host COMMAND weblineend_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                        ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # X in the air through the whole traversal on the same rig: the air combo's heading and clip, the air-to-ground attack's and the swing kick's attack tags with a target.
  add_executable(airmelee_host airmelee_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(airmelee_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(airmelee_host PRIVATE tse_traversal)
  add_test(NAME airmelee_host COMMAND airmelee_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                      ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The combo window's end and the dodge's time scale start (clip events of the graph data) through the whole traversal: the late second press, a perfect dodge's slow motion.
  add_executable(combat_events_host combat_events_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(combat_events_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(combat_events_host PRIVATE tse_traversal tsrec)
  add_test(NAME combat_events_host COMMAND combat_events_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The spider sense warning and the bullet dodge's sounds (the hero's Conduits' answers to the managers' events) through the whole traversal over the web shooter's rig
  # (threat_audio_host.cpp; docs/log/claude-audio-combat.md round eight).
  add_executable(threat_audio_host threat_audio_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(threat_audio_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(threat_audio_host PRIVATE tse_traversal)
  add_test(NAME threat_audio_host COMMAND threat_audio_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The RB web shooter through the whole traversal on the same rig (ped_world.h): the gadget pick, the web status, the wall stick, the one-hit rule for webs.
  add_executable(webshooter_host webshooter_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp ${MSM2HOST}/webshot.cpp)
  target_include_directories(webshooter_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(webshooter_host PRIVATE tse_traversal)
  add_test(NAME webshooter_host COMMAND webshooter_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                        ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # Every event the web moves, the takedown, the sense and the dodge post resolves to playable media (wwise_resolve.h; docs/log/claude-audio-combat.md round nine).
  add_executable(wwise_resolve_host wwise_resolve_host.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(wwise_resolve_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include)
  target_link_libraries(wwise_resolve_host PRIVATE tse_traversal)
  add_test(NAME wwise_resolve_host COMMAND wwise_resolve_host $ENV{HOME}/Games/MSM2)
  # The fire animation of the RB web shooter on the hero graph (HeroWeaponStateFiring's requests, the layers 3 / 4, the hand's motion).
  add_executable(webfire_anim_host webfire_anim_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(webfire_anim_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(webfire_anim_host PRIVATE tse_traversal)
  add_test(NAME webfire_anim_host COMMAND webfire_anim_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # X in the air with a ped in reach through the whole traversal on the same rig: what the air melee does into a target.
  add_executable(air_melee_ped_host air_melee_ped_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(air_melee_ped_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(air_melee_ped_host PRIVATE tse_traversal)
  add_test(NAME air_melee_ped_host COMMAND air_melee_ped_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # HeroStateJumpToAirTarget: the launcher, A up to the launched ped, X up there.
  add_executable(jump_to_air_host jump_to_air_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(jump_to_air_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(jump_to_air_host PRIVATE tse_traversal)
  add_test(NAME jump_to_air_host COMMAND jump_to_air_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                         ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The attack picker's target (the combo keeps its enemy, the stick redirects it) and its buffered press (dropped while the aim trigger is held) on the same rig.
  add_executable(lockon_host lockon_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(lockon_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(lockon_host PRIVATE tse_traversal)
  add_test(NAME lockon_host COMMAND lockon_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                    ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  # The WAMCollisionFinder on the host: a ped in front of a wall makes the picker ask for HeroStateMeleeIntoCollision (not hosted yet: the finder is off in the plugin).
  add_executable(into_collision_host into_collision_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(into_collision_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(into_collision_host PRIVATE tse_traversal)
  add_test(NAME into_collision_host COMMAND into_collision_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
  add_executable(camera_seed_oracle camera_seed_oracle.cpp ../math/pe.cpp)
  target_include_directories(camera_seed_oracle PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(camera_seed_oracle PRIVATE tse_traversal swingoracle)
  add_test(NAME camera_seed_oracle COMMAND camera_seed_oracle ${CMAKE_SOURCE_DIR}/data/gta-re/GTA5_Enhanced.dump.exe
                                           ${CMAKE_SOURCE_DIR}/data/gta/tuning/camera.tct5)
endif()
add_executable(air_host air_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/air.cpp ${MSM2HOST}/dodge.cpp ${MSM2HOST}/threat_host.cpp ${MSM2HOST}/swing_anim_graph.cpp ${MSM2HOST}/answers.cpp ${MSM2HOST}/surface.cpp ${MSM2HOST}/fallproc.cpp ${MSM2HOST}/predict.cpp ${MSM2HOST}/perks.cpp ${MSM2HOST}/airtrick.cpp ${MSM2HOST}/tminput.cpp ${MSM2HOST}/overledge.cpp ${MSM2HOST}/camera.cpp ${MSM2HOST}/swing_anim_standin.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/melee_manager.cpp ${MSM2HOST}/syncanim_host.cpp)
target_include_directories(air_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(air_host PRIVATE msm2port tsrec)
add_test(NAME air_host COMMAND air_host ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tsair20)

add_executable(airdive_host airdive_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/air.cpp ${MSM2HOST}/dodge.cpp ${MSM2HOST}/threat_host.cpp ${MSM2HOST}/swing_anim_graph.cpp ${MSM2HOST}/answers.cpp ${MSM2HOST}/surface.cpp ${MSM2HOST}/fallproc.cpp ${MSM2HOST}/predict.cpp ${MSM2HOST}/perks.cpp ${MSM2HOST}/airtrick.cpp ${MSM2HOST}/tminput.cpp ${MSM2HOST}/overledge.cpp ${MSM2HOST}/camera.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/melee_manager.cpp ${MSM2HOST}/syncanim_host.cpp)
target_include_directories(airdive_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(airdive_host PRIVATE msm2port tsrec)
add_test(NAME airdive_host COMMAND airdive_host ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tsair20)

add_executable(overledge_host overledge_host.cpp ${MSM2HOST}/overledge.cpp ${MSM2HOST}/camera.cpp)
target_include_directories(overledge_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(overledge_host PRIVATE msm2port tsrec)
add_test(NAME overledge_host COMMAND overledge_host ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${CMAKE_SOURCE_DIR}/data/gta/tuning/overledge.tsol)

add_executable(airtrick_host airtrick_host.cpp ${MSM2HOST}/airtrick.cpp)
target_include_directories(airtrick_host PRIVATE ${MSM2HOST})
target_link_libraries(airtrick_host PRIVATE msm2port tsrec)
add_test(NAME airtrick_host COMMAND airtrick_host ${TS_RECORDINGS_DIR} ${TS_TESTSET} ${CMAKE_SOURCE_DIR}/data/gta/tuning/air_tricks.tstrick)

add_executable(surface_host surface_host.cpp ${MSM2HOST}/surface.cpp ${MSM2HOST}/mover.cpp)
target_include_directories(surface_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(surface_host PRIVATE msm2port)
add_test(NAME surface_host COMMAND surface_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv)

add_executable(mover_host mover_host.cpp ${MSM2HOST}/mover.cpp ${MSM2HOST}/surface.cpp)
target_include_directories(mover_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(mover_host PRIVATE msm2port tsrec)
add_test(NAME mover_host COMMAND mover_host ${TS_RECORDINGS_DIR} ${TS_TESTSET})

# GTA host perching (gta/plugin/src/msm2host/beam.cpp) over the LS LedgePaths with the snapshot data/gta/tuning/beam.tsbm3
# (gta/plugin/tools/beam_tuning.py) and the hero graph.
add_executable(beam_host beam_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/beam.cpp ${MSM2HOST}/camera_shake.cpp ${MSM2HOST}/swing_anim_graph.cpp
                         ${MSM2HOST}/tminput.cpp ${MSM2HOST}/mover.cpp ${MSM2HOST}/surface.cpp)
target_include_directories(beam_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(beam_host PRIVATE msm2port tsrec)
add_test(NAME beam_host COMMAND beam_host ${CMAKE_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp
                                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/beam.tsbm3
                                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc ${CMAKE_SOURCE_DIR}/data/anim/graph
                                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/camerashake.tcs
                                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv)

# GTA host running (gta/plugin/src/msm2host/run.cpp) on a flat floor with data/gta/tuning/run.tsrn
# (gta/plugin/tools/run_tuning.py).
add_executable(run_host run_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/run.cpp ${MSM2HOST}/mover.cpp ${MSM2HOST}/surface.cpp
                        ${MSM2HOST}/swing_anim_graph.cpp ${MSM2HOST}/tminput.cpp ${MSM2HOST}/perks.cpp)
target_include_directories(run_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(run_host PRIVATE msm2port tsrec)
add_test(NAME run_host COMMAND run_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/run.tsrn
                                        ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                                        ${CMAKE_SOURCE_DIR}/data/anim/graph
                                        ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv)

# HeroStateMeleeLand / MeleeLandIdle (HostRun / HostGround) requested after Idle, back to Idle.
add_executable(melee_land_host melee_land_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/ground.cpp ${MSM2HOST}/run.cpp
                               ${MSM2HOST}/mover.cpp ${MSM2HOST}/surface.cpp ${MSM2HOST}/swing_anim_graph.cpp
                               ${MSM2HOST}/tminput.cpp ${MSM2HOST}/perks.cpp)
target_include_directories(melee_land_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(melee_land_host PRIVATE msm2port tsrec)
add_test(NAME melee_land_host COMMAND melee_land_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/run.tsrn
                                                      ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                                                      ${CMAKE_SOURCE_DIR}/data/anim/graph
                                                      ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv)

# GTA host ground states (gta/plugin/src/msm2host/ground.cpp: Idle and Run) on run_host's floor and data
# (data/gta/tuning/run.tsrn).
add_executable(ground_host ground_host.cpp ${MSM2HOST}/aim.cpp ${MSM2HOST}/aimmanager.cpp ${MSM2HOST}/ground.cpp ${MSM2HOST}/run.cpp
                           ${MSM2HOST}/mover.cpp ${MSM2HOST}/surface.cpp ${MSM2HOST}/swing_anim_graph.cpp
                           ${MSM2HOST}/tminput.cpp ${MSM2HOST}/perks.cpp)
target_include_directories(ground_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(ground_host PRIVATE msm2port tsrec)
if(NOT CMAKE_CROSSCOMPILING)
  target_compile_definitions(ground_host PRIVATE TS_GROUND_TRAVERSAL)
  target_link_libraries(ground_host PRIVATE tse_traversal)
  add_test(NAME ground_host COMMAND ground_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/run.tsrn
                                               ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                                               ${CMAKE_SOURCE_DIR}/data/anim/graph
                                               ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv
                                               ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst)
  add_executable(dodge_binding dodge_binding.cpp)
  target_link_libraries(dodge_binding PRIVATE tse_traversal tsrec swingoracle)
  add_test(NAME dodge_binding COMMAND dodge_binding ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tsair20
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc
                            ${CMAKE_SOURCE_DIR}/data/recordings/dev/peter_retained_graph_1004)
  # The host's map queries stop at GTA's see-through windows (a swing's path into a storefront, web_wings_perch).
  add_executable(map_probe_host map_probe_host.cpp)
  target_link_libraries(map_probe_host PRIVATE tse_traversal tsrec)
  add_test(NAME map_probe_host COMMAND map_probe_host ${CMAKE_SOURCE_DIR}/data/engine/cache
                                                      ${CMAKE_SOURCE_DIR}/data/engine/ipl_active.txt)
  # The aim mode (HostAimManager, HeroStateAimModeIdle) from a JumpLandIdle landing into the slingshot or back to Idle.
  add_executable(aim_host aim_host.cpp)
  target_link_libraries(aim_host PRIVATE tse_traversal tsrec)
  add_test(NAME aim_host COMMAND aim_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # The GTA clip adapter on tag-keyed (kDirection, kAirTrickDirection) and variant clip groups: the graph's resolved clip.
  add_executable(cliptags_host cliptags_host.cpp)
  target_link_libraries(cliptags_host PRIVATE tse_traversal tsrec)
  add_test(NAME cliptags_host COMMAND cliptags_host ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # The wall run's root-motion phase: the clip's FinalizeMotionEvent and the graph's frame motion on the host against MSM2's answers in the test set.
  add_executable(wallrun_root_host wallrun_root_host.cpp)
  target_link_libraries(wallrun_root_host PRIVATE tse_traversal tsrec)
  add_test(NAME wallrun_root_host COMMAND wallrun_root_host ${CMAKE_SOURCE_DIR}/data/recordings ${CMAKE_SOURCE_DIR}/tests/testset.txt ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # The GTA clip player's priorities against the graph's layer blend (crossfade and cut).
  add_executable(animdriver_host animdriver_host.cpp)
  target_link_libraries(animdriver_host PRIVATE tse_traversal tsrec)
  add_test(NAME animdriver_host COMMAND animdriver_host ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # The swing kick's CheckTransitions (HostKickCheck) on a floor, in the air and against a wall.
  add_executable(kick_host kick_host.cpp)
  target_link_libraries(kick_host PRIVATE tse_traversal tsrec)
  add_test(NAME kick_host COMMAND kick_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # HeroStateAirFire (the RB web shot in the air) through the whole traversal, against dev/airfire-1.
  add_executable(airfire_host airfire_host.cpp)
  target_link_libraries(airfire_host PRIVATE tse_traversal tsrec)
  add_test(NAME airfire_host COMMAND airfire_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph
                                    ${CMAKE_SOURCE_DIR}/data/recordings/dev/airfire-1)
  # The dodges (HostDodge): B in the air, into a wall, and A / B in HeroStateDodgeToWall.
  add_executable(dodge_host dodge_host.cpp)
  target_link_libraries(dodge_host PRIVATE tse_traversal tsrec)
  add_test(NAME dodge_host COMMAND dodge_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # Perched takeoffs and the perch's hand pose (Seed::perch on an LS point perch) through the whole traversal over a box world.
  add_executable(perch_takeoff_host perch_takeoff_host.cpp)
  target_link_libraries(perch_takeoff_host PRIVATE tse_traversal tsrec)
  add_test(NAME perch_takeoff_host COMMAND perch_takeoff_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst
                                  ${CMAKE_SOURCE_DIR}/data/anim/graph
                                  ${CMAKE_SOURCE_DIR}/data/gta/ledgepaths/gta_ledgepaths.tslp)
  # The wall crawl perch's jumps (TM +0x2d8 / +0x2e0, jump type 0x19) through the whole traversal over a box world.
  add_executable(crawl_perch_host crawl_perch_host.cpp)
  target_link_libraries(crawl_perch_host PRIVATE tse_traversal tsrec)
  add_test(NAME crawl_perch_host COMMAND crawl_perch_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst
                                ${CMAKE_SOURCE_DIR}/data/anim/graph)
  # Phase 1 ground exits (wall run, perch, mount, vault, wings, slingshot) into the hosted ground states and the
  # hand-back from Idle / Run, through the whole traversal over a box world.
  # Its fixture links the tuning next to the box world's ledge paths (tests/host/gen_groundexit_world.py).
  add_executable(groundexit_host groundexit_host.cpp)
  target_link_libraries(groundexit_host PRIVATE tse_traversal tsrec)
  execute_process(COMMAND git -C ${PROJECT_SOURCE_DIR} rev-parse --path-format=absolute --git-common-dir
                  OUTPUT_VARIABLE GROUNDEXIT_COMMON_GIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  get_filename_component(GROUNDEXIT_REPOSITORY "${GROUNDEXIT_COMMON_GIT}" DIRECTORY)
  find_program(GROUNDEXIT_FIXTURE_PYTHON NAMES python python3
               HINTS ${PROJECT_SOURCE_DIR}/volumes/.venv/bin ${GROUNDEXIT_REPOSITORY}/volumes/.venv/bin REQUIRED)
  add_test(NAME groundexit_world COMMAND ${GROUNDEXIT_FIXTURE_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/gen_groundexit_world.py
           ${CMAKE_CURRENT_BINARY_DIR}/groundexit ${CMAKE_SOURCE_DIR}/data/gta/tuning)
  set_tests_properties(groundexit_world PROPERTIES FIXTURES_SETUP groundexit)
  add_test(NAME groundexit_host COMMAND groundexit_host ${CMAKE_CURRENT_BINARY_DIR}/groundexit/tuning/high_swings.tst
                               ${CMAKE_SOURCE_DIR}/data/anim/graph)
  set_tests_properties(groundexit_host PROPERTIES FIXTURES_REQUIRED groundexit)
  # The hero on a staircase (tread boxes and GTA's stair slope over them) through the whole traversal, on the same fixture.
  add_executable(stairs_climb_host stairs_climb_host.cpp)
  target_link_libraries(stairs_climb_host PRIVATE tse_traversal tsrec)
  add_test(NAME stairs_climb_host COMMAND stairs_climb_host ${CMAKE_CURRENT_BINARY_DIR}/groundexit/tuning/high_swings.tst
                                 ${CMAKE_SOURCE_DIR}/data/anim/graph)
  set_tests_properties(stairs_climb_host PROPERTIES FIXTURES_REQUIRED groundexit)
endif()

# GTA host web lines (gta/plugin/src/msm2host/webropes.cpp) on the host's HeroSwingConfig and
# data/gta/tuning/webline.tswl2 (gta/plugin/tools/webline_tuning.py).
add_executable(webropes_host webropes_host.cpp ${MSM2HOST}/webropes.cpp)
target_include_directories(webropes_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(webropes_host PRIVATE msm2port)
add_test(NAME webropes_host COMMAND webropes_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst
                                                  ${CMAKE_SOURCE_DIR}/data/gta/tuning/webline.tswl2)

# GTA host web drawing (gta/plugin/src/msm2host/webmesh.cpp): the lines built each frame are the rope manager's live
# ropes, ends and widths (swing, zip, two zips, the slingshot's two strands), with the knot list from the MSM2 install.
add_executable(webshell_material_host webshell_material_host.cpp)
target_link_libraries(webshell_material_host PRIVATE msm2port)
add_test(NAME webshell_material_host COMMAND webshell_material_host $ENV{HOME}/Games/MSM2)
add_executable(handback_host handback_host.cpp)
target_include_directories(handback_host PRIVATE ${MSM2HOST})
add_test(NAME handback_host COMMAND handback_host)
add_executable(webdraw_host webdraw_host.cpp ${MSM2HOST}/webmesh.cpp ${MSM2HOST}/webropes.cpp ${MSM2HOST}/cineweb.cpp ${MSM2HOST}/webblanket.cpp)
target_include_directories(webdraw_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(webdraw_host PRIVATE msm2port)
add_test(NAME webdraw_host COMMAND webdraw_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst
                                                ${CMAKE_SOURCE_DIR}/data/gta/tuning/webline.tswl2 $ENV{HOME}/Games/MSM2)

# The answers tse_game --answers logged against an MSM2 recording of the same pad (a tool, not a test).
add_executable(answer_diff answer_diff.cpp ${MSM2HOST}/answers.cpp)
target_include_directories(answer_diff PRIVATE ${MSM2HOST})
target_link_libraries(answer_diff PRIVATE msm2port tsrec)
add_executable(answer_words_test answer_words_test.cpp)
add_test(NAME answer_words COMMAND answer_words_test)

# The active finisher (Y+B) on the host without a game: the button cache's chord, the graph's CanDoFinisherOnTarget, the ped's tracker,
# the focus bars (gta/plugin/src/msm2host/finisher_host.cpp, wam.cpp). Needs the MSM2 install for the config values.
add_executable(finisher_press_host finisher_press_host.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/tminput.cpp)
target_include_directories(finisher_press_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(finisher_press_host PRIVATE msm2port tsrec)
add_test(NAME finisher_press_host COMMAND finisher_press_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc)

# The hit pause (HostWam's hero pause and the ped's share) against the frames dev/hitpause-1 holds the hero's anim for (docs/re/hit-pause.md).
add_executable(hit_pause_host hit_pause_host.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/tminput.cpp)
target_include_directories(hit_pause_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(hit_pause_host PRIVATE msm2port tsrec)
add_test(NAME hit_pause_host COMMAND hit_pause_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                          ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc)

# The victim's Conduit sounds of a melee impact (ImpactConduitEvent, gta/plugin/src/msm2host/conduit.cpp): plain hits, the named attack types' special impact
# sounds, a killing hit, against the install's enemy Conduits (docs/re/hit-effects.md section 7). Needs the MSM2 install.
add_executable(impact_sound_host impact_sound_host.cpp ${MSM2HOST}/conduit.cpp)
target_include_directories(impact_sound_host PRIVATE ${MSM2HOST})
target_link_libraries(impact_sound_host PRIVATE msm2port)
add_test(NAME impact_sound_host COMMAND impact_sound_host $ENV{HOME}/Games/MSM2)

# The Conduits' answers to a finisher's messages (Finisher_Start / _Stop, the time scale's takedown sound, HAP_UI_FinisherAvailibility, CHR_ENM_IsFinisherTarget_On / _Off;
# docs/log/claude-finsound.md). Needs the MSM2 install.
add_executable(finisher_sound_host finisher_sound_host.cpp ${MSM2HOST}/conduit.cpp)
target_include_directories(finisher_sound_host PRIVATE ${MSM2HOST})
target_link_libraries(finisher_sound_host PRIVATE msm2port)
add_test(NAME finisher_sound_host COMMAND finisher_sound_host $ENV{HOME}/Games/MSM2)

# Replay of CombatCameraHitEffects (port/melee/hit_effects.cpp) on the take dev/hitfx-1: the start, the sample, the update and the camera's turn from each call's
# component image, compared byte for byte (docs/re/hit-effects.md section 10). Needs the install and the take.
add_executable(hit_effects_replay hit_effects_replay.cpp)
target_include_directories(hit_effects_replay PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(hit_effects_replay PRIVATE msm2port tsrec)
add_test(NAME hit_effects_replay COMMAND hit_effects_replay ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2)

# Replay of Camera2::CombatCameraMover (port/camera/combat_camera.cpp): the distance step inside every solve of dev/hitfx-3 .. dev/hitfx-7 (the mover's first 0x800 bytes), the solve
# whole with its framing push and collision arguments on dev/camera-1 .. 7 (the mover's 0x1130 bytes), vf13's three steps with their inputs read on dev/camera-7, byte for byte
# (docs/re/combat-camera.md). Needs the install and the takes.
add_executable(combat_camera_replay combat_camera_replay.cpp)
target_include_directories(combat_camera_replay PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(combat_camera_replay PRIVATE msm2port tsrec)
add_test(NAME combat_camera_replay COMMAND combat_camera_replay ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2 dev/hitfx-3 dev/hitfx-4 dev/hitfx-5 dev/hitfx-6 dev/hitfx-7 dev/camera-1 dev/camera-2 dev/camera-3 dev/camera-4 dev/camera-5 dev/camera-6 dev/camera-7 dev/camera-8 dev/camera-9)

# Replay of Camera2::CombatCameraContextBlender's update whole (port/camera/combat_context_blender.cpp) on dev/camera-2, 4 and 6, the takes with the blender's whole image
# before and after every update, with the install's config; the put and the lookup on their own (docs/re/combat-camera.md). Needs the install and the takes.
add_executable(combat_context_blender_replay combat_context_blender_replay.cpp)
target_include_directories(combat_context_blender_replay PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(combat_context_blender_replay PRIVATE msm2port tsrec)
add_test(NAME combat_context_blender_replay COMMAND combat_context_blender_replay ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2 dev/camera-2 dev/camera-4 dev/camera-6)

# A melee hit's camera and vibration words (gta/plugin/src/msm2host/hit_effects.h, HostWam's hit-effect ops): the install's CameraHitEffectsConfig, a finisher's lens
# kick and vibration level over the press rig, and the wall combo's lens of dev/hitpause-1 against the take (docs/re/hit-effects.md). Needs the install and the take.
add_executable(hit_effects_host hit_effects_host.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/tminput.cpp)
target_include_directories(hit_effects_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(hit_effects_host PRIVATE msm2port tsrec)
add_test(NAME hit_effects_host COMMAND hit_effects_host ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                             ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc)

# Hero::Attitude's replay on the takes dev/hitfx-2, dev/hitfx-3 and dev/hitfx-6 (att_phase_b; the last has a fight's end and the 5 s): each frame's words from the
# frame before's. Needs the takes.
add_executable(attitude_replay attitude_replay.cpp)
target_include_directories(attitude_replay PRIVATE ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(attitude_replay PRIVATE msm2port tsrec)
add_test(NAME attitude_replay COMMAND attitude_replay ${TS_RECORDINGS_DIR})

# Hero::HeroJustFrameTracker's replay on the take dev/hitfx-2 (docs/re/just-frame.md): every start and update against the tracker's images, the ticks against
# the sweetener's posts, the calls' order in the frame. Needs the take.
add_executable(just_frame_replay just_frame_replay.cpp)
target_include_directories(just_frame_replay PRIVATE ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(just_frame_replay PRIVATE msm2port tsrec)
add_test(NAME just_frame_replay COMMAND just_frame_replay ${TS_RECORDINGS_DIR} ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin)

# MSM2's timed impact (Hero::HeroJustFrameTracker in HostWam, msm2/just_frame.h) over the press rig: a press inside the window around a move's impact, and
# presses outside it. Needs the MSM2 install.
add_executable(just_frame_host just_frame_host.cpp ${MSM2HOST}/wam.cpp ${MSM2HOST}/finisher_host.cpp ${MSM2HOST}/tminput.cpp)
target_include_directories(just_frame_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(just_frame_host PRIVATE msm2port tsrec)
add_test(NAME just_frame_host COMMAND just_frame_host $ENV{HOME}/Games/MSM2 ${CMAKE_SOURCE_DIR}/data/gta/tuning/wam_peter.twam
                            ${CMAKE_SOURCE_DIR}/data/gta/tuning/hero_meleeconfig.bin ${CMAKE_SOURCE_DIR}/data/gta/tuning/buttons.tbc)

# The slow motion of the clips' own TimeScale events (gta/plugin/src/msm2host/finisher_feel.h): the class's checks, the install's events and five moves of
# dev/finisher-feel-1..3 against the takes' global scale (docs/re/finisher-feel.md section 16). Needs the MSM2 install and the takes (data/recordings).
add_executable(finisher_feel_host finisher_feel_host.cpp)
target_include_directories(finisher_feel_host PRIVATE ${MSM2HOST})
target_link_libraries(finisher_feel_host PRIVATE msm2port tsrec)
add_test(NAME finisher_feel_host COMMAND finisher_feel_host ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2)

# The web lines of a hosted melee move (melee_weblines.cpp): the hero clip's StartWebLineEvent / StopWebLineEvent and cine web spawns from the install, over fake ropes.
add_executable(melee_weblines_host melee_weblines_host.cpp ${MSM2HOST}/melee_weblines.cpp ${MSM2HOST}/cineweb.cpp ${MSM2HOST}/webblanket.cpp)
target_include_directories(melee_weblines_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(melee_weblines_host PRIVATE msm2port tsrec)
add_test(NAME melee_weblines_host COMMAND melee_weblines_host $ENV{HOME}/Games/MSM2)

# The finisher's anim camera (gta/plugin/src/msm2host/anim_camera.h) against dev/finisher-feel-2's per-frame camera actor transform (docs/re/finisher-feel.md section 9).
# The clip table comes from gta/plugin/tools/finisher_camera_tuning.py (FINISHER_CAMERAS_TSV).
add_executable(finisher_camera_host finisher_camera_host.cpp)
target_include_directories(finisher_camera_host PRIVATE ${MSM2HOST})
target_link_libraries(finisher_camera_host PRIVATE msm2port tsrec)
add_test(NAME finisher_camera_host COMMAND finisher_camera_host ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2)


# Replay of the hero camera manager's selection 0x1065590 (port/camera/combat_selection.cpp, docs/re/combat-camera.md section 7) on every cm_select call of
# dev/camera-5 (the take in which the combat camera is switched off for good) and of the fight takes. Needs the install and the takes.
add_executable(combat_selection_replay combat_selection_replay.cpp)
target_include_directories(combat_selection_replay PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/tests/common ${CMAKE_SOURCE_DIR}/volumes/runtime)
target_link_libraries(combat_selection_replay PRIVATE msm2port tsrec)
add_test(NAME combat_selection_replay COMMAND combat_selection_replay ${TS_RECORDINGS_DIR} $ENV{HOME}/Games/MSM2 dev/camera-5 dev/camera-2 dev/camera-3 dev/camera-4 dev/camera-6 dev/camera-7 dev/camera-8 dev/hitfx-6)
# The combat mover's start (port/camera/combat_enter.cpp, docs/re/combat-camera.md section 7d) against the takes' ccm_enter images: the built mover, the
# words the enter leaves, the frame matrix, the write set. Needs the takes.
add_executable(combat_enter_replay combat_enter_replay.cpp)
target_include_directories(combat_enter_replay PRIVATE ${CMAKE_SOURCE_DIR}/tests/common)
target_link_libraries(combat_enter_replay PRIVATE msm2port tsrec)
add_test(NAME combat_enter_replay COMMAND combat_enter_replay ${TS_RECORDINGS_DIR} dev/camera-5 dev/camera-2 dev/camera-3 dev/camera-4 dev/camera-6 dev/camera-7 dev/camera-8 dev/camera-9 dev/selection-1)
# MSM2's combat camera hosted (gta/plugin/src/msm2host/combat_camera_host.h) through the whole traversal over a floor with two peds: the request and
# its 2.0 s blend, the camera's steps against the follow camera's own in the same script, the fighters inside the frustum, the 4 s it is kept after
# the last enemy and the 0.75 s back (needs the game files).
if(NOT CMAKE_CROSSCOMPILING)
  add_executable(combat_camera_host combat_camera_host.cpp ${MSM2HOST}/enemy.cpp ${MSM2HOST}/conduit.cpp)
  target_include_directories(combat_camera_host PRIVATE ${MSM2HOST} ${CMAKE_SOURCE_DIR}/port/include ${CMAKE_SOURCE_DIR}/engine/include ${CMAKE_SOURCE_DIR}/volumes/runtime)
  target_link_libraries(combat_camera_host PRIVATE tse_traversal)
  add_test(NAME combat_camera_host COMMAND combat_camera_host ${CMAKE_SOURCE_DIR}/data/gta/tuning/high_swings.tst ${CMAKE_SOURCE_DIR}/data/anim/graph $ENV{HOME}/Games/MSM2
           ${CMAKE_SOURCE_DIR}/data/gta/tuning/react_hunter.twam)
endif()
