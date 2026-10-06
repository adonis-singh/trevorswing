# Swing kick

Status: partial. It is a combat attack run by the WAM combat graph, not a traversal state. Target search
and data are located; the hand-off from the swing into the attack is not traced. Spec:
`re/specs/abilities/swing_kick.spec`.

Player text: hold Melee while swinging to kick an enemy at the end of the swing.

## What is known

- Target search: `MeleeSwingPointHunter::IssueSwingKickAsync` 0xf3de10 (async sweep for an enemy along
  the swing arc), called from 0xf3d2d0 and 0xf3f3e0 (virtual functions of the hunter).
- Range: `HeroMeleeConfig.SwingKickMeleeRange` (+0xf8).
- The attack is picked by the WAM graph (`WAM::WAMGraphAttackPicker` 0xfc4d70) with tag `kSwingKick`;
  combos counted by `WAMSwingKickComboMoveCounter`, `WAMComboTagHelperSwingKickCombo`,
  `WAMTarget.OverideSwingKickComboMaxInARow`.
- The swing CheckTransitions 0x1330070 has no melee slot. The melee states (HeroStateMeleeAir, Synced,
  Unsynced …) are reached through HTM +0x168 0x1108c30, which the Jump-family motion 0x12f0380 calls.
  So the kick probably starts from the combat system once the swing releases into a jump.
- Kick-to-re-swing clips from air tricks: `Trick_*_ReSwing_Kick` (Back, Fwd × Back/Front/Left/Right).
- Upgrades: `skill_swing_kick_combo` (WebSwingCombo node, flag only), `perk_swing_kick_damage` (×1.1 on
  kSwingKick), `LeadSolesPerk.SwingKickFlybackMult`, `KickFlipPerk` (0x12f1fd0).

## Where the kick runs (static, 10-01)

- `MeleeSwingPointHunter` is a hero component (ClassInfo 0xb1f40b0, size 0x1a0, registration 0x108300): batch A
  0xf3d350, batch B 0xf3d2d0, reset 0xf3d780. Batch B runs for enabled instances (+0x25 bit 0 set, bit 1 clear)
  and issues two ray sets every frame:
  - `IssueSwingKickAsync` 0xf3de10, when +0x48 bit 0: 24 rays from the hero (+1.5 m) to the aim point +0x94 (the
    handle at +0x90 moves it to its object's +0x30) raised 1.5 m plus 100 m along (0, 1, 0) turned about X by
    -cone..+cone (+0x104 deg, 4 steps) and about Y by 0..5 × 0.628 rad; handles at +0xa0, count +0x100. The results
    0xf3ed70 (batch A) keep, of the hits on the aim point's side of the hero, the one with the largest
    (dy / |d|)² · |d| (d = hit − aim point) as result 0 (+0x68, +0x50 bit 0). These find web anchors above the enemy.
  - `IssueIronWhiplashAsync` 0xf3d9e0, when +0x48 bit 1 or 2: 3 pitches × 5 yaws (±35° around the heading from the
    velocity at +0x10c..+0x114), from the hero +1.5 m, two rays each; handles +0x118 / +0x154, counts +0x194 / +0x190.
- Readers of the component: `WAM::WAMGraphAttackPicker` vf7 0xfc50d0 (caches the hunter's and the
  WAMGraphInstanceManager's component handles, +0x1c, at picker +0x54 / +0x58), `HeroStateMeleeTweakSync`
  vf13 0x1256430 (OnExit: hunter reset 0xf3d7a0) and vf27 0x1257030, `HeroStateMeleeIronWhiplash` vf13 0x124de60,
  `Hero::HeroLocal` vf0 0xf00800, and helpers 0x124e490..0x125b22d of the melee states.
- `HeroStateMeleeTweakSync` vf27 0x1257030 (the kick start, once) sets the warp target +0x50c from mode +0x574 (0: the target
  object's position; 1/2: the hero position plus the heading at +0x144 scaled by +0x5b8, height from the anim root),
  runs the warp 0x1258660 (when +0x57c <= 0) or 0x1258e10, and with +0x570 == 1 points the hunter at the enemy
  (0xf3d8f0 with the target handle +0x13c, or 0xf3d860 with the point +0x524). TweakSync is a general
  motion-warped melee state; the swing kick is the mode with the hunter.
- Input (move list `uimoveslist.config`, text from `loc_en.bin`): "In the air: Hold [ACTION_MELEE]", "Hold
  [ACTION_MELEE] while in the air to swing kick into an enemy." The combo skill (`skill_swing_kick_combo.config`)
  adds "On impact with Swing Kick: [ACTION_WEB_STRIKE]", a follow-up that lifts the enemy higher.
- Range (`heromeleeconfig.config` SwingKickMeleeRange): MaxRangeXZ 9 m, MaxRangeBottom −10 m, snap angle 70° at max
  range and 90° at min range, IgnoreAngleRange 2.
- So the swing kick is a melee attack that the WAM combat graph picks against an enemy (tag `kSwingKick`), and it
  plays in `HeroStateMeleeTweakSync` using an anchor from the hunter. It is not a branch of the swing state
  machine. It needs an enemy target.

## Recording dev/swingkick-1 (10-01)

peter_tower save, a Hunter Patrol crime, driven live (`.agent/volumes/live.py`), specs `swing_kick.spec` +
`state-machine.spec`, 4439 frames. Jump (melee held in the air) → `sk_tm_melee` 0x1108c30 returns 1 →
HeroStateMeleeTweakSync + Local OnEnter → OnExit ~100 frames later → Fall/Jump.

| frame | +0x570 | +0x574 | target +0x13c | frames to OnExit |
|---|---|---|---|---|
| 14375 | 1 | 0 (target object) | 0x308d15 | 107 |
| 15664 | 1 | 2 (hero + heading) | 0 | 102 |
| 15987 | 1 | 2 | 0 | 50 |

The first is a kick on an enemy; the other two came after the fight with no enemy. The hunter issued 288
anchor searches (0xf3de10) while enemies were near.

## Motion (static, 10-01)

- vf30 0x1257310 is the motion step. Phase byte +0x560: 0 windup (0x125b7c0, until anim time >= +0x57c, then
  warp setup 0x1258660), 1 warp (0x125b330, until anim time >= +0x578), 2/3/4 recovery (0x125bb60). Each writes
  the frame displacement to rdx.
- Warp setup 0x1258660: distance from the hero to the target +0x50c picks a row of a 0x40-byte table (distance
  range +0x28/+0x2c, rate range +0x30/+0x34, cap +0x38); samples the clip root motion over [+0x57c, +0x578]
  (0x28cbd60) and sets the playback rates +0x5a8/+0x5ac so the root motion covers the distance; the anim rate
  setter is 0x28ce590.
- Phase 1 displacement: the motion warp at +0x45c (init 0x32d1340, basis 0x32d1dc0, position 0x32d2100 =
  context 0x32d16f0 + solve 0x32d22b0) moves the hero toward +0x50c by the end time +0x578; with +0x5c4 bit 3 a
  height clamp toward +0x528; plus the integrator 0x125aa10 (horizontal velocity +0x580/+0x588 MoveTowards
  +0x5a4 at +0x58c per second, vertical +0x584 += +0x590·dt, trapezoid displacement).
- Per-frame hooks for all of these are in `swing_kick.spec` (tws_update, tws_motion*, tws_integrate, warp_*,
  tws_anim_*), for the second recording.

## Port (`port/abilities/swing_kick.cpp`, 10-01)

All of the state's motion is ported and checked against the exe by `swingkick_motion_oracle` (the originals run
in-process with every engine call patched to a recorder; 5 x 1M random cases, 0 mismatches, 599340d):

- `Begin` = vf27 0x1257030: melee base start, warp target by mode (0: root locator; 1/2: hero + SetLen(heading,
  remaining root XZ travel) * scale, y + remaining root height), `WarpSetup` when startTime <= 0, else
  `WindupSetup` 0x1258e10 (frame alignment, approach point 0x125a920, mover velocity with the anim-tag damping and
  move bit 11 target speed; phase 0), then the hunter aim (0xf3d8f0 at the target object or 0xf3d860 at start).
- `Step` = vf30 0x1257310: phase 0 runs `WarpSetup` once anim time >= startTime; phase 1 sets flags bit 2 once anim
  time >= endTime, and on the next frame ends the warp: `EndWarp` 0x12593b0 (f56c 2: melee end, state vf36, mover
  flags, mover vertical speed limited by the last 0.066 s of root height, root state reset, phase 2), `EndWarpAir`
  0x1259180 (f56c 4: in the air the limit from the next 0.033 s, anim request 0x17ea5606 with a 0.2 s anchor blend,
  phase 4; on the ground f56c = 2 and `EndWarp`), or the plain melee end into phase 3. Then the phase's motion:
  `Phase0` 0x125b7c0 / `Phase1` 0x125b330 after `UpdateTarget` 0x1259840, `Phase2` 0x125bb60 for phases 2-4; phase 4
  on the ground first plays the land clip 0x28320e0e and returns to phase 2.
- `WarpSetup` 0x1258660 with `AlignFrame` 0x1259d80 and `KickFrame` 0x1257bf0 (target object, TargetSpaceChecker
  free direction, locator), `Integrate` 0x125aa10, `CollisionAvoidance` 0x125a3a0, `WarpPos` 0x32d2100.
- Every engine read and write is a virtual of `swingkick::Engine` (`msm2/abilities_swing_kick.h`); a host
  implements those.
- `Exit` = vf13 0x1256430: melee base exit, anim rate 1, melee end, CeilingCushioner release, channel 7 (0xab2650),
  attack end 0x10b6c30, hunter reset 0xf3d7a0, [cache+0xa8] vf11(+0x5c0), targeting +0x1503e = 0, vertical reset
  0x10537b0, root component handle +0x458 released and zeroed.

## The no-target kick (dev/swingkick-3/4, 10-01)

All 11 kicks in dev/swingkick-3/4 have no target: object 0, mode 2 (target = hero + heading), f56c 3, hunter 1,
endTime 0.7, startTime 0.336, scale 1, exitId 0x20. The heading is the hero matrix row 2 at OnEnter (see "The
heading" below: the stick was centred). They all play
`characters\hero\hero_spiderman\animations\combat\aggro_melee_swingkick_far_spiderman.animclip` (61 frames at
30 fps, 2.0 s, whole-clip root (-0.153, -0.357, 12.425)). The close variant `aggro_melee_swingkick_close_spiderman`
is 2.07 s with a 10.69 m root. Clip events (time = u16 * duration / 65535): StartWebLineEvent 0.1 s,
AnimDamageEvent 0.533 s, AnimDamageClearEvent 0.9 s, EarlyTransitionOnMissEvent 1.067 s, AllowHeroTransitionEvent
0, 1.2 and 1.7 s. Full-length kicks exit at clip time 1.705 s.

What the engine answers, read off the recordings:

- The clip clock starts at 0 in Begin; each step first advances it by dt * the rate the previous step set, then
  runs vf30. AnimRootDelta(t0, t1) = root(t1) - root(t0) with the root track linearly interpolated between frames
  (max error 6e-7). RootPoseT is the root delta over the last advance. RootMotion is that delta in the hero basis,
  except on the step where phase 1 ends and the one after it, where the root frame alignment (SetRootFrame) is
  still in it.
- KickLocator = the 'sync' joint's clip-space position at max(time, endTime): (-0.0391, -0.1719, 1.086) at 0.7 s.
- AnimTurn returns false with dir = hero forward; VerticalOffset returns true with dy 0; CeilingCushion passes the
  displacement through; no AnimRateWindowController; AnimTag(0x7e41973b) = 0x3b482ae0; move bit 11 set, so mode 2
  never asks for rate bands.
- The phase clock (StateValue +0x562 = 0x09, bit 3) is the hero actor's clock, equal to the game clock (double at
  0xc10e6e0) in every recording.

### The heading (10-02)

The melee base OnEnter `HeroStateMeleeBase::vf11` 0x1247170 copies TransitionData +0x23 (12 bytes, unaligned) to
the heading +0x144 when a component is above 0.01 in magnitude, else the actor matrix row 2 divided by its scale
(+0x78), else (0, 0, 1). The request comes from HTM vf45 0x1108c30 (the melee transition, branch 0x9643ec51 for
TweakSync, TransitionData ctor 0x1257b30): the direction is the move's +0x14..+0x1c (0xfbe2c0), or when that is
all zero, HTM +0x760 (stick, world) when HTM +0x7d4 > 0.01, else HTM +0x700 (facing, the hero matrix row 2), and is
written back to the move. testset/air_tricks frame 11108 (Miles): stick (-0.138, 0, 0.990) at length 1.0 after the
input update 0x113d250, facing (0.806, 0, 0.591); the heading is the stick.

Writes to the state between the calls, by code outside the port: the base melee heading +0x144, +0x454 (bit 7
cleared before the exit), vf35 0x1257890 (after the base vf35 0x1248540, with platform [[this+0xf0]+0x100]:
Platform_TransformPoint 0x3533c10 on target +0x50c when mode != 0 and on start +0x524, fn_3533ae0 on dir +0x518),
the hunter 0x125af80 (anchor +0x530..+0x53b, +0x570 = 2), and a KickLocator call outside the step that stores the
locator at the current time once past endTime. The state object is reused from kick to kick; bytes the OnEnter
does not set keep the previous kick's values. TweakSync vtable 0x544b390: vf11 0x1256340 OnEnter (calls Begin),
vf13 0x1256430, vf27 0x1257030, vf30 0x1257310, vf35 0x1257890, vf36 0x1248590.

## GTA host (`gta/plugin/src/msm2host/swingkick.{h,cpp}`, 00d432d)

`HostSwingKick` runs `Begin`/`Step`/`Exit` over a host `swingkick::Engine` that answers the anim calls from the
clip tracks in `data/gta/tuning/swing_kick.tssk` (written by `gta/plugin/tools/swingkick_tuning.py` from
dev/swingkick-3/4: state template with a fresh-byte mask, move, tag, damp, root translation/rotation and sync joint
per frame, event times). Sweeps go to `World::sweep`. Target-object and mode 0/1 paths throw. STAND-INs: the root
pose at Begin is zero (the previous anim's pose in MSM2), and RootMotion is the bare clip delta on the two steps
where phase 1 ends. `transitionAllowed()` (clip past 1.7 s) and `damageWindow()` (0.533..0.9 s) are for the
driver and the GTA ped hit.

Replay `swingkick_host` (tests/swingkick/host_test.cpp): one host over all 11 kicks, anim from the snapshot,
hero/mover/clock and sweep results from the recording, the outside writes applied as recorded. 630 steps, 11 exits,
73,763 checks, 0 mismatches (state max error 2.4e-7, motion 3.4e-4, warp 3.7e-4, sweep arguments bit-exact). The 12
steps at the end of phase 1 are measured, not checked: up to 0.22 m.

## Landing (static, 10-05)

The melee driver's CheckTransitions 0x1249e80 (HeroStateMeleeTweakSync's and the other melee drivers' vf12) is where a
melee move meets the ground. Ported in `port/state/melee_land.cpp` (`msm2/state_melee_land.h`) with HeroStateMeleeLand
(0xb23b6c0: JumpLand with driver vf10-13 0x124fe90 / 0x124fed0 / 0x1250000 / 0x12500e0, vf52 0x1250120 and processor
vf11 0x124f500) and HeroStateMeleeLandIdle (0xb23b7c0: JumpLandIdle with driver vf11-13 0x124f930 / 0x124fa90 /
0x124fc40 and processor vf10 / 11 / 25 / 32 0x124f690 / 0x124f6c0 / 0x124f760 / 0x124f730), and TweakSyncLocal vf27
0x125c110; exe oracle `state_melee_land_oracle` 6,000,000 checks, 0 mismatches. Type ids are crc32_name of the class
names (static initializers 0x13f9e0 / 0x13fb10): MeleeLand 0xce4e34fc, MeleeLandIdle 0xa0a6ac58, MeleeOutro 0xfc3aa5a3.

- On the ground (`!(0 > mover +0x6dc)`) once the clip ended (or past the processor's +0x444), with the driver's +0x180
  bit 2 set, 0x1249e80 requests MeleeLand (stick above 0x99c1820 or mover speed >= 1 m/s) or MeleeLandIdle, both with
  the move +0x150, fall speed, +0x170 and TM stance + 1. Without bit 2 it goes on to vf27, the AnimTransition window
  (0x11a0420) on the ground and the window 0x119fb80 in the air.
- Bit 2 is the move's HeroStateType UseLandingState (+0x2c). In spiderman_default.wam.nodegraph the SwingKick action's
  HeroStateType (WAMHeroStateType_TweakSync) sets only SpeedControls; UseLandingState is written true on 3 Synced
  nodes and never false, its default is false. So the swing kick never requests MeleeLand / MeleeLandIdle: its ground
  contact is vf27 0x125c110 (TM +0xd0 TransitionDodgeToWall 0x11050c0, TM +0x668 TransitionWallGrasp(0.5, 1, 0.8, 1))
  and the window chains.
- MeleeLand's vf52 0x1250120 (JumpLand's CheckTransitions calls vf52 through the vtable at +0x1a0, 0x12e6679 and
  0x12e68a2): after .data 0x99e8018 (0.5 s) in the state JumpLand's Idle; before, with the stick released (or forced),
  MeleeLandIdle with idle 1 and time 0.5 - time in state.
- MeleeLandIdle's check: the jump press with one target and TM +0x148, then (byte 0x99e8014 = 1) TransitionIdle once
  past its time unless the actor's HeroStateIdle component (exact-class lookup) has mode 3, then JumpLandIdle's.
- The lock-on [cache+0x208] is set at both entries (0xfc6630) and cleared at the exits (0xfc5da0), without a null test.

Hosted (HostRun::enterMeleeLanding, HostGround State::MeleeLand / MeleeLandIdle; `melee_land_host`). The kick's own
check (claude-zipkick, docs/log/claude-zipkick.md): HostKickCheck runs 0x1249e80 every kick frame before the step, with
vf27 (TransitionDodgeToWall over the targeting's dodge-to-wall probes, `msm2/dodge_to_wall.h`; TransitionWallGrasp) and
the windows 0x11a0420 / 0x119fb80 (`msm2/transition_window_air.h`); `kick_host`. HeroStateDodgeToWall is hosted
(HostDodgeToWall, [dodge-to-wall.md](dodge-to-wall.md)). Not hosted, named: melee moves (0xfbe2c0), targets, TM +0x138 / +0x148, the WAM attack query 0xfc7740 (the host's
picker holds no move: 0xfc9d20 false).

## Dodge to wall (static, 10-05)

The swing kick's vf21 0x12565b0 arms targeting block +0x14d10 (+0x1503e, config +0x14ec0..+0x14ee4 all defaults; OnExit
clears it). Each frame the targeting update 0x1151b60 evaluates the last frame's probes (0x114d8f0), arms the block
when the hero moves at 3 m/s or more (0x1142eb0: the velocity's direction, range min(speed * 2 dt + 0.25, 2)), and
issues 18 sweeps of 0.4 m (0x114a9b0: from 2, 1.65 and 1.35 m up, along the direction turned 0 / -10 / +10 deg, then
0.75 m higher at 0 / -5 / +5); the late update 0x11520c0 turns their hits into candidates (0x114add0: solid, |n.y| <=
0.6, its normal within 60 deg of against the probe, not across a gap) with 4 probes each (the wall at both sides 0.3 m apart, 0.8 m
down, and a ray 2.4 m down 0.7 m out). A candidate passes when both side sweeps meet the wall within 0.5 m, the low
sweep meets it more than 0.6 m below, and nothing is within 1.2 m below in front; the best by facing (0.99) and
height (0.01) is the target 0x1148660 that TM +0xd0 0x11050c0 turns into HeroStateDodgeToWall (0xb244c70).

## Hunter and web point port (claude-swingkick-hunter, 10-06)

`port/abilities/swing_kick_hunter.cpp` (`msm2/melee_swing_hunter.h`): AimPoint 0xf3d860, AimTarget 0xf3d8f0, Reset
0xf3d7a0, HasResult 0xf3d9b0, Result 0xf3d960, IssueSwingKickAsync 0xf3de10, the results 0xf3ed70 and the batch bodies
0xf3d2d0 / 0xf3d350 over a `HunterEngine` (hero matrix, handle slots, rays, results, batch flags). The IronWhiplash
half (0xf3d9e0 / 0xf3e1e0, aim bits 1/2) is not ported: the batch bodies throw when those bits are set.
`swingkick::WebPoint` = 0x125af80 (TweakSync's web line far end +0x530; mode 0 from the target and the root joint,
mode 1 from the hunter's result, else start + 50 m up with the hunter aimed at start) calling the manager's SetPoint
0x10330e0 through the Engine. Exe oracle `swingkick_hunter_oracle` (all ten functions, random states, 0 mismatches) and replay
`swingkick_hunter_replay` on dev/swingkick-web (2675 issues and results, 751 aims, 114 web points, 0 mismatches; in
one issue the hero moved between the hook's dump and the read, the replay takes that height from the rays).

## What Los Santos must provide

GTA peds as targets (position, velocity, a hit reaction). That is combat-port territory: a GTA version
would detect the ped along the swing arc, play the kick clip and apply a ragdoll impulse.

## Port size

The kick motion is about 1,500 decompiled lines (vf27, vf30 and its three phases, the warp setup, the motion
warp, the integrator) plus the hunter and the melee clip's root motion. The WAM graph pick is not needed: the
host triggers the kick itself (in the air, ped within SwingKickMeleeRange, melee held).

## The web line (claude-swingkick, 10-06)

MSM2 (dev/swingkick-web / -web2): the kick's TweakSync aims MeleeSwingPointHunter at its start (vf27, 0xf3d860(start,
-1, -1)); each frame 0x125af80 takes the hunter's result (24 rays up around the aim point, the highest-closest hit in
front) as the web point +0x530 (mode 2), else start + (0, 50, 0), and sets it as every WebLineEventManager point. The
clip's StartWebLineEvent (0.1 s, kRightHand, WebLineLocationOffset, kSwing) spawns a WebShooterLine that acquires a
kind-2 rope (slot 1, user 5) and moves its far end to the manager's point every frame; StopWebLineEvent (1.2 s) or the
melee exit (HeroStateMeleeBase vf13 -> manager vf3 0x1031fd0) releases it; the line dies 2 s later. The WAM picker
also aims the hunter at the hero every frame of its window (from the windup's entry).
Ported with exe oracles: msm2/melee_swing_hunter.h (`swingkick_hunter_oracle`, `swingkick_hunter_replay`),
swingkick::WebPoint, msm2/web_line_events.h (`webline_events_oracle`, `webline_events_replay`). Hosted:
gta/plugin/src/msm2host/kickweb.{h,cpp} (HostKickWeb; `swingkick_kickweb_replay` 22,946 checks 0 mismatches on
dev/swingkick-web2; kick_host). STAND-IN: the WAM aim's window (windup and kick). docs/log/claude-swingkick.md.

## The air melee's transitions (claude-wam-melee, 10-06)

HTM +0x168 0x1108c30 (all HeroStateType branches), +0x170 0x1108b50, +0x148 0x11083e0 and HeroStateMeleeAirLocal
CheckTransitions 0x1244950 with vf26 / vf28 / vf29 are ported with exe oracles: [../melee-air.md](../melee-air.md).
