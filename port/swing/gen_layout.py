#!/usr/bin/env python3
"""Generates port/include/msm2/swing_layout.h: in-memory layouts of the swing driver
(Hero::HeroStateSwingLocal, 0x730 bytes) and the tuning blocks it reads, with padding for unknown bytes and a
static_assert per field, so recorded dumps load directly and outputs compare field by field.

  python3 port/swing/gen_layout.py

Field meanings and evidence: docs/re/swing-physics.md (driver, section 7), docs/re/config.md (tuning).
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "include/msm2/swing_layout.h"

# (offset, type, name, comment). Types: f32 f64 u8 u32 i32 ptr Vec3 Vec4 Mat3 Mat4 'u8[N]' 'f32[N]' 'Vec4[N]',
# or 'T*' for a typed pointer.
DRIVER = ("SwingDriver", 0x730, "Hero::HeroStateSwingLocal (vtable 0x545b290)", [
    (0x10, "ptr", "actor", "component actor (clock at +0x90..+0xa8, transform at [+0])"),
    (0xe0, "f64", "state_start", "actor clock at state entry (TimeInState = clock - this)"),
    (0x128, "ptr", "cache", "HeroPointerCache"),
    (0x140, "attach::SwingCollider", "collider", "Hero::SwingCollider (msm2/attach_collider.h)"),
    (0x398, "SwingMotionTurnParams*", "turn", "trk+0x4a8"),
    (0x3a0, "SwingMotionSpeedParams*", "speed", "trk+0x480"),
    (0x3a8, "SwingDragItem*", "drag", "trk+0x708"),
    (0x3b0, "SwingMotionGravityParams*", "gravity", "trk+0x4e8"),
    (0x3b8, "SwingAutoBreakParams*", "autobreak", "trk+0x548"),
    (0x3c0, "f32", "floor_offset", "trk FloorOffset scaled by assist"),
    (0x3c8, "u64", "volume_obj", "0x1007ee0(actor position): volume object under the hero"),
    (0x3d4, "Mat4", "actor_xf", "actor transform copy; +0x3f4 forward row, +0x404 position P0"),
    (0x414, "Mat4", "cam_xf", "camera transform copy"),
    (0x454, "Vec3", "stick_dir", "world stick direction (horizontal)"),
    (0x460, "f32", "stick_mag", ""),
    (0x464, "f32", "stick_angle", "radians"),
    (0x468, "f32", "input_filt", "input strength filter"),
    (0x46c, "f32", "input", "signed input strength (< 0 pull back)"),
    (0x470, "f32", "input_hold", "hold timer"),
    (0x474, "f32", "assist", "game setting 0x5b"),
    (0x478, "f32", "trk400", "trk+0x400"),
    (0x47c, "f32", "floor_weight", "swing-floor weight"),
    (0x480, "f32", "engage_t0", "engage blend ramp start (s)"),
    (0x484, "f32", "engage_t1", "engage blend ramp end (s)"),
    (0x488, "f32", "engage", "engage blend 0..1"),
    (0x490, "Vec4[4]", "att_xf", "attach object rotation rows (+0x490, +0x4a0, +0x4b0) and translation +0x4c0"),
    (0x4d0, "Mat3", "att_inv", "inverse rotation rows (12-byte stride)"),
    (0x4f4, "f32", "attach_speed", "attach B speed"),
    (0x4f8, "Vec3", "attach_a", "local attach point A"),
    (0x504, "Vec3", "attach_b", "local attach point B (swing pivot for angles)"),
    (0x510, "Vec3", "attach_b_prev", "world attach B, previous frame"),
    (0x51c, "Vec3", "pivot", "simulation pivot (world)"),
    (0x528, "Vec3", "pivot_local", "simulation pivot (local)"),
    (0x534, "Vec3", "locked_pivot", "pivot locked during a loop-de-loop"),
    (0x540, "u8", "upswing_reached", ""),
    (0x548, "f32", "boost_speed", "engage boost target speed"),
    (0x54c, "f32", "boost_accel_tgt", ""),
    (0x550, "f32", "boost_accel", ""),
    (0x554, "f32", "boost_accel_rate", ""),
    (0x558, "u8", "boost_active", ""),
    (0x55c, "Vec3", "look_vel", "look-ahead nudge velocity"),
    (0x568, "f32", "wall_scale", "wall-proximity turn scale"),
    (0x56c, "Vec3", "floor_point", ""),
    (0x578, "u8", "floor_valid", ""),
    (0x57c, "f32", "f57c", "UpdateMotion ramp from V.y"),
    (0x580, "f32", "floor_h", "swing floor height"),
    (0x584, "f32", "floor_sink", "swing floor sink rate"),
    (0x588, "f32", "floor_lift_v", "floor lift velocity"),
    (0x58c, "f32", "push_up", "push-up speed"),
    (0x590, "f32", "line_len", "nominal line length"),
    (0x594, "f32", "lift_down", "floor-lift down speed"),
    (0x598, "Vec3", "vel", "velocity"),
    (0x5a4, "Vec3", "prev_vel", ""),
    (0x5bc, "Vec3", "tan_dir", "unit arc tangent"),
    (0x5c8, "Vec3", "tan_vel", "|V.t| t"),
    (0x5d4, "Vec3", "prev_tan", ""),
    (0x5e0, "f32", "steer_ang_vel", "tangent steer angular velocity"),
    (0x5e4, "f32", "steer_timer", ""),
    (0x5e8, "f32", "turn_ang_vel", "rad/s"),
    (0x5ec, "f32", "turn_ramp", ""),
    (0x5f0, "f32", "facing_vel", ""),
    (0x5f4, "f32", "facing_off", ""),
    (0x5f8, "f32", "entry_blend", "entry blend of mover velocity"),
    (0x5fc, "f32", "pivot_w", "pivot shift weight"),
    (0x600, "f32", "pivot_timer", ""),
    (0x604, "f32", "hspeed_cap", "horizontal speed cap"),
    (0x608, "f32", "hspeed_cap_full", "cap at full stick"),
    (0x614, "f32", "last_dt", ""),
    (0x634, "f32", "facing_in", ""),
    (0x638, "f32", "cam_turn", "camera turn factor (smoothed)"),
    (0x63c, "f32", "arc_rate", "deg/s"),
    (0x640, "f32", "prev_arc_rate", ""),
    (0x644, "f32", "ang_speed", "deg/s"),
    (0x64c, "f32", "arc", ""),
    (0x650, "f32", "prev_arc", ""),
    (0x654, "f32", "tilt", ""),
    (0x658, "f32", "first_tilt", ""),
    (0x65c, "Vec3", "loop_stick_ref", ""),
    (0x668, "Vec3", "loop_stick", ""),
    (0x674, "u8", "loop", "loop-de-loop active (TransitionData flag 0x200, SwingLoopPerk)"),
    (0x675, "u8", "loop_done", ""),
    (0x678, "Vec3", "steer_base", "steering target base direction"),
    (0x684, "f32", "stick_ref", "stick reference angle"),
    (0x688, "f32", "stick_change", ""),
    (0x68c, "f32", "steer_enable", ""),
    (0x690, "f32", "flick", ""),
    (0x694, "f32", "steer_delay", ""),
    (0x698, "i32", "mode", "0 downswing, 1 upswing, 2 loop, 3 past apex"),
    (0x69c, "f32", "mode3_timer", ""),
    (0x6a0, "f32", "pull_back", "pull-back damping"),
    (0x6a4, "SwingStateValue", "facing_mode", "facing / pose mode (Facing 0x1334140 switches on it)"),
    (0x6b0, "SwingStateValue", "anim_stage", "swing animation stage: 0, 1 after 0x132c260, 2 after 0x132c230"),
    (0x6bc, "u32", "anim_hash", "animation request hash passed to 0x132c160"),
    (0x6c0, "Mat4", "anim_xf", "actor_xf at the last animation request"),
    (0x70c, "u32", "stick_obj", "handle of an object that redirects the stick (0x29bd7b0, 0x145d140)"),
    (0x71c, "f32", "volume_grav", "0x1468b90: max over the volumes the actor is in"),
    (0x720, "f32", "up_grav_scale", "upswing gravity scale"),
    (0x725, "u8", "first_step", "first sub-step flag"),
    (0x726, "u8", "impact_sent", ""),
    (0x72a, "u8", "far_below", "hero far below the ground under A"),
    (0x72c, "u8", "stick_turn", "stick turned relative to the camera (0x1457950) until the stick drops"),
    (0x72f, "u8", "pitch_cat", "tangent pitch category 0..3 (0x133c7e0), 0xff before the first"),
])

# Tuning blocks inside HeroTraversalTracker (docs/re/config.md). Each starts with an 8-byte vtable.
MOMENTUM = ("HeroMomentumStage", 0x28, "trk+0x370", [
    (0x08, "f32", "MomentumValue", ""),
    (0x0c, "f32", "LineLengthTweak", ""),
    (0x10, "f32", "LineAngleTweak", ""),
    (0x14, "f32", "TruePivotFactorStart", "1 is clean swing, 0 is true pivot"),
    (0x18, "f32", "TruePivotFactorTrough", ""),
    (0x1c, "f32", "TruePivotFactorFinal", ""),
    (0x20, "f32", "TurnSpeedScale", ""),
])
SPEED = ("SwingMotionSpeedParams", 0x28, "trk+0x480", [
    (0x08, "f32", "TerminalVelocityPureMax", ""),
    (0x0c, "f32", "TermVelFallSpeedMin", ""),
    (0x10, "f32", "TermVelFallSpeedMax", ""),
    (0x14, "f32", "TermVelFallBonusMin", ""),
    (0x18, "f32", "TermVelFallBonusMax", ""),
    (0x1c, "f32", "SpeedBoostTarget", ""),
    (0x20, "f32", "SpeedBoostAccel", ""),
    (0x24, "f32", "SpeedBoostAccelAccel", ""),
])
TURN = ("SwingMotionTurnParams", 0x40, "trk+0x4a8", [
    (0x08, "f32", "TurnSpeedMinMin", ""),
    (0x0c, "f32", "TurnSpeedMinMax", ""),
    (0x10, "f32", "TurnSpeedMaxMin", ""),
    (0x14, "f32", "TurnSpeedMaxMax", ""),
    (0x18, "f32", "TurnGainMin", ""),
    (0x1c, "f32", "TurnGainMax", ""),
    (0x20, "f32", "TurnDampMin", ""),
    (0x24, "f32", "TurnDampMax", ""),
    (0x28, "f32", "TurnRampSpeed", ""),
    (0x2c, "f32", "TurnSpeedTiltAngleMin", ""),
    (0x30, "f32", "TurnSpeedTiltAngleMax", ""),
    (0x34, "f32", "TurnSpeedTiltScale", ""),
    (0x38, "f32", "TurnSpeedPitchMin", ""),
    (0x3c, "f32", "TurnSpeedPitchMax", ""),
])
GRAVITY = ("SwingMotionGravityParams", 0x60, "trk+0x4e8", [
    (0x08, "f32", "GravityFallHold", ""),
    (0x0c, "f32", "RisePitchAngleMin", ""),
    (0x10, "f32", "RisePitchAngleMax", ""),
    (0x14, "f32", "RiseTiltAngleMin", ""),
    (0x18, "f32", "RiseTiltAngleMax", ""),
    (0x1c, "f32", "RiseLowSpeedMin", ""),
    (0x20, "f32", "RiseLowSpeedMax", ""),
    (0x24, "f32", "RiseHighSpeedMin", ""),
    (0x28, "f32", "RiseHighSpeedMax", ""),
    (0x2c, "f32", "RiseGravityLowMin", ""),
    (0x30, "f32", "RiseGravityLowMax", ""),
    (0x34, "f32", "RiseGravityHighMin", ""),
    (0x38, "f32", "RiseGravityHighMax", ""),
    (0x3c, "f32", "RiseGravityLowMinZero", ""),
    (0x40, "f32", "RiseGravityLowMaxZero", ""),
    (0x44, "f32", "RiseGravityHighMinZero", ""),
    (0x48, "f32", "RiseGravityHighMaxZero", ""),
    (0x4c, "f32", "RiseGravityLowTilt", ""),
    (0x50, "f32", "RiseGravityHighTilt", ""),
    (0x54, "f32", "RiseLineLengthScale", ""),
    (0x58, "f32", "RiseLineLengthMin", ""),
    (0x5c, "f32", "RiseLineLengthMax", ""),
])
AUTOBREAK = ("SwingAutoBreakParams", 0x28, "trk+0x548", [
    (0x08, "f32", "LineLengthMin", ""),
    (0x0c, "f32", "LineLengthMax", ""),
    (0x10, "f32", "BreakAngleMin", ""),
    (0x14, "f32", "BreakAngleMax", ""),
    (0x18, "f32", "ToJumpSpeed", ""),
    (0x1c, "f32", "PlaneAngleMax", ""),
    (0x20, "f32", "ToggleBreakMin", ""),
    (0x24, "f32", "ToggleBreakMax", ""),
])
DRAG = ("SwingDragItem", 0x30, "trk+0x708", [
    (0x08, "f32", "MomentumValue", ""),
    (0x0c, "f32", "CoefFull", ""),
    (0x10, "f32", "CoefZero", ""),
    (0x14, "f32", "CoefBack", ""),
    (0x18, "f32", "UpCoefFull", ""),
    (0x1c, "f32", "UpCoefZero", ""),
    (0x20, "f32", "UpCoefBack", ""),
    (0x24, "f32", "FallGravity", ""),
    (0x28, "f32", "MaxSpeed", ""),
])
TRACKER = ("TraversalTracker", 0x780, "Hero::HeroTraversalTracker, bytes 0..0x780 (swing block from +0x370)", [
    (0x370, "HeroMomentumStage", "momentum", ""),
    (0x400, "f32", "f400", "not a reflected field; driver +0x478"),
    (0x480, "SwingMotionSpeedParams", "speed", "SwingMotionParameters.SpeedParams"),
    (0x4a8, "SwingMotionTurnParams", "turn", ""),
    (0x4e8, "SwingMotionGravityParams", "gravity", ""),
    (0x548, "SwingAutoBreakParams", "autobreak", ""),
    (0x570, "f32", "FloorOffset", "height kept above the floor to clear obstacles"),
    (0x574, "f32", "MomentumScale", ""),
    (0x708, "SwingDragItem", "drag", "active drag set"),
    (0x76e, "u8", "flags76e", "bit 0x10 cleared when the swing enters mode 3"),
])
SWINGCFG = ("HeroSwingConfig", 0x10a0, "0x107dd00(player): [[player+0x48] + (flag ? 0x618 : 0x5f8)]", [
    (0x128, "f32", "PitchCat1", "tangent pitch (deg) thresholds of 0x133c7e0"),
    (0x12c, "f32", "PitchCat2", ""),
    (0x130, "f32", "PitchCat3", ""),
    (0x140, "f32", "SpeedInputMin", ""),
    (0x144, "f32", "SpeedInputMid", ""),
    (0x148, "f32", "SpeedInputMax", ""),
    (0x14c, "f32", "SpeedInputMidValue", ""),
    (0x150, "f32", "ZeroInputPivotScaleStart", ""),
    (0x154, "f32", "ZeroInputPivotScaleTrough", ""),
    (0x158, "f32", "ZeroInputPivotScaleFinal", ""),
])
MOVER = ("MoverStandard", 0x460, "HeroPointerCache+0xf8", [
    (0x16c, "Vec3", "contact_normal", ""),
    (0x1a8, "u8", "contact", ""),
    (0x2d4, "Vec3", "pos", "0x350f0e0 GetVelocity: (pos - prev_pos - offset) / step_dt"),
    (0x304, "Vec3", "offset", ""),
    (0x3c4, "Vec3", "prev_pos", ""),
    (0x44c, "f32", "step_dt", ""),
])
CAMHINT = ("SwingCameraHint", 0x10, "HeroCameraManager+0x14c, written by Physics after 0.2 s in state", [
    (0x0, "Vec3", "dir", ""),
    (0xc, "u8", "set", ""),
])

STATEVAL = ("SwingStateValue", 0xc, "timestamped byte state set by 0x3676910, aged by 0x3676890", [
    (0x0, "u8", "value", ""),
    (0x1, "u8", "prev", "previous value (written when a set changes it)"),
    (0x2, "u8", "flags", "time source: 2 0x34588b0, 4 [0xc10e6f8], 8 entity clock of handle, else g_now; bit 0 set"),
    (0x4, "f32", "time", "time of the last set"),
    (0x8, "u32", "handle", "entity handle for time source 8"),
])

PROC = ("SwingProcessor", 0x2f0, "0x119f3f0(driver): the state's processor", [
    (0x1ac, "Vec3", "attach_local", "0x132a8c0 RefreshAttach: local attach point A"),
    (0x204, "u32", "anim_req", "0x132c260: 0xd82aaf8c, 0x132c230: 0x9413ffd2"),
    (0x208, "u32", "anim_req_arg", ""),
    (0x244, "u8", "anim_req_set", ""),
    (0x245, "u8", "anim_req_set2", ""),
    (0x258, "u32", "anim_hash", "0x132c160(proc, hash, flags)"),
    (0x2e1, "u8", "f2e1", ""),
    (0x2e2, "u8", "f2e2", ""),
    (0x2e5, "u8", "anim_flag0", "flags bit 0 (also set by 0x132c260/0x132c230)"),
    (0x2e6, "u8", "anim_flag1", "flags bit 1"),
    (0x2e7, "u8", "anim_flag2", "flags bit 2"),
    (0x2ed, "u8", "f2ed", "cleared by 0x1329790 when a loop-de-loop ends"),
    (0x2ee, "u8", "f2ee", "set by 0x132c190 when a loop ends"),
])

STRUCTS = [MOMENTUM, SPEED, TURN, GRAVITY, AUTOBREAK, DRAG, TRACKER, SWINGCFG, MOVER, CAMHINT, STATEVAL, PROC, DRIVER]

SIMPLE = {"f32": ("float", 4), "f64": ("double", 8), "u8": ("uint8_t", 1), "u32": ("uint32_t", 4),
          "i32": ("int32_t", 4), "u64": ("uint64_t", 8), "ptr": ("void*", 8), "Vec3": ("Vec3", 12), "Vec4": ("Vec4", 16),
          "Mat3": ("Mat3", 36), "Mat4": ("Mat4", 64)}


def ctype(t, sizes):
    """(declaration prefix, array suffix, size) for a field type."""
    if t.endswith("*"):
        return t, "", 8
    if "[" in t:
        base, n = t[:-1].split("[")
        n = int(n, 0)
        c, s = SIMPLE[base]
        return c, f"[{n}]", s * n
    if t in SIMPLE:
        c, s = SIMPLE[t]
        return c, "", s
    if t == "attach::SwingCollider":
        return t, "", 0x258
    return t, "", sizes[t]


def main():
    sizes = {}
    out = ["// Generated by port/swing/gen_layout.py; edit the tables there.",
           "// In-memory layouts of the MSM2 swing driver and its tuning (Spider-Man2.exe v1.131.0.0),",
           "// loadable from recorded dumps. Offsets: docs/re/swing-physics.md, docs/re/config.md.",
           "#pragma once", "#include <cstddef>", "#include <cstdint>", "", '#include "msm2/attach_collider.h"',
           '#include "msm2/math.h"', "",
           "namespace msm2 {", ""]
    out += [f"struct {s[0]};" for s in STRUCTS]
    out += ["", "#pragma pack(push, 1)"]
    asserts = []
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
