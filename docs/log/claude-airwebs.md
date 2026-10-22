# claude-airwebs (2026-10-22): Kill_v13's web lines against MSM2; the air throw's web against the animation

Branch claude-airwebs on main adbb5a843. The user, on the clips of 2026-10-22 (docs/feedback/2026-10-22-clips.md): "webs are placed at the wrong time and place in 13" and "20s web and
animation don't match, the web doesn't go with the animation, it just goes through trevor and it looks janky."
Tags: [run] I ran it, [read] I read it in code, the install or an MSM2 take, [ours] our rule (MSM2 has no original).

## The MSM2 rope takes (new tool)
`re/specs/webs/rope_ends.spec`: the hero's rope manager per frame (the slot points the manager keeps: webStart, gunAttach, webAttach, webEnd of both hands; every rope after its update:
near end, far end, kind, slot, far entity and joint, f984), and the rope API calls (acquire, far end on a point / entity / joint, release). A trimmed copy of testset/webline.spec (40 KB a
rope a frame). Recorded with harness/fight.py (--video) over the finisher plan of finb-3: dev/airwebs-N. Reader scratch: data/scratch/claude-airwebs/{ropes,ropes_dump,ropes_show,moves_of}.py.

Takes kept (mine, data/recordings/dev/): airwebs-5 (Kill_v24: WebEndJoints line, left hand, 1.933 s), -6 (Kill_v16), -8 and -16 (Kill_v13, both with its three events), -15 (aggro_kill_hit_webslam02: a Locator line at
0.118 s, then WebEndJoints right 1.184 s and left 1.246 s). Moves are identified by their rope calls (data/scratch/claude-airwebs/has_v13.py: right then left hero-webEnd acquire within 3 frames
100 .. 110 frames after the MeleeSynced entry), not by the picker's variety hook, which is stale for most moves (take 15's "Kill_v13" at 8683 is webslam02).

## Task 1: Kill_v13's lines (the user: "webs are placed at the wrong time and place in 13")

What MSM2 does [run: airwebs-8 (entry 11778) and -16 (entry 4141), rope_ends.spec, every number the take's own]:
| | MSM2 | host before |
|---|---|---|
| the 0.100 s StartWebLineEvent (left hand, WebEndJoints) | **no rope**: no acquire and no call of the event handler's first test (0x3258280) in the first 0.2 s, in both takes | a line from frame 6 to 0.4 s, then dying until 1.9 s |
| the 1.762 s right hand | acquire kind 5, slot 1, f984 0, user 0x17, far end = the hero's own joint RT_webEnd (0xaf7a521c) at +106 frames (entry 11778 -> 11884; 4141 -> 4247) | rope 1 at +106 |
| the 1.800 s left hand | slot 0, LF_webEnd (0xf5e6fda9) at +108 frames (4249: +108) | rope 2 at +109 |
| the stops 2.315 / 2.333 s | releases at +139 / +140; the ropes die 90 frames (1.5 s) after, at +230 | rope ends +228 .. +230 |
The slots, joints, f984 / user words, the start frames and the lifetimes of the host's lines 2 and 3 already match MSM2's (the worker of 2026-10-22 hosted them from the same ported manager); the pose
they read is MSM2's own: the ported pose's igLoc_LF_webStart / webEnd of Kill_v24 at the clip's time 1.95 s are (0.00, 0.47, 0.54) and (-1.37, -2.49, 1.97) in the actor's frame, MSM2's manager slots
at its first rope frame are (0.00, 0.45, 0.55) and (-1.37, -2.50, 1.97) [run: a scratch trace of tests/host/melee_weblines_host's Posed rig against airwebs-5]. (The first FK of the clip I made, with
the pedreact worker's fk.py, gave other numbers for webEnd: it is not the engine's pose and is not used.)
So the one thing in the delivered clip that MSM2 does not show is the line at 0.1 .. 0.4 s (in MSM2's clip 13 the long strand up to the left at 0.0 .. 0.4 s is the arrival's zip rope, which
is there before the move's first frame; it is not the move's: finb-3's frames before the move show it).
Fix [ours, empirical]: `HostMeleeWebLines::deafBefore(0.11)` on the finishers' manager (ported.cpp meleeWeb_): the manager does not hear events of its first 0.11 s of clip time. Evidence for
the window: Kill_v13's 0.100 s event heard by nobody (two takes); the first acquires of other moves at +8 frames (0.118 .. 0.133 s of clip time: webslam02, Kill_Beast, ... 5 moves) and +9, +12, +14. Why
MSM2 does it is not read: the component is made at the move's start (ts_comp hook, finb-3 frame 5205: the same frame as wam_start) and registers its handlers in its init (0x1031e60), so
it is not the registration; the candidates are the clip instance's blend-in or the event queue (the handler's first test 0x3258280 is "the event's instance is alive and not blending out").
The window is between 0.100 s and 0.118 s; 0.11 s is the middle. The yank states' manager is not deaf (its events at time 0 are the state's).
