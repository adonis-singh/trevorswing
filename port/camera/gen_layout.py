#!/usr/bin/env python3
"""Generates port/include/msm2/camera_layout.h: in-memory layouts of the camera state structs, with
padding for unknown bytes and a static_assert per field, so recorded dumps load directly.

  python3 port/camera/gen_layout.py
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "include/msm2/camera_layout.h"

# SwingCam module (FollowController +0x8f0 = HeroCameraManager +0xc98), 0x308 bytes. docs/re/swing-camera.md.
# (offset, type, name, comment). Types: f32 u8 u32 i32 u64 Vec3 Mat4 or 'u8[N]'.
SWINGCAM = (0x308, [
    (0x00, "u8[0xc]", "hdr", "vtable, owner"),
    (0x0c, "u32", "h_actor", "handle: actor whose matrix is copied to +0x4c"),
    (0x10, "u32", "h_cam", "handle: HeroCameraManager"),
    (0x14, "u32", "h_cfg", "handle: HeroConfigManager (GetSwingCameraConfig)"),
    (0x20, "u8", "sub", "sub-state: 0 standard, 1 airborne, 2 wingsuit (StateValue, setter 0x3676910)"),
    (0x21, "u8", "sub_prev", ""),
    (0x22, "u8", "sub_flags", "bit0 set on change; bits 1-3 select the clock"),
    (0x24, "f32", "sub_time", "clock at the last sub-state change"),
    (0x28, "u32", "sub_h", "StateValue clock handle (flags bit 3)"),
    (0x30, "u64", "block", "float[13] result block pointer"),
    (0x38, "u8", "swinging", "time in HeroStateSwingLocal > 0.2"),
    (0x39, "u8", "from_dive", "swing entered from a dive"),
    (0x3a, "u8", "swing_start", "rising edge of swinging"),
    (0x3b, "u8", "mode1", "swing mode (+0x698) == 1"),
    (0x3c, "u8", "mode3", "swing mode == 3"),
    (0x3d, "u8", "mode2", "swing mode == 2"),
    (0x3e, "u8", "dive", ""),
    (0x3f, "u8", "dive_prev", ""),
    (0x40, "u8", "dive_req", "external dive request"),
    (0x41, "u8", "air", "hero flags bit 2 (selects sub-state 1)"),
    (0x42, "u8", "wallrun_idle", "in HeroStateWallRunIdle"),
    (0x43, "u8", "jumping", "jump-derived / wall-run corner / short swing"),
    (0x44, "u8", "f44", ""),
    (0x45, "u8", "wingsuit", ""),
    (0x46, "u8", "ws_flag", "0x1442db0(wingsuit state)"),
    (0x47, "u8", "ws_boost", "wingsuit: pitch triple (-0.5, -30, 5) instead of Settle"),
    (0x48, "u8", "wingsuit_req", ""),
    (0x4c, "Mat4", "actor_mat", "matrix of h_actor"),
    (0x8c, "Mat4", "cam_mat", "camera matrix (HeroCameraManager vf16); +0xac forward, +0xbc position"),
    (0xcc, "f32", "active_time", ""),
    (0xd0, "f32", "swing_time", "signed: >0 swinging, <0 not"),
    (0xd4, "f32", "swing_state_time", "time in HeroStateSwingLocal"),
    (0xd8, "f32", "swing_angle", "clamp(swing_angle_raw, 0, 180)"),
    (0xdc, "f32", "swing_angle_raw", "0x1339460 out (degrees)"),
    (0xe0, "f32", "swing_e0", "0x1339460 out"),
    (0xe4, "Vec3", "swing_vel", "HeroStateSwingLocal +0x598"),
    (0xf0, "Vec3", "swing_dir", "HeroStateSwingLocal +0x5bc"),
    (0xfc, "Vec3", "vel", "hero velocity"),
    (0x108, "u32", "ovr_flags", "overrides: 1 Z target, 2 Z triple, 4 FOV boost, 8 FOV triple, 0x10 ..."),
    (0x10c, "u32", "h_vel", "handle: velocity object (vf16)"),
    (0x110, "u32", "h_hero", "handle: HeroCharacter"),
    (0x120, "u32", "h_120", ""),
    (0x124, "Vec3", "base", "base offset (x, y, z = follow distance)"),
    (0x130, "Vec3", "base_from", ""),
    (0x13c, "Vec3", "base_to", ""),
    (0x148, "f32", "base_w", ""),
    (0x14c, "f32", "base_w_vel", ""),
    (0x150, "f32", "base_gain", ""),
    (0x154, "f32", "base_damp", ""),
    (0x158, "f32", "base_speed", ""),
    (0x15c, "u8[0x73]", "air_state", "airborne sub-state (0xf785d0, 0xf78a50, 0xf77ad0)"),
    (0x1cf, "u8", "wallrun_cam", "wall-run camera request, cleared by BaseOffset"),
    (0x1d0, "f32", "fov_out", ""),
    (0x1d4, "f32", "fov", ""),
    (0x1d8, "f32", "fov_vel", ""),
    (0x1dc, "f32", "fov_boost_ovr", ""),
    (0x1e0, "f32", "fov_gain_ovr", ""),
    (0x1e4, "f32", "fov_damp_ovr", ""),
    (0x1e8, "f32", "fov_speed_ovr", ""),
    (0x1ec, "f32", "fov_dive_scale", "1e30 = off"),
    (0x1f0, "f32", "fov_dive_t0", ""),
    (0x1f4, "f32", "fov_dive_len", ""),
    (0x1f8, "f32", "fov_dive_time", ""),
    (0x1fc, "f32", "z", "Z offset (speed bonus)"),
    (0x200, "f32", "z_vel", ""),
    (0x204, "f32", "z_ovr", ""),
    (0x208, "f32", "z_gain_ovr", ""),
    (0x20c, "f32", "z_damp_ovr", ""),
    (0x210, "f32", "z_speed_ovr", ""),
    (0x214, "f32", "tweak", ""),
    (0x218, "f32", "tweak_z", ""),
    (0x21c, "f32", "tweak_fov", ""),
    (0x220, "Vec3", "vel_ovr", ""),
    (0x22c, "u8", "vel_ovr_on", ""),
    (0x230, "f32", "f230", ""),
    (0x234, "f32", "zo_delay", "Z override: delay before the triple override (flags 0x10)"),
    (0x238, "f32", "zo_gain", ""),
    (0x23c, "f32", "zo_damp", ""),
    (0x240, "f32", "zo_speed", ""),
    (0x244, "u8[0xc]", "f244", ""),
    (0x250, "f32", "zo_timer", ""),
    (0x254, "u8", "zo_state", "0 waiting, 1 triple applied"),
    (0x255, "u8[3]", "f255", ""),
    (0x258, "f32", "y_raw", ""),
    (0x25c, "f32", "y", "Y offset"),
    (0x260, "f32", "y_vel", ""),
    (0x264, "f32", "y_cos_start", "cos(swing angle) at swing start"),
    (0x268, "f32", "y_start", "y_raw at swing start"),
    (0x26c, "u8", "y_rising", "swing started moving up"),
    (0x26d, "u8", "y_first_half", "first half of the swing"),
    (0x270, "f32", "ws_ramp", "wingsuit deploy ramp 0..1"),
    (0x274, "f32", "ws_ramp_amp", ""),
    (0x278, "f32", "ws_pitch_time", "wingsuit time for the pitch triple blend"),
    (0x27c, "f32", "bump_t", ""),
    (0x280, "f32", "bump", "Z bump: -0.75 * ease(bump_t), 0 once bump_t reaches 1"),
    (0x284, "f32", "slip_w", "external camera blend weight (0xf73510)"),
    (0x288, "u8[0x14]", "f288", ""),
    (0x29c, "u32", "ws_29c", "wingsuit state +0x5e8"),
    (0x2a0, "f32", "resp0", "pitch response values sent through 0x1061260"),
    (0x2a4, "f32", "resp1", ""),
    (0x2a8, "f32", "resp2", ""),
    (0x2ac, "f32", "jump_hold_time", ""),
    (0x2b0, "f32", "jump_hold_y", ""),
    (0x2b4, "f32", "x", "X offset"),
    (0x2b8, "f32", "x_vel", ""),
    (0x2bc, "f32", "f2bc", ""),
    (0x2c0, "f32", "roll", "roll target"),
    (0x2c4, "f32", "roll_f2c4", ""),
    (0x2c8, "f32", "roll_gain", ""),
    (0x2cc, "f32", "roll_damp", ""),
    (0x2d0, "f32", "roll_speed", ""),
    (0x2d4, "f32", "dive_y", ""),
    (0x2d8, "f32", "dive_time", ""),
    (0x2dc, "f32", "dive_pitch", "dive pitch target; 1e30 = from DiveData.PitchTarget*"),
    (0x2e0, "f32", "f2e0", ""),
    (0x2e4, "f32", "pclamp_w", "pitch clamp 0xf739a0: 1 - volume weight"),
    (0x2e8, "f32", "pclamp_pitch", "pitch clamp 0xf739a0: clamped pitch"),
    (0x2ec, "f32", "wingsuit_time", ""),
    (0x2f0, "f32", "jump_time", ""),
    (0x2f4, "f32", "pitch", "degrees"),
    (0x2f8, "f32", "pitch_target", ""),
    (0x2fc, "f32", "pitch_vel", ""),
    (0x300, "u8", "was_active", ""),
    (0x301, "u8[7]", "tail", ""),
])

# FollowCameraMover (Camera2::LookCameraMover subclass, vtable 0x537ff18), 0x3d8 bytes: stick input fields.
FOLLOWMOVER = (0x3d8, [
    (0x00, "u64", "vt", "vtable"),
    (0x10, "u64", "cam", "camera component; [[+0x10]] is the camera matrix the offsets are rotated by"),
    (0x50, "u64", "src_cfg", "source stick config (FOV scaling 0x33611f0; null skips Recenter)"),
    (0x70, "CameraStickConfig", "stick_cfg", "copy of the stick config (mover+0x50), speeds scaled by 0x3343200"),
    (0x210, "Mat3", "basis", "reference frame: yaw turns about row 1, pitch about row 0 (0x33433e0)"),
    (0x24c, "Vec3", "recenter", "recenter request of 0x3347250 (zero = none)"),
    (0x25c, "u32", "basis_frame", "frame counter (global 0x14c10e708) of the last basis update (0x3347190)"),
    (0x260, "f32", "speed_scale", "stick speed scale (0x3343200)"),
    (0x268, "u32", "clock", "frame counter copy: global 0x14c10e708 when clock_b, else 0x14c10e6f4 (0x3345320)"),
    (0x270, "u8", "clock_b", ""),
    (0x274, "f32", "mod_vx", "turn speed requested by the FollowModifiers"),
    (0x278, "f32", "mod_vy", ""),
    (0x27c, "f32", "mod_w", "FollowModifier weight (vf 0xe8): 1 while a modifier drives the camera"),
    (0x280, "u8", "mod_keep", "keeps the turn speed when mod_w reaches 1 (cleared by 0x3345fc0)"),
    (0x281, "u8", "mods_blocked", "a modifier's vf 0x58 returned true"),
    (0x282, "u8", "gyro_on", "enables the gyro/mouse delta path in 0x3345fc0"),
    (0x284, "f32", "stick_x", "camera stick X (HeroCameraManager vf20 of the active camera)"),
    (0x288, "f32", "stick_y", "camera stick Y (negated action value)"),
    (0x298, "f32", "stick_mag", "sqrt(x*x + y*y), clamped to 1 unless global 0x14bb50cf8"),
    (0x29c, "f32", "stick_angle", "Atan2(x, y)"),
    (0x2a0, "u8", "sign_x", "last sign of stick_x beyond 0.03 (1 / 0xff)"),
    (0x2a1, "u8", "sign_y", ""),
    (0x2a4, "f32", "hold", "time the stick has been at full deflection"),
    (0x2a8, "f32[4]", "ring_angle", "ring of stick_angle"),
    (0x2b8, "f32[4]", "ring_mag", "ring of stick_mag"),
    (0x2c8, "i32", "ring_idx", ""),
    (0x2cc, "f32", "yaw", "camera yaw (rad) about +0x21c"),
    (0x2d0, "f32", "pitch", "camera pitch (rad) about +0x210"),
    (0x2d4, "f32", "turn_vx", "turn speed (rad/s) yaw"),
    (0x2d8, "f32", "turn_vy", "turn speed pitch"),
    (0x2dc, "f32", "pitch_min", ""),
    (0x2e0, "f32", "pitch_max", ""),
    (0x2e4, "f32", "yaw_min", ""),
    (0x2e8, "f32", "yaw_max", ""),
    (0x2ec, "f32", "mix_base", "floor of the stick mix factor (0x3345550)"),
    (0x2f8, "f32", "turn_acc", "current turn acceleration (deg/s^2)"),
    (0x2fc, "u8", "moved", "set once stick_mag > 0.1"),
    (0x2fd, "u8", "pos_snap", "snap argument of the position chain vf 0xb8"),
    (0x300, "Vec3", "pivot_off", "pivot offset in the camera object frame (vf 0xd8)"),
    (0x30c, "Vec3", "off_level", "local camera offset when the view is level with the basis (vf 0xc0)"),
    (0x318, "Vec3", "off_neg", "local offset blended in as dot(view z, basis y) goes to -1"),
    (0x324, "Vec3", "off_pos", "local offset blended in as dot(view z, basis y) goes to +1"),
    (0x330, "Vec3", "off_local", "pitch-blended local offset (+ extra distance, 0x99a0d0)"),
    (0x33c, "Vec3", "off_world", "off_local rotated by the camera matrix"),
    (0x348, "Vec3", "offset", "camera position relative to the pivot after collision (ctx pt)"),
    (0x354, "Vec3", "pivot", "vf 0xd8 result; camera position = pivot + offset (vf 0xd0)"),
    (0x360, "f32", "coll_scale", "collision length scale, also shrunk when the offset gets longer"),
    (0x364, "f32", "coll_f364", "passed to the collision query"),
    (0x368, "f32", "mix_x", "stick speed target when mixing (0x3345550)"),
    (0x36c, "f32", "mix_y", ""),
    (0x37c, "Vec3", "look_pt", "look-at point (0x33462d0)"),
    (0x388, "f32", "mix_w", "blend of the stick speed toward +0x368/+0x36c"),
    (0x38c, "f32", "h_scale", "horizontal speed scale (0x3343200)"),
    (0x394, "f32", "look_w", ""),
    (0x398, "u8", "invert_on", "apply the invert settings"),
    (0x399, "u8", "f399", "with stick_mag < 0.07: clear f39a and call vf 0x88"),
    (0x39a, "u8", "f39a", "copy of global 0x14bb50cf8: invert through 0x3489aa0"),
    (0x3a0, "Vec3", "up", "camera object up (vf 0x60) of the last basis change (0x99ab50)"),
    (0x3b8, "f32", "extra_dist", "added to |off_local.z| (0x99a0d0)"),
    (0x3bc, "f32", "dist_min", ""),
    (0x3c0, "f32", "dist_max", ""),
    (0x3c4, "f32", "fov_add", "added to the camera FOV each vf 0x68 (0x9999c0)"),
    (0x3c8, "f32", "mod_time", "max FollowModifier vf 0x60 (+0x168) of the last active frame: fade-out time"),
    (0x3cc, "f32", "mod_fade", "1 while a modifier is active, then MoveTowards 0 at 1/mod_time; mod_w = mod_fade^1.25"),
    (0x3d1, "u8", "up_custom", "0x99ab50 runs when set or when up_default is clear"),
    (0x3d2, "u8", "up_default", "set once the camera object up is (0, 1, 0) within 0.001"),
    (0x3d4, "u32", "fov_comp", "handle of a component adding +0xe0 to the FOV (0x9d3df0) and adjusting the snapped matrix (0x9d3e00)"),
])

# Camera2::CameraCollisionBase (component, vf 0x50 0x3349f90): scales the camera offset by a world query.
CAMCOLLISION = (0x78, [
    (0x00, "u64", "vt", "vtable"),
    (0x10, "u64", "actor", ""),
    (0x48, "f32", "radius", "passed to the query vf 0x60"),
    (0x4c, "f32", "in_rate_far", "decay rate moving in when the hit is at in_d1 or farther"),
    (0x50, "f32", "in_rate_near", "decay rate moving in when the hit is at in_d0 or nearer"),
    (0x54, "f32", "in_d0", ""),
    (0x58, "f32", "in_d1", ""),
    (0x5c, "f32", "in_exp", "powf exponent on LinearStep(hit, in_d0, in_d1)"),
    (0x60, "f32", "rate_fast", "decay rate at speed >= 0.35"),
    (0x64, "f32", "rate_slow", "decay rate at speed <= 0.05"),
    (0x68, "f32", "lim_a", "component 0xc200760 +0x2d4 (0 without it)"),
    (0x6c, "f32", "lim_b", "component 0xc200760 +0x2d8"),
    (0x70, "f32", "dt", "(float) global 0x14c10e6e8"),
])

# View block of the FollowModifier context (0x999ae0 builds two copies: +0x08 working, +0x6c input).
FOLLOWMODVIEW = (0x64, [
    (0x00, "Mat3", "basis", "mover basis"),
    (0x24, "Vec3", "pt", "mover +0x348"),
    (0x30, "Vec3", "pivot", "mover vf 0xd8 (0x3343c00)"),
    (0x3c, "f32", "stick_x", ""),
    (0x40, "f32", "stick_y", ""),
    (0x44, "f32", "yaw", "current yaw; modifiers write the target yaw"),
    (0x48, "f32", "tx", "stick turn speed yaw (rad/s)"),
    (0x4c, "f32", "pitch", "current pitch; modifiers write the target pitch"),
    (0x50, "f32", "ty", ""),
    (0x54, "f32", "dt", "dt; modifiers write the time to reach the target"),
    (0x58, "f32", "pitch_min", ""),
    (0x5c, "f32", "pitch_max", ""),
    (0x60, "u8", "flags", "bit 0: keep the turn speed (mover +0x280)"),
])
FOLLOWMODCTX = (0xd0, [
    (0x00, "u64", "camobj", "camera object (game pointer)"),
    (0x08, "FollowModView", "out", "working copy, read back by 0x999ae0"),
    (0x6c, "FollowModView", "in", "input copy"),
])

# Camera2::FollowModifierTargetFacing (vf 0x50 0x9ad3c0), the base of the Follower and TargetSettle modifiers.
FOLLOWMODTF = (0x2c8, [
    (0x00, "u64", "vt", "vtable"),
    (0x10, "u64", "target_ref", "holder of the target object (Follower reads [[+0x10]]+0x20)"),
    (0x25, "u8", "comp_flags", "Component flags; bit 0 cleared by 0x29ba570 (remove)"),
    (0x48, "i32", "priority", "sort key of 0x999ae0"),
    (0x50, "i32", "type", "target kind switched on by 0x9ae260 (Follower 0, TargetSettle 1)"),
    (0x60, "Vec3", "vel_dir", "target direction (Follower: Normalize(average hero velocity))"),
    (0xbc, "Vec3", "dir", "0x9ae260: target direction of this frame"),
    (0xc8, "Vec3", "fc8", "zeroed by 0x9ae260"),
    (0xe4, "f32", "yaw_bias", "rad, added to the target yaw"),
    (0xe8, "f32", "pitch_bias", "rad, added to the target pitch"),
    (0xec, "f32", "pitch_lo", "rad"),
    (0xf0, "f32", "pitch_hi", "rad"),
    (0xf4, "f32", "yaw_target", "rad; 1e30 = none"),
    (0xf8, "f32", "pitch_target", "rad; 1e30 = none"),
    (0xfc, "f32", "tolerance", "deg; 0x9af8d0 reports done when both errors are below"),
    (0x100, "f32", "weight", "blend weight of the targets (0x9ae260)"),
    (0x104, "f32", "yaw_acc", "deg; ProfileStep acc (>= 0) or SpringStep c1 (< 0, not converted)"),
    (0x108, "f32", "yaw_dec", "deg; ProfileStep dec or SpringStep c2"),
    (0x10c, "f32", "yaw_vmax", "deg"),
    (0x110, "f32", "pitch_acc", ""),
    (0x114, "f32", "pitch_dec", ""),
    (0x118, "f32", "pitch_vmax", ""),
    (0x11c, "f32", "vel_yaw", "angular speed toward the target"),
    (0x120, "f32", "vel_pitch", ""),
    (0x124, "f32", "prev_yaw", "reset to 1e30 by vf 0x98"),
    (0x128, "f32", "prev_pitch", ""),
    (0x12c, "f32", "yaw_vend", "ProfileStep end speed (types 3-5, 8)"),
    (0x130, "f32", "pitch_vend", ""),
    (0x134, "u32", "frame", "global 0x14c10e6f4 when 0x9af8d0 last ran"),
    (0x138, "u8", "use_vend", ""),
    (0x13c, "f32", "yaw_off_prev", "stick offsets of 0x9ae260"),
    (0x140, "f32", "pitch_off_prev", ""),
    (0x144, "f32", "yaw_off_max", ""),
    (0x148, "f32", "pitch_off_max", ""),
    (0x14c, "f32", "yaw_off", ""),
    (0x150, "f32", "pitch_off", ""),
    (0x154, "f32", "yaw_off_vel", ""),
    (0x158, "f32", "pitch_off_vel", ""),
    (0x15c, "f32", "off_rate", ""),
    (0x160, "f32", "min_active", "game time since +0x164 needed before acting"),
    (0x164, "f32", "start_time", "game time"),
    (0x168, "f32", "fade_time", "vf 0x60"),
    (0x16c, "f32", "weight_lo", "component +0x128 ramp (unported)"),
    (0x170, "f32", "weight_hi", ""),
    (0x174, "f32", "timer", ""),
    (0x180, "f32", "f180", "chooses 0x9b0010 (> 0.0001) or 0x9af8d0"),
    (0x184, "f32", "pitch_curve_lo", "deg; pitch *= powf(LinearStep(|pitch|, lo, hi), exp)"),
    (0x188, "f32", "pitch_curve_hi", ""),
    (0x18c, "f32", "pitch_curve_exp", ""),
    (0x190, "f32", "yaw_dead_pos", "deg; dead zone of 0x9ad700 for positive yaw error"),
    (0x194, "f32", "yaw_dead_neg", ""),
    (0x198, "f32", "pitch_dead_neg", ""),
    (0x19c, "f32", "pitch_dead_pos", ""),
    (0x1a8, "f32", "input_time", "time the stick has been held"),
    (0x1ac, "f32", "breakout_time", ""),
    (0x1b0, "f32", "complete_time", ""),
    (0x1b4, "f32", "complete_acc", ""),
    (0x1b9, "u8", "destroy_on_input", ""),
    (0x1ba, "u8", "f1ba", ""),
    (0x1bb, "u8", "destroy_on_complete", ""),
    (0x1bc, "u8", "f1bc", ""),
    (0x1bf, "u8", "loading", "GameLoadSystem vf17 result, sets ctx flag bit 0"),
    (0x1c0, "u8", "complete", ""),
    (0x1c1, "u8", "rotate_dir", "type 1: vel_dir = Rotate(vel_dir, camera object vf 0xa0) each frame"),
    (0x1c2, "u8", "moved", "result of 0x9af8d0/0x9b0010"),
])
# Camera2::FollowModifierFollower (vf 0x50 0x9aa660): velocity follow.
FOLLOWMODFOLLOWER = (0x510, [
    (0x000, "FollowModTF", "tf", ""),
    (0x2c8, "Vec3[32]", "vel_ring", "hero velocity history (0x9ac0d0)"),
    (0x448, "i32", "vel_idx", ""),
    (0x44c, "f32", "roll_src", "0x9abdf0"),
    (0x450, "f32", "yaw_offset", "deg, added to the target yaw"),
    (0x454, "f32", "yaw_offset_vel", ""),
    (0x458, "f32", "roll_gain", ""),
    (0x45c, "f32", "roll_time", ""),
    (0x460, "f32", "follow_t", "0..1 follow strength"),
    (0x464, "f32", "follow_time", ""),
    (0x468, "f32", "pitch_override", "deg; 1e30 = none"),
    (0x46c, "f32", "speed_override", "1e30 = none"),
    (0x470, "f32", "accel_override", ""),
    (0x474, "f32", "decel_override", ""),
    (0x47c, "f32", "default_pitch", "deg"),
    (0x480, "f32", "post_input_delay", ""),
    (0x484, "f32", "post_input_ramp", ""),
    (0x488, "f32", "speed_trigger", ""),
    (0x48c, "f32", "lookahead_linear", ""),
    (0x490, "f32", "lookahead_angular", ""),
    (0x494, "f32", "lookahead_blend", ""),
    (0x498, "f32", "angle_min", "deg"),
    (0x49c, "f32", "angle_mid", ""),
    (0x4a0, "f32", "angle_max", ""),
    (0x4a4, "f32[3]", "speed_tab", ""),
    (0x4b0, "f32", "rate", ""),
    (0x4b4, "f32[3]", "rate_tab", ""),
    (0x4c0, "f32[3]", "accel_tab", ""),
    (0x4cc, "f32[3]", "decel_tab", ""),
    (0x4d8, "f32", "max_turn_speed", ""),
    (0x4dc, "f32", "min_reverse_angle", ""),
    (0x4e0, "f32", "min_yaw_diff", ""),
    (0x4e4, "f32", "pitch_window_up", "deg"),
    (0x4e8, "f32", "pitch_window_down", "deg"),
    (0x4f0, "f32", "pitch_hi", "rad"),
    (0x4f4, "f32", "pitch_lo", "rad"),
    (0x4f8, "f32", "input_time", "game time of the last stick input"),
    (0x4fc, "f32", "block_until", ""),
    (0x500, "f32", "resume_time", ""),
    (0x504, "u8", "use_ctx_up", "up vector from ctx basis row 1 instead of the camera object"),
    (0x505, "u8", "enabled", ""),
])
# Camera2::FollowModifierTargetSettle (vf 0x50 0x9b0430).
FOLLOWMODSETTLE = (0x2e0, [
    (0x000, "FollowModTF", "tf", ""),
    (0x2c8, "i32", "mode", ""),
    (0x2cc, "f32", "start", "game time"),
    (0x2d0, "f32", "block_until", ""),
    (0x2d4, "f32", "delay", ""),
    (0x2d8, "f32", "moving_time", ""),
])

# FollowController (HeroCameraManager +0x3a8). Camera blocks: 13 floats (CamBlock, camera.h).
FOLLOWCTRL = (0xed0, [
    (0x00, "u64", "cm", "HeroCameraManager"),
    (0x2c, "u32", "h_override", "component handle of the override path of 0xf7fe80 (with override)"),
    (0x30, "u64", "src", "source block of the blend; the game stores its address, the port its offset (0xf7e8c0)"),
    (0x38, "CamBlock", "blend", "from -> mode block by blend_w, offsets scaled by off_scale"),
    (0x6c, "CamBlock", "blend_raw", "blend before the offset scale"),
    (0xa0, "CamBlock", "from", "start of the mode blend"),
    (0xd4, "CamBlock", "out", "output to the camera (0xf7be60): out_from -> out_to by out_w, scaled"),
    (0x108, "CamBlock", "out_from", "start of the output blend (follows blend unless out_hold)"),
    (0x13c, "CamBlock", "out_to", "copy of blend"),
    (0x170, "CamBlock[12]", "mode_blocks", "per-mode blocks, chosen by mode (0xf7e8c0)"),
    (0x3e0, "i32", "mode", "camera mode"),
    (0xdb0, "u64", "module", "module of the current mode"),
    (0xdd4, "u32", "h_dd4", "component handle released (0x29bd730) once blend_w is 1"),
    (0xde0, "Vec3", "off_scale", "per-axis scale of the three block offsets"),
    (0xdfc, "i32", "pivot_mode", "0xf7c1c0: 0/3 pivot_vec * inverse(camera object) * height + side, 4 * height, 5 not ported, 6 * inverse, else pivot_vec"),
    (0xe00, "Vec3", "pivot_vec", "turned toward the component vector +0x60c in pivot mode 0 (0xf7f790)"),
    (0xe30, "f32", "pivot_gain", ""),
    (0xe34, "f32", "pivot_damp", ""),
    (0xe38, "f32", "pivot_rate", "max turn rate, deg/s"),
    (0xe3c, "u8", "pivot_reset", "pivot_vec snaps to the target once"),
    (0xe54, "f32", "pivot_vel", "RotateToward angular velocity"),
    (0xe88, "f32", "blend_w", "SpringStep toward 1 (0xf7e8c0)"),
    (0xe8c, "f32", "blend_gain", ""),
    (0xe90, "f32", "blend_damp", ""),
    (0xe94, "f32", "blend_speed", ""),
    (0xe98, "f32", "blend_vel", ""),
    (0xe9c, "f32", "out_w", "SpringStep toward 1 (0xf7fe80)"),
    (0xea0, "f32", "out_gain", ""),
    (0xea4, "f32", "out_damp", ""),
    (0xea8, "f32", "out_speed", ""),
    (0xeac, "f32", "out_vel", ""),
    (0xeb5, "u8", "out_hold", "keep out_from"),
    (0xeb6, "u8", "override", "override block path of 0xf7fe80 (not ported)"),
    (0xec1, "u8", "frozen", "0xf7e8c0 does nothing"),
])

STRUCTS = {"SwingCam": SWINGCAM, "FollowCameraMover": FOLLOWMOVER, "FollowModView": FOLLOWMODVIEW,
           "FollowModCtx": FOLLOWMODCTX, "FollowModTF": FOLLOWMODTF,
           "FollowModFollower": FOLLOWMODFOLLOWER, "FollowModSettle": FOLLOWMODSETTLE,
           "CameraCollision": CAMCOLLISION, "FollowController": FOLLOWCTRL}
SIZES = {"CamBlock": 0x34, "CameraStickConfig": 0xd0, "FollowModView": 0x64, "FollowModTF": 0x2c8, "f32": 4, "u8": 1, "u32": 4, "i32": 4, "u64": 8, "Vec3": 12, "Mat3": 36, "Mat4": 64}
CTYPES = {"CamBlock": "CamBlock", "CameraStickConfig": "CameraStickConfig", "FollowModView": "FollowModView", "FollowModTF": "FollowModTF", "f32": "float", "u8": "uint8_t", "u32": "uint32_t", "i32": "int32_t", "u64": "uint64_t", "Mat3": "Mat3",
          "Vec3": "Vec3", "Mat4": "Mat4"}


def emit(name, size, fields):
    out = [f"struct {name} {{  // 0x{size:x} bytes"]
    asserts = []
    pos = 0
    for off, ty, fname, comment in fields:
        assert off >= pos, f"{name}.{fname} at 0x{off:x} overlaps (pos 0x{pos:x})"
        if off > pos:
            out.append(f"  uint8_t pad_{pos:x}[0x{off - pos:x}];")
        if "[" in ty:
            base, n = ty[:-1].split("[")
            n = int(n, 0)
            decl, sz = f"{CTYPES[base]} {fname}[0x{n:x}];", n * SIZES[base]
        else:
            decl, sz = f"{CTYPES[ty]} {fname};", SIZES[ty]
        out.append(f"  {decl}" + (f"  // +0x{off:x} {comment}" if comment else f"  // +0x{off:x}"))
        asserts.append(f"static_assert(offsetof({name}, {fname}) == 0x{off:x});")
        pos = off + sz
    assert pos <= size
    if pos < size:
        out.append(f"  uint8_t pad_{pos:x}[0x{size - pos:x}];")
    out.append("};")
    out.append(f"static_assert(sizeof({name}) == 0x{size:x});")
    return "\n".join(out + asserts)


def main():
    body = "\n\n".join(emit(n, s, f) for n, (s, f) in STRUCTS.items())
    OUT.write_text(f"""// Generated by port/camera/gen_layout.py; edit the tables there.
// In-memory layouts of MSM2 camera state (Spider-Man2.exe v1.131.0.0), loadable from recorded dumps.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/camera_config.h"
#include "msm2/math.h"

namespace msm2::camera {{

#pragma pack(push, 1)
{body}
#pragma pack(pop)

}}  // namespace msm2::camera
""")


if __name__ == "__main__":
    main()
