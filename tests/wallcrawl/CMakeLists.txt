# Wall crawl (port/wallcrawl).

# Recorded check of the move batch 0x13ee5e0 on the test set (engine answers from the wallcrawl.spec hooks).
difftest(wallcrawl_move_replay move_replay.cpp)

# Recorded check of the Corner (shared OnEnter 0x13dd150, batch A 0x13dd4f0) from the wallcrawl.spec Corner hooks.
difftest(wallcrawl_corner_replay corner_replay.cpp)

# Oracle: the original HeroStateWallCrawlMoveLocal move batch 0x13ee5e0 (motion 0x13eb1f0 with its steer helpers,
# vf28, vf29, the frame message) vs port/wallcrawl on random states (needs the game files).
add_executable(wallcrawl_move_oracle move_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_move_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_move_oracle COMMAND wallcrawl_move_oracle)

# Oracle: the original wall crawl entry (air entry 0x112bed0, TransitionWallCrawlEnter 0x1122ad0, history check
# 0x1138ab0) vs port/wallcrawl/entry.cpp on random states (needs the game files).
add_executable(wallcrawl_entry_oracle entry_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_entry_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_entry_oracle COMMAND wallcrawl_entry_oracle)

# Oracle: the original WallCrawlTracker frame 0xf5cff0 and reset 0xf5cf40 vs port/wallcrawl/tracker.cpp on random
# tracker states and stick runs (needs the game files).
add_executable(wallcrawl_tracker_oracle tracker_oracle.cpp)
target_link_libraries(wallcrawl_tracker_oracle PRIVATE msm2port tsrec swingoracle)
add_test(NAME wallcrawl_tracker_oracle COMMAND wallcrawl_tracker_oracle 200000)

# Oracle: the original wall crawl HTM transitions (Idle 0x1123360, Move 0x1123510, ToJump 0x1125ff0, ToFall
# 0x1126250, ToStand 0x11266f0, FromWallRun 0x1123280, Corner 0x1124820) vs port/wallcrawl/transitions.cpp on random
# states (needs the game files).
add_executable(wallcrawl_transitions_oracle transitions_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_transitions_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_transitions_oracle COMMAND wallcrawl_transitions_oracle)

# Oracle: the original HeroStateWallCrawlEnter (OnEnter 0x13e0cd0, motion 0x13e2380, OnExit 0x13e1110) and
# HeroStateWallCrawlEnterLocal (OnEnter, CheckTransitions, frames, OnExit) vs port/wallcrawl/enterstate.cpp on
# random step sequences (needs the game files).
add_executable(wallcrawl_enterstate_oracle enterstate_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_enterstate_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_enterstate_oracle COMMAND wallcrawl_enterstate_oracle)

# Oracle: the original MoveProcessorGroundWallCrawl surface probes (0x152d710, IssueProbes 0x152db90, collect
# 0x152e1b0, cylinder normal 0x152e590) vs port/wallcrawl/surface.cpp (needs the game files).
add_executable(wallcrawl_surface_oracle surface_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_surface_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_surface_oracle COMMAND wallcrawl_surface_oracle)

# Oracle: the original HeroStateWallCrawlToJump (OnEnter 0x1400760, motion 0x1401800, refresh 0x1400c70, vf16,
# OnExit 0x1400a10) and HeroStateWallCrawlToJumpLocal (OnEnter, CheckTransitions, OnExit) vs
# port/wallcrawl/tojump.cpp on random step sequences (needs the game files).
add_executable(wallcrawl_tojump_oracle tojump_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_tojump_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_tojump_oracle COMMAND wallcrawl_tojump_oracle)

# Oracle: the original HeroStateWallCrawlToFall (OnEnter 0x13fe370, motion 0x13ff8c0, refresh 0x13fe890, vf16,
# OnExit 0x13fe630) and HeroStateWallCrawlToFallLocal (OnEnter, CheckTransitions, OnExit) vs
# port/wallcrawl/tofall.cpp on random step sequences (needs the game files).
add_executable(wallcrawl_tofall_oracle tofall_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_tofall_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_tofall_oracle COMMAND wallcrawl_tofall_oracle)

# Oracle: the original HeroStateWallCrawlToStand (OnEnter 0x1402360, motion 0x1402ff0, refresh 0x14027c0, vf16,
# vf20, OnExit 0x14025c0) and HeroStateWallCrawlToStandLocal (OnEnter, CheckTransitions, OnExit) vs
# port/wallcrawl/tostand.cpp on random step sequences (needs the game files).
add_executable(wallcrawl_tostand_oracle tostand_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_tostand_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_tostand_oracle COMMAND wallcrawl_tostand_oracle)

# Oracle: the original HeroStateWallCrawlMove shared state (activation 0x13e8cd0 with the base's 0x13da0d0,
# OnEnter 0x13e8d60 with the base's 0x13da200, message vf15 0x13e8ff0 with clips 0x13e9d90 and rate/lean
# 0x13e9760, batch 0x13e92b0, OnExit 0x13e9110 with the base's 0x13da330 / 0x13da720) vs port/wallcrawl/shared.cpp
# on random step sequences (needs the game files).
add_executable(wallcrawl_shared_oracle shared_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_shared_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_shared_oracle COMMAND wallcrawl_shared_oracle)
add_test(NAME wallcrawl_shared_idle_oracle COMMAND wallcrawl_shared_oracle 200000 1 idle)

# Oracle: the original HeroStateWallRunToWallCrawl (OnEnter 0x1405d50, batches 0x1406550 / 0x1406610, done
# 0x14068a0, OnExit 0x1406220) and HeroStateWallRunToWallCrawlLocal (OnEnter, CheckTransitions) vs
# port/wallcrawl/fromwallrun.cpp on random step sequences (needs the game files).
add_executable(wallcrawl_fromwallrun_oracle fromwallrun_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_fromwallrun_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_fromwallrun_oracle COMMAND wallcrawl_fromwallrun_oracle)

# Oracle: the original HeroStateWallCrawlCorner (OnEnter 0x13dd150, OnExit 0x13dd320, batches 0x13dd4f0 / 0x13dd710,
# done 0x13dd820) and HeroStateWallCrawlCornerLocal (OnEnter, CheckTransitions, batch A with the speed curve
# 0x13e9420, OnExit) vs port/wallcrawl/corner.cpp on random step sequences (needs the game files).
add_executable(wallcrawl_corner_oracle corner_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_corner_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_corner_oracle COMMAND wallcrawl_corner_oracle)

# Oracle: the original Corner camera callback 0x13e0010 -> 0x13e0020 vs port/wallcrawl/corner_camera.cpp on random
# drivers and shared states (needs the game files).
add_executable(wallcrawl_corner_camera_oracle corner_camera_oracle.cpp)
target_link_libraries(wallcrawl_corner_camera_oracle PRIVATE msm2port tsrec swingoracle)
add_test(NAME wallcrawl_corner_camera_oracle COMMAND wallcrawl_corner_camera_oracle 200000)

# Oracle: the original HeroStateWallCrawlToWallRun (OnEnter 0x140b630, OnExit 0x140bbf0, batches 0x140bde0 /
# 0x140be80) and HeroStateWallCrawlToWallRunLocal (OnEnter, CheckTransitions, OnExit, batches) vs
# port/wallcrawl/towallrun.cpp on random states (needs the game files).
difftest(wallcrawl_towallrun_oracle towallrun_oracle.cpp)
target_link_libraries(wallcrawl_towallrun_oracle PRIVATE swingoracle)

# Oracle: the original WallCrawlCustomIKTargets (constructor 0x101fde0, vf0 0x101f410, probes 0x1020ce0, fit
# 0x1020230, batch 0x101fd00, vf10 0x101f650, vf11 0x101fc80, 0x10201a0 / 0x10201b0 / 0x1020210) vs
# port/wallcrawl/ik_targets.cpp on random components (needs the game files).
add_executable(wallcrawl_ik_oracle ik_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_ik_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_ik_oracle COMMAND wallcrawl_ik_oracle)

# GTA host wall crawl (gta/plugin/src/msm2host/wallcrawl.cpp) on Linux over a box world, with the snapshot
# data/gta/tuning/wallcrawl.twc5 (gta/plugin/tools/wallcrawl_tuning.py), the hero graph and the hero mover snapshot.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(wallcrawl_host wallcrawl_host.cpp ${TS_HOST}/aim.cpp ${TS_HOST}/aimmanager.cpp ${TS_HOST}/wallcrawl.cpp ${TS_HOST}/wallcorner.cpp ${TS_HOST}/wallprobe.cpp ${TS_HOST}/tminput.cpp
               ${TS_HOST}/swing_anim_graph.cpp ${TS_HOST}/mover.cpp ${TS_HOST}/surface.cpp ${TS_HOST}/camera.cpp
               ${TS_HOST}/camera_world.cpp ${TS_HOST}/camera_shake.cpp)
target_link_libraries(wallcrawl_host PRIVATE msm2port tsrec tse_physics)
target_include_directories(wallcrawl_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/port ${PROJECT_SOURCE_DIR}/volumes/runtime
                                                  ${PROJECT_SOURCE_DIR}/tests/camera)
add_test(NAME wallcrawl_host COMMAND wallcrawl_host ${PROJECT_SOURCE_DIR}/data/gta/tuning/wallcrawl.twc5
                                     ${PROJECT_SOURCE_DIR}/data/gta/tuning/buttons.tbc ${PROJECT_SOURCE_DIR}/data/anim/graph
                                     ${PROJECT_SOURCE_DIR}/data/gta/tuning/hero_mover.tmv
                                     ${PROJECT_SOURCE_DIR}/data/gta/tuning/camera.tct5
                                     ${PROJECT_SOURCE_DIR}/data/gta/tuning/camerashake.tcs)

# port/wallcrawl/surfaceprobe.cpp against the exe's WallCrawlSurfaceProbe update 0xf5bdf0 (needs the game files).
add_executable(wallcrawl_surfaceprobe_oracle surfaceprobe_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_surfaceprobe_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_surfaceprobe_oracle COMMAND wallcrawl_surfaceprobe_oracle)

# Oracle: the original wall grasp (TransitionWallGrasp 0x112c300, Jump vf33 0x12ea880, HTM vf161 0x1122a00, the
# HeroStateWallGrasp batch 0x1340c30, HeroStateWallGraspLocal CheckTransitions 0x13411d0) vs port/wallcrawl/grasp.cpp
# on random states (needs the game files).
add_executable(wallcrawl_grasp_oracle grasp_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_grasp_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_grasp_oracle COMMAND wallcrawl_grasp_oracle)

# Oracle: the original HeroStateWallCrawlPerch (OnEnter 0x13ef880, setup 0x13f04c0, batches 0x13efd50 / 0x13efe30,
# HeroPreUpdateEvent 0x13f0f30, done 0x13f0030, OnExit 0x13efbc0), HeroStateWallCrawlPerchLocal (OnEnter 0x13f19f0,
# CheckTransitions 0x13f2080, batches 0x13f27d0 / 0x13f28c0, camera callback 0x13f2bd0, OnExit 0x13f2670), the HTM
# perch slots +0x570 0x11257f0 / +0x590 0x1125d20 and WallCrawlPerchClearanceChecker 0x13f1700 vs port/wallcrawl/perch.cpp
# on random step sequences (needs the game files).
add_executable(wallcrawl_perch_oracle perch_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(wallcrawl_perch_oracle PRIVATE msm2port)
add_test(NAME wallcrawl_perch_oracle COMMAND wallcrawl_perch_oracle 100000)
