#!/usr/bin/env python3
"""Generates port/include/msm2/wallrun_layout.h: in-memory layout of the wall run driver
(Hero::HeroStateWallRunMoveLocal, 0x478 bytes) with padding for unknown bytes and a static_assert per field,
so recorded dumps load directly and outputs compare field by field.

  python3 port/wallrun/gen_layout.py

Field meanings and evidence: docs/re/wallrun.md. Wall-space vectors come in pairs: the local value (wall
frame) and its world value, converted by 0x1426cc0 (local -> world) and 0x1426590 (world -> local).
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "include/msm2/wallrun_layout.h"

# (offset, type, name, comment). Types: f32 f64 u8 u32 ptr Vec3 Mat4 'u8[N]' 'f32[N]'.
DRIVER = ("WallRunMove", 0x478, "Hero::HeroStateWallRunMoveLocal (vtable 0x546d1b8)", [
    (0x10, "ptr", "actor", "component actor (transform at [+0])"),
    (0x18, "f32", "time_scale", "batch 0x1423230: vf19 gets dt * time_scale"),
    (0x25, "u8", "batch_flags", "batch 0x1423230 updates the driver when bit 0 is set and bit 1 clear"),
    (0xe0, "f64", "state_start", "actor clock at state entry"),
    (0xe8, "u8", "state_flags", "State::OnEnter 0x3673ab0 sets bit 2"),
    (0xe9, "u8", "state_e9", "State::OnEnter: request +0x21"),
    (0xf0, "ptr", "refresh_desc", "message descriptor of the batch refresh (0x1423230)"),
    (0xf8, "ptr", "msgdesc", "message descriptor"),
    (0x100, "u8", "driver_f100", "StateDriverBase::OnEnter 0x3678b70: request +0x21"),
    (0x108, "f32", "msg_time", "StateDriver: clock of the last message (0x3678e20), -1 none"),
    (0x110, "ptr", "tm", "HeroTransitionManager (vtable 0x542ebe0; 0x1138d30/0x1138df0 assist input)"),
    (0x128, "ptr", "cache", "HeroPointerCache"),
    (0x130, "ptr", "owner", "[+0x50] input object"),
    (0x140, "u32", "wall_handle", "OnEnter: 0x34d2e50(request wall_ref); its entity transform is the wall frame (0x14142d0)"),
    (0x144, "Mat4", "to_world", "wall frame -> world (rows +0x144/+0x154/+0x164, translation +0x174)"),
    (0x184, "Mat4", "to_local", "world -> wall frame rotation rows (+0x184/+0x194/+0x1a4); translation unused"),
    (0x1c4, "Vec3", "base_stick_dir", "0x1414470: StickWorldDirection without the angle"),
    (0x1d0, "f32", "base_stick_mag", "0x1414470"),
    (0x1d4, "u8", "base_held", "0x1414470: kWallRun 0x74465ea1 held (input object [[cache+0xa0]+0x50])"),
    (0x1d8, "WallRunStateValue", "anim", "animation stage state value (0x1427ce0; 0x1427500 sets 2, 0x1427620 sets 3)"),
    (0x1e4, "u32", "anim_hash", "requested animation hash"),
    (0x1e8, "u32", "anim_override", "0x1427ce0: replaces the stage-0 animation hash when nonzero"),
    (0x1ec, "u32", "side_left", "0x1427620: side-step to the actor's -X side (message 0xbcb74ebf)"),
    (0x1f0, "u32", "f1f0", "0x1427ce0 clears"),
    (0x1f4, "u8", "anim_start", "0x1427ce0 stage 0: request the entry animation"),
    (0x1f5, "u8", "anim_keep_clip", "0x1427ce0 stage 0: keep the playing clip (hash and progress)"),
    (0x1f6, "u8", "f1f6", "message 0x557ddd2b"),
    (0x1f8, "f32", "f1f8", "0x1427ce0: f1f6 = (f1f8 != 1e30)"),
    (0x1fc, "f32", "anim_event", "0x1424b40: first clip event time after the request time, else length - 0.03"),
    (0x200, "f32", "anim_range0", "0x1424b40: clip config range 0x54638a5f"),
    (0x204, "f32", "anim_range1", "0x1424b40: clip config range 0x3889fb34"),
    (0x208, "f32", "anim_range3", "0x1424b40: clip config range 0x4e54fa8f (< 0: 0.25, or 1e30 for flag 0)"),
    (0x20c, "f32", "anim_range2", "0x1424b40: clip config range 0x39f3330f (< 0: -1, or 1e30 for flag 0)"),
    (0x210, "f32", "anim_length", "0x1424b40: clip length (+0x400)"),
    (0x214, "u8", "f214", "set by 0x1427620; Motion clears it"),
    (0x215, "u8", "f215", "0x1429030 sets with the back-off animation"),
    (0x218, "f32", "time", "time in the wall run, += (float)g_dt"),
    (0x21c, "u8", "f21c", "0x1425510: probe f11ec"),
    (0x220, "f32", "timer220", "counts down"),
    (0x224, "f32", "timer224", "counts down"),
    (0x228, "u8", "exit", "0x142a110: leave the wall run"),
    (0x229, "u8", "dist_check", "0x1425510: wall lost (probe invalid, normal off, too far); 0x142a110 then checks the distance from the wall frame line"),
    (0x22a, "u8", "f22a", "0x1425510: probe f11fd && f11fe while following"),
    (0x22b, "u8", "exit_contact", "0x142a110: left because of a character contact"),
    (0x22c, "u8", "speed_init", "set once the entry speed floor TotalSpeedMin is applied"),
    (0x22d, "u8", "jump_exit", "CheckTransitions: left by a jump; OnExit then sets the tracker release blends to 1"),
    (0x230, "f32", "run_dist", "0x1428000: += |displacement| each frame"),
    (0x234, "f32", "f234", "CheckTransitions: += dt while 0x1427930 runs and refuses; > 0.2 allows the jump"),
    (0x238, "f32", "timer238", "counts down"),
    (0x23c, "f32", "f23c", "OnEnter: request timer238"),
    (0x240, "Vec3", "l_vel_dir", "local of +0x24c"),
    (0x24c, "Vec3", "vel_dir", "velocity direction (world)"),
    (0x258, "f32", "speed", ""),
    (0x25c, "f32", "speed_target", ""),
    (0x260, "f32", "settle_hold", "counts down; the speed settles while 0 or below target"),
    (0x264, "f32", "settle_time", "+= dt while settling"),
    (0x268, "f32", "settle_ramp", "deceleration ramp time"),
    (0x26c, "f32", "dist_vel", "0x1425510: SpringStep velocity of the wall distance"),
    (0x270, "f32", "exit_blend", "CheckTransitions: blend time for the next state; OnExit tracker jump blend when > 1e-4"),
    (0x274, "Vec3", "w274", "world of +0x280"),
    (0x280, "Vec3", "l280", ""),
    (0x298, "Vec3", "l298", ""),
    (0x2a4, "Vec3", "w2a4", ""),
    (0x28c, "f32", "backoff_time", "0x1429030: time the stick points away from the wall; > 0.1 requests 0x2cd84374"),
    (0x290, "f32", "backoff_ramp", "0x1429030: += dt, back-off threshold ramp 0.2..0.5"),
    (0x294, "u8", "steer_blocked", "0x14233c0: the turn was refused (turned more than ~143 deg from the lane, downward)"),
    (0x2b0, "Mat4", "enter_cam", "OnEnter: HeroCameraManager vf+0x80 matrix"),
    (0x2f0, "u8", "f2f0", "OnEnter: request +0x6d; forces the entry impact sound, 0x14245e0 skips its speed check"),
    (0x2f1, "u8", "cfg_sel1", "config selector (0x107c6f0 / 0x107ce90)"),
    (0x2f2, "u8", "f2f2", "OnEnter: request +0x6e"),
    (0x2f3, "u8", "cfg_sel0", "config selector (0x107c6f0 / 0x107ce90 / 0x107d060)"),
    (0x2f4, "f32", "reverse_time", "0x1429030 counts it down while reversing; 0x14233c0: no steering while > 1e-4"),
    (0x2f8, "u8", "action_latch", "0x1429030: stays set while action 0x5f911068 is held"),
    (0x2f9, "u8", "reverse", "0x1429030: stick against the run direction (dot < -0.5)"),
    (0x2fc, "f32", "f2fc", "0x1425510: zeroed when f300 and all 24 probe records hit at distance >= -5"),
    (0x300, "u8", "f300", ""),
    (0x304, "Vec3", "l_vel", "local of +0x310"),
    (0x310, "Vec3", "vel", "blended velocity (world)"),
    (0x31c, "f32", "clear_smooth", "0x1428000: clearance 0x1414020 moved toward at 10/s unless 1e30"),
    (0x320, "Vec3", "l_point", "local of +0x32c"),
    (0x32c, "Vec3", "point", "wall point (world)"),
    (0x338, "Vec3", "l338", "local point"),
    (0x344, "Vec3", "w344", "world point"),
    (0x350, "Vec3", "l_normal", "local of +0x35c"),
    (0x35c, "Vec3", "normal", "horizontal wall normal (world, y = 0)"),
    (0x368, "Vec3", "l368", ""),
    (0x374, "Vec3", "w374", "0x1425510: wall normal followed (3D); normal is its horizontal"),
    (0x380, "Vec3", "l380", "0x1425510: l368 of the previous frame"),
    (0x38c, "Vec3", "l38c", "0x1425510: l368 two frames back"),
    (0x398, "Vec3", "l398", "0x1425510: l_normal of the previous frame"),
    (0x3a4, "Vec3", "l3a4", "0x1425510: l_normal two frames back"),
    (0x3b0, "Vec3", "l3b0", ""),
    (0x3bc, "Vec3", "w3bc", ""),
    (0x3c8, "Vec3", "l3c8", "local point"),
    (0x3d4, "Vec3", "w3d4", "world point (distance from the wall frame)"),
    (0x3e0, "Vec3", "l3e0", ""),
    (0x3ec, "Vec3", "w3ec", ""),
    (0x3f8, "Vec3", "stick_dir", "StickWorldDirection"),
    (0x404, "f32", "stick_mag", ""),
    (0x408, "f32", "stick_angle", ""),
    (0x410, "f32", "steer_time", "0x14233c0: time steering (+= dt), 0 when not"),
    (0x40c, "f32", "nostick_time", "0x1429030: time with stick_mag < 0.001"),
    (0x414, "f32", "speed_angle", "radians; scales the speed target and settle rate (0x107d060 config); also the RotateToward angular velocity of 0x14233c0"),
    (0x418, "f32", "f418", "OnEnter zeroes"),
    (0x41c, "f32", "release_time", "0x1429030: time since kWallRun 0x74465ea1 was released"),
    (0x420, "u8", "released", "0x1429030: release_time > 0.01"),
    (0x424, "f32", "pull_speed", "0x1425510: speed back toward the wall while f42c"),
    (0x428, "f32", "f428", "0x1425510: time to close the wall distance at pull_speed and the pull acceleration; 0x1427ce0 stage 2 waits while below 0.2"),
    (0x42c, "u8", "f42c", "0x1425510: pulling back to the wall (distance > cfg pull_start until < pull_stop); 0x1427ce0: stage 2 -> 5 when set, stage 5 -> 1 when clear"),
    (0x430, "Vec3", "side_dir", "0x1427620: side-step direction"),
    (0x43c, "f32", "side_speed", "0x1427620: side-step distance / side_time"),
    (0x440, "f32", "side_time", "0x1427620: side-step duration (>= 0.25)"),
    (0x444, "u8", "side_active", "0x1427620 sets; Motion's speed hold clears"),
    (0x448, "Vec3", "pull_dir", "0x1429e50: steering assistant pull direction (horizontal)"),
    (0x454, "f32", "pull_rate", "0x1429e50: >= 0.5"),
    (0x458, "u8", "pull_valid", "0x1429e50"),
    (0x459, "u8", "mover_f18", "activation 0x1420fe0: mover +0x154 bit 18 (0x40000); OnExit sets it again"),
    (0x45c, "Vec3", "l_disp", "local of +0x468"),
    (0x468, "Vec3", "disp", "displacement toward the wall (world)"),
])

# Hero::WallRunSpeedSetup (reflected; vf10 0x1fd2e20 sets the defaults given here). Field names from
# HeroWallRunConfig VertSpeedOutdoor/VertSpeedIndoor.
SPEEDSETUP = ("WallRunSpeedSetup", 0x40, "Hero::WallRunSpeedSetup (vtable 0x5829330)", [
    (0x0, "ptr", "vtable", ""),
    (0x8, "f32", "total_min", "TotalSpeedMin (0)"),
    (0xc, "f32", "settle_min", "SettleSpeedMin (5)"),
    (0x10, "f32", "settle_max", "SettleSpeedMax (7)"),
    (0x14, "f32", "settle_accel", "SettleAccel (10)"),
    (0x18, "f32", "decel_min", "SettleDecelMin (10)"),
    (0x1c, "f32", "decel_max", "SettleDecelMax (10)"),
    (0x20, "f32", "decel_gap_min", "SettleDecelGapMin (5)"),
    (0x24, "f32", "decel_gap_max", "SettleDecelGapMax (20)"),
    (0x28, "f32", "total_max", "TotalSpeedMax (50)"),
    (0x2c, "f32", "f2c", "(50)"),
    (0x30, "f32", "f30", "(0)"),
    (0x34, "f32", "f34", "(0)"),
    (0x38, "f32", "f38", "(0.5)"),
    (0x3c, "f32", "f3c", "(0.5)"),
])
# Config returned by 0x107c6f0 / 0x107ce90 (cache+0x80, this+0x2f3, this+0x2f1): two setups blended by stick
# magnitude.
SPEEDPAIR = ("WallRunSpeedPair", 0x90, "speed setup config (0x107c6f0 / 0x107ce90)", [
    (0x10, "WallRunSpeedSetup", "lo", "stick magnitude at WallRunConfig.stick_lo"),
    (0x50, "WallRunSpeedSetup", "hi", "stick magnitude at WallRunConfig.stick_hi"),
])
# Config returned by 0x107dd60 (cache+0x80) = [[cache+0x80]+0x48]+0x6c0 (only the fields read so far).
RUNCFG = ("WallRunConfig", 0x100, "wall run config (0x107dd60)", [
    (0x90, "f32", "stick_lo", "speed setup blend: stick magnitude ramp start"),
    (0x94, "f32", "stick_hi", "ramp end"),
    (0x98, "f32", "enter_into_scale", "OnEnter, upward entry: scale of the speed into the wall"),
    (0x9c, "f32", "enter_side_blend", "OnEnter, upward entry: blend of the horizontal speed toward its full length"),
    (0xa0, "f32", "enter_angle_lo", "OnEnter: degrees between vel_dir and the horizontal velocity, ramp start"),
    (0xa4, "f32", "enter_angle_hi", "ramp end"),
    (0xa8, "f32", "enter_keep_lo", "OnEnter: kept fraction of the horizontal velocity along the wall normal at enter_angle_lo"),
    (0xac, "f32", "enter_keep_hi", "at enter_angle_hi"),
    (0xb0, "f32", "fb0", "0x1414020; 0x1425510: wall distance offset"),
    (0xb4, "f32", "fb4", "0x1414020"),
    (0xc4, "f32", "pull_start", "0x1425510: distance above which the pull back starts"),
    (0xc8, "f32", "lost_dist", "0x1425510: distance above which the wall is lost"),
    (0xcc, "f32", "pull_stop", "0x1425510: distance below which the pull stops"),
    (0xd0, "f32", "pull_speed_lo", "0x1425510: speed ramp of the pull parameters"),
    (0xd4, "f32", "pull_speed_hi", ""),
    (0xd8, "f32", "pull_rate_lo", "0x1425510: minimum pull speed"),
    (0xdc, "f32", "pull_rate_hi", ""),
    (0xe0, "f32", "pull_accel_lo", "0x1425510: pull acceleration"),
    (0xe4, "f32", "pull_accel_hi", ""),
])
# Config returned by 0x107d060 (cache+0x80, this+0x2f3) (only the fields read so far).
ANGLECFG = ("WallRunAngleConfig", 0x6c, "wall run config (0x107d060)", [
    (0x30, "f32", "turn_c1_lo", "0x14233c0 RotateToward c1 at turn_speed_lo"),
    (0x34, "f32", "turn_c2_lo", "c2"),
    (0x38, "f32", "turn_rate_lo", "max rate, degrees/s"),
    (0x3c, "f32", "turn_c1_hi", "at turn_speed_hi"),
    (0x40, "f32", "turn_c2_hi", ""),
    (0x44, "f32", "turn_rate_hi", ""),
    (0x48, "f32", "turn_speed_lo", "speed ramp of the turn parameters"),
    (0x4c, "f32", "turn_speed_hi", ""),
    (0x50, "f32", "max_down_pitch", "degrees; vel_dir pitch below the horizon is limited to it"),
    (0x54, "f32", "steer_ramp_lo", "steer_time ramp"),
    (0x58, "f32", "steer_ramp_hi", ""),
    (0x5c, "f32", "angle_min", "degrees: speed_angle ramp start"),
    (0x60, "f32", "angle_max", "ramp end"),
    (0x64, "f32", "target_scale", "speed target scale at angle_max"),
    (0x68, "f32", "rate_scale", "settle deceleration scale at angle_max"),
])

# Probe sample record, W+0x38c+0x38*i (accessor 0xf50b40 clamps i to 0..23).
PROBEREC = ("WallRunProbeRecord", 0x38, "wall probe sample", [
    (0x18, "Vec3", "normal", ""),
    (0x28, "u8", "flags", "bit 7: valid"),
    (0x30, "f32", "dist", "distance along the normal"),
    (0x34, "u8", "hit", ""),
])
# Wall probe object W = [cache+0x290] (only the fields read so far).
PROBE = ("WallRunProbe", 0x1d00, "wall probe object (cache+0x290)", [
    (0x123c, "f32", "top_gap", "0x1414610: no re-entry below 2.3 (with has_top)"),
    (0x11ac, "u32", "wall_handle", "entity handle of the wall"),
    (0x38c, "WallRunProbeRecord[24]", "rec", "0xf50b40; sample spacing 0xf50b70 = 0.33"),
    (0x1160, "f32", "f1160", "0x14233c0: turn boost ramp 3..8"),
    (0x1164, "u8", "f1164", "0x14233c0: turn boost active"),
    (0x11b0, "Vec3", "point", "0x1425510: wall point"),
    (0x11bc, "Vec3[3]", "slot", "CheckTransitions: points within 2 of the wall plane for a ledge (flags +0x11fc..+0x11fe)"),
    (0x11e0, "Vec3", "normal", "0x1425510: wall normal"),
    (0x11ec, "u8", "f11ec", ""),
    (0x11f0, "u8", "flags", "bit 7: valid"),
    (0x11fc, "u8", "valid", ""),
    (0x11fd, "u8", "f11fd", ""),
    (0x11fe, "u8", "f11fe", ""),
    (0x1224, "f32", "top_y", "CheckTransitions: wall top height (with +0x1240)"),
    (0x1240, "u8", "has_top", ""),
    (0x19c8, "f32", "range", "0xf50990: probe range of the samples"),
    (0x1c84, "f32", "clearance", "0x1414020"),
])

# StateValue (setter 0x3676910): timestamped byte state.
STATEVAL = ("WallRunStateValue", 0xc, "StateValue (setter 0x3676910)", [
    (0x0, "u8", "value", ""),
    (0x1, "u8", "prev", "previous value (written when a set changes it)"),
    (0x2, "u8", "flags", "time source: 2 0x34588b0, 4 [0xc10e6f8], 8 entity clock of handle, else g_now; bit 0 set"),
    (0x4, "f32", "time", "time of the last set"),
    (0x8, "u32", "handle", "entity handle for time source 8"),
])
# MoverStandard (cache+0xf8), fields read by the wall run.
MOVER = ("WallRunMover", 0x460, "MoverStandard (cache+0xf8)", [
    (0x70, "f32", "f70", "height (0xf55ff0: contour 2's query)"),
    (0x78, "f32", "f78", "0x1414020"),
    (0x154, "u32", "flags154", "bit 0 cleared by Motion when the side step ends"),
    (0x3f4, "Vec3", "ground_normal", "0x142a110"),
    (0x45d, "u8", "grounded", "0x142a110"),
])
# Hero::WallRunSteeringAssistant component (type 0xb1f4dc0, 0x378 bytes; port/wallrun/assist.cpp, msm2/wallrun_assist.h).
# Phase 3 0xf64f10 issues the clearance sweeps and gathers the side-step candidates; phase 0 0xf64e80 collects the
# sweeps into the pull 0xf656a0 / 0xf65690 / 0xf65680 read.
ASSISTCAND = ("WallRunAssistCandidate", 0x10, "side-step candidate (0xf65150)", [
    (0x0, "u32", "handle", "entity handle (index +8 & 0x7ff << 20 | serial +0xc & 0xfffff)"),
    (0x4, "f32", "half_width", "the box's +0x50"),
    (0x8, "f32", "local_x", "the hero's offset along the box's first axis"),
    (0xc, "f32", "below", "box bottom (centre y - its +0x54) above the hero"),
])
ASSISTREC = ("WallRunAssistSweep", 0x20, "clearance sweep (0xf65770 issue, 0xf65b80 collect)", [
    (0x0, "u32", "handle", "Coll_IssueSweep handle"),
    (0x4, "Vec3", "pos", "hit position (0x2bf1a40), zero without a hit"),
    (0x10, "Vec3", "normal", "hit normal (0x2bf1960), zero without a hit"),
    (0x1c, "u8", "hit", ""),
])
ASSIST = ("WallRunSteeringAssistant", 0x378, "component 0xb1f4dc0", [
    (0x10, "ptr", "actor", "component actor"),
    (0x25, "u8", "batch_flags", "bit 0 enabled, bit 1 off: the phase batches skip the component"),
    (0x48, "Mat4", "actor_xf", "0xf66080: the actor's matrix (identity 0xa019980 without one)"),
    (0x88, "Vec3", "normal", "0xf66080: HeroStateWallRunMoveLocal +0x35c"),
    (0x94, "Vec3", "flat_normal", "0xf66080: normal's (x, 0, z), normalized"),
    (0xa0, "Vec3", "dir", "0xf66080: (-flat z, 0, flat x) normalized; the pull direction (negated when f364 < 0)"),
    (0xac, "Vec3", "vel_dir", "0xf66080: HeroStateWallRunMoveLocal +0x24c"),
    (0xb8, "WallRunAssistCandidate[16]", "cand", "0xf65150, from the sphere database 0x99e9e78"),
    (0x1b8, "u32", "cand_count", ""),
    (0x1bc, "WallRunAssistSweep", "up", "straight up from the hero"),
    (0x1dc, "WallRunAssistSweep[6]", "plus", "up from the hero + dir * i * 0.11666667"),
    (0x29c, "WallRunAssistSweep[6]", "minus", "up from the hero - dir * i * 0.11666667"),
    (0x35c, "f32", "f35c", "0xf656a0 out 3: the up sweep's hit height above the hero, 100 without"),
    (0x360, "f32", "f360", "0xf656a0 out 4: the nearest hit height on the pulled side"),
    (0x364, "f32", "f364", "signed pull amount; |f364| <= 1e-4: none"),
    (0x368, "u8", "issued", "0xf65770 issued sweeps for the next collect"),
    (0x36c, "f32", "f36c", "0xf65690: lowest side hit height above the hero (1e30 none)"),
    (0x370, "f32", "f370", "0xf65680: least height of the hero over a box top (above -0.5) or, with TM +0x7ff bit 5, the ground (1e30 none)"),
    (0x374, "u8", "active", "HeroMacroState vf+0x60(4) at phase 3; the wake 0xf65ad0 sets it"),
])

# OnEnter 0x14211e0 data (built by TransitionWallRun 0x1127070); only the fields read.
ENTERREQ = ("WallRunEnterRequest", 0x78, "wall run OnEnter data", [
    (0x21, "u8", "f21", "State::OnEnter: -> state_e9, driver_f100"),
    (0x24, "u64", "wall_ref", "0x34d2e50 -> wall_handle"),
    (0x2c, "Vec3", "point", "wall frame -> l_point, l338"),
    (0x38, "Vec3", "normal", "wall frame -> l368"),
    (0x44, "Vec3", "vel_dir", "wall frame -> l_vel_dir"),
    (0x50, "f32", "time", "-> time"),
    (0x54, "f32", "speed", "> 0: the entry speed"),
    (0x58, "f32", "min_speed", "entry speed floor"),
    (0x5c, "u32", "anim_override", "-> anim_override"),
    (0x60, "f32", "f1f8", "-> f1f8"),
    (0x64, "f32", "timer238", "-> timer238, f23c"),
    (0x68, "u8", "anim_start", "-> anim_start (!= 0)"),
    (0x69, "u8", "anim_keep_clip", "-> anim_keep_clip (!= 0)"),
    (0x6b, "u8", "cfg_sel1", "-> cfg_sel1 (!= 0)"),
    (0x6d, "u8", "f2f0", "-> f2f0 (!= 0)"),
    (0x6e, "u8", "f2f2", "-> f2f2 (!= 0)"),
    (0x6f, "u8", "flatten", "drop the mover velocity's component along w374 before the entry speed"),
    (0x70, "u8", "reverse", "reverse_time = 2, reverse, action_latch"),
])

# The state Motion's message goes to (HeroStateWallRunMove, ClassInfo 0xb25edc0): receiver vf15 0x141fd10, its
# animation part 0x1420730.
REMOTE = ("WallRunRemote", 0x1f0, "Hero::HeroStateWallRunMove (ClassInfo 0xb25edc0, vtable 0x546d0a8)", [
    (0x10, "ptr", "actor", ""),
    (0xf0, "ptr", "cache", "HeroPointerCache: +0x50 animation graph, +0xf8 mover"),
    (0x144, "Mat4", "frame", "rows +0x144/+0x154/+0x164: l_normal / l_vel_dir = x*row0 + y*row1 + z*row2"),
    (0x188, "u32", "anim_cur", "0x1420730: clip last requested"),
    (0x18c, "u32", "anim_hash", "message 0xfaf1bd0"),
    (0x190, "u32", "anim_first", "0x1420730: first clip requested"),
    (0x198, "u32", "side_cur", "0x1420730: side parameter last sent to the graph"),
    (0x19c, "u32", "side_left", "message 0xbcb74ebf; a negative value keeps the previous one"),
    (0x1a0, "f32", "clip_phase", "0x1420730: one-shot parameter 0x4c4ff823, reset to 1e30"),
    (0x1a4, "f32", "rate", "message 0xc6d5613e: clip rate when > 0"),
    (0x1a8, "Vec3", "normal", "message 0x3b88625d"),
    (0x1b4, "Vec3", "l_normal", "normal through frame"),
    (0x1c0, "Vec3", "vel_dir", "message 0x8c21510c"),
    (0x1cc, "Vec3", "l_vel_dir", "vel_dir through frame"),
    (0x1d8, "f32", "speed", "0x1420730: animation speed"),
    (0x1dc, "f32", "f1dc", "message 0x5becae87 (Motion does not send it): -101"),
    (0x1e0, "u8", "anim_started", "0x1420730"),
    (0x1e1, "u8", "f1f6", "message 0x557ddd2b"),
    (0x1e3, "u8", "f1e3", "0x1420730 clears"),
    (0x1e4, "f32", "spring", "0x1420730: SpringStep value"),
    (0x1e8, "f32", "spring_vel", "0x1420730: SpringStep velocity"),
])

STRUCTS = [STATEVAL, MOVER, ASSISTCAND, ASSISTREC, ASSIST, PROBEREC, PROBE, SPEEDSETUP, SPEEDPAIR, RUNCFG, ANGLECFG, ENTERREQ, DRIVER, REMOTE]

SIMPLE = {"f32": ("float", 4), "f64": ("double", 8), "u8": ("uint8_t", 1), "u32": ("uint32_t", 4),
          "u64": ("uint64_t", 8), "ptr": ("uint64_t", 8), "Vec3": ("Vec3", 12), "Mat4": ("Mat4", 64)}


def ctype(t, sizes):
    """(declaration prefix, array suffix, size) for a field type."""
    if "[" in t:
        base, n = t[:-1].split("[")
        n = int(n, 0)
        c, s = SIMPLE[base] if base in SIMPLE else (base, sizes[base])
        return c, f"[{n}]", s * n
    if t in SIMPLE:
        c, s = SIMPLE[t]
        return c, "", s
    return t, "", sizes[t]


def main():
    out = ["// Generated by port/wallrun/gen_layout.py; edit the tables there.",
           "// In-memory layout of the MSM2 wall run driver (Spider-Man2.exe v1.131.0.0), loadable from recorded",
           "// dumps. Offsets: docs/re/wallrun.md. Pointers are recorded game addresses (uint64_t).",
           "#pragma once", "#include <cstddef>", "#include <cstdint>", "", '#include "msm2/math.h"', "",
           "namespace msm2 {", "", "#pragma pack(push, 1)"]
    asserts = []
    sizes = {}
    for name, size, what, fields in STRUCTS:
        out.append(f"struct {name} {{  // 0x{size:x} bytes, {what}")
        pos = 0
        for off, t, fname, comment in sorted(fields):
            assert off >= pos, f"{name}.{fname} overlaps"
            if off > pos:
                out.append(f"  uint8_t pad_{pos:x}[0x{off - pos:x}];")
            c, arr, fs = ctype(t, sizes)
            out.append(f"  {c} {fname}{arr};  // +0x{off:x}" + (f" {comment}" if comment else ""))
            asserts.append(f"static_assert(offsetof({name}, {fname}) == 0x{off:x});")
            pos = off + fs
        assert pos <= size, f"{name} too large"
        if pos < size:
            out.append(f"  uint8_t pad_{pos:x}[0x{size - pos:x}];")
        out.append("};")
        asserts.append(f"static_assert(sizeof({name}) == 0x{size:x});")
        sizes[name] = size
    out += ["#pragma pack(pop)", ""] + asserts + ["", "}  // namespace msm2", ""]
    OUT.write_text("\n".join(out))
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
