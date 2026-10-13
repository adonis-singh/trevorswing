# claude-animdata: the animation graph data (round one, 2026-10-12)

Worker round on `anim/graph_data.py`, `port/animgraph` and the clip events. No game, no take, no bake, nothing written to the shared
`data/anim/graph`. Everything run through `tools/capped.sh` (the replays through `tools/heavy.sh`), `ulimit -c 0`, builds `-j 6` niced.
Scratch was `data/scratch/claude-animdata` (deleted at the end; every number that matters is below).

Marks: **[exe]** read in Hex-Rays output of Spider-Man2.exe (`re/ida.sh decomp`), **[install]** read from the install's assets,
**[rec]** read from MSM2 recordings, **[run]** a test or oracle I ran, **[name]** inferred from a name only.

## 0. Short version

1. The "117 missing" clip keys are not a builder defect. They are clip nodes the installed classes still carry for clips that were removed
   from the animsets: 107 of Peter's 117 keys are in no clip lookup of any of the install's 773 animsets, 10 only in
   `miles_spiderman_traversal.animset`, which is not in Peter's actor list. MSM2 gives such a node no clip and 1/30 s as well (0x28f87c0 /
   0x28f70b0 fail, 0x28dc900). No hosted class reaches one: the 10 hosted Peter classes and 6 hosted hunter classes that carry such a key
   carry it on nodes their root does not reach. The count stays 117 / 114 / 16.
2. BackAttack is not one of them. Its 0.033 s was the test's bare move: the class is one clip node on a clip group keyed by `kRange`
   (entries `kRangeLong`, `kRangeShort`, no default entry), and `takedown_press_host` requested it without the tag. MSM2's attack tags
   (0xfbb590) always set it; the host's melee state calls them too, without the target (item 4), which gives kRangeShort. With the tag:
   2.0667 s (63 frames) short, 2.1667 s (66 frames) long.
3. Reading the lookup in the exe did find two real differences in the builder and the port, both confirmed by MSM2's own state in the
   recordings, and both fixed: (a) a clip group's variants are keys of the group's **own** animset, not of the first animset of the actor's list
   that has the key (one hosted class: `Fastfall_Land_Roll` at `kSpeedIdle` was 1.3 s / 40 frames / 8 events, MSM2 plays 1.1 s / 34 frames /
   12 events); (b) a key whose group fails in one animset **goes on to the next animset** that has the key (no hosted class changes; Miles'
   `Fall_Land` and `Fastfall_Land_Roll` do, recorded). Graph format TSAG0005, exe oracle of 0x28f87c0 with 1,000,000 cases, 0 mismatches.
4. On the way (section 9, not fixed): MSM2's melee state passes its target to the attack tags (0x1247b30), the port's env drops it and the
   host passes 0. So `kHitDirection` is never set on that path and **DodgeUnder**, whose group is keyed by it without a default entry, is
   the class with no clip (0.033 s) on the host; `kRange` is always Short there (Combo_Ground_1 / _2 and BackAttack never play their long clip).
5. Item 2 of the brief: 135 clip event types on hosted classes' clips are read by nothing on the host. **26 of them are asked for by ported
   or host code** and silently answered "no event" (section 8): the combo window events the WAM picker reads, `FinalizeMotionEvent`,
   `HeroDodgeTimeScaleStartEvent`, `CameraStartBlendOutEvent`, `HeroSetBeamModeEvent` and others.

## 1. Commits (branch claude-animdata, from main 5563f78f6)

- 5240c8007 anim graph data and port: the animset stack walk, TSAG0005, the stack oracle, BackAttack with its range tag in the takedown test.
- 7a2676861 and the commit after it: this log; the authored sound oracle's pinned counts.

Files: `anim/graph_data.py` (the builder), `anim/bake_classes.py` and `anim/graph_trace.py` (their TSAG readers), `port/animgraph/graph.cpp`,
`port/include/msm2/animgraph.h`, `gta/plugin/src/msm2host/{swing_anim_graph.cpp,swing_anim_graph.h,syncanim_host.h}` (a resolved clip is
identified by its id, its asset comes from the record), `tests/animgraph/{select_oracle.cpp,query_oracle.cpp,CMakeLists.txt}`,
`tests/host/{cliptags_host.cpp,takedown_press_host.cpp}`, `tests/assets/clip_events_test.cpp`, `tests/wwise/authored_sound_oracle.cpp`.
I did not touch `port/assets/assets.cpp`.

## 2. How MSM2 resolves a clip node's key **[exe]**

`0x28dc900` (clip node) -> `0x28dbef0` (resolve when the tag fingerprint changed) -> `0x28f87c0` (the animset stack) -> `0x28f70b0` (one animset).

- `0x28f87c0(stack, &clip, &entry, &animset, &modifier, key, prevEntry, tags, rng, sync, noCommit, generation)`: the stack is
  `{u8 count, u8 count, u32 enabled mask, u32 generation, +0x18 entries, +0x50 variant callback}`, entries 0x30 bytes
  `{+8 animset, +0x10 its id (animset +8), +0x20 the generation it was added at, +0x28 modifier handle}`. For each animset in order that is
  enabled (its mask bit, or its generation not after the node's byte +0x66): `0x28f70b0`. Status 0 (resolved) returns the clip, the entry and
  **that animset**; status 2 (the matched group entry is the node's previous one, the node keeps its clip) returns; **status 1 goes on to the
  next animset**. All failed: 1, and `0x28dbef0` clears the node's clip (1/30 s in `0x28dc900`).
- `0x28f70b0(animset, ...)`: a binary search of the key in **this animset's** lookup (`animset +0x38`, count `+0x40`, 24-byte entries);
  absent: status 1. Entry byte +4 zero: a plain clip (`0x28f81d0`). Else a group: an empty tag set without the any bit fails; any mode or an
  empty set with it takes a random entry; else the best entry by tags, the default entry, or status 1 without one. The variant picked
  (`0x28f7d90` / `0x28f7e80`) is then looked up **in the same animset's lookup** (`0x308def0` on `animset +0x38` again); absent there: status 1.
- So a key no animset of the stack has can not resolve, whatever the tags: the engine has no second table for it. (The stack can hold
  animsets added at run time, with a later generation; the actors' installed lists are what the builder and the port use. Every animset is
  taken as enabled.)

The builder took "the first animset of the list that has the key" for node keys **and for group variants**, and the port had one record per
key. That is right when the first animset has the key as a plain clip (the large majority) and wrong in the two cases of section 5.

## 3. The 117 missing keys **[install]**

A key is "missing" when no animset of the actor's `AnimControllerComponent.AnimSets` has it in its clip lookup (section 0xB79CF1D7).

| graph | animsets | clip nodes | on a node the root reaches | not reached | missing keys | of them on reached nodes | in no animset of the install (773 read) | only in animsets outside the actor's list |
|---|---|---|---|---|---|---|---|---|
| peter | 11 | 6397 | 5892 | 505 | 117 | 82 keys, 77 classes | 107 | 10 (`miles_spiderman_traversal`) |
| miles | 13 | 7945 | 7004 | 941 | 114 | 76 keys | 114 | 0 |
| hunter | 2 | 903 | 790 | 113 | 16 | 3 keys, 3 classes | 10 | 6 (`enm_thug_innerdemon` 4, `enm_beetle_heavy` 1, `spiderman_combat` 1) |

"Reaches" is the port's `ReachableNodes` (root, blend children, select lists). 505 of Peter's clip nodes are not reached by their class's
root at all (454 of those still have a clip): the classes keep nodes of older versions of themselves. No second lookup, no clip group form
the builder does not read, no per-hero override is involved: the keys are simply gone from the data (they are not in the string tables
either: 4 of the 117 are names, of the classes themselves).

**Hosted classes that carry a missing key** (hosted = baked, `peter_clips.tsv` 975 classes, `hunter_clips.tsv` 321), all on nodes the root
does not reach, so nothing changes for them:

- Peter (10): Air_To_Ground_Attack (1 node), Combo_Ender_Ground_v1 (2), Dodge_Jump (1), Dodge_Jump_Land (1), TraversalStrike_Air (1),
  Trick_Fail_Fall (2), Trick_Fail_Ground (2), Trick_Mode (1), Venom_Dash_Blocked (1), Webstrike_Air (1).
- Hunter (6): React_Kill_v22, React_Wall_Thrash_1, React_Wall_Thrash_2, React_WebLine, React_WebLine_Pull_Air (1 each), React_Yank_Impact (2).

**Classes whose root does reach a clip node without a clip** (1/30 s in MSM2 too), none baked, none named as a u32 in `wam_peter.twam` or
`react_hunter.twam` (the scan finds BackAttack there, so it would find them):

- Peter (77): the Miles-combat leftovers of the previous game (`Melee_AirAttack_*_DocOc`, `WebStrike_Attack_Air_DocOc`, `React_*_Proma`,
  `React_PromaTrap_*`, `React_Hook_*`, `React_TM_*`, `React_Shield_Bash_Getaway*`, `React_Sync_2H_Hit`, `Venom_Dash_Rhino_Blocked`,
  `Venom_Dash_Roxxon_Blocked`, `Venom_Punch_Rhino`, `SilverSable_Blocked_React`, `Charge_Ride_Yank_Right`, `DestroyPropeller_Shooting_*`,
  `ESU_SA_Reversal_Mysterio_Hit01..03`, `Aggro_StealthKill_Hang*` x12), mission classes (`MS_A2_ESU_Parkour_*` x5,
  `GP_A2_RAFT_Wallrun_Dodge_*` x3, `Truck_Chase_LeapOff`, `Buddy_Falcon_Chase_TakeDown_02_Sling`, `Webzip_Takedown_Drone_*` x3,
  `SM_Test_Chemicals`, `Web_Rush_Fly_PerchToPerch`), and `Trick_Fail_Fall_Fwd / _Left / _Right`, `Trick_Fail_Impact_Fwd / _Left / _Right`,
  `Trick_Mode_to_Air`, `Air_to_Trick_Mode` (their clips are Miles': the 10 keys of `miles_spiderman_traversal`), `React_Combo_Kickoff`,
  `React_Pummel_Hit`, `React_Pummel_Dodge`.
- Hunter (3): React_WebZap_Death, React_Ledge_Perch_StealthKill_FaceSmash_Settle, React_Portal_Takedown_01 (their clips are other enemy
  types').

Missing count before and after: **117 -> 117, 114 -> 114, 16 -> 16**. The builder's header now says what the kind 3 records are.

## 4. BackAttack **[install] [run]**

`BackAttack` (0x80cd410c) comes from `spiderman_combat.animset` (the first of the list with the class). 5 clip nodes, the root (+0x1a0) is
a clip node on the group 0xe0b8ba27:

| entry | tags | clip | frames | seconds |
|---|---|---|---|---|
| 0 | kRange = kRangeLong | accurate_dodge_contextual_double_kick_attack_long_spiderman | 66 | 2.1667 |
| 1 | kRange = kRangeShort | accurate_dodge_contextual_double_kick_attack_spiderman | 63 | 2.0667 |
| default | none (0xffff) | | | |

Without `kRange` (0x7e41973b), or with kRangeMedium, no entry matches and there is no default: no clip, 1/30 s. That is what
`takedown_press_host`'s "other actions" did: `RunPair` requests the class on a fresh graph with a bare move and no attack tags. In MSM2 the
tag is always there before the move: `0xfbb590` (ported, `port/wamuser/attack.cpp`) sets `kRange` from the target's distance against the
action's `AnimFilterShortRangeMax` / `AnimFilterLongRangeMin`; both are 2.5 for BackAttack (`wam_graph_dump.py table BackAttack`), so the
tag is Short up to 2.5 m and Long beyond, never Medium. The host calls the same function on the hero graph (`HostWam::userAttack`,
wam.cpp), but from the melee state without the target: distance 0, always Short (section 9). The bake's 63-frame clip is entry 1.

| | before | after |
|---|---|---|
| BackAttack in the test, no kRange | 0.033 s, 1 frame played | 0.033 s (kept as a check: the tag is the WAM user's to set) |
| BackAttack, kRangeShort | not run | 2.07 s, 124 frames at 60 Hz, ped plays react_backattack |
| BackAttack, kRangeLong | not run | 2.17 s, 129 frames at 60 Hz |

The graph data is the same before and after for this class (the group and both clips were always in the tsag). The test's `stub` flag and
its "known 0.033 s" expectation are gone. **Not checked live**: BackAttack on the host goes through HostMeleeSynced's vf24 like the combo,
which sets the tags before vf25 requests the class (read, not run). The lead's live check 6 (DodgeUnder, then X from behind) stays.

## 5. The two differences, and MSM2's own evidence **[exe] [install] [rec]**

**(a) A group's variants belong to the group's animset.** Four of Peter's keys are plain clips with different assets in two animsets of his
list (the same file name in two folders):

| key | first animset of the list | later animset | used by |
|---|---|---|---|
| 2fb0f6a5 fastfall_roll_tocrouch_spiderman | spiderman_traversal: `animations\`, 40 frames, 1.3 s | spiderman_base: `animations\traversal\`, 34 frames, 1.1 s | no node directly; the kSpeedIdle variant of spiderman_base's group cb81a180 (Fastfall_Land_Roll) |
| 50fe724e air_sling_c000_pitchsweep_spiderman | spiderman_traversal: 11 frames | spiderman_base: 21 frames | Air_Sling_Pickup directly (first animset: unchanged) |
| 7fe1994a aggro_melee_punchl_blocked_v2_spiderman | spiderman_combat: 30 frames | miles_spiderman_combat: 48 frames | the `*_Blocked` classes directly (unchanged) |
| ccf442dd aggro_melee_kickright_blocked_v2_spiderman | spiderman_combat: 31 frames | miles_spiderman_combat: 51 frames | the `*_Blocked` classes directly (unchanged) |

Miles has two more (6485c6e4 stand_idle_spiderman_miles 221 / 359 frames, b72901cb). Only where such a key is a **group variant** of a later
animset's group did the builder take the wrong asset: Peter 1 (Fastfall_Land_Roll, entry kSpeedIdle), Miles 2 (the same, and `Idle`'s
kElevationStand + kAwarenessPassive entry: 7.33 s where MSM2 plays 11.93 s). Every other group variant (3,289 for Peter, 4,621 for Miles,
928 for the hunter) is in its group's own animset with the asset the first animset gives too.

**(b) A failed group goes on.** 220 of Peter's keys are groups in `spiderman_combat` and again in `miles_spiderman_combat` (Miles: 399 keys
in two or three animsets, the hunter: none). 147 of the 220 first groups have a default entry and never fail on tags; 63 have later groups
that fail the same way; that leaves 10, of which a class's root reaches 4:

| key | class | first animset | next animset | hosted |
|---|---|---|---|---|
| 00b726cd | Aggro_Stumble | kDirection N / S / E / W, no default | the same entries, default 0 | no |
| e3058ab6 | React_Knockdown_Far | kHitDirection Back / Front / Left / Right, no default | kDirection S / N / W / E, default 1 (front) | no |
| 9d99db0c | React_TwitchIdle, React_TwitchMove | a group with no entries | one entry | no |
| 74a39580 | Dodge_Ground | kDirection N / S / W / E | kDirection x kHeroMode: every set that matches it matches the first group too | yes: no set resolves differently |

Before, the port gave these no clip (1/30 s) where MSM2 takes the next animset's group. None is baked for Peter. (React_Knockdown_Far is
the hero's far knockdown: if it is hosted later, its clip under an unset kHitDirection comes from this rule.)

**MSM2's own state.** The test set's `anim_binding_ready` dumps (0x28d7b40: instance and node blob) hold per clip node the key (+0x2c),
the clip pointer (+0x40), the resolved clip's asset id (+0x50, written by 0x28dbef0 from clip +8) and the group entry (+0x64). The test
set's 35 sessions hold 17,528 resolved clip nodes (dev/peter_slingshot_ref_1005 272 more):

| what the node resolved to | nodes | where |
|---|---|---|
| a plain clip, the first animset's | 7,016 | |
| a group variant, own animset = first animset's asset | 10,466 | |
| a group variant with the **own** animset's asset, not the first-in-list one | 32 | Peter Fastfall_Land_Roll entry 0 -> 9fd9e225e65d5993 (peter_charge_jump 6, peter_slingshot 8, web_wings 4; dev/peter_slingshot_ref_1005 8 more); Miles Idle entry 0 -> 85b2ba732279ee7e (abilities_ground, falls_landings, low_swings, zip_back) |
| a variant of the **next** animset's group | 14 | Miles Fastfall_Land_Roll (falls_landings, low_swings): miles_spiderman_base's group needs kIndex + kFallMode + kSpeed, spiderman_base's kSpeedIdle entry answered; Miles Fall_Land entry 1 (point_launch): spiderman_traversal's group after miles_spiderman_traversal's |
| the first-in-list asset where the own animset's differs | 0 | |

The same nodes checked against the old and the new graph files: section 7.

## 6. The fix

**Builder (`anim/graph_data.py`), format TSAG0005.** Per node key: the animsets of the list that have it, in order, up to the first plain
clip; a group record carries `next`, the id of the key's record in the next animset. A group's variants are resolved in the group's own
animset. Every clip and group record carries its lookup key and its animset index, a clip its asset id. A record's id is the key for the
first animset written with that key and an alias (`alias_id`: a CRC of key and animset, stepped off any real key) for a later animset's
record of the same key. For Peter no clip needs an alias (2fb0f6a5 is written once, with spiderman_base's asset, so the baked variant
`cb81a180=2fb0f6a5` keeps its name); the 193 aliases are the later animsets' groups. Miles has one clip alias (Idle's variant).
The header documents the walk and what the kind 3 records are. Builder time: 2.4 s for Peter (was 1.8 s).

| graph | classes | clips | events | groups | with a next animset | missing | aliases | bytes |
|---|---|---|---|---|---|---|---|---|
| peter before | 2708 | 5198 | 18134 | 556 | | 117 | | 1,928,816 |
| peter after | 2708 | 5358 | 18712 | 749 | 193 | 117 | 193 | 2,080,484 |
| miles before | 3121 | 6101 | 22181 | 677 | | 114 | | 2,361,752 |
| miles after | 3121 | 6464 | 23959 | 1038 | 361 | 114 | 362 | 2,596,200 |
| hunter before | 565 | 1080 | 3113 | 225 | | 16 | | 314,648 |
| hunter after | 565 | 1080 | 3113 | 225 | 0 | 16 | 0 | 334,628 |

The added clips and groups are the later animsets' groups and their variants (reached only when the first group fails). The class records
are byte-identical before and after, and every record that existed keeps its content except the one clip below.

**Classes whose duration or clip changes** (old and new graph files compared per class, every reachable clip node, every entry and variant):

| graph | class | node | entry | old | new |
|---|---|---|---|---|---|
| peter | **Fastfall_Land_Roll** (0x41553f1f, hosted) | 0x0, group cb81a180 | kSpeed = kSpeedIdle, variant 2fb0f6a5 | 1.3000 s, 40 frames, 8 events (asset a4613ccf7fbb1719) | 1.1000 s, 34 frames, 12 events (asset 9fd9e225e65d5993) |
| miles | Idle (0xecb475a5) | 0x0, group 5b127c2b | kElevationStand + kAwarenessPassive, variant 6485c6e4 (new id cad15579) | 7.3333 s, 221 frames | 11.9333 s, 359 frames |
| hunter | none | | | | |

Plus, on tags only (no record changes): the keys of section 5 (b), which now resolve through the next animset where they resolved nothing:
Peter Aggro_Stumble, React_Knockdown_Far, React_TwitchIdle, React_TwitchMove (not hosted); Miles 33 keys (Fall_Land, Fastfall_Land_Roll,
Idle, Idle_Turn, Idle_Fidget, Beam_Move*, Air_HeadAim, Trick_Mode_to_*, ...).

The GTA side of Fastfall_Land_Roll: `assets/extract_anims.py` names its output by the clip's file name, so two assets of one name are one
file, the later path of the sorted list. For fastfall_roll_tocrouch_spiderman that is `animations\traversal\`, 34 frames: **the bake
already holds the clip MSM2 plays**; only the graph ran it as 1.3 s with the other clip's events (the ped played 34 frames over 1.3 s).
The other three same-named pairs also keep the asset MSM2 plays for Peter (11, 30, 31 frames). That is luck of the sort order, not a rule:
a clip id's asset is now in the tsag if the extraction should ever key by it.

**Port (`port/animgraph`).**
- `ClipDef` gets `id` (the map key), `key` (the lookup key, runtime clip +0x38: the identity hash 0x28de27a keeps using it), `animset`,
  `asset`, `next`. `Data::Load` reads TSAG0005 and checks that every `next` and every variant names a record.
- `ResolveEntry` is the old `ResolveClip` body for one record (0x28f70b0); `ResolveClip` (0x28f87c0) walks `next` while the status is 1,
  with the node's previous entry, the same generator and each animset's own variant history (`VariantHistory` is keyed by the record's id).
- `Clips` no longer reads the animsets' lookups: `Get(const ClipDef&, bulk)` and `Events` load `clip.asset`, `Modifier(const ClipDef&)` is
  the modifier of `clip.animset`. `Get(key)`, `Modifier(key)` and `AssetOf(key)` are gone (three test sites and one host site changed).
  For every record that existed before, the animset is the one the old code took (the first of the list giving the key that asset).
- A third reader of the event record's payload offset read it as a u32 (`Clips::Events`, the marker matching): now a u16 like the other two
  (docs/re/finisher-feel.md section 16). No effect on today's data (it only decided which records are payload-less).
- Not ported: an animset disabled by the stack's mask and generation, the variant callback (stack +0x50, null in the oracle), a variant key
  absent from its group's animset (0 in the three graphs; the builder asserts it), a clip the registry has not loaded (0x28f81d0 null).

**Host.** `swing_anim_graph.cpp` matches baked variants by clip id (for Peter the ids are the keys the bake wrote), `currentHeroClipAssets`
takes `clip->asset`, the "played" sets hold ids. `checkBaked` and `anim/bake_classes.py` still enumerate the first animset's group only: no
baked class resolves through a later one (the table of 5 (b)); a class that does would need the walk there too.

## 7. Oracle, mutants, tests **[run]**

**Exe oracle** `graph_select_oracle <graph dir> [cases]` (tests/animgraph/select_oracle.cpp), native 0x28f87c0 and 0x28f70b0 unpatched on
fake stacks and animsets built from the graph data (per animset the records the data has of it and its groups' variants, keyed by lookup
key), both float modes, random tags modelled on the entries of any animset of the key's chain, random previous entry, noCommit, generator
state, generation and enable route (mask bit or generation):

- `ResolveClip` against 0x28f87c0: **1,000,000 cases** (250,000 per hero and float mode; status, clip, entry, generator state, every chain
  group's history bytes): 814,437 resolved (13,510 by a later animset), 109,889 kept, 75,674 failed, **0 mismatches**.
- `ResolveEntry` against 0x28f70b0: 1,200,000 cases on every group record (749 + 1038, the later animsets' included), 0 mismatches.
- Whole run: 39,172,824 checks, 0 mismatches, 4.4 s.

**Hand mutants** of `ResolveClip` at 300,000 stack cases each, all caught: no walk to the next animset (16,817 mismatches); a kept entry
(status 2) goes on (1,439); later animsets lose the node's previous entry (1,218).

**Graph data against MSM2's resolved nodes** (section 5's dumps; per node: can this graph file's record of the key, and its next
animsets' records, resolve under that entry to that asset?), 36 sessions (the test set's 35 and dev/peter_slingshot_ref_1005), 17,800 nodes:
the old files 17,746 (54 not: abilities_ground 6, falls_landings 8, low_swings 10, peter_charge_jump 6, peter_slingshot 8, point_launch 2,
web_wings 4, zip_back 2, the dev session 8), **the new files 17,800 of 17,800**. 14 dumps are of no class of the hero's graph (not counted).

**Recorded graph calls** (`animgraph`, tests/animgraph/graph_test.cpp, the whole test set, 35 sessions; base build + shared graph against
this build + scratch graph; 149 s and 147 s through tools/heavy.sh). Every counter that changes improves; all others are identical:

| counter | before | after |
|---|---|---|
| other callers' layer queries, approx | 140,769 / 154,607 | 141,212 / 154,607 |
| fall mode events | 1,147 / 1,150 (3 failed) | 1,150 / 1,150 |
| entity joints from the graph's commands, bit-exact | 18,783 / 18,794 (11 failed) | 18,791 / 18,794 (3 failed) |
| clip group variant picks | 7,454 / 8,036 (582 failed) | 7,486 / 8,035 (549 failed) |
| retagged instance (0x28f3b50 + 0x28d7b40) | 43 / 48 (5 failed) | 48 / 48 |
| swing processor queries | 21,698 / 21,698 | the same |

The test exits 1 before and after (failures that are not this round's: sync windows 96, generator 15, trick events 2, one root delta, the
remaining variant picks).

**The offline host tests on the scratch graph directory** (the brief's list, then the others that take the directory). "Old" is the base
commit's head build (`data/build-head/5563f78f6...`) on the shared graph.

| test | old | new | change |
|---|---|---|---|
| melee_manager_host | PASS | PASS | output identical |
| takedown_press_host | PASS (92 ok) | PASS | BackAttack rows: section 4. Everything else identical |
| finisher_press_host | PASS | PASS | identical (takes no graph directory) |
| enemy_host | PASS | PASS | identical |
| webwhip_host | ok | ok | identical |
| melee_weblines_host | all ok | all ok | identical (no graph directory) |
| finisher_feel_host | PASS | PASS | identical (no graph directory) |
| clip_events_test | PASS, 221,796 checks | PASS, 232,245 checks | its pinned counts and digests cover every clip record, and there are more records: Peter 8614 -> 8891 sound, 4333 -> 4456 foot, Miles 10166 -> 10569, 4761 -> 5230; pins updated |
| pose_oracle, pose_event_query | not run old | PASS, 1,156,172 and 36,254 checks, 0 mismatches | (no graph directory) |
| cliptags_host | PASS | PASS | new check: Fastfall_Land_Roll at kSpeedIdle is the 34-frame asset; `checkBaked` passes on the new graph with the existing `peter_clips.tsv` |
| graph_query_oracle | PASS, 5,160,703 checks | PASS, 5,213,652 checks | more clips |
| instance_param_oracle | PASS | PASS | identical |
| graph_select_oracle | PASS, 29,390,578 checks | PASS, 39,172,824 checks | the stack oracle added |

The other 24 ctest tests that take the graph directory, old against new:

| tests | result |
|---|---|
| ground_host | PASS both; one line changes: `ground_landing: peter soft RollLand ... Idle 39, roll 39 frames` -> `Idle 34, roll 34 frames` (the landing roll to the crouch is the 34-frame clip: the fix on a hosted path) |
| authored_sound_oracle | its pinned installed sound counts cover every clip record (as clip_events_test): 8614 -> 8891, 10166 -> 10569; pins updated, then 472,560 checks, 0 differences |
| beam_host, run_host, melee_land_host, dodge_binding, aim_host, animdriver_host, kick_host, airfire_host, dodge_host, perch_takeoff_host, crawl_perch_host, launch_host, scaledledge_host, pivot_host, sprint_mount_host, syncanim_host_sync_test, syncanim_host_take_test, syncanim_host_take_test_2, wallcrawl_host, crest_host | exit 0 both, output identical |
| groundexit_host, wallrun_host | abort both ways on a fixture file missing from the build directory (`tuning/high_swings.tst`, `wallrun_box.tslp`): not this round's |

The whole tree builds (`ninja -C build`, 2789 steps). The mingw plugin build was not run (the three plugin files changed are compiled by
the clang host tests too).

## 8. Clip events the host does not read (item 2 of the brief; a list, nothing implemented) **[install] [name]**

Scope: the clips the 975 hosted Peter classes and the 321 hosted hunter classes can reach (2,395 and 451 clips), every event record of the
install (u16 payload offset). 222 payload types appear; no payload-less marker besides the one already read. "Read" means: in
`graph_data.py` `EVENT_TYPES` / `MARKER_EVENTS` (the tsag), or parsed at run time by `assets::ClipEvents`' callers (SoundEvent,
FootstepEvent, DialogEvent, the three TimeScale events, StartWebLineEvent / StopWebLineEvent, AnimSpawnActorEvent). 87 are read, **135 are
not**.

Why "not read" is silent: `Graph::EventsOf` / `FirstEvent` answer from the tsag's events, and on a graph bound to the install
(`BindEvents`) `BoundEvents` runs the native query and then drops every result `Clips::FindEvent` can not describe (`if (!authored)
continue`). A type outside the whitelist is therefore "no event" on both paths: -1, 1e30 or an empty list, never an error.

**26 of the 135 are asked for by ported or host code** (the hash appears in `port/` or `gta/plugin/src`; the last column). Those I followed
to the graph: the WAM picker's `AnimConfigFloat(0xa94d2cc3 / 0x162be276 / 0x841294e0)` -> `hero_.animEvent` -> `FirstEvent` (ported.cpp
7301): the lock-on window of `LockOnEntry` falls back to AllowEarlyTransition where the clip has combo window events; the wall run's
`RequestClip` ranges `{0x54638a5f, 0x3889fb34, 0x39f3330f, 0x4e54fa8f}` -> `FirstEvent` (wallrun.cpp 268): the second and third are always
-1; the dodge's counter recovery `FirstEvent(0xa1d4a502)` (ported.cpp 385): always -1; `e.ev->type == 0xf65b1f45` in the frame events
(ported.cpp 1155): never arrives; the beam move's `ClipEvents(inst, 0x305e5717, ...)` -> `EventsOf` (beam.cpp 630): always empty. The
others I did not follow past the grep: the reader may be unhosted or answered another way.

The meaning column is from the event's name and, where a file is named, from that code's comment; none of it is read in the exe here.

| hash | name | Peter classes | hunter classes | clips | example class | what it is (by the name) | named in |
|---|---|---|---|---|---|---|---|
| 4a199123 | AirTrickTransitionOverrideOneTransitionEvent | 95 | 0 | 95 | Fastfall_Trick_Fwd_to_Down | air trick: overrides the one transition the trick allows next | port/include/msm2/abilities_air_tricks.h |
| 3dc95bf0 | BotDeathEarlyThrowWeaponEvent | 0 | 82 | 90 | React_AF_Air_Kill_Miles_1 | enemy: drops / throws its weapon early in a death reaction |  |
| 4ebe743d | WAMPoseTagEvent | 50 | 0 | 118 | Dodge_FromWall_Land | tags the hero's pose for the WAM picker (Idle reads its range, +0x128) | port/include/msm2/state_idle.h, port/state/idle.cpp |
| 6f616e43 | FallImpactEvent | 0 | 42 | 46 | React_Flyback | enemy: the body hits the ground in a fall reaction (impact sound / FX / damage) |  |
| 3c146f44 | SwingIntroFollowAnimEvent | 41 | 0 | 113 | Web_Reswing_FromMid_2LH | swing intro: names the anim that follows |  |
| 841294e0 | MeleeAnticipationEndEvent | 39 | 0 | 64 | Combo_Ender_Air_SlamDown | melee: end of the wind-up (the WAM picker reads its time) | port/wam/picker.cpp |
| 99442740 | AnimPropActionEvent | 30 | 6 | 37 | Fastfall_Trick_Fwd_to_Down | prop action on the actor (web props, weapons) |  |
| d855d2e2 | AnimBotImpactedEvent | 0 | 35 | 56 | React_Stealth_Kill_v4 | enemy: the moment the bot is hit inside a synced reaction |  |
| ce7bc972 | SetWAMTargetStateEvent | 0 | 33 | 54 | React_Flyback | enemy: sets the target's WAM state (grounded, launched, webbed ...) for the picker |  |
| 162be276 | ComboWindowEndEvent | 31 | 0 | 49 | Combo_Ender_Air_SlamDown | melee: the combo input window closes (the WAM picker reads it) | port/wam/picker.cpp |
| 563cc416 | SandminionDeathDissolveAnimEvent | 0 | 28 | 30 | React_Flyback | enemy type FX (sand minion dissolve): not a GTA ped's |  |
| 3889fb34 | FinalizeMotionEvent | 23 | 0 | 78 | Move_Turn180 | locks the move's motion / facing from this time (wall run, beam move, web wings and Run ask for it) | host/wallrun.cpp, port/abilities/web_wings.cpp, port/include/msm2/state_beam_move.h, port/include/msm2/wallrun.h, port/state/beam_move.cpp, port/state/run.cpp |
| 70212ede | HeroSetSwingReleaseEvent | 21 | 0 | 16 | Web_Swing_Jump_Mid_6_ReSwing_Kick | swing: sets the release the next jump uses |  |
| 6845dc9d | HeroMeleeVibrationEvent | 19 | 0 | 17 | WebZip_Jump_AirPose | controller rumble of a melee move |  |
| f65b1f45 | CameraStartBlendOutEvent | 18 | 0 | 19 | Kill_v26 | anim camera: start blending back to the follow camera | host/ported.cpp |
| a7a4292c | CombatCameraRequestCustomContextEvent | 14 | 0 | 15 | GroundPound_Landing | combat camera: custom framing context for the move |  |
| 4fe6016f | SoundRattleEvent | 13 | 0 | 22 | GroundPound_Landing | prop / suit rattle sound |  |
| a1d4a502 | HeroDodgeTimeScaleStartEvent | 13 | 0 | 47 | WallGrasp_Dodge | dodge: the slow motion window start (the host's counter recovery asks for it) | host/dodge.h, host/ported.cpp |
| d5c01fe6 | AnimBodyMoveBaseEvent | 0 | 12 | 13 | React_Webstrike_CloseRange | body-move audio (cloth / foley base layer) |  |
| 23f344eb | AnimHeroCarryPartialDeactivateEvent | 10 | 0 | 5 | Web_Swing_LH_A | carry partial animation off |  |
| 956e05ed | AutoClearWAMTargetStateEvent | 0 | 10 | 30 | React_Knockback_CarHit_Hood_Recover | enemy: clears the target's WAM state by itself |  |
| c0e8036d | BotWallFlopFallEvent | 0 | 10 | 10 | React_Knockback_WallHitLight | enemy: the wall flop turns into a fall |  |
| cbb1ebd7 | RagdollBodyDropEvent | 0 | 10 | 11 | React_Knockback_WallHitLight | enemy: the ragdoll takes over / body drop |  |
| dbc2dde8 | DebugAnimRateWindowStartEvent | 10 | 0 | 18 | Dodge_FromWall_Land | debug marker of a rate window |  |
| 415a45c2 | HeroSetWingsuitVisibility | 9 | 0 | 14 | WebZip_Sling_Wingsuit_RH | web wings mesh on / off |  |
| 72fb236c | StartSimpleLocatorFXCrawlEvent | 9 | 0 | 10 | WAM_Kill_Miles_11 | FX on a locator |  |
| 7abceb6d | AnimWeaponRetractEvent | 0 | 9 | 12 | React_Flyback | enemy weapon retract |  |
| 9756b18e | AnimMeleeButtonHoldFilterEvent | 9 | 0 | 24 | Combo_Ender_Ground_v1 | melee: the held-button filter window (hold to launch / continue) |  |
| 9ea2ec8c | MeleeCameraTrackJointEvent | 9 | 0 | 9 | Combo_Ender_Air_v1 | melee camera tracks a joint |  |
| 22f099c5 | HeroSetRopeHandEvent | 8 | 0 | 6 | Web_Swing_Kick_LH_Side | which hand holds the rope |  |
| 30a2294f | ActivateCameraEvent | 8 | 0 | 1 | Web_Swing_LH_A | activates a named camera |  |
| 4673a5c8 | CameraShakeAnimEvent | 7 | 1 | 10 | IronWhiplash | camera shake |  |
| 4584b172 | BotThrowWeaponEvent | 0 | 7 | 7 | React_Kill_v10 | enemy throws its weapon (the yank's generic virtuals name it) | port/state/web_yank_generic_virtuals.cpp |
| 91b1df61 | WingsuitEnableAnimVarsEvent | 7 | 0 | 12 | Wingsuit_Stall | web wings: the glide's anim variables apply from here | port/include/msm2/abilities_web_wings.h |
| a94d2cc3 | ComboWindowStartEvent | 7 | 0 | 9 | Parkour_Attack | melee: the combo input window opens (the WAM picker reads it) | port/wam/picker.cpp |
| dc0000a5 | HeroAnimMovePillTracksJoint | 7 | 0 | 7 | Wall_Thrash_IronArm_7 | the hero's collision pill follows a joint during the move |  |
| fa7a879d | HeroAnimWebFXFireEvent | 7 | 0 | 31 | Air_Dodge_Counter_Strafe | web FX fired from the hand (Roll reads its time) | port/include/msm2/state_roll.h, port/state/roll.cpp |
| 28053412 | BotWallFlopNavBounceAnimEvent | 0 | 6 | 3 | React_Knockback_WallHitLight | enemy wall flop: bounce back onto the nav mesh |  |
| 3a033299 | AnimAimOffEvent | 6 | 0 | 69 | Move_Turn180 | aim layer off |  |
| 3e39ea7b | AnimAimOnEvent | 6 | 0 | 71 | Move_Turn180 | aim layer on |  |
| 63612eb5 | AnimPartialRagdollDisableChainEvent | 0 | 6 | 6 | React_Combo_Carry_3 | enemy: partial ragdoll chain off |  |
| 639b0caa | AnimSpawnCocoonEvent | 0 | 6 | 6 | React_Stealth_Kill_LedgePerch_v2 | enemy: spawn the web cocoon (stealth kill) |  |
| 88004466 | JumpCycleEndEvent | 6 | 0 | 9 | WallGrasp_Jump | jump cycle end (the fall processor asks for its time) | port/state/fall_proc.cpp |
| 88dfc2ae | DebugAnimRateWindowEndEvent | 6 | 0 | 8 | ParryAttack_IronArms | debug marker of a rate window |  |
| dc0f2a61 | HeroSetWingsuitIntroEvent | 6 | 0 | 18 | Web_Swing_Jump_High | web wings intro choice |  |
| 1a59c95a | EnableWAMAdjustHeightForBodyTypeEvent | 5 | 0 | 5 | Aggro_Stealth_Back_3 | synced move: adjust height for the victim's body type on |  |
| 3a2adf7a | BotReactGroundSlammedEvent | 0 | 5 | 5 | React_Kill_v28 | enemy: slammed to the ground |  |
| 5bf918f3 | DisableWAMAdjustHeightForBodyTypeEvent | 5 | 0 | 5 | Aggro_Stealth_Back_3 | the same, off |  |
| 85847721 | HeroAnimSetLocalTimeScaleEvent | 5 | 0 | 5 | ParryAttack_IronArms | the hero's own playback rate inside a move | host/finisher_feel.h |
| 8b594b8a | HeroUseCombatPropEvent | 5 | 0 | 5 | WAM_NonKill_Air_1 | combat prop use |  |
| 94ffa02a | AnimBodyMoveHandLeftEvent | 5 | 0 | 5 | Ledge_Overhang_Attach_Fwd1m_Up2m | body-move audio, left hand |  |
| e8b3cc2d | AnimBodyMoveHandRightEvent | 5 | 0 | 5 | Ledge_Overhang_Attach_Fwd1m_Up2m | body-move audio, right hand |  |
| ef7498bd | ClipPersistentVarAnimEvent | 4 | 1 | 9 | Corner_Swing_Intro | sets a persistent anim variable |  |
| f4e7b570 | HeroAnimClearLocalTimeScaleEvent | 5 | 0 | 5 | ParryAttack_IronArms | clears the hero's own playback rate |  |
| f746954f | StealthKillAllowEarlyWallStuckEvent | 0 | 5 | 5 | React_Stealth_Kill_Wall_v1 | stealth kill: the victim may stick to the wall early |  |
| 11506f5e | AnimChestFacingOverrideEvent | 0 | 4 | 6 | React_WebZap | enemy chest facing override |  |
| 12e34fa1 | AllowFiringEvent | 4 | 0 | 18 | Move_Turn180 | web shooters may fire from here (Run reads its time) | port/include/msm2/state_run.h, port/state/run.cpp |
| 35b8dac1 | FocusTrackingAddSolverByNameEvent | 4 | 0 | 22 | Air_Dodge_Counter_Strafe | head / focus tracking solver |  |
| 80b26dff | HeroSetAlertedEvent | 4 | 0 | 6 | Trick_Fail_Ground | sets the hero's alerted (combat idle) state |  |
| 9ea8d398 | AnimAddWAMComboTagEvent | 1 | 3 | 4 | WebYank_Yank_2H | adds a WAM combo tag (what DodgeUnder's AllowBackAttack is on the node side) |  |
| a1b36bc4 | WebBlanketActivateEvent | 0 | 4 | 4 | React_Stealth_Kill_v4 | enemy: web blanket on |  |
| c3f7d8f6 | FocusTrackingOverrideFocusScaleEvent | 4 | 0 | 22 | Air_Dodge_Counter_Strafe | head / focus tracking scale |  |
| fd359ad4 | SetPropAsWebDangleActorEvent | 0 | 4 | 4 | React_Stealth_Kill_LedgePerch_v2 | enemy: dangle prop |  |
| 305e5717 | HeroSetBeamModeEvent | 3 | 0 | 9 | Beam_Move_Outro | beam move: land / turn times (the beam move processor asks for kinds 0..2) | host/beam.cpp, port/include/msm2/state_beam_move_proc.h, port/state/beam_move_proc.cpp |
| 7dcdc7db | AnimLandEvent | 3 | 0 | 3 | Jump_ToCeilingCrawl_Land | the clip's landing time (the crawl corner reads it) | port/include/msm2/wallcrawl_corner.h, port/wallcrawl/corner.cpp |
| 557a3ca9 | HeroAirAssistTimeScaleStartEvent | 2 | 0 | 2 | Combo_Ender_Air_v1 | air assist slow motion start (the dodge batch reads it) | port/state/dodge_batch.cpp |
| 8197b7f2 | BotImpactedEvent | 0 | 2 | 1 | React_Prone_Idle | enemy: contact (the wall stuck state posts / reads it) | port/botstate/wall_stuck.cpp, port/include/msm2/wall_stuck.h |
| 8cfd8f70 | HeroTriggerIronArmsDeployEvent | 2 | 0 | 2 | Kill_v25 | iron arms deploy (the fall processor's enter asks for it) | port/state/fall_proc_enter.cpp |
| 39f3330f | AllowWallRunSteeringEvent | 1 | 0 | 5 | Wall_Run_Up_Intro | wall run: steering allowed (the wall run's clip ranges ask for it) | host/wallrun.cpp, port/include/msm2/wallrun.h |
| 4a2d2047 | AnimScaleDriverRateOffEvent | 1 | 0 | 1 | WingSuit_Updraft | web wings: driver rate scaling off | port/abilities/web_wings.cpp |
| 57180d87 | StopJumpEvent | 1 | 0 | 2 | Dodge_Under_Slam | ends the jump phase (the synced throw's run reads it) | port/state/synced_throw_run.cpp |
| 669c4718 | AllowWallRunTransitionEvent | 1 | 0 | 3 | HandPlant_ToWall | wall run transition window (launch-to-wall reads it) | port/include/msm2/launch_wall.h |
| 7adfbb7e | AnimScaleDriverRateOnEvent | 1 | 0 | 1 | WingSuit_Updraft | web wings: driver rate scaling on | port/abilities/web_wings.cpp |
| aeb43c1f | AnimReReactEvent | 0 | 1 | 4 | ProneGround_Knockback | hit react: may re-react from here (the hero's hit react state reads its time: immunity end) | port/include/msm2/state_hit_react_state.h, port/state/hit_react_state.cpp |
| c34cc0cc | WebLineFireIdleMarkerEvent | 1 | 0 | 2 | WebYank_Intro_2H | web line fire: the attach clip's idle marker time | port/include/msm2/state_web_line_fire.h, port/state/web_line_fire.cpp |

The other 60 (1 to 3 hosted classes each, named nowhere in the code; hosted class count in brackets): HeroAnimYankFailedTransitionEvent (3), CombatCameraStartCustomFOVEvent (3), AnimPropSpawnByAssetEvent (3), AnimDamageClearEvent (3), SyncedAnimForceMoveOffEvent (2), AnimWeaponForwardEvent (2), WebTearBeginEvent (2), HeroYankWeaponMarkerEvent (2), SyncedAnimForceMoveOnEvent (2), HeroPropTransferEvent (2), CatFinisherEvent (2), AnimMotionInflectionPointEvent (2), AnimPartialRagdollConditionEvent (2), WhipsToProceduralEvent (2), IgnoreAnimatedCameraEvent (2), HeroTriggerIronArmsRetractEvent (2), BotDeleteOffscreenEvent (2), AnimVentThresholdCrossedEvent (2), CameraStopTrackingVictimEvent (2), WebTearEndEvent (2), SyncedAnimInterruptTagEvent (2), CameraFinishBlendOutEvent (2), IronSpiderArmsEvent (2), AnimSetVarEvent (2), AnimTriggerCustomPostSyncReactionEvent (2), BodyContactVFXEvent (2), AnimBodyMoveHeadEvent (2), MeleeEquipableAnimRetractStartedEvent (1), HeroSlingOverrideStartEvent (1), HeroSpiderAssaultAnimDamageClearEvent (1), ElectrifiedStatusStopEvent (1), AnimDodgeStartEvent (1), GroundFlopEarlyTransitionEndAnimEvent (1), AnimRemoveWAMComboTagEvent (1), HeroAnimVenomDashImpactAOEEvent (1), HeroParryRemoveShieldEvent (1), ? (1), HeroAnimVenomImpactDashHitEvent (1), HeroPitchBlendStopEvent (1), HeroSpiderAssaultAnimDamageEvent (1), EarlyTransitionOnMissEvent (1), SyncedAnimOrientationHintEvent (1), AirTrickFailSetupEvent (1), AnimDodgeEndEvent (1), HeroIronWhiplashAOEEvent (1), AnimSlottedAbilityCancelInterruptAudioMarkerEvent (1), HeroIronWhiplashActivateStatusSpreadPerkEvent (1), HeroAnimVenomImpactDashStartRotationEvent (1), HeroReParryInputTimingEnabledEvent (1), HeroIronWhiplashStaggerEvent (1), HeroReParryInputTimingDisabledEvent (1), HeroSlingOverrideEndEvent (1), HeroVenomDashToJumpTransitionWindowEvent (1), ClearWAMTargetStateEvent (1), ? (1), MeleeEquipableAnimRetractFinishedEvent (1), BossPhaseTransitionTriggerEvent (1), HeroAnimFireEvent (1), HeroParryDamageStopEvent (1), ? (1)

## 9. Found on the way, not fixed: the melee state's attack tags lose their target **[exe] [run]**

Looking for who sets BackAttack's `kRange` on the host: `HeroStateMeleeBase` vf24 (0x1247b30, decompiled) is

    graph +0x74 = (+0x74 & ~0x104) | 4;  0x28cb150(graph, 0);
    if (state +0x15c) 0xfbb0a0(user, ...);
    0xfbb590(user, 0x28a8970(state + 0x13c), state + 0x144, *(u32*)(state + 0x140), state +0x15c == 0);

The second argument of the attack tags is **the move's target actor** (the handle at +0x13c, `MeleeSynced::object`). The port's
`Vf24` calls `e.UserTarget(s.heading, s.move, s.stance == 0)`: the env has no target, and the host's implementation passes 0
(`melee.cpp` 179: `userAttack(g(), 0, ...)`; `air.cpp` 2637 passes the target; `swingkick.cpp` 395 passes 0, and what MSM2's swing kick
passes was not read). With target 0 the
ported `AttackTags` sets `kMeleeTarget = kMeleeTargetMissing`, `kRange = kRangeShort` (distance 0) and no `kHitDirection` at all.

What that does to the hosted classes whose groups are keyed by these tags (a probe on the scratch graph: tags set as the function sets
them, the class requested, one frame; the probe was a temporary function in cliptags_host, not committed):

| class (action) | group key | tags as the host sets them today (no target) | with the target, 2 m, facing | with the target, 4 m, from behind |
|---|---|---|---|---|
| **DodgeUnder** (34, Synced) | kHitDirection Front / Back, no default | **no clip, 0.0333 s** | 1.5667 s, 48 frames (aggro_dodge_hit_under_turn) | 1.5667 s, 48 frames (..._fromback) |
| Combo_Ground_1 (69) | kRange Long / Short, default | 2.1000 s, 64 frames | the same | 1.7000 s, 52 frames |
| Combo_Ground_2 (50) | kRange Short / Long, no default | 1.2000 s, 37 frames | the same | 1.4333 s, 44 frames (roundhouse_long) |
| BackAttack (57) | kRange Long / Short, no default | 2.0667 s, 63 frames | the same | 2.1667 s, 66 frames |

So the move that "ends after two frames" on a host that never set `kHitDirection` in the session is **DodgeUnder**, the move before
BackAttack, and the long variants of the ground combo and of BackAttack are never chosen. (A melee air move sets `kHitDirection` through
air.cpp; the tag then stays on the graph and DodgeUnder resolves with the stale side.) `WebSling_Strike` (kMeleeTarget Present / Missing,
no default) is the other hosted class keyed by these tags; which path sets its tag I did not follow.
Not fixed here: it is `port/state/melee_synced.cpp` + its env, oracle and host (`melee.cpp`), outside this round's files and in other
workers' hands. The fix is one argument: `UserTarget` takes the target (state +0x13c through 0x28a8970), the host passes the WAM actor of
that handle as air.cpp does. Not run live: I have no take that shows DodgeUnder on the host.

## 10. What the lead does at the merge

1. Merge the branch; the plugin, the engine and the tests must be built from the merged tree **together with** step 2: old binaries abort on
   a TSAG0005 file ("not a TSAG0004 file") and new ones on a TSAG0004 file.
2. Regenerate the three graph files into the shared directory: `data/venv/bin/python anim/graph_data.py peter`, `... miles`, `... hunter`
   (about 2 s each). Expected lines: `2708 classes, 5358 clips (18712 events), 749 groups (193 with a next animset), 117 missing, 193 aliases`;
   `3121 classes, 6464 clips (23959 events), 1038 groups (361 with a next animset), 114 missing, 362 aliases`;
   `565 classes, 1080 clips (3113 events), 225 groups (0 with a next animset), 16 missing, 0 aliases`.
3. **No re-bake.** `peter_clips.tsv` and `hunter_clips.tsv` stay valid: no class, group id or clip id the bake wrote changes (`checkBaked`
   passes on the new graph with the existing tsv), and the baked Fastfall_Land_Roll idle clip already is the 34-frame asset. The next bake
   reads TSAG0005 through the changed `tsag_read` (parsed here on the new files with `volumes/.venv`: 749 / 225 groups, every clip id's
   label equal to the old rule's; the bake itself was not run).
4. Frozen session copies of the tsag (sbs sessions) are TSAG0003 / TSAG0004 and are read by `anim/graph_trace.py` only, which takes all three.
5. Live: after a fast fall with the stick released, the landing roll to the crouch is 1.1 s (was 1.3 s): JumpLand ends 0.2 s sooner there.
   BackAttack: the takedown log's check 6, and before it DodgeUnder itself (section 9).
6. PENDING / PROGRESS: not edited by me (the files move under every worker). Rows to touch: the anim graph runtime row ("Actor AnimSets
   resolve in installed order") and Phase 1 defect 17's BackAttack note.

## 11. Not done, open, and what is only inferred

- Not run: the bake, the mingw plugin build, anything live. `tests/render/msm2_renderer_test` (reads `data/anim/graph` by a fixed path).
- The fall-through is not in `bake_classes.py`'s `group_entry` nor in `GraphSwingAnim::checkBaked` (section 6).
- The modifier (node +0x48) is the resolving animset's in MSM2 (0x28f87c0 returns it with the clip); the port takes the first animset of
  the list that gives the key that asset, as before, also for a variant of a later animset's group. Whether those modifiers differ was not
  examined (all pose oracles pass).
- `tests/animgraph/query_oracle.cpp`'s recorded-instance replay finds a dumped node's clip record by the key at node +0x34; for a key with
  an alias record (Miles' Idle variant only) the asset id at +0x50 would be the right handle.
- The lookup entry's kind 0x8000 (against 0) on a third of the plain clips: only the low byte is read by 0x28f70b0; what the bit means was not read.
- Section 8's "what it is" column is from names. Its 26 flagged rows are candidates: each needs its reader checked before the type goes
  into `EVENT_TYPES` (adding a type changes what a hosted state sees).
- BackAttack on the live host: the tag path was read, not run.

Wall-clock by the machine's clock: 23:03 to about 00:10. IDA: one decompile batch (0x28f70b0, 0x28dc900, 0x28dbef0, 0x28f87c0, 0x28f8cb0,
0x28f9460, 0x28f5880) and 0x1247b30.

## Lead review of round one (2026-10-13 00:35)

Rebased on main 2a82b94a4. The cine webs (merged the same night) used the removed Clips::AssetOf and the by-key
Get / Modifier: cineweb.cpp and melee_weblines_host.cpp now build a ClipDef from the prop's animset lookup record.
Whole tree builds. The three graphs regenerated with the counts the worker gave (peter 5358 clips, 749 groups, 193
with a next animset, 117 missing; miles 6464 / 1038 / 361 / 114; hunter 1080 / 225 / 0 / 16; about a second each).
graph_select_oracle on them: 39,172,824 checks, 0 mismatches; mutants of mine: the walk going on after a kept
status too: 1,911 mismatches; no walk at all: 22,195.
The shared data/anim/graph files are TSAG0005 since 00:13 (the old three are in data/scratch/claude/graph4 until the
merge has held a day). Of the 80 host / graph tests, 30 of the first 31 pass and animgraph exits 1 as before the
round; the rest (the long replays) were still running when this was queued.
Next round: the attack tags' target the worker found missing (HeroStateMeleeBase vf24 passes the move's target to
0xfbb590: kHitDirection never set, kRange always Short, DodgeUnder without a clip), and the 26 clip event types that
ported code asks for and gets "no event".

## Round two (2026-10-13): the attack tags' target, the user's facing, the clip events ported code asks for

Commits (branch claude-animdata on main cae7f1701): 369182a7c the target in vf24's attack tag call, the host's actor, the oracle's
no-stance branch; 0a4b03065 the user's facing, melee_range_host; a945af222 TSAG0006 and the seven event types; the log commits.

Rebased on main cae7f1701. No game, no bake; the shared `data/anim/graph` untouched (tests on a scratch graph directory). Everything
through `tools/capped.sh`, `ulimit -c 0`, niced; the recordings were read by scripts one at a time, no replay of the test set.
Marks as in round one; **[take]** = read from an MSM2 recording, **[gta]** = read from a GTA session of the host.

### R2.0 Short version

1. **The attack tags get their target** (0x1247b30 -> 0xfbb590): `MeleeSyncedEngine::UserTarget` takes the move's target (state +0x13c), the host
   passes its WAM actor. `kRange`, `kHitDirection` and `kMeleeTarget` are now MSM2's.
2. **A second cause, found by the offline proof: the host's `HeroWAMUser::facing` was never initialized.** MSM2's activation 0xfb8700 sets
   +0xe0 to the actor's forward; the host left it zero, the per-frame update only turns the vector (a zero vector stays zero), and the attack
   tags' `kDirection` was therefore **always West**. Three GTA sessions of tonight show it: Combo_Ground_1 played the *left* intro
   (`aggro_melee_intro_lft_spinleftkick`, baked variant v84033e11) on all 116 frames it was on, never another. Fixed in `HostWam::reset` (one line).
3. With both, the host picks MSM2's own clip in every case I could take from a recording: dev/thin-1's Combo_Ground_1 at 4.06 m behind-right
   (impact 0.6702 s), at 3.21 m behind-left (0.6000 s), at 0.89 m in front (0.3021 s), Combo_Ground_2 at 6.05 m (0.3333 s) and at 1.02 m
   (0.3000 s). DodgeUnder has its clip (1.5667 s, front or back by the side) and BackAttack its long clip beyond 2.5 m.
4. **Clip events**: the graph file now says which payload types it carries and which the clips have besides (TSAG0006). A reader that asks for
   a type the data dropped unseen gets an exception instead of "no event". Seven of the eight types of the brief are carried now;
   `FinalizeMotionEvent` is not, on purpose: with it the hosted wall run reaches its root motion 0x425ee0, which the host does not have.

### R2.1 The attack tags' target and the user's facing

**What MSM2 does [exe].** `HeroStateMeleeBase` vf24 0x1247b30: `0xfbb590(user, 0x28a8970(state + 0x13c), state + 0x144, move, stance == 0)`.
The attack tags (ported, `port/wamuser/attack.cpp`, its own oracle) set on the hero graph: `kDirection` from the direction to the target
(the heading without one) in the basis of the user's facing +0xe0 (North within 45 degrees of the facing; East / West to the sides;
SouthEast / SouthWest when the forward part is below -0.5); with a target `kHitDirection` (Back when the direction to the target agrees
with the target's own forward, else Front), `kMeleeTarget` Present; `kRange` from the distance against the action's
`AnimFilterShortRangeMax` (def +0x198) and `AnimFilterLongRangeMin` (+0x19c): Short up to the first, Long from the second, Medium between.
The user's facing: the activation vf7 0xfb8700 (decompiled) sets +0xe0 to the actor transform's forward (row 2 over the scale, (0, 0, 1)
without a transform); the update 0xfbc640 then turns it toward the actor's forward at rate -6.

**What the host did.** (1) `MeleeSyncedEngine::UserTarget(heading, move, noStance)` had no target; the oracle's port side read the handle
from the state itself, so the port was exact by that convention, and the host's implementation passed 0: no `kHitDirection`, `kRange`
Short, `kMeleeTarget` Missing. (2) `HostWam::reset` zeroed the user and never set the facing; `BlendDir` of a zero vector is a zero vector,
the basis of a zero direction is zero, side and forward are 0, and the tag falls through to West every time.

**Changes.**
- `port/include/msm2/state_melee_synced.h`, `port/state/melee_synced.cpp`: `UserTarget(uint32_t target, heading, move, noStance)`, vf24
  passes `s.object`. The target is in the signature now, a host can not leave it out.
- `gta/plugin/src/msm2host/melee.cpp` (one line): `userAttack(g(), f->wam->actorOf(target), ...)`. The actor's position and transform are
  the ped's (HostWam's actor of the handle, as the air melee already passed it); the thresholds are the move def's own +0x198 / +0x19c,
  which HostWam builds from the install's WAM graph file (2.5 / 2.5 for ComboGround1, ComboGround2, DodgeUnder and BackAttack).
- `gta/plugin/src/msm2host/wam.cpp` (one line in `reset`): `user_.facing` = the hero actor's forward, as 0xfb8700. Nothing else reads the facing.
- Not changed: `swingkick.cpp` 394 passes 0 as well, and MSM2's swing kick passes its target too (its vf24 0x1256a20 runs the base's; the
  swing kick oracle compares exactly that). It is the same one-line fix; I left it because it changes an accepted traversal move's tags
  (`kRange` by distance where the kick's own code does not overwrite it) and I have no take of it.

**Oracle [run].** `state_melee_synced_oracle <rec> <testset> 10100000`: 1,010,720 OnEnter cases (vf11 0x1252bb0, which runs vf24 through
the real vtable; the log compares whether the actor handed to 0xfbb590 is the target's), 70,700,000 checks over the ten entry points,
0 mismatches. The generator never produced stance 0 (4 random bytes), so vf24's no-stance branch had no coverage: it now zeroes the
stance in a quarter of the cases. Hand mutants at 300,000 OnEnter cases: no target (225,281 mismatches), the second target (299,926), the
target only with a stance (0 before the generator change: it escaped; 56,342 after).

**The takes [take].** dev/thin-1, dev/hitpause-1 and dev/hitfx-1 record the SyncedAnimManager at every solve (0x36a25d0, 0xcb0 bytes):
per participant the clip class (+0x3c), the SyncedAnimImpactEvent time of its clip (+0x44) and its world transform (+0x1a8). The impact
time names the clip (install: Combo_Ground_1's group has ten entries by kDirection x kRange: the five `*_spinleftkick` clips at 0.3021 s,
`aggro_melee_introlong_fwd` 0.5021, `_r180` 0.6702, `_l180` 0.6000, `_l90` 0.5000, `_r090` 0.5021; Combo_Ground_2: `combo_02_v2` 0.3000,
`combof2_roundhouse_long` 0.3333). All 68 Combo_Ground_1 / _2 moves of the three takes:

| class | target | moves | clip |
|---|---|---|---|
| Combo_Ground_1 | within 2.5 m | 23 | all Short (0.3021) |
| Combo_Ground_1 | beyond 2.5 m | 2 | both Long: 3.86 m -> 0.6702 (r180), 3.11 m -> 0.6000 (l180) |
| Combo_Ground_1 | no guest | 14 | all Short |
| Combo_Ground_2 | within 2.5 m | 20 | all Short (0.3000) |
| Combo_Ground_2 | beyond 2.5 m | 1 | Long: 5.91 m -> 0.3333 |
| Combo_Ground_2 | no guest | 8 | all Short |

No DodgeUnder and no BackAttack is in these takes.

**The host, offline [run].** `tests/host/melee_range_host.cpp` (new, 20 checks, PASS): the press rig's real WAM picker, X toward a ped at
the take's geometry (the guest in the hero's frame at the manager's first solve), the picked move started through
`HostMeleeSynced::begin` on the hero's graph, the real melee manager and the bot host; then the graph's tags and resolved clip.

| case (MSM2 space: x left, z forward) | host before | host now | MSM2's take |
|---|---|---|---|
| Combo_Ground_1, ped at (-0.035, +0.886), 0.89 m | West, Short: `intro_lft_spinleftkick`, 64 frames, impact 0.3021 | North, Short: `intro_fwd_spinleftkick`, 64 frames, 0.3021 | 0.3021 (thin-1 8549) |
| Combo_Ground_1, ped at (-0.629, -4.012), 4.06 m | West, Short: `intro_lft`, 0.3021 | SouthEast, Long: `introlong_r180`, 52 frames, 1.7 s, 0.6702 | 0.6702 (thin-1 3605) |
| Combo_Ground_1, ped at (+1.429, -2.873), 3.21 m | West, Short: `intro_lft`, 0.3021 | SouthWest, Long: `introlong_l180`, 52 frames, 0.6000 | 0.6000 (thin-1 7165) |
| Combo_Ground_2, ped at (0, +1.018) | Short: `combo_02_v2`, 37 frames, 0.3000 | the same | 0.3000 (thin-1 3652) |
| Combo_Ground_2, ped at (+4.070, +4.472), 6.05 m | Short, 0.3000 | Long: `roundhouse_long`, 44 frames, 1.4333 s, 0.3333 | 0.3333 (thin-1 6917) |
| DodgeUnder, ped 1.5 m ahead, facing the hero | **no clip, 0.0333 s** | `aggro_dodge_hit_under_turn`, 48 frames, 1.5667 s | none |
| DodgeUnder, the ped's back to the hero | no clip | `..._fromback`, 48 frames | none |
| BackAttack, ped 2.0 m, from behind | Short, 63 frames, 2.0667 s | the same | none |
| BackAttack, ped 3.5 m, from behind | Short, 63 frames | Long, 66 frames, 2.1667 s | none |

The Combo_Ground_1 rows run the whole start. The rig's picker does not reach a second hit, a dodge or a back attack (its fake hero has no
clip clock), so the other rows request the class under the tags `HostWam::userAttack` (the call vf24 makes) sets for the rig's real target;
"before" is the same call without the target. The "host before" Combo_Ground_1 column is the West tag read in the GTA sessions (below)
and reproduced by the test before the facing fix. Every variant the fix selects is baked (`peter_clips.tsv`: Combo_Ground_1 nine,
Combo_Ground_2 two, DodgeUnder two, BackAttack two).

**The live host before [gta].** `combat.csv` of hfx-combo-20261013-000835, hfx-whiff-20261013-000850 and rt7-x-20261013-000249:
`combo_ground_1_v84033e11` (= 3c9332b3 -> 00bc9b32, `aggro_melee_intro_lft_spinleftkick`) on all 116 frames of the hero's clip column,
`combo_ground_2_vbdd93696` (Short) on all of its frames.

**What changes for a player.**
- The first hit of the ground combo starts with the kick that matches where the target is: straight ahead when he is in front (it was
  always the turn-to-the-left intro), a half turn over the right or left shoulder when he is behind, and beyond 2.5 m the longer lunge
  (impact at 0.50 to 0.67 s instead of 0.30 s, the clip 1.53 or 1.7 s instead of 2.1 s).
- The second hit is the long roundhouse (1.43 s, impact 0.33 s) on a target beyond 2.5 m.
- DodgeUnder plays its 1.57 s turn under the attacker, from the front or from behind, instead of ending after two frames in a session
  where no air attack had left a `kHitDirection` on the graph.
- BackAttack takes its long clip beyond 2.5 m.
- Not checked: the other classes keyed by these tags (WebSling_Strike by `kMeleeTarget`, TraversalStrike_Ground by `kHitDirection`, Land
  and the web strike intros by `kRange`) are set by their own states; I did not follow which of them call the attack tags.

### R2.2 Clip events: a dropped type no longer answers "no event"

**The mechanism.** The builder knew which payload types it kept (`EVENT_TYPES`) and dropped every other event without a trace; the graph
answered a query for any other type with nothing. Now:

- `anim/graph_data.py` writes, after the clip records (format **TSAG0006**), the carried types and every other payload type on the written
  clips, each with a flag "known not carried". Known are `RUN_TIME_EVENT_TYPES` (7: the audio, time scale and spawn-actor payloads the
  hosts read from the install at run time) and `ASKED_NOT_CARRIED` (30: every other type on the heroes' or the hunter's clips that `port/`
  or `gta/plugin/src` names as a constant, each with its reader in a comment).
- `Data::CarriesEvent(type)` (port/animgraph): true for a carried type; false for a type on no clip (there is no such event) and for a
  known one; **`std::logic_error`** for a type the clips have and nobody listed ("clip event type 0x... is on the graph's clips but not
  in the graph data"). `Graph::FirstEvent` and `Graph::EventsOf` ask it first (`Graph::Answers`: the native wildcards 0 and 0xffffffff
  and a bound graph's authored audio types pass). An exception, not `Fail`'s abort: the hosts hand back on it with the message.
- Peter's file: 92 types carried, 199 on the clips and not carried, 25 of them listed as asked for (hunter: 80 and 3).
- `clip_events_test` checks all four answers: Combo_Ground_1's ComboWindowEndEvent and MeleeAnticipationEndEvent at MSM2's times (below),
  a type on no clip, a known one (WAMPoseTagEvent), and the throw (SwingIntroFollowAnimEvent, on 113 hosted clips, asked for by nothing).
- Not covered: a consumer that compares the types of the frame's delivered events (`e.ev->type == ...`, `Ported::deliverEvents` and the
  ground / run / wall run hosts) asks nothing, so a dropped type there still never arrives silently. All the types those sites compare are
  carried now (CameraStartBlendOutEvent was the one that was not). And a type that only reaches a query through data (a config that names an
  event) is not in my scan of the constants: it throws on its first query, with its hash.

**The types added (`EVENT_TYPES`), with their readers.**

| type | reader | the host before | now |
|---|---|---|---|
| ComboWindowStartEvent 0xa94d2cc3, ComboWindowEndEvent 0x162be276 | the WAM picker's lock-on entry (`LockOnEntry` 0xfc5e30 from the move's start 0xfca200; `HostWam` `AnimConfigFloat` -> `Graph::FirstEvent`): the window [from, to] of the running move's anim time in which a press counts as the buffered follow-up (`InLockOn`: the buffer is at least 0.6 s, the follow-up starts at the entry's time) | both -1: from = AllowComboTransition - 0.3 (at least 0.1), to = max(AllowEarlyTransition, from) | from = the start event where the clip has one, to = the end event. Combo_Ground_1 (intro_fwd): to 0.8687 -> **1.0363 s**; its long r180 clip: 1.2666 -> 1.4666; Combo_Ground_2: 0.7333 -> 0.8667 (long 0.9 -> 1.0667); DodgeUnder: [0.4, 1.1] -> [0.28, 1.0667]; BackAttack: 1.1828 -> 1.1804 |
| MeleeAnticipationEndEvent 0x841294e0 | the picker's attack timing request (`LockOnRequest`: the rate sections of a move with a `WamAttackTiming`: anticipation [0, this time], action up to the impact, to-combo, recovery) | -1: no anticipation section, its rate added to the action's over [0, impact] | the clip's time (Combo_Ground_1 0.2354 s; 39 hosted classes have it). The request itself (0x3b5da0, the actor's pose info component) is not hosted (`HostWam` `AnimRequest` is empty), so nothing changes for a player yet |
| HeroDodgeTimeScaleStartEvent 0xa1d4a502 | `DodgeManagerStart` / `DodgeManagerChain` (`ActorRecoveryTime`, 0x3256ed0(actor, type, 0); `Ported`'s lambda -> `FirstEvent` on layer 0) into manager +0x1cfc: the dodge clip's time at which the counter dodge's time scale (`ThreatRecoveryTimeScale`) starts | -1: the time scale started on the dodge's first frame | the clip's event: Dodge_Counter_Away 0.0827 s, DodgeUnder 0.3 s, Air_Dodge_Counter_Away 0.2824 s (11 hosted classes) |
| CameraStartBlendOutEvent 0xf65b1f45 | `Ported::deliverEvents` -> `animCam_.startBlendOut()` (anim_camera.h) | never delivered: the anim camera blended out only at the move's end | delivered at the hero clip's time (18 hosted classes: Kill_Air_To_Ground_v1 0.932 s of 1.667, Cat_Finisher 3.467 of 3.833, ...) |
| AllowWallRunSteeringEvent 0x39f3330f | the wall run's clip request (`RequestAnim` 0x1424b40, range 2 -> `anim_range2`; wallrun.cpp `RequestClip` -> `FirstEvent`) | -1: `anim_range2` -1 or 1e30 by the caller's flag | Wall_Run_Up_Intro 0.266 s (the one hosted class) |
| HeroSetBeamModeEvent 0x305e5717 | the beam move processor's events 0x120bec0 (`BeamMoveProcEvents`; beam.cpp `ClipEvents` -> `EventsOf`, the payload's `BeamAction`): kind 0 the time into `landTime`, 1 `turnFrom`, 2 `turnTo` | no events: all three -1 | Beam_Move_Intro: turnFrom 0.0002, turnTo 0.533; Beam_Move_Outro 0.4036 and Beam_Intro_ToOutro 0.0259 into landTime. `BeamAction` is an enum stored by name (0x41287693: kFlipMirrorImmediate 0, kFlipMirrorNextAnimOn 1, kFlipMirrorNextAnimOff 2): the builder writes the value (`ENUM_FIELDS`) where it wrote the name's hash |

**Not added: FinalizeMotionEvent 0x3889fb34.** It is the wall run's clip range 1 (`anim_range1`), and with a time there the wall run's
facing 0x1427ce0 (port/wallrun/facing.cpp) takes the clip's root motion until that time: `WallRunWorld::RootMotion` (0x425ee0), which the
host answers with `unreachable("root motion 0x425ee0")`. With the type carried `wallrun_host` aborts on exactly that, and a live wall run
would hand back. So the hosted wall run has been running without its root-motion phase because the event never arrived; that is a wall
run task (host 0x425ee0, then carry the type). The type also feeds Run (`EventTime`), the beam move (+0x1ec; with it carried 3 of
beam_host's scenarios end differently: 499 instead of 496 return to BeamIdle) and the web wings. It is in `ASKED_NOT_CARRIED` with this
reason.

**What the takes show [take].**
- The picker's own queries, dev/wampick-2 (0x3256e90 answers per probed clip, re/specs/enemyreact/wampick.spec): for the 2.1 s clip
  ComboWindowEndEvent **1.0363** (7 calls), ComboWindowStartEvent -1 (7), MeleeAnticipationEndEvent **0.2354** (9); for the 1.3 s clip
  0.9333 and 0.2708. Of the 25 query groups that ask for one of the three types the old graph file can give the recorded answers for 3
  (those where MSM2 answered -1 throughout), the new file for 25 of 25. The picker's lock-on entries in the same take (+0x2f8 of the
  picker dumps): (from 0.2021, to **1.0363**, time 0.5021) nine times, (0.2333, 0.9333, 0.5051) twice, (0.1, 1.1262, 0.6262) twice:
  the "now" column above, where the host had to 0.8687.
- The dodge manager, dev/spidersense-1 / -2 / -3 (the manager's summary block +0x1cd0 at every update): +0x1cfc is **0.0827** at each
  type 3 dodge start (twice in -1, once in -2; 0.0840 once in -2 and once in -3), 0.0976 and 0.2272 at type 2 starts, 0.0 at type 12
  starts, and back to -1 a few frames later (4 frames for 0.0827 s). 0.0827 s is Dodge_Counter_Away's event in the install.
- The anim camera: docs/re/finisher-feel.md already has it from the finisher takes ("Return minus blend-out time = the
  CameraStartBlendOutEvent of the hero clip", E + 65 and E + 214 frames; Kill_v13 and Kill_Air_To_Ground_v1 at 2.866 s and 0.932 s).
- The wall run steering and the beam mode events: see the scan below.
- MSM2's recorded answers to clip event time queries over the test set's 35 sessions (every hook on 0x3257000, 0x3256ed0 and 0x3256e90:
  the payload type asked and the time answered; a scan of the recordings, not a replay): 38 types are asked.
  **AllowWallRunSteeringEvent: 268 calls, 64 answered with a time** (0.266 s wherever I read the value: Wall_Run_Up_Intro's event); the
  host answered -1 to all of them. **FinalizeMotionEvent: 378 calls, 115 with a time** (0.13 to 0.67 s): Run's own reader
  (`rn_evtime`) gets a time in 110 calls, the wall run's in 5 of its 268. **AllowFiringEvent: 455 calls from Run, 105 with a time**
  (1.1333 s): in `ASKED_NOT_CARRIED`, the next candidate. AnimInitialMotionCompleteEvent is asked 1814 times by Run and never answered
  with a time (it is on no clip of the hero: the graph answers none, correctly); AnimLandEvent 5 times by the crawl corner, never with a
  time. The other 33 asked types were already carried.
- The beam move processor: the test set has no call of its update hook (`pc_bm_update`), so HeroSetBeamModeEvent has no take behind it
  here; the three kinds are read from the install and the enum table only.

### R2.3 Tests [run]

All on a scratch graph directory (the three files regenerated there, the other files of `data/anim/graph` linked); "old" is main's head
build `data/build-head/cae7f1701...` on the shared TSAG0005 files.

| test | result |
|---|---|
| state_melee_synced_oracle, 10,100,000 cases | 1,010,720 OnEnter cases, 70,700,000 checks, 0 mismatches; three hand mutants caught (R2.1) |
| wamuser_attack_oracle (the attack tags, unchanged code) | 200,000 cases (119,627 with a target), 1,000,000 checks, 0 mismatches |
| graph_select_oracle 250000 (round one's stack oracle, unchanged code) | 39,172,824 checks, 0 mismatches |
| melee_range_host (new) | PASS, 20 checks (R2.1) |
| takedown_press_host, finisher_press_host, melee_manager_host, enemy_host | PASS (96 / 51 checks), output identical to old: the facing and the target change no pick and no takedown |
| clip_events_test | PASS, 234,072 checks (old 232,245): 19,144 traversal events on Peter's clips (18,712), the query checks of R2.2 |
| graph_query_oracle | PASS, 5,214,004 checks, 0 mismatches; bound native queries described: 2,944 (2,910): the new types |
| the other 29 ctest tests that take the graph directory (beam_host, wallrun_host, wallcrawl_host, run_host, ground_host, dodge_host, dodge_binding, launch_host, scaledledge_host, pivot_host, sprint_mount_host, the three syncanim tests, webwhip_host, webstrike_host, cliptags_host, authored_sound_oracle, instance_param_oracle, ...) | exit 0, output identical to old; none throws for an unlisted event type |
| animgraph (the test set's recorded graph calls, 35 sessions, through tools/heavy.sh) | all 14 summary lines identical to old (event times 1267 / 1267, swing queries 21,698 / 21,698); no throw; exit 1 old and new, as before round one |

With FinalizeMotionEvent carried (tried, then taken out): wallrun_host aborts on `root motion 0x425ee0 is not reached on the host`, and
beam_host's summary changes in two counts (R2.2). With HeroSetBeamModeEvent's `BeamAction` as the name's hash instead of the enum value
the beam test did not change either: it does not look at the three times.
The whole tree builds with clang (`ninja -C build`). Not built: mingw.

### R2.4 What the lead does at the merge

1. Build the merged tree and regenerate the three graph files together (the format is **TSAG0006**; a binary of either side aborts on the
   other's file): `data/venv/bin/python anim/graph_data.py peter`, `... miles`, `... hunter` (about 2 s each). Expected lines:
   `peter.tsag: 2708 classes, 5358 clips (19144 events), 749 groups (193 with a next animset), 117 missing, 193 aliases, 92 event types
   carried, 199 on the clips and not carried (25 of them asked for by ported code)`; miles `6464 clips (24423 events), 1038 groups (361),
   114 missing, 362 aliases, 92 carried, 206 not carried (25)`; hunter `1080 clips (3114 events), 225 groups (0), 16 missing, 0 aliases,
   92 carried, 80 not carried (3)`.
2. No re-bake: no class, group id or clip id changes; `peter_clips.tsv` already has every variant the tags now select (Combo_Ground_1 nine,
   Combo_Ground_2, DodgeUnder and BackAttack two each). The bake's reader takes TSAG0006 (the lists at the end are not read).
3. Live, in this order: (a) X at a ped in front: the forward spin kick intro, not the left turn; X at a ped 3 to 4 m away and behind: the
   half-turn lunge (the hero's clip is `combo_ground_1_vefcd6f80` or `_v19684fee` in combat.csv); the second hit on a ped beyond 2.5 m:
   `combo_ground_2_v8ee88e50`. (b) DodgeUnder (dodge toward an attacking ped): the 1.57 s turn plays; then X from behind: BackAttack.
   (c) A combo with late presses: the second X up to 1.04 s into the first hit still continues the combo (it stopped counting at 0.87 s).
   (d) A perfect dodge: the slow motion starts 5 frames into Dodge_Counter_Away instead of on its first frame. (e) A finisher with a
   CameraStartBlendOutEvent (Kill_Air_To_Ground_v1, Cat_Finisher): the camera starts back at the event, before the move ends. (f) A wall run
   up from the ground and a beam walk: unchanged in the offline tests; watch for a hand-back with "clip event type ... is on the graph's
   clips": that is a reader asking for a type nobody listed (R2.2), and the message names it.
4. The swing kick's attack tags still go without the target (`swingkick.cpp` 394): one line, when a take of a swing kick on a ped exists.

### R2.5 Not done, open

- FinalizeMotionEvent and AllowFiringEvent (both asked by Run in MSM2's recordings and answered with times) and the other 28 types of
  `ASKED_NOT_CARRIED`: each needs its reader looked at; FinalizeMotionEvent needs the wall run's root motion 0x425ee0 first.
- The frame-event consumers are not behind the new check (R2.2).
- The lock-on window and the dodge's recovery time are checked at the graph (the events' times against MSM2's answers), not through
  `Ported`: its readers are in ported.cpp, which only the mingw build compiles. The mingw build was not run this round either; the
  plugin files I changed (melee.cpp, wam.cpp) are compiled by the clang host tests.
- DodgeUnder and BackAttack have no take with the manager hooks; their rows are the install's groups under the ported tags.
- `melee_range_host` reaches Combo_Ground_2, DodgeUnder and BackAttack by their tags, not through the picker (the rig's fake hero has
  no clip clock, so no combo window and no dodge).
- MeleeAnticipationEndEvent is carried and read, and its consumer (the anim rate request 0x3b5da0) is not hosted.

## Lead review of round two, merged (2026-10-13 03:10)

Rebased on main df201d7c2, whole tree built. The three graphs regenerated as TSAG0006 with the worker's counts (peter
19144 events, 92 types carried, 199 not carried, 25 asked for; about a second each) and installed in data/anim/graph
at 03:00 (the TSAG0005 three are in data/scratch/claude/graph5b for a day). 16 tests pass: melee_range_host,
state_melee_synced_oracle, graph_query / graph_select oracles, clip_events_test, ground_host and the host tests of
the other workers' areas. Mutants of mine: the state handing no target to the attack tags: state_melee_synced_oracle
and melee_range_host fail; the user's facing left unset in HostWam::reset: melee_range_host fails.
Live (GTA of 01:44, this build), no fatal:
- a2-front (X, a ped 1.2 m ahead): combo_ground_1_v32faf816 on all 129 frames (the forward intro; the left-turn
  v84033e11 before), dead at 0.42 s.
- a2-far (4.0 m): combo_ground_1_v254d194c, 95 frames, dead at 0.64 s (the long lunge).
- a2-combo (four X, one_hit 0): combo_ground_1_v32faf816 34, combo_ground_2_vbdd93696 37, combo_ground_3 36,
  combo_ender_ground_v2 112. a2-two, a2-fin (Kill_v16), a2-td (Stealth_Kill_v1): as before.

## Round three (2026-10-13): the air combo, the swing kick's target, FinalizeMotionEvent / AllowFiringEvent, two events through Ported

Brief: PENDING known defect 15 (prove or disprove round two's two causes, fix what is left), the swing kick's target, the wall run's root
motion 0x425ee0 and FinalizeMotionEvent, then AllowFiringEvent, and an offline whole-traversal scenario each for the lock-on window and the
dodge's time scale start. Same marks as before: **[exe]** read in Spider-Man2.exe, **[take]** read in a recording, **[install]** read in
the installed files, **[run]** run here, **[inferred]**. No game was started; nothing was written into `data/anim/graph`.

Commits (branch claude-animdata, rebased on main 8bc3f9118): 16389df52 the swing kick's target, 3900207f6 the near kick's prediction and
airmelee_host, d3ccdae9f the dodge manager's recovery block and combat_events_host, 0e8a4f418 the two event types and the wall run's frame
motion.

### R3.0 Short version

1. **Defect 15 is not caused by round two's two causes, and it does not reproduce offline on main.** With both round-two fixes taken out
   again the air attack path is the same in every frame (state, position, heading, class, clip, clip time); only the kDirection tag differs,
   and none of the three classes involved selects a clip by it (R3.1). What the four NOT YET notes saw has two older causes, both fixed on
   2026-10-05 by others: the class was not baked (part 1), and HeroStateMeleeAir ran with the plain Jump motion (parts 3, 4, 6). Nothing after
   those fixes was shown to the user as the combo by itself, so the row needs his look, not a new fix: the lines to run are in R3.1.
2. What was left in the air attack path, found by running it with a ped: **X held in the air at a ped inside the swing kick's approach
   distance, under a swing point, threw** (`the melee component's prediction (vf27)`: a live fatal and hand-back). Hosted (the ported mover
   history query the dodge to wall already uses); the kick now plays its close clip there. And the swing kick's and the air-to-ground attack's
   attack tags now get the target (R3.2).
3. **FinalizeMotionEvent** and **AllowFiringEvent** are carried. The wall run's frame motion 0x425ee0 was already ported and hosted
   everywhere else (`SwingAnim::frameRoot`, the graph's +0x538 record); the wall run's world answers it the same way now, and a new test
   compares it with MSM2's 21 recorded reads: 18 bit-equal, the largest difference 1.2e-7 m (R3.3). **The graph files change: regenerate
   at the merge** (R3.5).
4. The two scenarios through `Ported` exist (`combat_events_host`) and fail on a graph without the events. **The dodge one found a
   regression of my round two**: the manager update's block that starts the time scale at the stored time was never hosted, so since TSAG0006
   a perfect dodge on a clip that has the event had no slow motion at all. The block is ported with the oracle extended and hosted (R3.4).

### R3.1 Defect 15: what the air attack picks, before and after

**What the press is [run].** X in the air goes to the WAM picker (HostWam since 2efcaf6f5, 10-06 13:12; the "WAM attack pick" stand-in of
the PENDING row and of docs/log/claude-airmelee.md is gone, air.cpp has no such note left). Through the whole traversal on the ped rig
(`tests/host/airmelee_host.cpp`: a standing jump, X 0.3 s after A, 60 Hz):

| around the hero | the press | state | class (clip) |
|---|---|---|---|
| nobody within reach (no ped, or a ped 6 m ahead) | ComboAir1, HeroStateMeleeAir | melee_air, 47 frames until the landing | Combo_Air_1 a8703c07, a plain clip (`combo_air_1`, 1.3 s) |
| a ped on the ground 1.6 to 5 m ahead | AirToGround, HeroStateMeleeTweakSync (HostSwingKick) | swing_kick, 80 frames, then idle; the ped hit once | Air_To_Ground_Attack d37b0c4e, a plain clip |
| X held 0.67 s, a swing point above | the press as above, then SwingKick 14 frames later (the MeleeAir / kick check's picker query) | swing_kick about 100 frames, then fall | SwingKick 932e8f5d, the clip group keyed kBodyScale x kRange |

In every run the heading stays the one X went down with (largest change 0.000 deg for a hero facing along, across and against the camera,
the stick at rest), the clip's time advances on every frame, and the GTA side is handed the class's baked clip (`trevorswing@class4
combo_air_1`).

**Before and after round two's fixes [run].** The two host lines of round two taken out again (the user's facing in `HostWam::reset`, the
target in melee.cpp), the same runs repeated: `kick_host`'s kick_air (61 frames: fall, melee_air, swing_kick) and six air runs of a probe (246
printed rows: every state change and every fourth frame). Every row is identical in state, position, heading, class, clip and clip time. The only difference is the tag kDirection:
West 13eb3383 (the facing a zero vector) against North 3444af63. Combo_Air_1 and Air_To_Ground_Attack are plain clips and SwingKick's
group has no kDirection key, so the tag picks nothing here. The melee.cpp line is the ground move's (HostMeleeSynced), not on this path at
all. So the two causes do not explain the defect.

**What the notes saw [log, git].** Part 1 ("locks up mid air into one pose", captured on main f1dcf8cf1): Combo_Air_1 entered the bake with
9bd172bcf (10-05 09:01); before it the class had no clip on the GTA side. Parts 3, 4 and 6 ("faces the camera ... snaps forward"): the host
ran HeroStateMeleeAir with the plain Jump motion over a recorded windup, a 180 degree turn; claude-airmelee's Task 1 ported the state's own
motion (6f372426b, 10-05 18:02; its replay: heading 337 to 339 through melee_air). All four notes are from before 18:02. Part 8, on the
videos of 19:35 and 19:48, lists what is still off in air tricks and does not mention the combo. The row stayed open because nobody showed
the user the combo afterwards and the pick was still a stand-in; the pick is the picker's since 10-06.

**The lines that show it live.** `gta/harness/combat_check.py` prints `hero states:` (the host states with their frame counts) and writes
combat.csv (columns host, anim_clip, anim_playing, anim_time, heading):
- `--peds 0 --jump 0.3 --presses 1`: `hero states: ... jump:N melee_air:N jump_land_idle:N ...`; on the melee_air rows anim_clip is
  `combo_air_1`, anim_playing 1, anim_time rising, heading constant. This is the row's sequence without the kick.
- `--peds 0 --jump 0.3 --presses 1 --hold 0.7` where there is something to swing from: `melee_air:` (about 14) then `swing_kick:` (about
  100), anim_clip `swingkick_v49da1b0a_l2500`; the heading must not flip between the two (the note's "snaps forward").
- `--peds 1 --dist 1.6 --jump 0.3 --presses 1`: `swing_kick:` with anim_clip `air_to_ground_attack`, the ped dead.
- `--peds 1 --dist 3 --jump 0.3 --presses 1 --hold 0.7` under a swing point: before this round an `event: ... fatal` line with
  `the melee component's prediction (vf27)`; now `swing_kick` with anim_clip `swingkick_ve6f7ead8_l2500` (the close clip).
`--jump` presses A before the first press only (`if a.jump and n == 0`), though its help says before each.

### R3.2 The swing kick's target, and the kick at a near ped

**[exe]** HeroStateMeleeTweakSync vf24 0x1256a20 calls the base 0x1247b30: `0xfbb590(user, 0x28a8970(state+0x13c), state+0x144,
*(state+0x140), stance == 0)`, the same call as HeroStateMeleeSynced's (round two). The port's env call had no target (the oracle's port
side answered the comparison from the case), and swingkick.cpp passed 0.

**Port and oracle.** `EnterEngine::UserTarget(uint32_t target, heading, move, noStance)`; vf24 passes `s.object`; the host resolves it
(`f->wam->actorOf(target)`). `swingkick_motion_oracle` now checks the handle the port passes against its state's +0x13c, and zeroes the
MeleeData stance in a quarter of the cases: before, `noStance` was never true in a generated case (the same gap round two had in the melee
synced oracle). 1,000,000 cases: 76,537 attack tag calls (38,158 with the target actor, 19,060 without a stance), 0 mismatches. Hand
mutants at 300,000 cases, each caught (exit 1): no target (the old host behaviour); the move's second target instead of +0x13c; the target
only with a stance.

**The tags it changes [run].** With a target: kMeleeTarget Missing f06d4e57 becomes Present fd719b99, kHitDirection is set (Front
85e3862c for a ped ahead), kRange follows the distance against the move's bounds (AirToGround 2.5 m: Short at 1.6 m, Long at 4 m). For the
swing kick itself vf24 sets kRange afterwards from its own test (move flag bit 11), so there only the first two change. Neither class
selects a clip by kMeleeTarget or kHitDirection, and Air_To_Ground_Attack is a plain clip: **the target alone changes no clip of the hero**.
It makes the tags MSM2's for whatever reads them later.

**What the takes show [take, run].** The swing kicks of the test set and of dev/swingkick-3 / -4 have no target object (the replays'
"kick without a target"); `swingkick_host` (72,601 checks) and `swingkick_host_testset` pass unchanged. No take has a swing kick or an
air-to-ground attack on an enemy, and the attack tags are in no recorded channel of those sessions (anim_setvari's caller ranges leave
0xfbb590 out). So the tags with a target are checked by the oracle and by `airmelee_host`, not against a take.

**The near kick [exe, run].** vf24's kRange test asks `[cache+0xf0] vf27(&p, t, 1, 0)` when the target is inside the action's approach
distance: HeroMoverManager vf27 0x350b910, the mover history's average speed and direction, ported long ago as `mover::AverageDirection`
(history_oracle) and hosted by the dodge to wall. HostSwingKick answered it with `unhosted(...)`, so X held at a ped 3 m ahead under a
swing point threw. Hosted the same way (swingkick.cpp `MeleePredict`). The run now: air-to-ground attack 14 frames, then SwingKick with
kRange Short and the 2.0667 s clip (`swingkick_ve6f7ead8_l2500`, the group's kRangeShort entry), the ped hit once; at 6 m kRange Long and
the 2.0 s clip. That the hold goes from the air-to-ground attack into the kick is what the ported kick check answers over the host's
picker; no take shows MSM2 doing it. HostSwingKick's other "target modes 0 and 1" calls (trajectory probe, mover target, target space,
target hold, a sub-location, the kind 5 dodge start) are still unhosted; none was reached with a ped 1.6 to 6 m ahead on flat ground.

### R3.3 FinalizeMotionEvent, the wall run's frame motion, AllowFiringEvent

**0x425ee0 [exe].** It copies 0x68 bytes from its object's +0x538; the caller reads +0x14 of the copy, the translation at +0x54c. In the
wall run's facing 0x1424d10 the object is r15 = `[[driver+0x128]+0x50]`, the hero graph, the same register it gives 0x28cc750 for the clip
time (the call at 0x1424f02). So it is the graph's frame motion record, which `pose::FrameRoots` already computes (pose_oracle)
and the other hosted states read as `SwingAnim::frameRoot` (the top mount's RootStep, Run's graphSide, the web whip). Nothing to port: wallrun.cpp `RootMotion()` returns `Layer0FrameRoot(anim, graph).t`.

**What the wall run does with it [exe, take].** While the clip's time is below its FinalizeMotionEvent (clip range 1, driver +0x204) the
facing takes the velocity from the frame motion's length along the run's direction. In the test set this happens in three sessions
(air_tricks, swing_dive, swing_hang: 21 reads), always on Wall_Run_Idle_Up_ToWallRun_U000 (675c74ae, the restart upward from the wall
idle), +0x204 = 0.2661 s: the frame motion grows from 0.009 to 0.11 m a frame, the hero accelerating up the wall over nine frames. The
host had range 1 = -1 and skipped the phase.

**`wallrun_root_host` (new) [run].** For each of those 21 reads the driver's clip is requested on the host's hero graph and advanced to the
recorded graph times: the clip's FinalizeMotionEvent on the host equals +0x204 bit for bit, and the host's frame motion equals the recorded
one, 18 of 21 bit-equal, the largest difference 1.19e-7 m. On the installed graph (without the type) it fails on the event, three times.

**Who else reads the type.** 23 hosted classes carry it [install]. Its readers:
- Run (`RunPhaseEvents`: +0x1fc, the start moves by the graph's root record +0x5b0 until then; Move_Intro 0.13 to 0.53 s by variant,
  Move_Turn180 0.4 to 0.67 s). **[take]** over the test set Run's reader is answered with a time 110 times, 18 distinct values, 17 of them
  an event time of the type on a clip of the file (one answer, 0.1666 s in abilities_ground, is on no Peter clip: not explained), and 439
  of Run's 8,980 recorded motion calls are in the root phase. The record there is the translation from the clip's start in the clip-start
  frame with the rotation so far (a left intro runs along -x while its rotation goes to -90 degrees; a pivot's z rises and falls back), and
  each frame's change of it has the length of that frame's +0x538 motion: what run.cpp's `rootRecord` builds (`rootMotion(clip, 0, time)`).
  **Not run:** a numeric comparison of the host's record with the recorded one; the start classes blend four directions on a graph variable
  I did not read from the takes. `run_host`: the reverse scenario now has an 11 frame root phase and ends as before; its printed results are
  unchanged.
- The beam move (+0x1ec). `beam_host`: 499 instead of 496 of the 1,538 walk scenarios end back in BeamIdle. No take has a beam move
  (round two); from the install only.
- The web wings' climb (`ClipRange` on its stall clip): no scenario reaches it here.

**AllowFiringEvent [exe, take].** Run's phase B keeps `max(event time, 0)` in +0x20c; driver vf37 0x13054f0 answers "the graph is past it",
which gates TM +0x688, the RB web shot from the ground (run.cpp `Tm688` -> `weaponFire`). Without the event the answer was always yes.
Over the test set Run asks 455 times and gets a time 105 times: 1.1333 / 1.1336 / 1.1026 s (the Land clips' times; Run entered while they play **[inferred]**)
and 0.5333 s (Move_Turn180); all four are event times on the file's clips. In my runs the host's Run plays its own class from its first frame, so the
event reaches it on Move_Turn180: no RB shot in the first 0.53 s of a turn-around. The second use (a start clip ending early in combat)
stays off: the host's `HasCombat` is false. **Not run:** a whole-traversal scenario for it.

### R3.4 Two events through `Ported`: `combat_events_host`

**The combo window [run].** A ped that survives the first hit 1.6 m ahead, X, then X again: 0.95 s into the first hit the melee state goes
on to Combo_Ground_2 (987295ae); 1.10 s into it there is no second hit. Stepping the gap: the last press that still continues is 1.033 s,
the first that does not 1.067 s (ComboWindowEndEvent 1.0363 s). On a graph built without round two's types the 0.95 s press fails: the
window ended at 0.8687 s.

**The dodge's time scale start: a regression of round two, fixed.** **[exe]** The manager update 0x108dde0, after its persist window
block: `if (0 <= +0x1cfc) { t = 0x28cc750(graph, 0); if (t >= +0x1cfc) { 0x108a940(mgr, +0x1d98 & 1); +0x1d98 &= ~1; +0x1cfc = -1; } }`.
The host's update (threat_host.cpp) ran the blocks before and after it, not this one, and nothing else reads +0x1cfc. Round two's log said
the time scale "starts at the event"; I had only checked the stored time. **[run]** The jump dodge off a wall (WallGrasp_Dodge, the event
at 0.1333 s) inside an attack's perfect window, 30 Hz:

| graph and host | the time scale |
|---|---|
| before round two (no event: Start starts it at once) | below 1 from the dodge's second frame |
| round two as merged | never leaves 1: no slow motion |
| now | 1 until the frame after the clip passes 0.1333 s (the sixth frame), then down to 0.30 and back |

Ported as `DodgeManagerRecovery` (port/state/dodge_manager.cpp) with `dodge_manager_oracle`'s recovery cases: the native update run as its
cooldown cases run it, the graph time and 0x108a940 answered and recorded; 300,000 cases (146,546 start the time scale, 104,298 wait,
49,156 without a time), 0 mismatches; three hand mutants caught (a time of exactly 0 never starts; the clip must pass the time, not reach
it; the chase bit not cleared). Hosted: `HostDodge::recovery()` after the persist block in `HostThreats`' update; ported.cpp gives
`attachThreats` a second callback, the hero graph's layer 0 time (the one ported.cpp edit of the round). The test's control: the ground roll
(Dodge_Ground, no event) starts the envelope with the dodge.

Which dodges this reaches on the host today: the classes with the event that a hosted state plays with a counter start. The ground roll is
not one (below).

### R3.5 Tests [run]

Rebased build (clang, `ninja -C build`), one test at a time through tools/capped.sh. "scratch" is a graph directory with the three files
regenerated by this branch's builder; "shared" is `data/anim/graph` as installed.

| test | result |
|---|---|
| swingkick_motion_oracle, 1,000,000 cases | 0 mismatches; 76,537 attack tag calls, 38,158 with the target actor, 19,060 without a stance; three hand mutants caught at 300,000 (R3.2) |
| state_dodge_manager_oracle | 2,900,029 checks, 0 mismatches; recovery: 300,000 cases; three hand mutants caught (R3.4) |
| airmelee_host (new) | PASS on shared and scratch: the three facings, the ped at 6 / 1.6 / 4 m, the three held kicks (R3.1, R3.2) |
| combat_events_host (new) | PASS on shared and scratch; on a graph without round two's four types: 3 checks fail (the 0.95 s press, the event, the start frame) |
| wallrun_root_host (new) | scratch: PASS, 49 checks, 21 reads in 3 sessions; shared: 3 fails (FinalizeMotionEvent is not in the installed file) |
| the 40 ctest tests that take the graph directory, each on shared and on scratch | exit 0 on both except wallrun_root_host on shared; output identical for 35. Different: graph_query_oracle and clip_events_test (their event counts: peter 19,280 traversal events for 19,163), beam_host (499 for 496 walks back in BeamIdle), wallrun_host (the idle scenario leaves the wall at frame 114 for 101, top y 30.10 for 30.21: the restart's root-motion phase), wallrun_root_host |
| ctest, 53 tests one at a time: every swingkick_* (motion oracle, integrate, replay, host, host_testset, hunter, kick web), every wallrun_* (13 test-set replays, 23 oracles, helpers, box ledge, wallrun_host), air_host, state_dodge_manager_oracle, the two state_threat oracles, history_oracle | 52 pass; wallrun_root_host fails as above (ctest gives it the shared graph) |
| kick_host, dodge_host, run_host, ground_host, webstrike_host, webshooter_host, melee_range_host, takedown_press_host | pass, output identical on shared and scratch (they are among the 40) |

Not run: the mingw build; the whole ctest; the `animgraph` test-set replay of round two.

### R3.6 What the lead does at the merge

1. Regenerate the three graph files (the format stays TSAG0006; two more types): `data/venv/bin/python anim/graph_data.py peter`, `miles`,
   `hunter`. Expected: `peter.tsag: 2708 classes, 5358 clips (19280 events), ... 95 event types carried, 196 on the clips and not carried
   (22 of them asked for by ported code)`; miles `24588 events, 95, 203 (22)`; hunter `3114 events, 95, 80 (3)`. Until then
   `wallrun_root_host` fails on the event (three lines) and the wall run, Run and the beam move behave as on main; nothing aborts either way.
2. No re-bake: no class, group or clip id changes.
3. Live, in the order a player meets them: (a) every start from standing and every turn-around on the ground now has its root-motion phase
   (Move_Intro, Move_Turn180): look at a few starts in each direction and a 180; this is the change with the least evidence behind it on
   the host. (b) The four combat_check lines of R3.1. (c) A wall run stopped on the wall, then up again: the restart accelerates over its
   first 0.27 s. (d) RB during a turn-around: no shot before 0.53 s. (e) A perfect dodge off a wall: the slow motion is back, a few frames
   into the dodge.
4. PENDING: row 15 could read "no offline reproduction on main (airmelee_host: heading held, clip advancing, baked clip); the two older
   causes are fixed since 10-05; needs the user's look at the combat_check lines"; row 18's "SyncedAnimCreate throws" was not reached by a
   ped on the ground (the press is AirToGround there); the near kick's throw is fixed.

### R3.7 Not done, open, and what is only inferred

- Defect 15 has no reproduction, so nothing here proves the user will accept it; the evidence is the frame rows and the history.
- A perfect dodge in the air (Dodge_Air) has no slow motion on the host, with and without round two (the same run on both graphs). Not
  looked into: its clip has no event, so it is Start's decision in the air, not this round's block.
- On the ground the host's dodge inside an attack is Dodge_Ground, whatever the stick; MSM2's takes (dev/spidersense-1 .. -3, type 3 starts
  with +0x1cfc 0.0827) play Dodge_Counter_Away there. The host's dodge type has no tracker target (dodge.cpp `TrackerTarget` false).
- The update 0x108dde0's last three blocks (the +0x1cf0, +0x1d88 and +0x1d90 countdowns) are not hosted; I did not look for their readers.
- Run's root phase and the beam move's +0x1ec: see R3.3 for what was and was not compared.
- AllowFiringEvent has no whole-traversal scenario.
- 22 types of `ASKED_NOT_CARRIED` remain.
- The mingw build was not run.

## Lead review of round three (claude, 2026-10-13)

Stacked in data/worktrees/claude-phase1 on main 7bf3b82b0 with claude-combatfix round one; one build.
- Graph files regenerated and installed in data/anim/graph before the merge (peter 19280 events, miles 24588, hunter 3120 events; the
  worker's log expected 3114 for the hunter; main has moved since its count and I did not trace the six). Format TSAG0006 unchanged.
- [run] 20 exact-name tests on the installed files, all pass: swingkick_motion_oracle, state_dodge_manager_oracle, airmelee_host,
  combat_events_host, wallrun_root_host, beam_host and the neighbours (enemy_host, kick_host, webshooter_host, webthrow_host, ...).
- Lead mutants, in the port's code: `DodgeManagerRecovery` clears no bit of +0x1d98: state_dodge_manager_oracle fails; its time test `>`
  for `>=`: fails; the swing kick's attack tags given target 0: swingkick_motion_oracle fails. Restored, both pass.
- Live (GTA, plaza): r3-air0-20261013-051722 `--peds 0 --jump 0.3 --presses 1`: idle, jump, melee_air, jump_land_idle, idle: one punch in
  the air facing forward, lands on his feet. r3-air1-20261013-051737 `--peds 1 --dist 1.6 --jump 0.3 --presses 1`: jump, swing_kick, idle;
  he comes down on the ped, who is dead at 0.88 s; no turn to the camera, no held pose. r3-starts-20261013-051855 (combat_check's new
  `--sticks`): four starts (forward, back, right, left), stops, and a forward-to-back turn-around: run / idle alternate, upright, no jump of
  the body in a 6-a-second sheet. No fatal line in any.
- Not looked at live: the wall run's restart (c), RB during a turn-around (d), the perfect dodge off a wall (e) of R3.6.
- PENDING row 15 reworded as R3.6 suggests: no reproduction; the user's look decides.
