# Web lines in MSM2's melee moves (claude-weblines, 2026-10-12)

Marks: **[exe]** read in the exe (IDA / Hex-Rays, or the port that was checked against it), **[install]** read in the install's assets (clip events
through `assets::ClipEvents`, `assets/msm2lib`), **[take]** seen in a recording, **[inferred]** concluded, not read. Scripts and numbers were
produced in `data/scratch/claude-weblines` (deleted; the recipes are in the last section).

## 1. What the user's side by side shows, and what MSM2 has three kinds of

The hero's combat clips make web strands visible in three different ways. Only the first is the web line system the traversal and the strike use.

| kind | event(s) in the hero clip | what draws it | in finishers |
|---|---|---|---|
| web line | `StartWebLineEvent` 0xc2b52c3b, `StopWebLineEvent` 0x430d2232 | the hero's `WebLineEventManager` -> `WebShooterLine` -> a rope of the hero's rope manager (the traversal's rope) | Kill_v25, 20+ other finishers, ~230 combat clips, many combo / yank / dodge-counter clips **[install]** |
| cine web | `AnimSpawnActorEvent` 0xe2ee0df5 with `Actor equipment/projectile/proj_web_cine/prop_web_1.actor` (or `prop_web_2`), `DriverName Kill_v23_01` .. | a spawned skinned prop animated by the clip `<hero clip>_web01 .. 04` | **Kill_v23** (4 spawns), Kill_Air_To_Ground_v1 (`aggro_melee_killhit_webkick_spiderman`: prop_web_1 and prop_web_2 at 0.103 s), 113 + 4 spawns in all **[install]** |
| prop web | `AnimPropActionEvent` (`ActionType kAttachLocator`, `PropName Prop_WebLine1` / `Prop_WebLine2`) and the clips `aggro_kill_hit_webwhip_webl` / `_webr`; the synced anim's `SyncedAnimWebShowEvent` / `HideEvent` (`WebIndex`: "make sure it lines up with the web that actually has an animclip for this anim", reflect.tsv) | a synced-anim prop (`prop_web_syncedanim.actor`) | **Kill_v6** (webwhip: `AnimPropActionEvent` at 0.153 s and 0.800 s), 78 + 1 Show / Hide events **[install]**; the mechanism is not read **[exe: not read]** |

The brief said Kill_v23 "has `StartWebLineEvent`": it has none (all 26 events of `kill_v23_spiderman` decoded, section 5). Its webs are the cine web.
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

## 4. The cine web

**[install]** `prop_web_1.actor` (equipment/projectile/proj_web_cine): components `SyncedAnimPropAlign` (AutoWeightJointStart web_1, AutoWeightJointEnd web_46; joints a_body,
web_top, web_bottom, LF_web, RT_web weight 1, base_* weight 0), `AnimControllerComponent` (animset `characters/prop/prop_web_tip_cine/prop_web_1.animset`: its drivers Kill_v23_01 ..
play the clips), `InitAnimFilter` (kPropIndexOne, kSyncedAnimParticipantGuest1), `ApplyHeroWebColor`, `HeroCombatProp`; model `prop_web_tip_cine.model` (63 joints).
The `_web01 .. 04` clips are 101 frames (3.33 s) like the hero clip, 66 joints, no events. `AnimSpawnActorEvent` (reflect.tsv): Actor, LocatorOrJoint, DriverName ("the driver we
will play on the spawned actor"), UseJointLocatorRotation, MatchParentTiming, FinishAnimBehavior. Who handles the event and runs SyncedAnimPropAlign **[exe: not read]**.

**[install, FK of the clips by an offline script]** web_1 follows the hero's hand joint to within 0.01-0.06 m for the whole clip: web01 -> RT_webStart, web02 -> LF_webStart, web03 -> LF_webStart,
web04 -> RT_webStart. The strand is a 46-joint chain: web01 / web02 extend from frame 15 (0.5 s), reach 3.65 m at frame 35, retract and collapse onto the hand by frame 52-55 (1.7 s); web03 / web04
extend in frames 48-62 (1.6-2.1 s, up to 2.8 m). The clips are in the synced anchor's space (the hero clip's), i.e. the prop's far end is where MSM2's enemy is; the align corrects it
onto the real participants. **[take, dev/finisher-feel-3, video 110.6-111.4 s]**: thin white curved strands from Peter's hands to the enemy's hands / forearm and chest, taut at the pull-in,
with slack in between; the strands are not the thick traversal ropes.

## 5. What is hosted (this round) and what is ours

`gta/plugin/src/msm2host/melee_weblines.{h,cpp}`, wired in `Ported` (the melee manager's component start / end through `HostWam::takeWebLineOps`, the hero clip's events by the clip's clock like
FinisherFeel's, the line batch with the other lines' and after the move while they die) and drawn by the existing rope drawer.
- **MSM2's, ported and exe-oracle checked before this round**: the manager's Start / Stop / Spawn / Attach / Update / Stop / Die, the locations, the rope manager and its sway / cone / width.
  Hosted as MSM2 runs them: the events read from the install at run time, the manager's init (template = first target, synced 1, count), a Start replacing the side's ring, the rope kind
  (kSwing 2 else 5), hand slots, `ParticipantType` default 1, the far end on the location (an entity's bounds centre, or a joint: `FarJoint`), the release at the Stop and at the component's end,
  the 2 s death.
- **Ours**: (a) the **cine web** (Kill_v23, Kill_Air_To_Ground_v1, ...): a rope from a hand to the first guest's chest (`igLoc_chest`) for 1.0 s from each spawn, the spawns alternating right / left
  hand. MSM2 plays the skinned prop (section 4); web01 / 02 are really up for ~1.2 s and web03 / 04 for ~0.5 s and use the hero's RT, LF, LF, RT hands. Hosting the actor (a Rig of
  prop_web_tip_cine.model, the `_web0N` clips through `assets::AnimClip::Sample`, the align) replaces it. (b) The ped's joints: `World::pedBone` maps MSM2's locator names (igLoc_head, chest,
  shoulders, upper arms, feet, hands ...) to GTA's bones (`GtaWorld::pedBone`; an unnamed locator ends at the bounds centre). (c) The guests are the melee manager's first and second target
  instead of the SyncedAnimManagerGame's participants. (d) The events fire on the hero clip's clock, not through the graph's advance. (e) No HeroWebFireEvent (the clips carry their own web sounds).
- **Not hosted** (skipped and counted by `HostMeleeWebLines::skipped`): a location on the hero's own joints (`ParticipantType kHost`, `WebLineLocationWebEndJoints`: 59 + 4 events; needs the hero's pose), the
  iron arms, a RopeConfig other than the kind's, TargetData attach points. Kill_v6's prop web, SyncedAnimWebShow / Hide, the yank and kick-throw clips' lines (HostSyncedThrow), the swing kick's (HostKickWeb),
  the web whip's (webwhip.*) keep their own hosts.

## 6. Tests and numbers

`tests/host/melee_weblines_host.cpp` (24 checks, install only): Kill_v25's four events decode to frames 4 / 5 / 11 / 12 with hand, `igLoc_head`, kGuest1; held lines per frame 0 (to frame 7),
1 (8-9), 2 (10-21), 1 (22-23), 0; ropes on slots 0 and 1, kind 5, far end the guest's head joint, released at the stops, dead 2 s later (122 frames); Kill_v23's four spawns at 0.523 / 0.553 / 1.556 /
1.562 s -> lines from frame 32, two at a time, right then left twice, chest joint, none after 2.8 s; the component's end stops both lines; no component, no line; Kill_v11's spin kick draws none.

## 7. What to look at live

Kill_v25 on a ped: two thin-ish rope-kind-5 lines from the hands to the head from 0.13 s to 0.4 s (MSM2's rope config, not the thin cine strand: compare with the take); Kill_v23: two lines to the chest
from 0.52 s, two more from 1.56 s; whether `GET_PED_BONE_COORDS` follows the synced ped's bones (the ped plays GTA clips, the rope follows GTA's bones, not MSM2's); that the rope's far end follows through
`RopeEntities::joint`; that the lines do not outlive the move visibly (they die 2 s after the release, dissolving as ropes do).

## Recipes

`clip_events.py` (assets/, in claude-phase1) with the filter changed to `WebLine|SpawnActor`; the FK: `Skeleton(prop_web_tip_cine.model)` + `AnimClip.local_transforms()` of `_web0N`, the hero's
`hero_spiderman_body.model` with `kill_v23_spiderman`; IDA: `re/ida.sh callers 11610d0`, `decomp 1031e60 1239210 20f5470`, `data 589eec0 14` (the Locator's vtable).
