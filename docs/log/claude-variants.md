# claude-variants

Workstream: live play fatal `swing anim: air_sling has no baked variant for its resolved clips 401cf836 50fe724e
4504497d 9b5be2ef 26081fbd 36a86cdc` (swing_anim_graph.cpp corners(), slingshot with LT at Legion Square, user's
controller play 2026-10-05). Make every clip pick set the graph can resolve to have a baked variant, and check that at
plugin init. Scratch data/scratch/claude-variants.

## 2026-10-05 why air_sling had no variant

The bake did not take its variants from recordings: since claude-landfix, anim/bake_classes.py clip_variants()
enumerates every combination of the class's tag values and every variant of the selected entries. For Air_Sling it
had all three (one per kFallMode entry: fae343e3, fae50564, 47f55038, 10 groups each).

The six clips of the fatal are a mix of two of them: 401cf836 50fe724e 26081fbd 36a86cdc are variant 47f55038's
(groups f16b0756 af2d2b9f 2648f6ab a5502730), 4504497d 9b5be2ef variant fae50564's (1f2f47f0 3d7b396c). A clip node
resolves its group (0x28dbef0) only when the graph visits it: Air_Sling's 1-D blend on Direction_Yaw visits only the
children holding the current yaw, so a direction the blend left keeps the clip of the fall mode of its last visit.
corners() compared every node's clipOf, stale ones included, so a fall mode change followed by a yaw change made a
mix no single tag set gives. The stale nodes are not in the pose.

Hero instances never get flag 0x20000000 (InsertNativeInstance sets it only when graph +4 bit 0x200 is clear; the hero
graph has it set) and kFrozen instances do not rebind variables, so the nodes one root pass reaches all resolve
under the one tag set of that pass. The hero tag set is never empty (reset() sets kFallMode and kIndex; no hosted
code sets a tag to 0), so the "any" mode's random entry per group (0x28f71be) does not occur.

Second gap, found by the new check: tag value kAny (0xfe3ea8d6). Launch (port/launch/proc.cpp:686) and beam
(port/state/beam.cpp:543) set kDirection to it, and 0x28f7245 scores a set's kAny as a wildcard. group_entry() did not
model a kAny value in the set, so Move, Move_Intro and Dual_Aim_Full lacked 31 pick sets (Move after a launch or a
beam exit would have fataled the same way).

## Changes (2bf09623b)

- port/animgraph: Instance::reachedIn / pass: each root pass (RootNode, used by Clock, EvaluateAt, Ready,
  SetInstanceTag) numbers itself; ClipNode records the pass that reached the node; Instance::Reached(word).
  MatchGroupEntry (0x28f7245) split out of ResolveClip; ReachableNodes(cls) (the root's tree through every blend
  and select child).
- GraphSwingAnim::corners() matches a variant on the clip nodes the last pass reached only.
- anim/bake_classes.py: group_entry() is MatchGroupEntry over the union of the set's and the entry's keys (kAny on
  either side); clip_variants() takes the groups the root reaches and adds kAny to every tag key's values.
- GraphSwingAnim::checkBaked(): for every baked class, the groups its root reaches, every tag set over their keys
  (unset, kAny, every value an entry names; any other value matches as unset), the entry the port's MatchGroupEntry
  selects in each group and every combination of those entries' variants: some baked variant holds those picks
  (groups without an entry are free). Throws one message listing every missing class and pick set. Called in
  Host::init (plugin start: `evt init_error ...` and abort, before any play) and by cliptags_host.
- cliptags_host: checkBaked, and `stale` (Air_Sling: yaw 0.9 under one fall mode, then AirPose at yaw 0.3: 4 reached
  nodes play the variant's clips, 4 unreached keep the first fall mode's).

The check on the bake installed at 18:29: `31 of 1379 resolvable clip pick sets have no baked variant` (Move 21,
Move_Intro 8, Dual_Aim_Full 2), Air_Sling none.

Follow-up (same day): checkBaked and clip_variants also enumerate a tag key none of the class's groups names holding
kAny (kDirection after a launch, in a class whose groups do not name it): 0x28f7245 adds the set's wildcards to every
entry's score, so the first all-wildcard entry wins instead of the last. No class's pick sets change with it on the
current data (data/scratch/claude-variants/scan2.py: 0 extra), it keeps the enumeration exact.

## Bake

Staged in data/scratch/claude-variants/stage from the branch (main 6929a36d1 + these commits), 22:09-22:20, then put
in place in data/ (data/scratch/claude-variants/install_stage.sh: dictionaries, peter_clips.tsv, clips.tsc; the old
trevorswing@class5.ycd dropped) while gta5 was free:
- 801 classes, 612 variants (same total as before: Move 28 -> 46, Move_Intro 17 -> 25, Dual_Aim_Full 7 -> 9 from kAny;
  Idle_Fidget 21 -> 5, Move_Outro 16 -> 6, Crawl_To_Stand_Idle 2 -> 0 from dropping groups the root does not reach),
  8656 clips in 5 dictionaries: class0 95.3 MB, class1 81.0, class2 53.5, class3 113.7 (108.4 MiB, the largest;
  limit 128 MiB), class4 26.3; 369.7 MB total (was 413.6 MB in 6).
- checkBaked on it: `801 classes, 1379 resolvable clip pick sets, each baked`.

Variants per class (classes with clip groups; the rest have one clip set):
web_swing_jump_mid_long 81, web_swing_release 49, web_swing_jump_high 49, ledge_perch_idle_fidget 49, move 46, 
idle_fidget_dead_controller 29, land 28, web_swing_jump 25, move_intro 25, web_swing_release_mid_long 9, 
dual_aim_full 9, fall_land_mirror 7, fall_land 7, fall_cycle 7, dodge_train 7, web_swing_spin_release_mid_rh 6, 
web_swing_spin_release_mid_lh 6, web_swing_spin_jump_mid_rh 6, web_swing_spin_jump_mid_long_rh 6, move_outro 6, 
web_swing_spin_jump_mid_long_lh 5, web_swing_spin_jump_mid_lh 5, move_turn180 5, idle_fidget 5, wingsuit_to_land 4, 
wingsuit_intro_fromair 4, sprint_start 4, sprint_mount_tosprint_r 4, react_knockdown 4, fastfall_land_roll 4, 
fall_todive_slow 4, dodge_jump_land 4, dodge_jump 4, dodge_fromwall_land 4, dodge_air 4, corner_swing_intro 4, 
web_swing_intro_rh 3, web_swing_intro_lh 3, web_swing_intro_2rh 3, web_swing_intro_2lh 3, trick_mode_to_right 3, 
trick_mode_to_left 3, trick_mode_to_fwd 3, trick_mode_to_back 3, trick_fail_ground 3, trick_fail_fall 3, swingkick 3, 
sprint_vaultover_land 3, sprint_mount_tosprint_l 3, idle 3, dodge_towall 3, beam_move_intro 3, beam_move 3, beam_land 
3, air_sling_lh 3, air_sling_2h 3, air_sling 3, stand_pivot_tosling_2h 2, stand_chargejump_to_stand 2, idle_turn 2, 
fastfall_land_togroundpound 2, beam_move_outro 2, beam_intro_tooutro 2, air_todive 2, web_swing_release_toground 1, 
web_swing_release_low 1, web_swing_release_high 1, web_swing_jump_low 1, walk_tojog 1, stand_jump 1, 
sprint_vaultover_up 1, sprint_vaultover_dn 1, perch_enter_airpose_over_long 1, jog_towalk 1 (74 classes)
