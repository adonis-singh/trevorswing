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

## Not located yet

The per-frame update chain (camera manager -> gameplay director -> follow-ped camera update -> frame), the
director's blend into its frame, the camera's collision, the control helper's look input. The probe
`gta-re/hook/specs/camera.spec` + `gta-re/pads/camera_probe.pad` (write watchpoints on the director's frame) names
the writers.
