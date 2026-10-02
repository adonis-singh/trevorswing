# HeroStateSprintMount and HeroStateSprintMountToVault

The free-run mount onto a ledge: the mount ability 0x1113130 (msm2/state_mount.h) requests it when the hero
runs into a ledge or rail. Both states derive from HeroStateScaledAnimToLedge (docs/re/swing-state-machine.md,
"ScaledAnimToLedge"; port/state/scaled_ledge.cpp), whose clip +0x120 carries the hero onto the ledge point. The
SprintMount layer adds up to three more clips around it and picks them from where the hero comes from.

Port: port/state/sprint_mount.cpp, msm2/state_sprint_mount.h. Oracle: tests/state/sprint_mount_oracle.cpp.

## Classes

| Class | ClassInfo | vtable | size | ctor | notes |
|---|---|---|---|---|---|
| HeroStateSprintMount | 0xb24a1f0 | 0x5459d58 | 0x310 | 0x131a180 | parent 0xb238de0 (ScaledAnimToLedge) |
| HeroStateSprintMountLocal (driver) | 0xb24a2e0 | 0x5459ed8 | 0x2a8 | 0x131ccc0 | parent 0xb2390e0; ctor sets +0x190..+0x1c0 to 0xffff |
| HeroStateSprintMountToVault | 0xb24a4e0 | 0x545a100 | 0x318 | 0x131dc00 | |
| HeroStateSprintMountToVaultLocal | 0xb24a5e0 | 0x545a200 | 0x2b8 | 0x131e100 | |

Batches: processor 0x131a0d0 calls the update 0x131a550(p, dt*[p+0x18]) when flags +0x25 bit 1 is clear and
bit 0 set (ToVault 0x131db40, same update). Driver batch A 0x131cbe0 calls 0x131d2a0, batch B 0x131cc50 calls
0x12193c0 (LedgePath base); ToVault driver 0x131e020 / 0x131e090 the same.

Small virtuals: vf5 dtors 0x131a090 / 0x131db00; vf23 0x131a080 returns 0; vf25 0x131a060 gives the clip rate
limits 0.6 / 2.0 and weight 0.7 (`kSprintMountClass`); ToVault vf26 0x131daf0 writes only out+8 = p+0x310.

## Request data

0x8c bytes for SprintMount (0x131a140), 0xa0 for ToVault (0x131dbb0): the ScaledAnimToLedge data (0x6c), then

| Offset | Field |
|---|---|
| +0x6c | next target point (Vec3), 0 without |
| +0x78 / +0x7c / +0x80 | lead-in, exit and turn clips, used when +0x85 is set |
| +0x84 | markup |
| +0x85 | the clips come from the request instead of the chooser |
| +0x86 | timed: the clip rate comes from the remaining time of the clip playing at entry |
| +0x87 / +0x88 / +0x89 | chooser input +0x21..+0x23 |
| +0x8a / +0x8b | driver +0x28b / +0x2a2 |
| +0x8c / +0x90 | ToVault clips (+0x310 / +0x314) |
| +0x94 | ToVault graph variable 0x6db5aa73 index into [[0xa885c28]+0x20], -1 without |
| +0x98 / +0x9c | ToVault driver +0x2ac / +0x2b0 bit 0 |

## Processor fields (after the ScaledAnimToLedge 0x2d8)

| Offset | Field |
|---|---|
| +0x2d8 | lead-in end time |
| +0x2dc | min(1e30, chooser +0x14) |
| +0x2e0 / +0x2e4 / +0x2e8 | lead-in, turn and exit clips |
| +0x2ec | turn amount, graph variable 0x995ee29c while the turn clip plays |
| +0x2f0 / +0x2f1 | lead-in / turn clip playing |
| +0x2f2 | the exit's first move also closes the gap to the target basis |
| +0x2f3 | the clip rate +0x2cc goes to the current clip next update |
| +0x2f4 / +0x2f5 | without an exit clip and without a next free-run target, exit with 0xe4f6b042 / 0x1ef98d21 |
| +0x2f8..+0x308 | 5 collision ids the camera sweep added to the actor's ignore list |
| +0x310 / +0x314 | ToVault clips |

## OnEnter 0x1318650 (ToVault 0x131da30)

ToVault first copies +0x8c/+0x90 and, with a variant, sets graph variable 0x6db5aa73 on the current clip
(0x28daca0) and the graph (0x28ce990), then jumps to 0x1318650.

1. Base OnEnter 0x121bc90. The clip playing at entry (read before any null check, so one must exist): its
   position `+0x3d0 < 0 ? 0 : (+0x3d8 - +0x3d4)*+0x3dc + +0x3d4`, forward = !(+0x3d4 >= +0x3d8), its hash.
2. Target basis T (0x121cd20). Distance d = xz length to T (robust, m = vmaxss(|dx|, |dz|)), height h = T.y -
   actor y. Graph reset, variables 0x76830dab = d, 0xf6e5e8c1 = h, 0x995ee29c = 0, SetProcFlags(1). Fields
   +0x2dc..+0x308 cleared (+0x2dc = 1e30).
3. Without +0x85: chooser input {hash, d, h, position, ground 10, align 0, next distance -1, next height 0,
   forward, +0x87, +0x88, +0x89}.
   - With a next point (any component nonzero; NaN counts as zero): the xz direction from T to it, its length,
     its height, and align = that direction . the normalized (ledge normal x, 0, z).
   - Ground: a ray from 2 m above to 8 m below the point 2 m beyond T away from the actor (query type 3,
     0x2c00720); on a hit ground = actor y - hit y.
   - vf26 (the chooser), then +0x2e0, +0x2e4, +0x120, +0x2e8, +0x2ec, +0x2dc = min, +0x2f4, +0x2f5 from it.
   With +0x85 the three clips come from the request.
4. Clip setup 0x121c520. Lead-in / turn flags from the clips. Rate = +0x2cc, or with +0x86 the remaining time
   of the entry clip over the frame time (.data 0xc10e6e8, 1.0 below 0.01).
5. Start: lead-in (ProcFlags2(0,0,0) when chooser +0x1a; lead-in end = the first 0xf7b9026f event more than 0.07
   after the layer time, else the layer duration, else the first event), or the turn clip with variable
   0x995ee29c, or the mount clip with the motion warp 0x32d1340. The started clip gets the rate clamped to ±20.
6. 0xfbadc0 on the traversal object, event 0x1cb7fec9 (self), 0xd237ff2f on the ledge entity.
7. Camera target (HeroCameraManager +0x1a8, component 0xae73660): blend +0x364 = 0.25; sweep (query 0xb, radius
   0.25) from the target offset +0x300 on bone 0x6fa4c3e9 at the mount clip's start to the same offset at its
   end, carried by the clip's root motion along the basis toward the world target; up to 5 hit collision ids
   go on the actor's ignore list (+0x2f8). More than 5 hits or a null hit turn camera collision off (0x105f890).
8. The ledge entity's LedgePath collision id goes on the ignore list unless already there. Event 0x516c478f.

## Chooser vf26 0x13198c0

Groups by the entry clip hash set the side and the lead-in. A running entry (0xdfaef7c8, 0xafd5ec47, or any
other clip while mover +0x6dc > 0) inside the mantle window (height 0.7..1.3, distance < 2.5, height + ground
< 5) picks a vault clip (0xa6e83529 / 0x88a63795 low and near, else 0xd01f8b92 / 0xfe51892e) with a chained
exit, or the mantle 0x3b360b5b / 0x157809e7 (max angle 45) when the next target is more than 4.3 away and in
line, or when there is none and request +0x87/+0x88 are clear; camera option 0x100 forces the vault. Outside
the window: height > 0.7 climbs, height below -1 (or NaN) drops (0x228920dd / 0x0cc72261 near, else hang
0x42f12de9 / 0x6cbf2f55), in between steps up with an exit clip. The turn helper 0x131a320 adds a turn clip
(0x7d4e8578 / 0x8741b81b) when the actor faces 60 degrees or more away from the target, quantized to quarter
turns, and can flip the side.

## Update 0x131a550

Applies a pending rate (+0x2f3). Picks the chain exit (+0x2f4). When the mount clip ends this frame and an exit
clip is set, the exit clip starts with the leftover time as rate; exits 0xbdf0055f / 0xeea4bed6 / 0x47ff383c /
0x14ab83b5 first peek at the driver's pending transition (0x3677680 under 0x3678470 on [cache+0xb8]+0x50):
another SprintMount whose chooser would hang, a 0xb2462b0 hang, or a low 0xb247bb0 transition swap the exit for
0xb6b729db / 0x4cb814b8. While the lead-in, turn or exit clip plays, the graph root motion goes to the mover
along the target basis (the exit with the actor's rotated forward, the others with the clip's root rotation
applied to the basis forward); a finished lead-in or turn starts the next clip. Otherwise the ScaledAnimToLedge
update 0x121d320 runs.

## OnExit 0x1319690

Base OnExit 0x121c130, 0xfbad50, camera target blend 0, camera collision on, removes the ledge collision id and
the +0x2f8 ids from the ignore list, event 0xd19994f2.

## Drivers (HeroStateSprintMountLocal 0xb24a2e0, ToVaultLocal 0xb24a5e0)

Port: `SprintMountDriver*` in port/state/sprint_mount.cpp on `SprintMountDriverWorld`. Oracle:
tests/state/sprint_mount_driver_oracle.cpp. Both drivers extend the ScaledAnimToLedge driver (0x190 bytes,
msm2/state_scaled_ledge.h); SprintMountLocal is 0x2a8, ToVaultLocal 0x2b8 (dtor 0x131dfe0). Vtables 0x5459ed8 /
0x545a200. Driver batch A 0x131cbe0 (ToVault 0x131e020) runs 0x131d2a0 with dt * [+0x18] when flags +0x25 has
bit 0 and not bit 1; batch B 0x131cc50 runs the base 0x12193c0.

| Offset | Field |
|---|---|
| +0x190 | 13 collision handles: the wall sweep, then 12 drop probes (0xffff when consumed) |
| +0x1c4 / +0x1f4 | 12 probe hit heights relative to the target (1e30 without a hit) / their distances 0.375 * (i+1) |
| +0x224 | dismount direction: the target basis forward, turned toward the stick by at most maxAngle (proc) |
| +0x230 / +0x234 | wall distance along +0x224 (10 without a hit) / the drop distance |
| +0x238 / +0x239 / +0x23a | drop ahead / deep drop (a probe below -1.75) / probes issued, results pending |
| +0x23c | camera facing modifier handle |
| +0x240 | camera direction at entry, with +0x2a2 projected off the mover up and normalized |
| +0x24c / +0x250 | exit / chain event times (actor events 0x3bff28c9 / 0x372bbe14, 1000 without; 1e30 unread) |
| +0x254..+0x260 | lead-in, turn, mount (over the rate) and exit clip durations, for vf19 |
| +0x264 | camera target point |
| +0x270 / +0x27c | stick direction / magnitude (StickWorldDirection 0x144e060) |
| +0x280 / +0x284 | time since buttons 0xd69724b0 / 0x8eed688b |
| +0x288 | sprint analog held |
| +0x289 | the ledge's LedgePath kind (component +0x87) is not 0, 3 or 6 |
| +0x28a | time in phase is past the processor's tEnd - 0.01 |
| +0x28b | request +0x8a; set by ToVault |
| +0x28c | left through a jump/dismount transition (OnExit then calls 0x11396a0(TM, 2)) |
| +0x28d | request +0x89: 0.2 instead of 0.33 jump button window |
| +0x290 | clip whose event config was read |
| +0x294 / +0x298 / +0x29c | event config clips: exit, idle, path (0 = the tables below) |
| +0x2a0 / +0x2a1 | event config: land with JumpLand / never fall |
| +0x2a2 | request +0x8b: camera facing |
| +0x2a8 / +0x2ac / +0x2b0 | ToVault: vault clip (request +0x90), +0x98, bit 0 from +0x9c |

OnEnter 0x131b150 (ToVault 0x131dce0 runs it, then sets +0x2a8..+0x2b0 and +0x28b): base OnEnter 0x121f490,
clears the fields (not +0x239), reads the camera direction (cm vf15 +0x18, cm is not null-checked), the actor
root as camera target, the path kind, resets the free-run tracker (0xf2edb0) and targets the ledge entity
(0xf32bb0 with the entity id `(word +8 & 0x7ff) << 20 | (dword +0xc & 0xfffff)`) when the request has a markup
and the entity's markup component passes 0xf0f150; resets the hunter (0x10a3130) and calls [cache+0x60]
vf10(0x3b, 2, 0).

Update 0x131d2a0: proc anim to +0x168, the base update 0x1220dd0 (0x1219370, exit time from event 0x3bff28c9,
camera blend vf20 with +0x184, else land read and probe). When the current clip is the mount clip and +0x290
differs, the clip's event config 0x91a6e23c (EntityConfig_FindWingsuit; the HeroParkourTransitionEvent
0x23cbc70, parsed by 0x30a38f0 when the config's first word has bit 0) fills +0x294..+0x2a1; another clip
clears +0x294, +0x298, +0x2a0, +0x2a1 (not +0x29c). The look component aims along the target forward. In the
mount clip without an exit clip, or in the exit clip, the event times fill +0x24c / +0x250. Then TM 0x113a470
(max(0.2, time in state)), the input 0x131d5e0, the previous frame's probe results 0x131d0a0, and new probes
IssueDismountCollision 0x131cdb0: one 0.3 sweep from 1 m above the target 10 m along +0x224, then 12 vertical
sweeps (radius 0.03, then 0.15) from 1 m above to 10 m below, 0.375 m apart. The probe read walks the probes up
to the wall distance: a probe that hits above -0.45 ends a drop run, one below starts or continues it.

CheckTransitions 0x131b6a0 (graph and mover not null-checked), in order: TM 0x1139b70; the tracker's markup
(+0x131 of the tracker target's 0xb1f0c00 component) gates most jump exits; without it, TM +0xa98 and TM +0x2a8
(1, 4, actor forward) leave. Ready means the mount clip (or the exit clip) has finished, by the layer or by one
more step at the clip rate (not for the drop clips 0x0cc72261 / 0x228920dd / 0x42f12de9 / 0x6cbf2f55, vault or
+0x2a1), or the layer time reached +0x24c; [TM+0x50]+0xe38 forces ready. TM +0x178 always wins. Then, ready:
the jump button within 0.33 (0.2) s jumps (TM +0x2a8 with a SwingJumpData, f10 = 6 without sprint); TM +0x3e0
mask 2 | (button B within 0.5 s) | 4 with sprint; a path ledge (+0x289, stick < 0.05, no sprint, TM+0x7c4 bit 0
clear, component +0x78 bit 16 clear) takes TM +0x6d8 with the path clip; the probe results; at the chain time
TM +0x6f0 then TM +0x68 idle; TM +0x358 (the markup component), +0x348 twice, +0x350, +0x310 (dismount
direction). When not standing on the ledge (height of the actor root over the ledge point < 0.35, ground below
for the jump clips 0x157809e7 / 0x3b360b5b) and no drop ahead (or proc +0x2a1): from a drop clip or with +0x2a0,
JumpLand (0xb246af0, clip +0x294, graph variable 0xf6e5e8c1, the mover velocity's speed along up) or TM +0xb0
with the velocity off the mover normal; else TM +0x6e8 or TM +0x70 with the exit clip table. Finally, once the
clip is done: TM +0x68 idle when standing, the dismount jump 0x25270fc4 (0xf0c150(7, 5)), TM +0x320 dismount
twice around TM +0x68 (distance min(drop, 3) when the drop is past 1.1, else min(drop, 0.85)), and TM +0xb0(0).

Clip tables: path clip 0x144d010, exit clip 0x144d0b0 (type 3 with the clip, 1 without), idle clip 0x144d1b0.

ToVault CheckTransitions 0x131dd40 (the current clip is read without a null check): waits until the clip has
less than half a frame left, TM +0x178, then requests 0xb24ba40 (data 0x133d560: +0x30 clip, +0x34 +0x2ac, +0x38
bit 0 = +0x2b0, bit 1 = +0x2a2) with, for +0x2a2, +0x24 = normalize(SlerpDir(+0x240, -mover up, 0.15 or 0.3 with
+0x239)).

OnExit 0x131b5c0: releases the camera facing modifier when cm +0x220 still matches +0x23c, base OnExit
0x121f740, tracker reset, look off, TM 0x11396a0(2) after +0x28c, [cache+0x60] vf11(0x3b, 2).

vf19 0x131c500 (camera motion, graph null-checked): the clip's bone 0x6fa4c3e9 at its current time (or the actor
root). The vault variant puts the camera target there and, with +0x2a2, updates or creates the facing modifier
(FollowModifierTargetFacing 0xae74670, 0x9ad7c0 / 0x105fce0) toward the slerped direction. Otherwise the
durations fill once (+0x25c zero), and the camera target moves to the target basis in xz at the bone height by
dt / remaining time of the clip sequence (0 while a turn clip is pending in the lead-in or turn).

## VaultDismount

The drop down the far side of the wall after ToVault. Port: port/state/vault_dismount.cpp,
msm2/state_vault_dismount.h. Oracle: tests/state/vault_dismount_oracle.cpp (all callees stubbed, Mat4_Mul and
0x1134ec0 real; `state_vault_dismount_oracle`). Host: gta/plugin/src/msm2host/vaultdismount.cpp.

| Class | ClassInfo | vtable | size | notes |
|---|---|---|---|---|
| HeroStateVaultDismount | 0xb24ba40 | 0x545b478 | 0x138 | data 0x133d560 (0x3c) |
| HeroStateVaultDismountLocal (driver) | 0xb24bb50 | 0x545b580 | 0x180 | |

Processor OnEnter 0x133cf90: request +0x30 clip (Request with -1), +0x34 sweep radius (0.2 when negative), the
entry position as landing point, exit time event 0x3bff28c9 and release time event 0xaf644be4 (else the exit
time) of the clip, 0x119e8f0(bit 0, 1, 1), flags bit 2 (sweeping), tracker fall mode 3, traversal enter,
message 0x9d031696. OnExit 0x133d230: 0x119e8f0(0, 0, 0), traversal exit, message 0xb2bf1846.

Batch 0x133d320 runs UpdateCollision 0x133d710, then moves by the frame's root step in the actor frame with its
height scaled: step.y = (land.y - y) * |root step y| / |root y left to the release| (1 when that is under 0.001).
UpdateCollision reads last frame's sweeps when the wall one is ready: a wall hit limits the forward distance to
its distance along the actor forward minus 0.4; a ground hit becomes the landing point. Then the root motion
from the frame's start to the release time (100 without one), the release (flags bit 1, 0x119e8f0(0, 0, 0),
sweeping off) once the clip passes it, and while sweeping a 0.3 sweep from 1 m above the actor along the forward
by the root's forward motion, and a radius sweep 10 m down from the point min(that, wall distance) ahead. The
first ground hit sets graph variable 0xf6e5e8c1 to the drop height along actor up.

Driver OnEnter 0x133de80: camera target (cm vf+0x120 +0x30), cm +0x80 = 3, +0x84 = 2, target at it without
blend, camera direction, request bit 1 (camera facing) and dir, then ClipConfig 0x133e4f0: exit 0x3bff28c9 and
idle 0x372bbe14 event times, move exit when the clip has the release event and its HeroParkourTransitionEvent
is not a jump land; the event's move / idle outro clips. It registers the camera callback 0x133e700 (key
StateUpdateCameraCallbackEvent [0xba5b4d0], flags 0x10101), which runs in the camera manager update.

CheckTransitions 0x133e050, once the layer reaches the exit or idle time or is done: without move exit and with
MoverStandard +0x716 clear, JumpLand (0xb246af0, move outro, stick above 0.02) or JumpLandIdle (0xb250bc0, idle
outro), with +0x45 / +0x33 = 2 when the look component's hash 0x1097d70 is 0x248b72be, else 1; then fall (TM
+0xb0) when done. With move exit: TM +0x70 (type 2 with a move outro, else 1) at the exit time or done, TM
+0x6f0 strafe, TM +0x68 idle with the idle outro, TM +0xb0 when done. OnExit 0x133dfe0 releases the facing
modifier when cm +0x220 still matches. Batch 0x133e410: TM +0x9c = max(0.2, time in state).

Camera 0x133e700 (dt from +0x138): the target follows bone 0x6fa4c3e9 at the clip time in xz; after 0.1 s in
the state its height eases to the landing height by dt / time left to the exit event. With the facing bit, the
facing modifier is updated or created toward dir.

## Recordings

harness/hook/specs/testset/sprint_mount.spec hooks the 11 state functions (sm_*) and every engine callee of both
worlds, limited by `callers` to the state code: processor 0x1318650-0x131b11b and 0x131da30-0x131dcaf (smp_*),
driver 0x131b150-0x131d83a and 0x131dce0-0x131dfd4 (smd_*), plus the base update 0x1220dd0 for the three calls
that return into it (0x1219370, 0x3256ed0, 0x1220ba0; the camera blend vf20 and 0x1220840 are tail jumps). The
driver update hook is 0x131d2a0, called by both batches A (0x131cbe0, ToVault 0x131e020) with dt already scaled;
it ends with a tail jump to IssueDismountCollision 0x131cdb0, so the hook's post record follows the probes. No
other call leaves the four ranges by a tail jump. The processor update's pending-transition peek calls the
driver's vf12 (CheckTransitions) through the SprintMountLocal component, so sm_dcheck also appears nested in
sm_pupdate. Replay test: tests/state/sprint_mount_test.cpp (`state_sprint_mount`).
