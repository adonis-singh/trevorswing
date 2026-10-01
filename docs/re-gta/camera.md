# GTA V gameplay camera (camera-port, Phase 2 row 7)

GTA5_Enhanced.exe 1.0.1158.13, RVAs. Static facts are from the runtime dump (`gta-re/trace.py`, `xref.py`).

## Class ids

RAGE camera classes carry a class id struct `{self pointer, joaat(lowercase class name)}` in `.data`. A class's
vf1 returns it; IsA checks are `vf 0x28(obj, &id)`. The table (`.data`, found by scanning for self-pointing
structs whose hash is the joaat of a known class name):

| id | class | id | class |
|---|---|---|---|
| 0x286bfe8 | camGameplayDirector | 0x286baa8 | camCinematicDirector |
| 0x286c0e8 | camFollowPedCamera | 0x286c0f8 | camFollowVehicleCamera |
| 0x286c0b8 | camFollowCamera | 0x286bff8 | camThirdPersonCamera |
| 0x286c0d8 | camFollowParachuteCamera | 0x286c068 | camThirdPersonPedAimCamera |
| 0x286c150 | camCollision | 0x286c160 | camControlHelper |
| 0x286c140 | camCatchUpHelper | 0x286c218 | camLookAheadHelper |
| 0x286c228 | camLookAtDampingHelper | 0x286c1f8 | camHintHelper |
| 0x286c208 | camInconsistentBehaviourZoomHelper | 0x286c278 | camThirdPersonFrameInterpolator |
| 0x286c1d8 | camFrameInterpolator | 0x286c258 | camSpringMount |
| 0x286bf88 | camBaseCamera | 0x286bf98 | camBaseDirector |
| 0x286c308 | camReplayDirector | 0x286c388 | camScriptedCamera |

## Directors

- The directors are in the list `[.data 0x2e977d0]` (u16 count `0x2e977d8`). 0x15e170 picks each one by class id
  into a global: camGameplayDirector `[0x2e97778]`, camCinematicDirector `[0x2e97760]`.
- The gameplay director's frame: +0x220 position (GET_GAMEPLAY_CAM_COORD 0x1be0190), +0x250 fov
  (GET_GAMEPLAY_CAM_FOV 0x1be0240). Getter 0x15f0d0 returns the director.
- SET_GAMEPLAY_CAM_RELATIVE_HEADING 0x1be0310 -> 0x1bdbd60: wraps the angle (degrees to radians, into
  [-pi, pi)), writes director +0x688 and sets +0x6c8 = 1. When the director `[0x2e9e728]` (getter 0x15ee00,
  probably the dominant rendered one) is the camCinematicDirector, it also sets the cinematic director's camera
  +0x2c0 (0x164f00: when it is a camCinematicMountedCamera and `[[+0x230]+0x164]` is set) +0x4fa bit 1 and +0x444.

## camFollowPedCamera

- vtable `.rdata 0x249faa0` (80 slots; the qword before it is the stripped RTTI slot), found through its class id
  getter 0x27d5b0 (`lea rax, [0x286c0e8]; ret`, slots 0 and 1). The vtable after it, 0x249fd30, belongs to
  another follow camera with getter 0x27d720 and shares the camFollowCamera / camThirdPersonCamera base slots.
- Slots camFollowPedCamera overrides (largest): vf75 0x20d7a0 (2.9 KB), vf60 0x1d1630 (2.7 KB), vf29 0x211ec0
  (2.2 KB), vf58 0x215290 (1.3 KB), vf55 0x1cdbe0 (1.3 KB), vf31 0x212dd0 (1.3 KB), vf43 0x214020 (1.2 KB).

## Per-frame update

From write watchpoints on the director's frame and the follow camera during `gta-re/pads/camera_probe.pad`
(session cam_probe, Trevor on foot at Legion Square; every write on the game's main thread):

- 0x2716d0, the camera manager, loops over the director list and calls 0x1b01c0(director, frame out) for each
  (at 0x2719a2), then blends the frames it returned by the directors' weights (+0x2d8 / +0x2e0).
- 0x1b01c0 is camBaseDirector's update: copies the frame passed in to +0x100 (0x15e6e0(dst, src) copies a frame),
  then vf11 (0x58), vf12 (0x60), vf13 (0x68), copies its frame +0x1e0 to the out frame unless +0x2e7 or
  +0x2e0 == 3, then vf14 (0x70).
- vf11 0x1b3b20 (camGameplayDirector) updates the active camera: from 0x1b47e4 into 0x166d82 -> 0x20fef1, which
  writes the follow-ped camera's +0x60 (at 0x1c6319) and +0x400 (0x1c62df); 0x166de7 then copies a frame into the
  camera's frame +0x100.
- vf12 0x1bc780 builds the director's frame +0x1e0: 0x1bc7c2 copies the camera's frame (position +0x220 at
  0x15e6ff, fov +0x250 at 0x15e73e, the matrix rows +0x200 / +0x210 through 0x318ea / 0x31908), then
  0x1bc80b -> 0x1aea32 -> 0x225791 adjusts the fov (0x2261e7).
- Frame layout: +0x00 matrix rows, +0x40 position, +0x70 fov.
- The follow-ped camera's +0x60 and +0x400 hold positions before its frame (+0x60 the pivot, +0x400 the
  collision-tested position, to be confirmed by the held-call replay).

`gta-re/hook/specs/camera.spec` cam_director holds 0x1b01c0 for the gameplay director only; the replay
(tse_camera_replay) runs it on the held call.

## Not located yet

The camera's collision, the control helper's look input, which of vf11's 52 callees run on foot (the held call's
trace).
