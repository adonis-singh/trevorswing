# Notes: Insomniac talks and interviews on Spider-Man traversal

Sources (summarized, not transcribed):

1. Doug Sheahan, "Concrete Jungle Gym: Building Traversal in Marvel's Spider-Man", GDC 2019
   ([GDC Vault](https://www.gdcvault.com/play/1026422/Concrete-Jungle-Gym-Building-Traversal),
   [YouTube](https://www.youtube.com/watch?v=OEaGEaCUq3g)). Main source; describes the 2018 game.
2. Doug Sheahan, "Higher, Faster, Farther: Evolving Traversal in Marvel's Spider-Man 2", GDC 2024
   ([GDC Vault](https://www.gdcvault.com/play/1034283/Higher-Faster-Farther-Evolving-Traversal);
   write-up: [Game Developer](https://www.gamedeveloper.com/programming/how-spider-man-2-s-traversal-physics-sling-a-faster-superhero-fantasy)).
   No public transcript found; the write-ups only cover web wings (gravity, lift and drag model with
   simplified fixed coefficients; deploy changed to a single Triangle tap) and higher speeds.
3. Ryan Smith interviews on Game Developer:
   ["Don't mean a thing if you ain't got that swing"](https://www.gamedeveloper.com/design/don-t-mean-a-thing-if-you-ain-t-got-that-swing-in-i-spider-man-i-)
   and ["Making Insomniac's Spider-Man do what a spider can"](https://www.gamedeveloper.com/design/making-insomniac-s-i-spider-man-i-do-what-a-spider-can).
4. [jb siraudin, "The almost unintentional dolly of Insomniac's Spidercam"](https://jbsiraudin.github.io/blog/spiderman-dolly/)
   (camera analysis of the GDC 2019 talk).

The right-hand column maps each idea to names found in `Spider-Man2.exe` (strings, RTTI). These are
leads, not verified behaviour: MSM2 (2023) evolved the 2018 system and the port must follow the binary.

## Attach-point selection

| Talk says | Binary lead |
|---|---|
| Raycast arrays were tried first and dropped (50 m lines left 20 m gaps, missed corners and trees). | `Hero::SwingCollider::IssueSwingLineTest` still exists: a final line test on the chosen point. |
| Buildings are wrapped in hand/procedurally placed **box volumes** ("markup"); volumes are collected from a cache-friendly **sphere database**, processed face by face, and only then one raycast finds the real point on the geometry. | `SwingHintVolume`, `SwingPushVolume`, `SwingUnderVolume`, `SwingVolumeDynamicHeight`, `SwingCornerMarkup`, `HeroSwingSetupVolume`, `GameplayBuiltVolumeSystem<SwingHintVolumeBuilt>`, `VehicleSwingHintVolumeData` (traffic). |
| Volumes were generated with Houdini for buildings; prefabs carry markup for props (trees, towers). Designers can set custom swing parameters per volume. | Volume `...Prius` classes (serialized config variants). |
| Point query runs as a background job; ~2 ms on PS4 in dense areas. | `SwingPointHunter` (a `Component`), `IssuePotentialValidationTests`, async tests. |
| Ideal point = stick input direction (the player picks a direction, not a point) + **ideal slope** + **ideal line length**. | `SwingPointParameters`, `SwingSetupConfig`, `SwingAngleMin/Max`. |
| Per face, two candidates: the point **closest** to the ideal point, and the **ray point** along the ideal line clamped to the face bounds. They are **blended** by how the input direction relates to the face normal (closest point for swinging parallel to a face, ray point for swinging at it). | |
| The blended point is shifted (usually up) toward the ideal slope for a consistent rhythm. | `SwingFloorDropMax`, `SwingFloorOverMin/Max`. |
| **Scoring**: weighted sum of (a) face normal vs input direction (prefer swinging parallel to faces), with snapping to nearby **edges/corners** and a **corner bonus** when it helps a turn; (b) angle between input direction and direction to the point; (c) line-length falloff around the ideal length; (d) slope falloff around the ideal slope. Highest score wins; weights are tuning data. | `TurnSwingAttachPoint`, `HeroSwingCornerTargeting`. |
| An attach point must be a minimum height above the hero; the **simulation** attach point may secretly rise above the building edge so lines are available sooner near rooftops. | |

## Swing physics (on the line)

| Talk says | Binary lead |
|---|---|
| Pendulum with mass 1: gravity split into parallel and perpendicular parts, tension along the line; the parallel gravity part cancels against part of tension. Tension + perpendicular gravity are applied to velocity. | `SwingMotionParameters`, `SwingMotionGravityParams`. |
| **4 sub-iterations per frame** (about 120 Hz at 30 fps). | Look for a loop of 4 in the swing update. |
| Line stays taut; once shortened it generally does not lengthen (slow restoration of lost length only). | `SwingRopeConfig`. |
| On attach, incoming velocity is **blended toward the arc tangent a little each iteration** instead of snapped. | `SwingEngageConfig`. |
| Steering = accelerated **rotation of the total velocity**; turn rate scaled by position in the arc (more at the trough, less at the apexes) and by turning toward vs away from the attach point. | `SwingMotionTurnParams`. |
| Speed: a **horizontal terminal velocity** per swing derived from fall speed (never reduces incoming speed); only horizontal speed is capped. Streaming limit: about 30 m/s average over 10 s (2018). | `SwingMotionSpeedParams`, `SwingSpeedMin/Max`, `MinSwingSpeed`. |
| **Variable upswing gravity** from current speed and arc position, for consistent release timing. | `SwingMotionGravityParams`. |
| Assist: the **simulation pivot is moved away from the wall** (visible attach point stays), blended back over time or while turning, so players can swing straight. | |
| Assist: forward/side collision probes nudge steering and damp it near gaps. | `SwingCollider::IssueLookAheadTests`, `IssueWallPlantTests`. |
| Assist: **line shortened slowly** to clear an upcoming rooftop (scan ahead for max height). | |
| Assist: **swing floor**: ground height from collision; vertical motion on the downswing is scaled to stay above ground. | `SwingFloorDropMax`, `SwingSetupGround`. |

## Release and jump

| Talk says | Binary lead |
|---|---|
| Two exits: **release** (simpler, quick follow-up) and **jump** (more height and speed). | `HeroStateSwingJump`, `SwingReleaseParameters`, `SwingJumpConfig`, `HeroWebSwingReleaseEvent`, `HeroWebSwingJumpEvent`. |
| Exit direction follows the release point on the arc (release low = speed, late = height). | `SwingReleaseMomentumData(Point)`, `SwingExitAngleModData`. |
| Shipped model is "free release": **fixed gravity per release point**, otherwise only line velocity (the earlier metric-driven height/time-to-peak model was dropped). | `SwingReleaseGravityData`, `SwingReleaseGravityPoint`, `SwingReleaseVertBoostData`, `SwingReleaseHorzBoostData`. |
| In-air steering was made much faster; large drag when pulling back on the stick. | `SwingDragParams`, `SwingDragItem`. |

## Animation (for the retargeting workstream)

- The arc is split into **downswing** and **upswing** clips, animation time driven by arc position;
  the **kick** at the trough is triggered from an estimated time-to-trough and played at full speed.
- Swing intros are blended by arc angle and end pose-matched to the swing; partial animations align
  body and arms to the web line. Animators can mark jump clips to choose custom sling intros.
- Binary leads: `HeroSwingAnimConfig`, `HeroSwingAnimDef`, `HeroSwingAnimCondition{TroughTime,FallSpeed,FallMode}`,
  `HeroSwingAnimWeightModifier*`, `SwingIntro_{Lt,Rt}_{1H,2H}`, `SwingAnimParameters`.

## Camera

| Talk says | Binary lead |
|---|---|
| Not a velocity-follow camera: the hero "drags" a camera boom using a predicted position. | `FollowCameraUserSwing`, `HeroSwingCameraConfig`. |
| Pitch roughly follows the arc: flattened on the downswing, exaggerated on the upswing. | `SwingCameraPitchData`, `Swing angle to target max down/up tilt`. |
| Hero screen position moves down then up over the swing. | `SwingCameraYOffsetData`, `YOffsetDownSwingGain/Damp/Speed`, `YOffsetUpSwing*`. |
| Roll when turning, scaled by line angle and turn speed (accessibility option). | `SwingCameraRollData`, `AccessibilitySwingCameraConfigSet`. |
| **FOV and follow distance** increase with speed; sudden speed changes go to follow distance; explosive moves spring the camera back. | `SwingCameraFOVData`, `SwingCameraZOffsetData`, `SwingCameraDiveData`, `SwingCameraSwingJumpData`. |
| One unified speed-driven FOV/distance model across all traversal moves. | `HeroSwingCameraConfigSet`, `HeroSwingCameraOverrideAction`. |

## Web-zip and point launch

- **Point launch** replaced the rigid "web tunnel" move: zip to a point on top of an object and
  spring off with a big jump, enterable and exitable from any direction.
- Later merged: point launch works on all **edges**, merged with zip-to-perch, on a single trigger
  input space; zip-to-wall became a separate mode so targeting would not conflict.
- **Web-zip** is described as a move to help connect swings in areas with low buildings (Smith).

## Tuning data

- Swinging is fully parameterized by a config data set; duplicates re-parameterize swinging for
  interiors and boss arenas (`SwingSetupStandard`, `SwingSetupGround`, `SwingSetupIndoor`,
  `SwingCameraConfigIndoor`, `HeroSwingSetupVolume` switches sets by region).
