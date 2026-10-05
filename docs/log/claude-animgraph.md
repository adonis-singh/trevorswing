# claude-animgraph log

Workstream: animgraph (tests/animgraph/graph_test.cpp) to 0 mismatches on the whole test set: the retained-tree
phase shift (0x28d4560 flags 4), fall-mode event timing and entity-joint divergence. Scratch:
data/scratch/claude-animgraph (runall.sh per-session runner, dbg.py/dbg2.py debug-variant patches of graph_test).

## 2026-10-05 05:10 — Retained phase shift replayed

0x28cb1f0 calls 0x28d4560 with flags 0x3c (4|8|0x10|0x20, no 1/2) on worker threads: 0x28d463b..0x28d4826 shift
the resident buffer (graph+0x408) in place (0x28dbb30 phase, 0x291f4a0 subtree), then 0x28d38b0 finishes it,
0x2938e10 delivers its events (0x10) and 0x28b3fc0 evaluates the pose (0x20). Graph::AdvanceRetained already ports
the shift (graph_query_oracle "recorded retained" + pose_oracle command time). graph_test now keeps the resident
buffer of the last emitting advance and runs AdvanceRetained, Finish, pose and events on flags 4; any other flag
combination without 1 fails the run. The old "unsupported" counter and verify_sessions.py's matching regex are gone.
Every 0x3c call in the set before an emitting advance shifts the buffer the native emitted before the recording
(peter_swing_launch 28, fall_rt170 11, ...): the graph state shifts exactly, pose and events of that buffer are not
in the recording; joint reads that would need such a pose are counted ("reads without an evaluated pose": 0 in
every session). Mid-session shifts now replay too (swing_hang 1337, swing_dive 198, falls_landings 44).

## 2026-10-05 07:40 — What was wrong: random choices, tag semantics, the binding refresh

Diagnosis (debug variant of graph_test comparing the port's emitted command buffer with every anim_emit post
dump, 12-call windows at swing entries): of 1,935 entity-joint failures on testset.1004-0159, 1,700 were frames
with a randomly chosen instance; the emitted trees differed by structure (native mirror node 7 where the port
picked child 0: aa01ad45, 2eb2f752, 72d0676f) or by variant duration (70128191 2.667 vs 3.067 s). The fall mode
events (fall_rt100 4354/4357) came from d2d6f17c's variant. Graph used a stand-in Pick (always 0; the host a
minstd_rand) and none of the native selection state:
- 0x28dd0a0 random select (weights or uniform, re-pick on wrap) and 0x28f70b0 clip groups (tag score, default
  entry, "any"/empty tag set -> random entry, the same entry keeps its clip, variant pick 0x28f7e80/0x28f7d90 with
  the record's last-pick byte +0xb shared by every graph of the animset, 0xff at load 0x28f5880) draw from
  0x307ebd0 on the graph's generator runtime+0x410 (0x28cac10 resets it; 0x28d0620 hands it to requested
  instances, 0x28d3aa0 gives probes a copy and flag 0x4000000, which never records a pick).
- Tags: native 0x314-byte sets. 0x28f3b50 (kTagAny = any mode, removal without a terminator), pins 0x28daca0
  (unpin shifts without lowering the count), +0x58 is the tags of the last clock (0x28db30f) or the pinned merge,
  and frozen instances bind and match from it. Clip nodes re-resolve by fingerprint (0x28dbef0), not by any change.
- 0x28d2b60 (runtime flag 0x200, set for the hero: runtime+4 = 0x324): when the tag fingerprint changed, each
  clocked, active, not-fading instance whose Ready (0x28d7b40) clip hash differs from +0x3c8 gets a frozen clone
  (0x28d9290/0x28dae90, inserted at blend 1 without a clock, blended out over word 17, flag 0x80000000) and blends
  itself in over word 17. Inserts blend by actor time since runtime+0x420 (= the game clock 0xc10e6e0 for the
  hero: 180/180 hitches emits).
Restarts from callers outside the caller-filtered hooks are missing inputs (fall_rt130 4298: a frozen instance
after the wall run's entry, no recorded 0x28cb150 call).

Fixes (ee4a4f018): all of the above in Graph (TSAG0004 adds group weights/flags/sum). New exe oracle
graph_select_oracle: 307ebd0, 28f80b0, 28f7d90, 28dd0a0, 28f70b0 on every group of both animsets with random tags,
previous entries and history bytes, 28f3b50/28f3ac0/28daca0: 29,420,136 checks, 0 mismatches. graph_query_oracle
5,152,206/0, graph_blend_oracle 2,073,434/0, graph_binding_oracle 2,655,991/0, instance_param_oracle 5,942/0
unchanged. graph_test (8156b705b) adopts the generator from the first anim_emit runtime dump and checks it at
every later one, and gives the graph the frame clock (bc_update).
Spec (12f901f3b, anim.spec, additive): anim_advance `rng rcx+0x410 16`; hero_update keeps hero_graph; every
caller's hero-graph SetVariable/tag/int/rate/Restart/layer time/release/varwrite/bool flag/pin
(anim_hero_*); anim_variant 0x28f7d90 with the hero generator (last pick, generator state, result). The replay
needs them: the generator and the history bytes before the first capture are not in testset.1004-0159.

## 2026-10-05 08:50 — Results; host playback defects (claude-sbs defect 6)

testset.1004-0159 (34, worktree build, TSAG0004 under data/scratch/claude-animgraph/root): animgraph 57,452
checks / 768 failed (was 54,704 / 2,045). PASS: air_dodge, fall_rt130, peter_swing_launch, swing_launch (+5 empty).
No retained update is unsupported any more; generator checks 2,8xx/2,8xx-ish per set with a handful of one-draw
slips. Every remaining joint/fall-mode failure is on an instance picked before the generator was captured, with an
unknown variant history byte, or after an unrecorded input. Traced examples: abilities_ground (testset.new) 8203
group fbebaac9 needs tags 0x5398d53b/0x7e41973b, written only by callers outside anim_setvari's range (the native
picks a 3-variant entry, the port a 1-variant default: one draw short); fall_rt130 4298 Restart from the wall
run's entry; zip_fan 7232 b8014dc8 phase 0.043 vs 0.099 at equal duration and bindings (a rate written outside
the recorded callers, ratio 0.4365). anim.spec's new hooks record all three.
testset.new (23 recorded sessions at c403445d7, anim_emit on every advance): 85,792 checks / 224 failed; the
generator matches on 7470/7473 abilities_ground frames (3 one-draw slips, each a missing tag write as above);
beam_launch, fall_rt100/130/150n/170, peter_fall_rt140, peter_swing_launch, point_launch entity joints exact.

Host defects (data/gta/sessions sbs-landing-perch-20261005-041130, sbs-perch-b1-20261005-042506):
- (a) landing perch 548: class f7d9c7f9 (fall_land, one clip node, group by fall mode, words 0.25). The host chose
  the baked set by the graph's current fall mode and swapped sets with a 0.1 s regrid. MSM2: the clip node resolves
  with the instance's own tags (pinned -> keeps its clip); an unpinned change crossfades (0x28d2b60 clone, word 17
  = 0.25 s). Fixed in the host (0e0a6f0f0) on top of the Graph refresh port. Needs a GTA rerun (claude-sbs).
- (b) slingshot 350: 0x836d639f (charge) -> 0x4087addd (jump from ground): no transition entry, 4087addd word 14 =
  0.0, so MSM2 cuts too (secs = 0 x blend); no phase sync (new instance phase 0, as the host's 351 shows). The host
  already does what the graph does. MSM2's own pose steps at the cut (port pose of Peter: joint 0b11bab9 yaw 20.7
  -> -12.6, pitch -29.5 -> -3.2 deg); the 101.8 deg host root step is clip content plus GTA's not-yet-playing first
  frame (anim_playing 0 at 350), not a graph blend.
- (c) wallcrawl 286: crawl_outro (0x942cec71) plays continuously (anim_time 0.7300, 0.7529, 0.7758); MSM2's pose is
  continuous there (joint 0b11bab9 yaw 14.35 / pitch -8.14 at all three) and the baked track has no sign flip; the
  one-frame root jump (b0 84 vs 5.7 deg, 0.3 m) is GTA-side, not the graph.

## 07:35 variant picks, instance flags, release handles
- graph_test: anim_variant records feed VariantHistory::observe (checks the record and history byte the port draws
  from, takes the recorded pick's byte where history is unknown); anim_release by port handle; anim_setvarint;
  iflag through SetInstanceFlag(hash, on) (0x28db0d0 writes entry byte +8 bit 7 in the instance blob; varOff gone).
- 1004-0159 set: 761 failed checks (was 768), 9/34 pass. 1005-0709 set: 369 failed, 13/34 pass; generator
  111459/111489. Host tests (ground, run, wallcrawl, wallrun, perch_takeoff, anim_swing) and graph_select_oracle pass.
- sbs_diff on TSAG0004: phase1-fall-landing runs; tse_game peter_jump_zips_perch engine run diffs without reader
  errors (its own acceptance failures: no class/clip reference rows).
