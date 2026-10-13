difftest(camera_swingcam camera_swingcam.cpp)
difftest(camera_mover camera_mover.cpp)
difftest(camera_stick camera_stick.cpp)
difftest(camera_turn camera_turn.cpp)
difftest(camera_integrate camera_integrate.cpp)
difftest(camera_cfg camera_cfg.cpp)
difftest(camera_mods camera_mods.cpp)
difftest(camera_follower camera_follower.cpp)
difftest(camera_tfacing camera_tfacing.cpp)
difftest(camera_position camera_position.cpp)
difftest(camera_step camera_step.cpp)
difftest(camera_frame camera_frame.cpp)
difftest(camera_ctrl camera_ctrl.cpp)
difftest(camera_chain camera_chain.cpp)
difftest(camera_target camera_target.cpp)
difftest(camera_collquery camera_collquery.cpp)
difftest(camera_modesel camera_modesel.cpp)
difftest(camera_effects camera_effects.cpp)
difftest(camera_override camera_override.cpp)
# HeroCameraManager target update 0x1064220 and setter 0x1061090 (port/camera/hero_target.cpp) against the originals.
add_executable(camera_target_oracle camera_target_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(camera_target_oracle PRIVATE msm2port)
add_test(NAME camera_target_oracle COMMAND camera_target_oracle)
# Camera modes 6 / 7 queries 0xf71740 (port/camera/mode6.cpp) against the original on random cases.
add_executable(camera_mode6_oracle camera_mode6_oracle.cpp)
target_link_libraries(camera_mode6_oracle PRIVATE msm2port swingoracle)
add_test(NAME camera_mode6_oracle COMMAND camera_mode6_oracle)
# Camera system blend node update 0x2987f60 (port/camera/blend.cpp) against the original on random blend nodes.
add_executable(camera_blend_oracle camera_blend_oracle.cpp)
target_link_libraries(camera_blend_oracle PRIVATE msm2port swingoracle)
add_test(NAME camera_blend_oracle COMMAND camera_blend_oracle)
# Follow camera activation vf12 0x999960 -> 0x3344360 (port/camera/activate.cpp) against the original on random cases.
add_executable(camera_activate_oracle camera_activate_oracle.cpp)
target_link_libraries(camera_activate_oracle PRIVATE msm2port swingoracle)
add_test(NAME camera_activate_oracle COMMAND camera_activate_oracle)
# ZipTo point driver camera vf20 0x13a9650 / vf21 0x13a7290 and processor vf+0xa8 0x139b110 (port/camera/launch_camera.cpp)
# against the originals on random cases.
add_executable(launch_camera_oracle launch_camera_oracle.cpp)
target_link_libraries(launch_camera_oracle PRIVATE msm2port swingoracle)
add_test(NAME launch_camera_oracle COMMAND launch_camera_oracle)
# Camera mode 0xb module 0xf798d0 (the web strike camera, port/camera/controller.cpp ModeB_Update) against the original.
add_executable(camera_modeb_oracle camera_modeb_oracle.cpp)
target_link_libraries(camera_modeb_oracle PRIVATE msm2port swingoracle)
add_test(NAME camera_modeb_oracle COMMAND camera_modeb_oracle)

# Oracles of the anim camera mover's functions (port/camera/anim_mover.cpp): the original code beside the port on random mover images.
add_executable(anim_mover_lookdir_oracle anim_mover_lookdir_oracle.cpp)
target_link_libraries(anim_mover_lookdir_oracle PRIVATE msm2port swingoracle)
add_test(NAME anim_mover_lookdir_oracle COMMAND anim_mover_lookdir_oracle)

add_executable(anim_mover_pose_oracle anim_mover_pose_oracle.cpp)
target_link_libraries(anim_mover_pose_oracle PRIVATE msm2port swingoracle)
add_test(NAME anim_mover_pose_oracle COMMAND anim_mover_pose_oracle)

add_executable(anim_mover_vf13_oracle anim_mover_vf13_oracle.cpp)
target_link_libraries(anim_mover_vf13_oracle PRIVATE msm2port swingoracle)
add_test(NAME anim_mover_vf13_oracle COMMAND anim_mover_vf13_oracle)

# Replay of the ported mover functions on dev/finisher-feel-3 (the camera hooks of re/specs/enemyreact/finisher_feel.spec).
add_executable(anim_mover_replay anim_mover_replay.cpp)
target_link_libraries(anim_mover_replay PRIVATE msm2port tsrec)

add_executable(anim_mover_update_oracle anim_mover_update_oracle.cpp)
target_link_libraries(anim_mover_update_oracle PRIVATE msm2port swingoracle)
add_test(NAME anim_mover_update_oracle COMMAND anim_mover_update_oracle)
# Oracle: Camera2::CombatCameraMover (port/camera/combat_camera.cpp, docs/re/combat-camera.md): the distance step, the framing push, the solve, vf13's
# three steps, the frame points and the zoom-to-fit rules' frame 0x998350 from Spider-Man2.exe vs the port (needs the game files).
difftest(combat_camera_oracle combat_camera_oracle.cpp)
target_link_libraries(combat_camera_oracle PRIVATE swingoracle)
# Oracle: the zoom-to-fit rules' conditions and actions (0x996760 / 0x995bf0, 0x993500) of Camera2::CombatCameraMover from Spider-Man2.exe vs the port.
difftest(combat_camera_rules_oracle combat_camera_rules_oracle.cpp)
target_link_libraries(combat_camera_rules_oracle PRIVATE swingoracle)

# Oracle: Camera2::CombatCameraContextBlender's update and its steps (port/camera/combat_context_blender.cpp, docs/re/combat-camera.md) from Spider-Man2.exe vs
# the port (needs the game files).
difftest(combat_context_blender_oracle combat_context_blender_oracle.cpp)
target_link_libraries(combat_context_blender_oracle PRIVATE swingoracle)

# Oracle: the hero camera manager's selection 0x1065590 between the follow camera and the combat camera and its batch update 0x105ba80
# (port/camera/combat_selection.cpp, docs/re/combat-camera.md section 7) from Spider-Man2.exe vs the port (needs the game files).
difftest(combat_selection_oracle combat_selection_oracle.cpp)
target_link_libraries(combat_selection_oracle PRIVATE swingoracle)
# Oracle: the combat mover's source list filler 0x9972e0 / 0x992490 (FillSources, AddSource) against the exe's on actors built by the test.
difftest(combat_camera_sources_oracle combat_camera_sources_oracle.cpp)
target_link_libraries(combat_camera_sources_oracle PRIVATE swingoracle)
# The combat mover's start: its constructor 0x991a30, init 0x98f8c0, enter 0x990180 and frame start 0x9906a0 (port/camera/combat_enter.cpp,
# docs/re/combat-camera.md section 7d) from Spider-Man2.exe vs the port (needs the game files).
difftest(combat_enter_oracle combat_enter_oracle.cpp)
target_link_libraries(combat_enter_oracle PRIVATE swingoracle)
# Oracle: the combat mover's main target's place 0x9952d0 (TargetPlace) with the exe's landing predictor real, against the port's on actors built by the test.
difftest(combat_camera_target_oracle combat_camera_target_oracle.cpp)
target_link_libraries(combat_camera_target_oracle PRIVATE swingoracle)
# Oracle: the combat mover's frame batch 0x9914d0 with LookCameraMover's 0x3344100 (FrameBatch) against the exe's on movers built by the test.
difftest(combat_camera_frame_oracle combat_camera_frame_oracle.cpp)
target_link_libraries(combat_camera_frame_oracle PRIVATE swingoracle)
# Oracle: the hero camera manager's requests for the combat camera 0x105eb60 and the follow camera 0x105f0e0 (port/camera/combat_request.cpp,
# docs/log/claude-camhost.md round five) from Spider-Man2.exe vs the port (needs the game files).
difftest(combat_request_oracle combat_request_oracle.cpp)
target_link_libraries(combat_request_oracle PRIVATE swingoracle)
