# claude-baketags

Workstream: the GTA clip adapter on tag-keyed clip groups (Dodge_Jump / Dodge_Jump_Land by kDirection,
Trick_Fail_Fall / Trick_Fail_Ground by kAirTrickDirection, claude-bake's "Not baked") and on the aim blend spaces
(AimModeIdle and the web zip intros bind Aim_Horizontal / Aim_Vertical; the bake had their centre pose only).
Scratch data/scratch/claude-baketags. Built on claude-landfix 91b399b0f, which bakes one clip set per clip variant
the groups resolve to and plays the one matching the instance's resolved clips (docs/log/claude-landfix.md).

## 2026-10-05 tag-keyed groups

What kept them out: `anim/bake_classes.py` playable() required every clip node of a class to have a lookup key, and
all four hold clip nodes without one that their root does not reach (Dodge_Jump's root is its group node, Trick_Fail_*'s
a select with the group node as its only child). playable() now checks the nodes the root reaches (reachable()); Trick_Mode comes in the same way.
With landfix's variants they bake one clip set per entry (Dodge_*: 4, Trick_Fail_*: 3 distinct clips).

Native tag setters (all already ported, values exactly MSM2's):
- kDirection 0x04548da6 via 0x28ce990 (the graph's SetTag): TraversalDodge OnEnter (port/state/traversal_dodge.cpp,
  hosted: msm2host/air.cpp DodgeProcEnterHost::SetTag, before the Dodge_Air request), JumpDodge processor OnEnter
  (port/state/jump_dodge.cpp: 0xfc9d388b for request +0xa4 bit 5, DirectionTagNorthSouth, DirectionTag 0.7071) and
  AirDodge (port/state/air_dodge.cpp). JumpDodge / AirDodge are not hosted (air.cpp: "JumpDodge/AirDodge processor"
  unhosted), so Dodge_Jump (dodge config jumpAnimName, SwingJumpAnim type 0x22) and Dodge_Jump_Land are baked but
  not requested by a hosted state yet.
- kAirTrickDirection 0xfb7ab66d via 0x12c3a20 SetClipVar (port/abilities/air_tricks.cpp: Up/Down/Left/Right by
  trick & 3, 0x09c66779 for a trick past 7), hosted through HostAirTrick -> TrickAnim::setClipVar. AirTrickLeave
  (air_tricks.cpp:342) requests Trick_Fail_Fall / Trick_Fail_Ground by default; they now play the clip of the trick's
  direction (the group's default entry Up for 0x09c66779 or unset).
The plugin needs no tag code of its own: current() reads the clip each group node resolved (clipOf, the port's
ResolveClip on the instance's tags) and plays the variant baked with it.

Other tag keys in hosted classes (kSpeed, kAwareness, kElevation, kRange, kIndex, kFallMode, kGroundType,
kPerchType, kBodyScale, kCombatLocation, kGadgetAimLayer): covered by landfix's variants the same way.

## 2026-10-05 aim blend spaces

AimModeIdle: root 1-D blend on Aim_Horizontal over 5 children (ranges (0,.25) (0,.5) (.25,.75) (.5,1) (.75,1)),
each child an additive BiBlend of a rapid-fire aim pose and a pitch sweep whose clip phase is Aim_Vertical. Web zip
intros (Air/Beam/Ceiling_Perch/Crawl_Aim/Ground/Perch/Stand/Wall_Perch_WebZip_2H_Intro): Aim_Horizontal 1-D blend
over 5 (3) children, each a 1-D blend on Aim_Vertical over 3.

Bake: X = Aim_Horizontal, Y = Aim_Vertical (the Lean column of peter_clips.tsv now holds Y's hash). Grid = the range
ends of the 1-D blends bound to the variable: 0x28dc4e0 takes the first child whose [lo, hi) holds x and the next
one when it overlaps, at (x - lo[i+1]) / (hi[i] - lo[i+1]), so between consecutive range ends each blend's weight is
linear in x and the plugin's interpolation between the baked ends is the graph's weight. A clip-phase Aim_Vertical
(the sweeps) adds AIM_PHASES (every 1/10; the sweep frames are within 0.65 deg of the line between grid points on the
median sweep). The plugin clamps a float grid variable as 0x28dc4e0 clamps the blend input ([first, last - 1e-5]).
Grid clips are named in basis points (`_x2500_l7000`; a range end like 0.375 or 0.76 is not a whole percent);
graph_trace.py divides by 10000.

Limited to AimModeIdle and the web zip classes (the zip driver 0x139caf0 writes both variables every frame,
port/anim/zip_anim.cpp). The other 30 classes binding them (Idle, Idle_Fidget*, Move_Outro, perches, slings,
Dual_Aim_*) keep 0.5: with their clip variants on the grid the bake has 8427 clips (566k frames) and CodeWalker's
ResourceBuilder.Build fails packing it (ArgumentOutOfRangeException, ResourceBuilder.cs:603). Baking them needs the
class dictionary split in several resources (and the plugin to name the dictionary per class).
Open: nothing writes Aim_Horizontal / Aim_Vertical in HeroStateAimModeIdle's hosted code (the combat aim update is not
ported), so the graph holds 0 / 0 there: rapid-fire r180 at the sweep's first frame.

## Result

799 classes, 4009 clips, trevorswing@class.ycd 141 MB (landfix's 794 / 3814 / 133 MB): +5 classes (Dodge_Jump,
Dodge_Jump_Land, Trick_Fail_Fall, Trick_Fail_Ground, Trick_Mode), AimModeIdle 55 clips (5 x 11), web zip intros
15 each (5 x 3).

Regenerate (outputs under data/ are gitignored: data/anim/ycd/trevorswing@class.ycd, data/anim/graph/peter_clips.tsv,
data/engine/cache/clips.tsc; the plugin's dlc rpf picks the ycd up at boot):
```
data/venv/bin/python assets/extract_anims.py peter     # only when clips are missing (~10 min)
data/venv/bin/python anim/bake_classes.py              # ~25 min, rewrites the ycd, peter_clips.tsv, clips.tsc
```
bake_swing.Graph reads each npz and closes it (an open NpzFile held a descriptor until a GC cycle; a run holding many
Graphs ran out of descriptors and glob found no clip).

## Tests

- cliptags_host (new): Dodge_Jump, Dodge_Jump_Land, Dodge_Air for every kDirection entry value and unset,
  Trick_Fail_Fall / _Ground for every kAirTrickDirection value, 0x09c66779 and unset: the request plays the baked
  variant whose pick is the graph's resolved clip, a variant of the entry with that value (unset: default entry);
  Web_Swing_Jump x12: 5 different variants, each the graph's pick.
- aim_host aim_weights (new): AimModeIdle with Aim_Horizontal / Aim_Vertical set each frame (40 frames, 34 grid
  cells): the corners' weights put the pose at the graph's own values, Aim_Horizontal read back from the root
  blend's children and weight (instance blob +0x34/+0x35/+0x38), Aim_Vertical from the sweeps' bound phase (2e-5).
- dodge_binding: the captured TraversalDodge's kDirection (set by the ported OnEnter) resolves Dodge_Air's group to
  the entry with that value, else the default, and current() plays its baked variant. The captured request has
  +0xa4 bit 5, so OnEnter sets 0xfc9d388b, which no entry names: entry 0 (North), dodge_air_vc82e3fa0.

With the staged bake (data/scratch/claude-baketags/graph): instance_param_oracle, graph_query_oracle,
graph_select_oracle, clip_events_test, beam_host, run_host, melee_land_host, ground_host, dodge_binding (8072269
checks), aim_host, cliptags_host, kick_host, perch_takeoff_host, groundexit_host, launch_host, pivot_host,
sprint_mount_host, wallcrawl_host, wallrun_host, authored_sound_oracle, crest_host PASS; scaledledge_host fails
frame 4442 as before (claude-bake). Plugin (mingw): TrevorSwing.asi, TrevorSwingCore.dll build.
