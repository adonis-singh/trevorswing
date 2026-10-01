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
| HeroStateSprintMountLocal (driver) | 0xb24a2e0 | | 0x240 | 0x131ccc0 | parent 0xb2390e0; ctor sets +0x190..+0x1c0 to 0xffff |
| HeroStateSprintMountToVault | 0xb24a4e0 | 0x545a100 | 0x318 | 0x131dc00 | |
| HeroStateSprintMountToVaultLocal | 0xb24a5e0 | | | 0x131e100 | |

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
