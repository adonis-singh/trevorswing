target_sources(msm2port PRIVATE release.cpp swing_exit.cpp swing_start.cpp swing_jump.cpp swing_update.cpp swing_enter.cpp)
target_sources(msm2port PRIVATE air_exit.cpp jump_exit.cpp)
target_sources(msm2port PRIVATE swing_init_vel.cpp swing_onexit.cpp swing_proc.cpp)
target_sources(msm2port PRIVATE fall_enter.cpp)
target_sources(msm2port PRIVATE jump_camera.cpp)
target_sources(msm2port PRIVATE fall_update.cpp fall_frame.cpp)
target_sources(msm2port PRIVATE air_motion.cpp air_crest.cpp traversal_dodge.cpp transition_jump.cpp air_dodge.cpp jump_dodge.cpp dodge_batch.cpp jump_dismount.cpp ledge_vault.cpp pivot_dismount.cpp direction_tag.cpp scaled_ledge.cpp ledge_grab.cpp mount.cpp roll.cpp)
target_sources(msm2port PRIVATE fall_proc.cpp fall_proc_enter.cpp)
target_sources(msm2port PRIVATE swing_autorelease.cpp swing_release_anim.cpp swing_momentum.cpp)
target_sources(msm2port PRIVATE tm_input.cpp)
target_sources(msm2port PRIVATE air_onexit.cpp)
target_sources(msm2port PRIVATE tm_update.cpp)
target_sources(msm2port PRIVATE wall_attach_jump.cpp perch_jump.cpp ground_jump.cpp jump_down.cpp)
target_sources(msm2port PRIVATE sprint_mount.cpp vault_dismount.cpp run.cpp run_proc.cpp)
target_sources(msm2port PRIVATE beam.cpp beam_finder.cpp beam_move.cpp beam_move_proc.cpp)
target_sources(msm2port PRIVATE landing.cpp jump_land.cpp jump_land_idle.cpp anim_motion.cpp idle.cpp idle_driver.cpp run_request.cpp
                               transition_window.cpp idle_charge_jump.cpp jump_dodge_land.cpp ground_motion.cpp dodge_config.cpp dodge_manager.cpp
                               aim_mode_idle.cpp melee_land.cpp transition_window_air.cpp dodge_to_wall.cpp dodge_to_wall_state.cpp wam_picker.cpp melee_air.cpp
                               melee_transition.cpp melee_air_check.cpp swim.cpp threat.cpp spider_sense.cpp
                               web_line_fire_tm.cpp web_line_fire.cpp web_line_fire_local.cpp traversal_strike.cpp traversal_strike_tm.cpp)
target_sources(msm2port PRIVATE hit_react_transition.cpp hit_react_state.cpp react_recover.cpp hit_react_health.cpp air_hit_react.cpp wall_flop.cpp)
target_sources(msm2port PRIVATE melee_air_enter.cpp melee_synced.cpp combat_tracker.cpp rate_scale.cpp)
target_sources(msm2port PRIVATE weapon_fire_tm.cpp)
target_sources(msm2port PRIVATE air_fire.cpp)
