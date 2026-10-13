# Web lines in MSM2's melee moves (claude-weblines, 2026-10-12; round two the same day: the cine web read and hosted, sections 4 to 8)

Marks: **[exe]** read in the exe (IDA / Hex-Rays, or the port that was checked against it), **[install]** read in the install's assets (clip events
through `assets::ClipEvents`, `assets/msm2lib`), **[take]** seen in a recording, **[inferred]** concluded, not read. Scripts and numbers were
produced in `data/scratch/claude-weblines` (deleted; the recipes are in the last section).

## 1. What the user's side by side shows, and what MSM2 has three kinds of

The hero's combat clips make web strands visible in three different ways. Only the first is the web line system the traversal and the strike use.

| kind | event(s) in the hero clip | what draws it | in finishers |
|---|---|---|---|
| web line | `StartWebLineEvent` 0xc2b52c3b, `StopWebLineEvent` 0x430d2232 | the hero's `WebLineEventManager` -> `WebShooterLine` -> a rope of the hero's rope manager (the traversal's rope) | Kill_v25, 20+ other finishers, ~230 combat clips, many combo / yank / dodge-counter clips **[install]** |
| cine web | `AnimSpawnActorEvent` 0xe2ee0df5 with `Actor equipment/projectile/proj_web_cine/prop_web_1.actor` (or `prop_web_2`), `DriverName Kill_v23_01` .. | a spawned skinned prop animated by a clip of its own (`<hero clip>_web01 .. 04`), aligned to the guest by its SyncedAnimPropAlign (section 4) | **Kill_v23** (4 spawns), Kill_Air_To_Ground_v1 (`aggro_melee_killhit_webkick_spiderman`: prop_web_1 and prop_web_2 at 0.103 s), 113 + 4 spawns in all **[install]** |
| prop web | `AnimPropActionEvent` (`ActionType kAttachLocator`, `PropName Prop_WebLine1` / `Prop_WebLine2`) and the clips `aggro_kill_hit_webwhip_webl` / `_webr`; the synced anim's `SyncedAnimWebShowEvent` / `HideEvent` (`WebIndex`: "make sure it lines up with the web that actually has an animclip for this anim", reflect.tsv) | a synced-anim prop (`prop_web_syncedanim.actor`) | **Kill_v6** (webwhip: `AnimPropActionEvent` at 0.153 s and 0.800 s), 78 + 1 Show / Hide events **[install]**; the mechanism is not read **[exe: not read]** |

The brief said Kill_v23 "has `StartWebLineEvent`": it has none (all 26 events of `kill_v23_spiderman` decoded, section 3). Its webs are the cine web.
Decoded counts over every hero clip (`*spiderman*`, Peter and Miles): 795 StartWebLineEvent, 672 StopWebLineEvent, 233 AnimSpawnActorEvent (113 of prop_web_1,
the rest symbiote tentacles and props), 78 SyncedAnimWebShowEvent **[install]**. The 174 / 133 of the brief count the 2,509 combat clips of Peter.

## 2. The web line system

**[exe]** (the port: `port/webline/events.cpp`, `msm2/web_line_events.h`, exe-oracle checked; sources of the addresses are in those files)
- `WebLineEventManager` (ClassInfo 0xb21e980, 0x168 bytes, vtable 0x5427ff0) is a hero component. Its init **0x1031e60(manager, init)** (decompiled here): the
  location template (+0x58) gets the entity `init[0]` (the first target; `0x11610d0`) and attach index 0 (`0x1161130`), `entities[0..1]` (+0x48) the targets,
  count `min(init[2], 2)` (+0x50) and the four flag bytes `init[12..15]` into +0x54 single, +0x55 keep, +0x56 attach points, +0x57 synced; it registers the handlers
  **0x1032d90** (StartWebLineEvent) and **0x1032e70** (StopWebLineEvent).
- The **melee manager** creates it at every move's start: 0x10b87a0 -> `0x28a42c0(hero, WebLineEventManager, init {targets (first two of the move's target list),
  count, +0xf = 1})` (`port/melee/manager.cpp`: `g.webEvents = e.WebLineEvents(targets, n)`), so a melee move's manager has single 0, keep 0, attach points 0, **synced 1**
  (the oracle logs `n | 1 << 56`). `EndMove` removes it (0x29bd730) and its vf3 0x1031fd0 stops every line of both rings.
- 0x1032d90 (Start): hand HandType (enum 1d9b2bb0: kDefault 0, kRightHand 1, kLeftHand 2, kBothHands 3, iron arms 4..7). Hands 2 / 3 spawn a line on slot 0 (left, ring 1),
  hands 0 / 1 / 3 on slot 1 (right, ring 0); before a spawn the side's ring is stopped unless `keep` (a new line on a side replaces the old one); `single` limits a side to
  one line. 0x1032d90 returns when the event's clip entry is dead (0x3258280).
- 0x1032350 (Spawn) makes a `WebShooterLine` component (ClassInfo 0xb21ea90, 0xf0 bytes), copies the manager's location template, sets the rope kind (**kSwing 2, else 5**
  = kWebShooter) and applies the event's **OverrideLocation** by its type: none / `WebLineLocationBase` (the template: the first target's entity), `WebLineLocationDefault`
  (an entity), `WebLineLocationLocator` (a joint or locator of an entity, or of its attached entity when `TargetType` is kTargetWeapon), `WebLineLocationOffset` (the
  event's point plus an offset), `WebLineLocationWebEndJoints` (the hero's own webEnd joints). The entity is `0x10320a0(index)`: with `synced` and the hero's
  SyncedAnimManagerGame the participant's entity (`0x36a0940`), else `entities[index - 1]` (0 the hero).
- `ParticipantType` (+0x28, enum 19aa8603: kHost 0, kGuest1 1, kGuest2 2) **defaults to 1** (vf10 0x20f5470 of WebLineLocationLocator stores 1 at +0x28, read here;
  WebLineLocationDefault's is the same shape **[inferred]**). `LocatorName` (+0x30, its CRC at +0x3c) is the joint, `TargetType` (+0x40, enum 702a8b19: kDefault,
  kTargetWeapon) the attached flag, the Offset's X / Y / Z at +0x50.
- Attach 0x1034080: HeroWebFireEvent (the shot's sound and effects), then `0xaac7a0` acquires a rope (kind 2 or 5, slot = the hand, user 5 / 7 | 0x10, f984 0 / 1 / 2) of the
  hero's rope manager; each frame `0x1033490` (Update 0x1034e00) puts the rope's far end on the location: a point -> `0xab51d0`, an entity -> `0xab5290` (its point), a joint ->
  `0xab5230` (entity, joint). Stop (0x1034720) releases the rope (`0xab25e0`, handle kept) and the line dies **2 s** later.
- The near end is the rope manager's hand slot (igLoc_*_webEnd of the hero's pose; the host feeds them for every move: `webs_.update(hands)`), the line's width, sway and end
  cone are the rope's own (`msm2/webline.h`): the thickness and material are the **rope config of the kind** (`HeroSwingConfig`), not the event's, unless the event names a
  `RopeConfig` asset (zip / perch / wall-run clips: `RopeConfig_PerchToPerch`, `ropeconfig_zip_fastfade`, `ropeconfig_wallruncrest`, `crimes_ski_rope_config`;
  none in the finishers' events decoded here) **[exe: port; install]**.
- The two handlers are the only receivers of the events for a hero. `StartWebLineEvent.TargetLocatorOverride` appears in payloads (45 events) but is not a member of the
  class (reflect.tsv lists Frame .. RopeConfig at +0x158): the loader ignores it **[inferred]**.

## 3. Event payloads (install)

`StartWebLineEvent` fields **[install]**: `HandType`, `OverrideLocation {Type, Obj}`, `OverrideRopeType`, `RopeConfig`. Over all 795: location none 560, Locator 106,
WebEndJoints 59, Base 28, Default 27, Offset 15. Locator names: igLoc_shoulder_r 13, igLoc_shoulder_l 12, igLoc_head 11, igLoc_chest 9, igLoc_spine_B 7, igLoc_Chest 6, a_body 6, then
a long tail. ParticipantType: kGuest2 5, kHost 4, kGuest1 3 (the rest default to 1). A null `OverrideLocation` (560) is the manager's template: the first target's bounds centre
(`LocationPoint` falls to the entity object's +0x40).

Decoded events (times: u16 / 65535 x the clip's duration; clips are 30 fps and the events sit on frames):

| clip | events |
|---|---|
| `aggro_kill_v25_spiderman` (3.567 s) | Start kLeftHand 0.133 s (frame 4) Locator `igLoc_head` kGuest1; Start kRightHand 0.167 s (5) same; Stop kLeftHand 0.367 s (11); Stop kRightHand 0.400 s (12) |
| `kill_v23_spiderman` (3.333 s) | no web line event; AnimSpawnActorEvent prop_web_1.actor `DriverName` Kill_v23_01 at 0.523 s, _02 at 0.553 s, _03 at 1.556 s, _04 at 1.562 s (the others of its 26 events: sounds, SyncedAnimConnect 0.356, Impact 1.774 (kImpact_Extreme, igLoc_toe_l, kPunch), Release 2.669) |
| `aggro_melee_killhit_webkick_spiderman` (1.667 s) | AnimSpawnActorEvent prop_web_1 at 0.103 s and prop_web_2 at 0.105 s, `UseJointLocatorRotation`, no driver |
| `aggro_kill_hit_webwhip_spiderman` (Kill_v6, 3.967 s) | no web line event; AnimPropActionEvent kAttachLocator Prop_WebLine1 at 0.153 s, Prop_WebLine2 at 0.800 s (prop web) |
| `aggro_kill_popup_spinkick_spiderman` (Kill_v11) | none |
| the yank / kick-throw clips (`aggro_webyank_*`, `aggro_dodge_flipover_kickthrow_*`, `aggro_melee_jumpoff_yank*`) | 1-2 Start (HandType, mostly null or `{WebLineLocationBase}`) and a Stop each; hosted by HostSyncedThrow / the strike, not by the manager of this document |

Hero finishers with a Start / Stop pair **[install]** (counts Start/Stop): aggro_kill_v24 1/1, v25 2/2, launch_slam (Kill_v13) 3/3, wing_tear 3/3, triangle_combo 2/2, flyingknee 2/1,
flipkick_webpull 2/2, backflip_necktoss 1/1, flip_kicka 1/1, lamistica 1/1, hit_webslam02 3/2, multikill_2thugs_* 2/1 and 3/2, symbiote heavy 2/2 and 4/4, scream 2/1,
melee_combat_finisher 3/2, nonlethal_finisher_01 2/1, meteor / dropkick / webyank finishers, and the stealth takedowns (`aggro_stealthkill_*`, `stealthstrike_*`). Cine webs: Kill_v23,
Kill_Air_To_Ground_v1, aggro_finisher_26 / lizard_ground / kraven_1 / boss_venom_1, kill_beetle / symbiote_heavy_v1 / symbiote_v1 / wraith, aggro_kill_v20.

## 4. The cine web (round two: read in the exe)

### 4.1 The spawn: the hero's AnimSpawnActorManager **[exe]**

- `AnimSpawnActorManager` (ClassInfo 0xad69160, 0xf88 bytes, vtable 0x52fbd98) is a component of the hero. Its vf7 **0x3bb0e0** keeps the handles of the hero's
  AnimControllerComponent (+0xf50) and StaticStateMachine (+0xf54) and registers **0x3bbff0** for AnimSpawnActorEvent (0xe2ee0df5). Its entries are 0x78 bytes at
  +0x48 (count +0xf48).
- 0x3bbff0 fills an AnimSpawnActorSpawnData from the event (Actor, the LocatorOrJoint hash, the DriverName hash, the flag bytes +0x180 .. +0x184, the two behaviour
  objects +0x188 / +0x198) and spawns the actor (0x34c63b0, callback **0x3bb8c0**), unless an entry of the same Name already lives (then only **0x3bc820**, the
  DelayDestroyActorBetweenStates case).
- 0x3bb8c0: the actor is created (0x34c6230) at the hero's object matrix, or with a LocatorOrJoint at that locator's (0x2b15fe0) or joint's (0x2b15dc0) matrix times
  it; its owner becomes the hero (0x2dbbe30: what the prop's align reads back through 0x2dbbde0); a free entry takes it and 0x3bc820 sets it up.
- 0x3bc820: the prop's driver is the event's DriverName, else the hero driver that sent the event; entry +0x72 gets bit 0 MatchParentTiming, 1 MatchParentRate,
  2 DelayDestroyActorBetweenStates, 3 UseJointLocatorRotation; the two behaviours are copied; the actor is attached to the hero through the component at the hero's
  HeroPointerCache (0xb1f26d0) +0x58 (**0x36e6bb0**(.., actor, locator hash, flags); bit 4 of +0x72 when it took it: the manager then leaves the actor's transform to
  it); the driver is requested on the prop's anim component (0x28c7080). The attachment's own math is **not read**; with no LocatorOrJoint the event's text says the
  root of the parent actor.
- The event's defaults (its init **0x20ff7d0** writes 0x00000100 at +0x180): UseJointLocatorRotation 0, **MatchParentTiming 1**, MatchParentRate 0, DelayDestroy 0,
  LogicalOwnerIsHero 0; FinishAnimBehavior and InterruptedBehavior both default to **AnimSpawnActorDespawnTypeDestroy** (0x08898077; registered by 0x20b530 and
  0x20b570). Kill_v23's four events give only Actor and DriverName, the web kick's two only Actor and UseJointLocatorRotation.
- Every frame (batch 0x3bb440 -> **0x3bd130**) an entry runs by its state (+0x28): 1 playing **0x3bd960**, 2 outro, 3 match parent 0x3bd570, 4 end of the
  animation; then an entry that is not attached gets its locator matrix (0x2afa260) written to the actor.
- 0x3bd960: with MatchParentTiming the hero driver's rate (+0x404) and **phase** (+0x3f4, through 0x3bc7c0) are written onto the prop's driver each frame, so the
  prop's clip is at the hero clip's fraction. When the prop's driver is no longer active or the hero's driver is gone, the entry's count (+0x70, 2 from the reset
  0x3bb5c0) runs down and then FinishAnimBehavior applies; when the hero's state machine has left the state the entry was spawned in (0x3bcb70), InterruptedBehavior
  applies at once. 0x3bc380 applies a behaviour: Destroy -> **0x3bbd20** (the actor removed, 0x28a4cf0), EndOfAnim 0x40cba812 -> state 4, Outro 0xa44f84b7 -> the outro
  driver and state 2, MatchParent 0xd6d0dbfa -> state 3. The component's own end (vf3 0x3bb1d0) destroys every entry.
- So a cine web lives from its event to the end of the hero's move (or two frames after its hero clip stopped playing), and what is seen of it in between is the
  clip's own doing (4.4).

### 4.2 The prop **[install]**

`prop_web_1.actor` (equipment/projectile/proj_web_cine; `prop_web_2.actor` is its twin with `prop_web_2.animset`): model `characters/prop/prop_web_tip_cine/prop_web_tip_cine.model`,
63 joints: `a_body` (root) with three children: `web_master` and under it **side by side** `web_1 .. web_46` and `web_48` (the strand: in the bind pose a line down -y,
0.0387 m apart, 1.82 m long), `cone_body / offset / tip / web_top / web_bottom / LF_web / RT_web` (a cone of 0.113 m radius at the far end) and `base_cone_body / base_offset
/ base_tip / base_*_web` (one at the hand). Components: `AnimControllerComponent` (AnimSets `prop_web_1.animset`: 291 driver classes, one per move and strand,
Kill_v23_01 .. 04 each with the one clip `kill_v23_spiderman_web01 .. 04`; Kill_Air_To_Ground_v1 -> `aggro_melee_killhit_webkick_web1`, in prop_web_2.animset ->
`_web2`), `InitAnimFilter` (kPropIndex kPropIndexOne, kSyncedAnimParticipant kSyncedAnimParticipantGuest1), `SyncedAnimPropAlign` (AutoWeightJointStart `web_1`,
AutoWeightJointEnd `web_46`, JointData: `a_body` with ApplyToChildren and no Weight, `web_top / web_bottom / LF_web / RT_web` Weight 1, `base_*` Weight 0),
`ApplyHeroWebColor`, `HeroCombatProp`, `ConduitComponent`. The model's meshes (round three, section 10): a core tube 2.8 mm in radius, six ribbons wound round it out to
12.4 mm (both of the web line's material), and the two end cones (their own material).

### 4.3 The align: SyncedAnimPropAlign **[exe; ported, msm2/prop_align.h]**

- `ProceduralJointAlign` (ClassInfo 0xc1e2870, 0xd8 bytes, vtable 0x52fb838) and `SyncedAnimPropAlign` (0xc24ec50, 0xe0, vtable 0x83e62c0; its batch is the
  base's). vf7 **0x3265160** builds the joint list from the Prius (0x94-byte entries at +0xb0): a JointData entry adds its joint with its Weight (default **-1**, "auto",
  JointAlignEntry's init 0x37e39d0), ApplyToChildren adds every descendant (0x2afc9b0) with it, a joint named again gets the later weight (0x3265d90); MaxNumJoints
  defaults to -1 (the model's count, 0x37e3a50). For the cine web: all 63 joints, auto weights except the end cone's four (1) and the base cone's four (0). It also sets
  blend +0xc4 = 0, flags +0xd4 = blending in, rate +0xcc = 1e30, target +0xd0 = 1.
- SyncedAnimPropAlign vf11 **0x36a5560**: the owner (the hero, 0x2dbbde0) -> its SyncedAnimManager (or the synced move it is in, 0x369e250); +0xd8 the manager,
  +0xa0 participant 0's entity (the host: the hero in a hero finisher), +0xa4 participant 1's, or 2's when the prop's anim filter kSyncedAnimParticipant
  (0x93c5124a) is kSyncedAnimParticipantGuest2 (0xf0819c54); a guest whose model is in the set 0x9f57530 starts a 0.1 s blend out (0x3266290); then the base's vf11
  **0x3265520**: vf10 and the blend's step (MoveTowards 0x3113c10: with the rate 1e30 the first frame takes it to 1). Without a manager the component removes itself.
- vf10 **0x36a5710**: +0x48 = 0x36a0c00(manager, guest, 0), the guest participant's **sync locator** (record +0xd0: the hero clip's `sync` joint at the clip's time, i.e.
  where the hero clip has the guest, in the hero's model space; port/syncanim/locator.cpp), and flag 0x40 = 0x36a0db0(manager, owner, 4) (the owner is a guest; 0 for
  the hero).
- The job **0x32664b0** per component: `from` = inverse(+0x48), `to` = guest object matrix x inverse(host object matrix) (the other way round with flag 0x40; with
  flag 8, DoPositionalAdjustmentOnly, `to`'s rotation is `from`'s inverse); the auto weight's axis from the pose's AutoWeightJointStart to End. Per joint: the
  model matrix m (a row shorter than 1e-4 rebuilt and the matrix made orthonormal, **0x3265ac0**: Hex-Rays shows it as empty), the full correction inverse(m) x m x
  from x to, its rotation (0x3123850), row lengths (0x40e0a0) and translation blended from the identity by k = weight x blend (1 - weight with flag 0x40), the auto
  weight being the joint's distance along the axis over the axis' length, clamped to 0 .. 1. The batch 0x32656a0 then multiplies each joint's model matrix by its
  matrix (**0x2b12ce0**, the listed joints only: nothing is passed down a chain, which is why the strand's joints sit side by side) and re-skins.
- So web_1 (weight 0) stays on the hero's hand as the clip has it, web_46 and web_48 (weight 1) move rigidly with the guest from where the clip has him to where he
  is, and the joints between take the part their place along the strand gives them. The prop itself is at the hero's transform, which is what makes `host` the
  right frame.

### 4.4 What the clips do **[install; tests/host/melee_weblines_host.cpp poses them with the hero's and the guest's clips]**

Kill_v23 (hero clip 3.333 s; the guest's `react_kill_v23_thug` as long; on the clips' own 30 frames a second):
- `_web01` (spawn 0.523 s): near end on the hero's `RT_webAttach` joint within 1 mm from 0.63 s to 1.30 s, far end 0.17 .. 0.19 m from the guest's `LF_clavicle`
  (on the body in front of the shoulder); up to 3.9 m of strand at 1.1 s (the slack loops of the take); the hand lets go at 1.33 s and the strand runs into the
  shoulder, 1 cm long at 1.80 s; its joints are scaled to 0 from 1.83 s.
- `_web02` (0.553 s): `LF_webAttach` and `RT_clavicle` (0.16 .. 0.18 m) the same; let go at 1.33 s; joints scaled to 0 from 1.67 s.
- `_web03`, `_web04` (1.556, 1.562 s): near ends on `LF_webAttach` / `RT_webAttach` within 2 mm from 1.65 s to 2.0 s; the far ends are **not on the guest**: they are
  two points of the floor 0.5 .. 0.6 m to either side of him (he pulls himself down onto the guest between them); let go at 2.03 s, folded away by 2.15 s.
- Between the clip's frames the strand's joints (straight lines, 4.3) and the hero's arm (rotations down its chain) are interpolated each on its own: the near end
  is up to 0.12 m off the hand on such an instant of the flip (MSM2's sampler, the same in MSM2).
Kill_Air_To_Ground_v1 (`aggro_melee_killhit_webkick_spiderman`, 1.667 s): prop_web_1 from the right hand and prop_web_2 from the left, shot into the floor 1.25 m
and 1.36 m to either side (far ends at the clip's floor from 0.30 s), up to 4.0 m long, held to 0.80 s (right) and 0.60 s (left); before and after, the strand is a
5 .. 6 cm stub at the wrist with its joints at scale 1 (so MSM2 shows that stub; the host draws it too).

## 5. What MSM2's take shows **[take dev/finisher-feel-3, video.mkv at 30 frames a second: 32 frames across 109.0 .. 113.2 s, and every frame of 110.33 .. 112.10 s]**

Kill_v23 (game frame 9410; video 109.2 s on; the clip runs slowed at first: its 0.523 s is the video's 110.40 s, its 1.556 s the video's 111.48 s):
- to 110.37 s: no web. Spider-Man is crouched in the air over the enemy's shoulder.
- 110.40 s: the first white tangle, a hand's width long, between his hands and the enemy's shoulders. 110.43 .. 110.53 s: he rolls backwards off the enemy, short
  strands from both hands to the shoulders.
- 110.57 .. 110.67 s: the strands grow into loose loops from his hands back to the enemy's upper body, blurred by the flip.
- 110.70 .. 110.77 s: he hangs upside down with his arms spread; two thin white strands sag in long loops from his hands to the enemy (one ends at the enemy's
  stretched-out left arm's side, the other at the body).
- 110.80 .. 110.90 s: the loops tighten. 110.93 .. 111.00 s: both strands taut and nearly straight from his two hands, converging where the enemy's raised left arm
  crosses his shoulders from this camera (the clips put the ends in front of the two shoulders, 4.4), as the enemy is pulled up to him.
- 111.03 .. 111.13 s: the strands slacken into small loops as the enemy closes in. 111.17 .. 111.30 s: short remnants between his hands and the enemy's collar.
- 111.33 .. 111.40 s: no strand to be seen (the first pair has run into the enemy).
- 111.47 .. 111.50 s: two new thin strands straight down from his hands. 111.53 .. 111.77 s: he stands on the falling enemy with his arms spread, then raised; the two
  strands run vertically from his hands past the enemy's raised hands down to the ground.
- 111.80 .. 111.83 s: they land; the strands end on the ground beside the enemy. 111.87 .. 111.90 s: faint remnants. From 111.93 s: none, and none to the end of the
  move. **Nothing trails on the ground and nothing hangs from his hands afterwards.**
The strands are thin (about a finger), white, and bend smoothly; they are not the traversal's ropes.

Kill_v25 (game frame 6789; video 65.5 s on), the web line family: two strands from his hands to the enemy's head while he yanks; after the Stop events the released
strands stay on the enemy and hang from his head downwards while he is flung up (seen at 66.7 .. 66.8 s; looked at every second frame only). So MSM2 **does draw** a
released web line.

## 6. Released web lines: what MSM2 does at the Stop and at the move's end **[exe: port; install; take]**

A StopWebLineEvent (and the component's end at EndMove, which stops both rings) puts the WebShooterLine in state 2 for **2 s** (0x1034720) and releases its rope
(0xab25e0, not "now", the handle kept). The 2 s are the component's own life, not something drawn: what is drawn is the rope, and a released rope is the rope
manager's business (port/webline: flags bit 1, the near end let go and dropping, the far end where it was, the dissolve, dead after its config's release time).
The melee lines are rope kind 5, whose config is HeroSwingConfig's **YankRopeConfig** (+0x610): ReleaseDropTime **1 s**, ReleaseDropSpeed 2 m/s, ReleaseTautTime
0.25 s, KillOnRelease false. So a released melee web line is seen for at most 1 s, dissolving, hanging from the ped's joint: MSM2's take of Kill_v25 shows just that,
and the host runs the same ported rope with the install's config, so it matches by construction. What the lead saw after the hosted Kill_v23 ("strands trail to the
ground", "still hang from his hand to the floor for about two seconds") were round one's stand-in ropes: four ropes of kind 5 released at the stand-in's stops and at
the component's end, each then dropping for its second. Kill_v23 has no rope in MSM2 and has none on the host now.

## 7. What is hosted and what is ours

`gta/plugin/src/msm2host/melee_weblines.{h,cpp}` (the web lines, round one) and `cineweb.{h,cpp}` (the cine webs, round two), wired in `Ported` (the hero clip's
events by the clip's clock, like FinisherFeel's) and drawn by the host's web drawer.
- **MSM2's, ported and exe-oracle checked**: the web lines' manager, events, locations, ropes (width, sway, cone, release) as before; the cine web's align:
  `msm2::propalign` (the job 0x32664b0 with the basis fix 0x3265ac0, the blend 0x3265520 / 0x3266290, the pose write 0x2b12ce0; tests/anim/prop_align_oracle).
- **MSM2's, read from the install at run time**: the hero clips' StartWebLineEvent / StopWebLineEvent / AnimSpawnActorEvent payloads; the prop actor's model, animsets
  and SyncedAnimPropAlign / InitAnimFilter components; the driver class's clip; the clip sampled by the pose VM (the lifted sampler and AnimOps_Run) at the hero
  clip's phase; the guest's sync locator and placed transform from the hosted SyncedAnimManager (0x36a0940, 0x36a0c00, 0x36a0db0, all ported).
- **Hosted as read, not oracle-checked** (engine glue, no function with inputs): the AnimSpawnActorManager's rules: a spawn when the hero clip's clock passes the
  event, the prop at the hero's actor matrix, the prop's phase the hero clip's, gone when the move ends or two frames after its hero clip stopped playing.
- **Ours** (cine webs): (a) the drawing (round three, section 10): the model's own strand meshes skinned on the joints, as MSM2 skins them, but shaded as the host
  shades the web lines (unlit white, alpha 0.66, one-sided), without the material's noise and the hero's web colour; the two end cones are not drawn; (b) a driver is played as its class's one clip, not as the class's graph (a class with
  none or several clips is skipped and counted); (c) the prop sits on the hero's actor matrix (MSM2's attachment 0x36e6bb0 is not read); (d) a strand shorter than
  1 cm or whose first joint is scaled to 0 is not drawn (MSM2's skin has nothing to show there); (e) the guest's object matrix is the manager's placed transform
  (where the host puts the ped), and a GTA ped is never one of the models MSM2 blends the align out for; (f) the strand's far end is where MSM2's guest clip has
  the body, which on a GTA ped is the baked hunter clip's pose on the ped's skeleton: the ped's own shoulder can be a few centimetres off.
- **Ours** (web lines, unchanged from round one): the ped joints (GTA bones for MSM2 locators), the guests = the melee manager's targets, the events fired by the
  clip's clock, no HeroWebFireEvent.
- **Not hosted**: Kill_v6's prop web (AnimPropActionEvent `Prop_WebLine1 / 2`, SyncedAnimWebShow / Hide: the mechanism is still not read); web line locations on
  the hero's own joints (59 + 4 events), the iron arms, RopeConfig assets, TargetData attach points; the other 107 cine web spawns of the install are hosted by the
  same code but only Kill_v23 and Kill_Air_To_Ground_v1 were posed and looked at offline.

## 8. Tests and numbers

- `tests/anim/prop_align_oracle` (the exe mapped, 0x28a8970 / 0x2afca90 / 0x2b15dc0 / 0x29ba570 stubbed, everything else the original's): **1,000,000 components,
  9,000,000 checks, 0 mismatches** (689 thousand with both auto weight joints, 500 thousand from the guest's side, 552 thousand entries on a kept pose, 240 thousand
  on a joint the model lacks; rigid, scaled, zero-row and non-finite matrices). Three hand mutants at 300,000 components each: the other side's weights 247,237
  mismatches, a target with two coordinates exchanged 219,904, no auto weight 94,897.
- Round four: `melee_weblines_host` **45 checks, all ok** (the blanket's ten: events; first frames 125, 164, 151, 171; 37 joints and the net; the corners
  2.75 m x 1.025 apart along the shot on the floor plus 0.03; the middle joints on the body 0.37 .. 0.50 m over the floor; follows for a second; whole for 60.0 s and
  gone at 60.5 s; ends with its victim; the web-to-wall's corners on the wall or the floor at its foot, its middle 0.36 m off the wall on the body). `webdraw_host`:
  the blanket 15,672 of 57,600 pieces, 24.9 % of the sheet's area, mean alpha 0.91 of the web's. enemy_host, melee_manager_host, webropes_host, finisher_feel_host,
  prop_align_oracle pass on the TSAG0005 tree.
- Round three: `melee_weblines_host` **44 checks, all ok** (the blanket's nine: the four guest clips' events; the first frame with a blanket 125, 164, 151, 171 for
  Stealth_Kill_v1 .. v4; 37 joints and the 512 x 512 net; the corners 2.75 m apart on the floor plus 0.01; the middle joints 0.075 above the chest; follows the body
  for a second, then still; whole for 12.0 s, gone at 12.5 s; none on a victim that is gone or in a move without the event). `webdraw_host` (all pass): each strand
  13,972 triangles (784 + 13,188), every skinned vertex within 12.6 / 13.4 mm of the joints' line on strands 2.82 and 2.65 m long; the blanket 14,778 of 57,600
  pieces drawn (23.6 % of the sheet's area, mean alpha 0.75 of the web's), within 1.351 m of the centre, 0.010 .. 0.166 m over the floor.
- `tests/host/melee_weblines_host <install>` (round two): **35 checks, all ok**. Web lines (round one's, with the stand-in's replaced): Kill_v25's events and lines; Kill_v23
  and Kill_Air_To_Ground_v1 have no web line event and acquire no rope. Cine webs: Kill_v23's four spawns and drivers; each strand drawn from the first 60 Hz frame
  whose clock passed its spawn (frames 32, 34, 94, 94) on every frame to its last (108, 99, 129, 129); four props at most; no prop and no strand once the move is
  over; near ends on RT / LF / LF / RT_webAttach within 1.0, 1.0, 2.1, 1.2 mm on the clip's frames (bound 5 mm; between frames 0.118, 0.093, 0.021, 0.016 m, 4.4);
  the first pair's far ends 0.170 .. 0.188 and 0.158 .. 0.181 m from the guest's LF / RT_clavicle (bound 0.14 .. 0.20: the joint is inside the torso, the strand ends
  on its surface); the second pair's on the floor (0.042 m) at -0.51 and +0.59 m; the radius 0.0124 m; a guest where the clip has him leaves the strand as the
  clip has it (1e-6 m), a guest moved by 2.1 m moves the far end with him (error 1e-6 m), the near end not at all, the middle by 0.77 m; Kill_Air_To_Ground_v1: two
  strands from frame 7, near ends within 0.9 and 2.6 mm, far ends on the floor (0.024 m), 3.95 and 3.99 m at their longest, none after the move.

## 9. What to look at live

Round four: the ground stealth takedown again (`combat_check --back`): from the event (2.07 / 2.73 / 2.51 / 2.85 s for v1 .. v4) a dense white net, twelve spokes,
about 2.8 m across, on the pavement round the ped and up over his torso and head, there until the ped is gone (60 s at most). `_webs.csv` rows of kind -2: about
15,000 drawn triangles, the near / far joints within a few centimetres above the ground's z (round three's were 0.6 m under it). Against dev/thin-1 144.6 .. 145.9 s.
Likely off: jagged strands (2.3 cm pieces), the net's hang over arms and legs (spheres on eight GTA bones), a flat net where the ped lies on a slope edge.
The web-to-wall (RB x3 at a ped by a wall): the same net on the wall round the pinned ped and over his body, from the pin on. MSM2 reference for it: none cut yet.

Round three: (1) any cine web finisher (Kill_v20 came up live, Kill_v23): the strand should now read as a thin twisted cord (a 6 mm core with ribbons round it), not a
band; rows of kind -1 in `_webs.csv` have 13,972 built triangles each. Compare with dev/finisher-feel-3 at 110.9 .. 111.0 s (taut) and 111.6 .. 111.8 s (the two
vertical strands). (2) The ground stealth takedown (`combat_check --back`): from 2.07 / 2.73 / 2.51 / 2.85 s of the move (v1 .. v4) a white net 2.75 m across lies over
the downed ped and the ground round him, follows him for a second, stays 12 s and fades in half a second (rows of kind -2). Compare with dev/thin-1 at 144.5 .. 145.9 s.
Likely off: the net's weight (pieces of 2.3 cm are coarser than MSM2's strands: kBlanketCut / kBlanketCover in webmesh.h), how well it lies over the body (our drape,
four of eight hint bones), the net floating or sinking on uneven ground, no spray from the hands.

Nothing here has run in a game. Kill_v23 on a ped (the plugin's `_webs.csv` rows of kind -1 are the strands): from 0.52 s two thin white strands from Trevor's
hands to the front of the ped's shoulders, looping while he flips, taut as the ped is pulled up, let go at 1.33 s and gone into the ped; from 1.56 s two strands from
his hands straight down to the ground on either side, gone by 2.15 s; **no rope trailing or hanging after the move**. Compare with the take at 110.4 .. 111.9 s
(section 5). Things that can be off: the strands' ends against Trevor's hands (they are at MSM2's joint in the hero's MSM2 pose, as the web ropes' hand points are)
and against the ped's shoulders (ours (f)); the tube's look against MSM2's skinned strand; whether a 4 m strand of 47 points draws within the triangle budget.
Kill_Air_To_Ground_v1: two strands into the ground from 0.27 s, and the 5 cm stubs at the wrists before and after. Kill_v25 (web lines): the two lines to the head
from 0.13 s, released at 0.37 / 0.40 s and then hanging from the head for up to a second (MSM2's, section 6).

## 10. Round three: the strand's thickness, the web blanket, Kill_v6

### 10.1 The strand's thickness **[install: the model's meshes; take]**

`prop_web_tip_cine.model` (LOD 0) has three meshes. Mesh 0 (462 vertices, 784 triangles, material `hero_web_traversal_helixbase_gamemodel`, graph
`gbl_hero_webline_rendertarget_framegrab`): the **core**, an eight-sided tube whose vertices are 2.0 .. 2.8 mm from the axis. Mesh 1 (10,531 vertices, 13,188
triangles, the same material): **six ribbons** 2 .. 4 mm wide wound in a helix round the core, out to 12.4 mm (its uv has six bands of 1/6). Mesh 2 (208 vertices,
248 triangles, material `gbl_web_traversal_webcone_singleplane` with the `ig_webcone_2_strings` textures): the two end cones (0.113 m). So what MSM2 shows is not
alpha cards and not a 12 mm tube: it is a thin core with a helix of thin ribbons round it, which is the twisted, braided cord of the take (dev/finisher-feel-3,
111.60 .. 111.73 s enlarged three times: a zigzag cord about 3 pixels wide where Peter's forearm, 0.25 m, is about 50, i.e. about 1.5 cm overall with gaps in it).
Round two drew the farthest vertex (the outermost ribbon) as a solid tube: 25 mm of solid white. The host now skins meshes 0 and 1 on the strand's joints
(WebMesh::buildStrand, the cone's skinning code) and draws them as the web lines are drawn. **MSM2's**: the geometry and the skinning. **Ours**: the shading (unlit
white at alpha 0.66; the material's noise textures, which thin the ribbons, and the hero's web colour are not applied), one-sided triangles (a ribbon is seen where it
faces the camera), no end cones.

### 10.2 The web blanket on a downed enemy **[exe: read, not ported; install; take]**

**What MSM2's take shows** (dev/thin-1, video 143.6 .. 147.2 s at 10 frames a second, 36 frames): to 144.3 s the throw and the slam; 144.4 s Peter low, both hands
towards the enemy lying 1.5 m away; 144.5 s a short spray of web specks from his hands; 144.6 s a white web net lies over the body, its strands running out over
the ground round it (about 2.5 m across); 144.7 .. 145.4 s the net stays as it is while Peter holds the pose (no line from his hands to it after the spray);
145.5 s on the camera blends back and he stands up; the net is still on the body at 145.9 s, the last frame looked at.

**The mechanism**
- The **guest's** react clip carries `WebBlanketActivateEvent` (0xa1b36bc4; fields SpawnOrientationType, SpawnJoint, CenteredJoint, Coverage, ColorOverride; no payload
  in the four clips): Stealth_Kill_v1 `aggro_stealthkill_back_legkick_thug` 2.068 s, v2 `react_stealthkill_back_webface_thug` 2.733 s, v3
  `aggro_stealthkill_back_takedownthrow_thug` 2.514 s, v4 `react_stealthkill_spinkick_thug` 2.849 s (each after the clip's AnimRagdollEvent). The hero clip of v3 has
  only the sound and effect side: `Play_WPN_Web_Impact_Fire` 2.461 s, ConduitAnimEvents `webBlanket_MuzzleFlash_L / R` 2.483 s, `Play_WPN_Web_FullWrap` 2.495 s; no
  web line and no spawn (v2 and v4 also have StartWebLineEvents to the head, the web line family).
- `BotStateRagdollGame` (vtable 0x531e490): its start vf2 **0x868d50** looks the event up in the bot's current clip (0x3256dd0(actor, clip, 0xa1b36bc4)); when the clip
  has not reached it, it keeps the time left (+0x228) and a copy of the event (+0x230); its update vf10 **0x868ef0** delivers the copy to the bot's component 0xad6ec60
  (**0x3ee560**) once the state has lasted that long.
- 0x3ee560: nothing when the bot has a blanket already (+0x3dd bit 1); the spawn point is the event's SpawnJoint on the bot, else **the bot's position plus one metre
  towards the attacker**; the direction by SpawnOrientationType: 0 the bot's forward, 1 up, 2 the spawn joint's or the bot's up; then **0x16cd0a0**(bot, attacker, point,
  direction, Coverage).
- 0x16cd0a0 -> **0x16cd110** spawns the actor by Coverage: 0 `enm_webblanket_attachedtowall_rigged.actor`, 1 `enm_webblanket_venttakedown.actor`, 2
  `enm_symbioteblanket.actor`, 3 / 4 `enm_webblanket_small.actor` with a centre joint; it gives the victim a `WebBlanketVictim` component (0xb87ae90) and keeps the victim
  (+0x58), the attacker (+0x54), the point (+0x14c) and the direction (+0x164) in the actor's `WebBlanket` component (ClassInfo 0xb87ada0, 0x3108 bytes, vtable 0x54b9920).
- The actor **[install]**: model `objects/fx/i20/webs/ig_webblanket_attachedtowall_rigged.model`: a root and a **6 x 6 grid of joints** `r1_c1 .. r6_c6`, 0.2 m apart on a
  1 m sheet (882 vertices, 1,600 triangles, two layers), material `gdgt_webblanket_blanket_01_simple` whose shape texture `webblanket_fullshape_02.texture` (2048 x 2048
  BC1, the net in the green channel: a six-cornered spider web, 9 % of the texels) is what is seen. `WebBlanket` Prius of the actor: IdealLength 2.75, JointSkew 1.1,
  OuterJointNudge 0.01, CenterJointNudge 0.075, eight JointHints (igLoc_head, igLoc_RT_uparm, igLoc_LF_uparm, spine, igLoc_RT_loleg, igLoc_LF_loleg, igLoc_foot_r,
  igLoc_foot_l); the Prius' defaults (init 0x1c6ba80, the pairing of values and fields from Hex-Rays' order): IdealLength 1.5, JointSkew 1.2, OuterJointNudge 0.02,
  CenterJointNudge 0.15, CenterJointName "chest", DissolveTime 0.5, CollisionRadius 0.2, MaxLineCheckLength 5, MaxDistFromIdealInitial 2, MaxDistFromIdealStretch 3.
- The component lays the grid over the victim and the collision round him each frame: batch 0x16ca970 -> **0x16cdc90** (626 lines of Hex-Rays) and **0x16ce770** (239:
  the per-joint collision results, hits on the victim and on other bots sorted out, the hit's entity, point and normal kept per joint, then the centre's surface),
  update 0x16ca870 -> **0x16ced50** (1,880 lines: the joints' states, each joint tied to the joint of the body or the surface it hit, its neighbours taken along). The
  dissolve is the material parameter `Dissolve_FromCenter` over DissolveTime (0x16ca970), started by WebBlanketDissolveEvent / WebBlanketDeactivateEvent (senders
  not read). **These three functions are not ported**: that is the open work, and it is the same component the web-to-wall needs (the actor's name says so:
  `..._attachedtowall_rigged`; BotStateWallStuck's webbing would arrive through the same 0x16cd0a0 with the wall as the surface).

**Hosted** (`gta/plugin/src/msm2host/webblanket.{h,cpp}`, drawn by WebMesh::buildBlanket): MSM2's from the install at run time: the event and its time (the guest
class of the running synced move looked up in the enemy's animsets), the actor's model, Prius and shape texture. **Ours**: (a) the drape (not 0x16ced50): a square of
IdealLength on the ground under the victim's centre joint, turned with his actor, the joints skewed by JointSkew, each on the floor (a ray down) plus
OuterJointNudge, lifted to CenterJointNudge above a hint joint within 0.35 m of it and back on the floor by 0.7 m; (b) the event fires on the move's clock, not on
the bot's ragdoll state; (c) the blanket follows the body for 1 s, stays 12 s and dissolves over DissolveTime; (d) the drawing: each triangle of the skinned sheet cut in
36, a piece drawn when the net covers 15 % of it, alpha by the cover, unlit white; (e) no muzzle flashes or spray at the hands; (f) only Coverage 0 without
SpawnJoint / CenteredJoint (the four stealth kills). GTA's bones answer four of the eight hints by name today (head, the two upper arms, the right lower leg; World::pedBone,
not touched).

### 10.2b Round four: the blanket's setup read, the wall confirmed, the host's placement and drawing redone

**Why round three's net was not there live** (s4-td-20261013-004818, `_webs.csv`): the sheet was built (14,778 pieces a frame) but lay at z 29.70, GTA's ped
origin minus one metre, i.e. under the pavement: the floor ray (KickWebWorld's, mask 10) did not hit and the fallback was the ped matrix' origin, which is 1 m below
the ped's centre. Only the joints lifted over the chest and head came through, and only a fifth of the pieces faced the camera.

**The setup, 0x16cdc90 [exe: Hex-Rays, read; not ported with an oracle]** (runs once, flag +0x2cc4 bit 0):
- The centre C: the victim's position (0x39c130), or his centre joint / locator (+0x194) times his object matrix; kept at +0x188.
- The shot +0x158 = normalize(C - spawn point +0x14c) (largest-component normalize; the direction's negative when the two coincide).
- The reference: the shot, unless cross(shot, direction +0x164) is shorter than 1e-5 (squared 1e-10, .rdata 0x533901c): then (0,1,0), or (0,0,1) when the
  direction's |y| is 0.9 or more (0x53059a8).
- Two frames by 0x311dec0 (BasisFromUpRef, ported for the wall launch): at C and at the spawn point, both with the direction +0x164 as their normal and the
  reference as their second argument; the actor is put on the first (0x2cf66b0); copies at +0xa4 .. +0x104, 0x16cda80's matrix at +0x64, the direction in the
  frame's space at +0x170.
- Up to 16 hint joints of the victim's model that the Prius names (+0x2f00, 32 bytes each: the name, joint or locator, the hint's CollisionNudge).
- The 6 x 6 joints (216-byte blocks from +0xe50, 88-byte collision records from +0x1e8): u = (2.5 - row) x 0.4 and v = (column - 2.5) x 0.4 (-1 .. 1), each
  sign(x) x powf(|x|, JointSkew +0x1a8) clamped to -1 .. 1, times IdealLength (+0x1a4) x 0.5 along the frame's two in-plane rows; the joint's ideal place; its ray
  direction = normalize(ideal - eye) with the **eye = C + 10 x direction** (.rdata 0x52f9bec); its nudge = +0x1ac + (+0x1b0 - +0x1ac) x max(|u|, |v|) (the two
  Prius nudges; which is which is taken from their names: the centre's at the middle, the outer one at the rim); its state reset.
- So the blanket is a square across the direction, seen from ten metres up it, and each joint is thrown along its ray onto what is there. For the downed victim the
  direction is the bot's forward (0x3ee560, SpawnOrientationType 0), which for a ragdolled bot on its back points up: the net comes down over body and ground,
  as the take shows.
- Then per frame 0x16ce770 reads the joints' collision results (36 queries and the centre's; hits on bots other than the victim and on some entity classes are
  passed over; the hit's entity, point, normal and the surface's joint kept) and 0x16ced50 (1,880 lines) moves the joints (states 1 / 2, neighbours within the grid,
  joints tied to the body joint or surface they hit, MaxDistFromIdealInitial / Stretch). **Still not ported.**

**The wall [exe]**: BotStateWallStuck (vtable 0x5303ac0) vf12 **0x897d60**, once (when its byte +0xf4 is 1 or its time +0xe4 has reached +0x1d0): 0x16cd010(bot,
attacker +0xa8, the bot's bounds centre in the world, the state's direction +0x1a0, the wall's entity and joint, Coverage = state +0xd8) -> the same 0x16cd110. So
the web-to-wall's webbing **is the same WebBlanket component**, the wall given as the surface entity (blanket +0x5c / +0x198). The web shot's impact (ShotWebFX vf27
0x1690240) and a grenade's (0x166e890) reach 0x16cd0a0 too.

**The end [exe]**: 0x16ca970 removes the actor when its victim is gone, and counts the dissolve (+0x1d4 from DissolveTime +0x1d8, the material's
`Dissolve_FromCenter`) down to the actor's end. The dissolve is started by 0x16cd5d0(blanket, kill decal, unstick bots), which frees the stuck bots and sends
WebBlanketDissolveEvent; its callers are the handler 0x16cdc70 (registered on the victim at the spawn), 0x16d1380, 0x7805f0, 0x7817e0 and 0xae2800. What makes them
call (the body's removal, a detach, an inconspicuous response) is **not traced**. There is no fixed lifetime in the component.

**Hosted now** (`webblanket.{h,cpp}`): the layout above as read (frame by the ported BasisFromUpRef, skewed grid, eye, rays, nudges). **Ours**: what the rays hit
(World::ray for the world; a sphere of CollisionRadius swept on spheres along GTA's bones for the body; no joint states or stretch limits), the direction up for a
downed ped (GTA's ped matrix has only a heading), a 2 cm lift against depth fighting, the life (while the ped exists, 60 s at most, two blankets at a time, then
the Prius' dissolve), the timing (the move's clock; the wall's at the pin). The web-to-wall's blanket is hosted through the same code (HostWebShooter records the
pin, Ported hands it on; enemy.cpp is not touched).
**Drawn** (WebMesh::buildBlanket): the install's sheet, skin and shape texture; ours: 36 pieces a triangle (2.3 cm on the 2.75 m blanket), a piece kept from 12 %
cover, alpha 4 x cover up to the web's 0.66, every piece wound to face the eye so both of the sheet's layers draw (the second layer is the same net turned: twelve
spokes), unlit white. An offline picture of the pieces from a camera like the take's (3 m away, 1.1 m up) shows a dense white twelve-spoked net with jagged strands.

### 10.2c Round five: the component ported and hosted **[exe: port, four oracles; install]**

`msm2::blanket` (port/include/msm2/web_blanket.h, port/webline/blanket.cpp) is the WebBlanket component, function by function:

| exe | port | checked |
|---|---|---|
| 0x16cdc90 the setup | `Setup` | exe oracle, 1,000,000 setups, 0 mismatches |
| 0x16cb860 AsyncIssueCollision | `IssueCollision` | exe oracle, 1,000,000 issues (25,283,338 sweeps), 0 mismatches |
| 0x16ced50 the update past its two calls | `Update` | exe oracle, 1,000,000 updates, 0 mismatches |
| 0x16ce770 the collection, with the centre's result (round eight) | `CollectResults` | exe oracle, 1,000,000 collections, 0 mismatches |
| 0x16cbd70 without a surface entity | `Follow` | read from the disassembly, no oracle |

Not ported: the centre query's result and the surface entity (0x16ce770's tail, 0x16cbd70's surface path, 0x16cda80 is), the hints' assignment to joints
(0x16cbd70 cc571..cc942), 0x3535590's body lookup, the pose write, the dissolve's requests (+0x1a0, 0x16d1380).

The life of a blanket, per update (the original's batches; queries are asynchronous, so an answer is collected one update after its issue):
1. **Timers** (0x16ca2e0): +0x1b4 0.25 s, +0x1b8 0.25 s, +0x1bc 0.175 s; the dissolve +0x1d4 is -1.
2. **Follow** (0x16cbd70): while +0x1b8 runs the frame's place is the victim's centre, and every joint's ideal place and ray move with it.
3. **Issue** (0x16cb860): while +0x1b4 runs, every joint's sweep and the centre's, each update; later only the joints that ask. A sphere of CollisionRadius
   from `lead` (+0x1d0: 1 m for Coverage 0) before the ideal place along the joint's ray, MaxLineCheckLength long; second and third rays start at the ideal
   place.
4. **Collect** (0x16ce770): the first hit that is the world, the victim, or an entity that is no character and no weapon.
5. **Update** (0x16ced50): a hit within MaxDistFromIdealInitial places the joint (on the world, an entity, or an entity's joint, in its space). A joint
   without one: after 0.175 s a second ray (the ideal place pushed down the first ray by 0.5 x IdealLength x 0.33 x rim, then along the sheet towards the
   middle) and a third (straight to the centre); and in the same update it takes the placement of a placed neighbour (from the middle outwards). Targets:
   the placement now, less the nudge along the ray. Farther than MaxDistFromIdealStretch from the ideal place: the ray is asked again. The joints'
   matrices fly from the spawn point to the targets at 1 .. 18 m/s and are held once within 0.05 m; up = the surface's normal, reference = the next joint.
6. **End**: every query answered and no placed joint on the victim: the dissolve starts (DissolveTime). Else it lies as long as its victim is there.

For a downed bot the direction is his actor's forward (0x3ee560), which is level: the sheet stands across his forward, the eye is 10 m ahead of him, the first
rays run along the ground. What makes the net lie on him is steps 5's second and third rays and the neighbours' placements, which is why MSM2's net is a
tight irregular wrap about a metre across and no square (dev/thin-1 145 .. 146 s).

The host (webblanket.cpp) runs these five functions per blanket per frame; its answers to the sweeps are ours (10.2b's spheres along GTA's bones for the
victim, World::ray for the world).

### 10.2d Round six: the webs on an enemy hit by web shots **[exe: read; install; take dev/webwall-1 19.3 .. 21.9 s]**

- **Web shells** (the web on the body): the enemy's status effects config (`WebShellEffectsConfig`) names `CocoonImpactWebTorso`
  (`objects/fx/i20/ig_webshell_impactweb.actor` -> `ig_webshell_sculptedtopose.model`, 63 joints, 5,178 triangles), `FullShell`
  (`enm_male_webwrap_anim.model`, 107 joints, 8,934 triangles), `CocoonStealthBehind`, `CocoonStealthPerch`, `CocoonSurrender` and a face web. Both
  models use the web blanket's material, so the blanket's drawer draws them. The take shows the torso web after the first hit. The tracker's shell code
  (round seven, read): at the first add of a build-up 0x16e5d60 applies InitialShell, or FullShell when there is none and
  OnlyUseFullShellForFullStatus is off, or a look variant `*_webImpact_initial` of the bot's own model (0x16e7120); at the limit `_webImpact_full` /
  FullShell; 0x16e8160 joint-matches the shell each update; 0x16e79e0 removes it (its events not traced). The Kraven hunter's config has only
  FullShell, so the full wrap is the shell from the first hit; CocoonImpactWebTorso belongs to another consumer. Hosted: FullShell on GTA's bone
  places, limbs turned along the bones (`HostWebBlankets::shell`).
- **The net on a prone webbed enemy**: react node WebBlanket 0x4bb140 -> a state request; the blanket through the playing clip's
  WebBlanketActivateEvent (0x868d50 / 0x868ef0 -> 0x3ee560), as a takedown's. The clip and its payload are not read. Hosted as
  `HostWebBlankets::floor` (ours: when and from where).
- **ShotWebFX** vf27 0x1690240 spawns a blanket on its hit (0x16cd0a0, direction up, Coverage by +0x188) but is not the RB shooter's shot class.

### 10.2e Round nine: the surface entity, the hints, the pose, what ends a blanket and a shell **[exe: port, three oracles; read]**

Addresses are RVAs of Spider-Man2.exe v1.131.0.0; the component's fields are named in `port/include/msm2/web_blanket.h`.

**0x16cbd70, whole** (`msm2::blanket::Follow`; from the disassembly, Hex-Rays' output of it is unusable). Each update, before the sweeps are issued:
- the frame starts as the blanket actor's own matrix (+0xe4 keeps it); `retry` and `follow` run down;
- while `follow` (0.25 s) runs and the victim is there: the frame's translation becomes his centre (the centre joint or locator +0x194, else 0x39c130), the frame's
  place in the surface's space (+0x64) is taken again (0x16cda80: frame x inverse(surface)); every hint is taken back (its joint's place in the frame is its own
  again, its query's tries 0); every joint's ideal place goes with the frame, its ray is turned (from the eye for a first ray, towards the centre for a second and
  third) and its query asked again; then each hint the victim's model has (a locator first, else a joint: its model matrix times his object's) goes to the grid joint
  NEAREST to it that has no hint yet (squared distance under 1e30, joints in index order), and that joint's ideal place is the hint's place (its ray stays);
- with a surface entity (+0x5c, resolved): the frame is `+0x64 x surface` (the entity's object matrix, its joint's or locator's times it when +0x198 names one, the
  identity without an object), flags2 bit 0 is set (0x16ced50 then carries the joints still flying along), and every joint's ideal place goes with the frame. Rays
  and queries stay unless the frame also went to the victim.
- **Who sets the surface entity.** Not the centre's sweep: +0x60 / +0x19c / +0x17c (0x16ce770's result) have ONE reader, 0x16cd7b0, which makes of them the place
  of the blanket's centre on what it met (the point through that entity's joint or object as it is now, 0.01 m along the direction, BasisFromDirectionPos with the
  actor's third row); the late update 0x16d1380 sends message 0x6b24f1f6 there once (flags2 bit 2; with Coverage 3 / 4 and flags2 bit 4 as its bytes) and, while
  `follow` runs, moves the child entity +0x50 there. +0x5c is written only at the spawn: 0x16cd0a0 and 0x16cd010 both take **0x35357e0(victim)**: the surface of his
  `MovingSurfaceRider` component (0xc22cdf0, +0x8c), else the `MovingSurface` component (0xc22cbe0) on him or one of his eight nearest parents, with +0x198 = 0; and
  0x16cd010 then takes the entity and joint name its caller gives when not 0 (BotStateWallStuck 0x897fc9: the state's wall entity and +0x1cc). A setter 0x16cec50
  exists and has no caller IDA sees.
- **0x16d1380 also sets the actor's transform to the frame** (0x2cf66b0) after every update: that is why the next update's "actor's matrix" is the last frame.

**The pose write** (0x16ced50 d0fb0..d1312; `msm2::blanket::Pose`): for the 36 names of the table 0xb87acf0 (0x16ca510), the model's joint of that name (0x2afca90, its
index under the joints' count 0x16cda60) gets `joint matrix x InverseAffine(frame)` in the pose's array (0x3098620); object flag bit 45 (+0x88) marks the pose as
written; then the bounds are taken from the pose (0x292c210 into +0x124, not read).

**What ends a blanket.** (a) the victim is gone (0x16ca970); (b) the update's own end, no joint on the victim (10.2c); (c) the request +0x1a0 (1: dissolve, 2: dissolve
and unstick the bots of its stuck list +0x2cac), applied by 0x16d1380 -> 0x16cd5d0 and set ONLY by **0x16cc990, the blankets' own limit** (`msm2::blanket::Crowd`): the
blanket that is first in the list 0xb87ad88 (count 0xb87ad90) runs it at its update's end over the blankets that are whole, have no request and are not of Coverage 2,
by their bounds' centres (object matrix x object +0x40; (0, -2^20, 0) without an object):
  - the first pair in list order within 0.5 m (squared 0.25, `<=`): the newer by the clock +0x1e0 stays when its direction is steep (|y| >= 0.9), else the older
    stays; the one that stays takes the other's victim into its stuck list and the other gets request 1, or 2 when the list is full (5); nothing else that update;
  - else the first blanket with two later ones within 1.5 m (2.25), or four within 2.5 m (6.25), gets request 2.
(d) `WebBlanketDeactivateEvent` (0x72636819; KillDecal +0x138, UnstickBot +0x139) sent to the victim: handler 0x16cdc70, registered by the spawn 0x16cd110, calls
0x16cd5d0 with the two bytes. It is a clip event of the bot's animations; which clips carry it was not looked up. (e) 0x7805f0, 0x7817e0, 0xae2800: not traced.
Round five's reading of handler 0x16ce6b0 was wrong: it does not ask for a dissolve. It is registered on every entity a joint lies on for `DestroyedStateEvent`
(0x76a90dcc) and `TransformationCompleteEvent` (0x52aaf0df) and gives each joint on that entity a query timer of 0.25 s (kTimed): the joint is laid again.
(The event descriptors in .data are {id slot, base, name, fields}: the name FOLLOWS the id slot; reading them as {name, fields, id} gives the neighbour's name.)

**What ends a web shell** (0x16e79e0's callers). The tracker's init 0x16e5890 registers eight handlers; two remove the shell:
- 0x16e7660 on `ActiveFinisherStartedVictimSideEvent` (0xa8b23d43): with the Prius' DestroyWebShellOnFinisher (tracker +0x3a4) the effect handle is released, the
  build-up set to 0 and the shell removed;
- 0x16e7740 on `StatusEffectTrackerWebbedBlockWebShellEvent` (0x711a5c33, a clip event): +0x448 = its Duration, the shell switch +0x438 = 0, the shell removed.
- 0x16e7c60, the tracker's own update (batches 0x16dc270 and 0x7d9250, for trackers that run and are not paused): with a build-up above 0 (+0x54) or an applied
  effect (+0x48) the shell is updated (0x16e8160), and with DissolveWebShellOnDeath (+0x3a2) or +0x43b the effect of a bot for whom 0x34711b0 is false (not read: by
  the flag's name, a bot no longer alive) is ended; with no build-up and no effect the shell is removed and the update unregistered.
The other six handlers (0x16e76f0, 0x16e75e0, 0x16e74e0, 0x16e7560, 0x16e77b0, 0x16e7780) and DestroyWebShellOnRagdoll's path were not read.

**Hosted** (webblanket.{h,cpp}): the surface entity (OURS: which one: the vehicle a ray from the victim's centre meets within 1.5 m, against the wall's normal or
down), a sweep's hit on a vehicle as a hit on that entity, the hints (a hint's place is GTA's bone of its name; "spine", "igLoc_foot_l / _r" added to the bone
table), the centre's sweep answered (its reader, the effect of message 0x6b24f1f6, is not hosted), the pose under the actor's transform, the limit 0x16cc990 in place
of the host's "two blankets at most" (OURS: the bounds' centre is the middle of the pose joints' box; unstick does nothing), the shell's end by 0x16e7c60's test
on the host's tracker (OURS: half a second to go; a dead ped's tracker is dropped by the host, so his shell stays with the body). The drawer's rule over its
40,000 triangles is in webmesh.h (SelectWebTris): ropes and strands whole nearest first; the sheets share the rest, none dropped.

### 10.3 Kill_v6's prop webs **[install; not hosted]**

`aggro_kill_hit_webwhip_spiderman` has two `AnimPropActionEvent`s (0x99442740: ActionType kAttachLocator, PropName Prop_WebLine1 at 0.153 s, Prop_WebLine2 at
0.800 s) and no SyncedAnimWebShow / Hide. `equipment/projectile/proj_web_cine/prop_web_syncedanim.actor` has an AnimControllerComponent with **no animset** and no
SyncedAnimPropAlign, so it is not the cine web's mechanism: the prop is a named slot of the hero (the handlers of the event's type are 0x33b4ed0 and 0x33b7700, not
read), and where `Prop_WebLine1` is defined and what plays `aggro_kill_hit_webwhip_webl / _webr` on it was not found. Open.

Round nine, recon only (reflection data and one decompile; nothing opened in the install, nothing ported): `AnimPropSpawnByAssetEvent.PropName`'s own description
says a prop name there is "NOT meant to match a name in the master prop config", so `AnimPropActionEvent.PropName` (+0x138; ActionType +0x148, ActionText +0x150,
AutoRemove +0x160, SpawnForShot +0x161, MatchAnimType +0x164, MatchAnimVars +0x168, AttachOrientation +0x16c) does name one: a `PropConfig` asset (`PropList` of
`PropItem { PropName, PropAsset }`), which `SharedHeroConfig.PropConfig` (+0x3a8) gives the hero. That is where `Prop_WebLine1 / 2` should be found, with
`prop_web_syncedanim.actor` as their PropAsset. Handler 0x33b4ed0 (183 lines of Hex-Rays) looks the prop up (0x28cc1a0, 0x28ce180, the handle table 0xba9da60) and
goes on through 0x33b71d0, 0x33b6ff0 and 0x33b7ea0; 0x33b7700 is 118 lines. Next: open the hero's shared config in the install and its PropConfig, then read
those three callees for kAttachLocator.

## Recipes

Round two: `re/ida.sh data 83e62c0 14` / `52fb838 14` / `52fbd98 10` (the three vtables), `decomp 32664b0 3265520 36a5560 36a5710 3bbff0 3bb8c0 3bc820 3bd130
3bd960 3bc380 20ff7d0`, `re/disasm.py -a 32664b0` and `-a 3265ac0` (Hex-Rays drops the auto weight's branch and all of 0x3265ac0), `re/disasm.py 20b530 -n 22` (the
default behaviour's registration); the actor's components: `msm2lib.config.Reader` over the actor's sections 0x135832C8 / 0x6D4301EF; the animset's classes:
`msm2lib.animset.AnimSet`; the take's frames: `ffmpeg -ss 109.0 -t 4.2 -i video.mkv -vf fps=30` into scratch, tiled 3 x 3 with their numbers.
Round one: `clip_events.py` (assets/) with the filter changed to `WebLine|SpawnActor`; the FK: `Skeleton(prop_web_tip_cine.model)` + `AnimClip.local_transforms()` of `_web0N`, the hero's
`hero_spiderman_body.model` with `kill_v23_spiderman`; IDA: `re/ida.sh callers 11610d0`, `decomp 1031e60 1239210 20f5470`, `data 589eec0 14` (the Locator's vtable).
