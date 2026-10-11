# claude-enemyfin: the finished ped does not look like MSM2's enemy

## Handoff

- Branch `claude-enemyfin` (from claude-phase1 e688e01a2), commit 6647c969d. Not merged.
- Cause (proved offline, not yet seen live): the hosted guest of a melee move never moved with its clip. Two inputs the engine gives a guest were missing in
  the host: (1) the guest's anim component keeps the graph's root blocks (+0x538 frame root, +0x5b0 root from the start) which the manager reads as the
  participant's pose root, `GraphActor::setRoots` had no caller in the plugin; (2) the guest's own state calls the manager's Motion (0x369f210) every frame, which
  sets the participant's flags bit 7 (`ParticipantReady` is true through it) and the blend rates. Without bit 7 the manager skips the guest's root motion, so the
  placed transform stays at the anchor: Kill_v23's guest stood on the spot at ground level (offline: 0.00 m up, 0.84 m of travel) while MSM2's enemy is lifted 1.43 m
  with the hero and carried 2.5 m. Both are needed (tested alone: neither moves the guest).
- Fix: `HostEnemies::frame` gives a driven bot's actor its graph's roots after each advance (`BotGraph::rootFromStart` is new); `MeleeManager::frame` calls
  Motion for every joined guest. Offline check: `melee_manager_host` "Kill_v23" (7 checks + the clip's heights), negative control with the Motion call removed: 3 FAIL.
- Not done / live: GTA's own clip time of the ped is still unknown (nothing recorded it); the `enemy` column now ends with `:sent/gta` (phase the host sent, GTA's
  GET_ENTITY_ANIM_CURRENT_TIME of the clip the sink started, -1 when not playing). Synced throws (`HostSyncedThrow`'s guest) have the same two gaps, untouched.
- Live: `python3 gta/harness/combat_check.py --peds 1 --presses 1 --button Y,B --hold 0.15 --focus 300 --dist 1.8 --shot-gap 0.2` (the session's arguments), read the
  `enemy` column of `combat.csv`: the ped's MSM2 y must rise to about 1.5 m above its start between hero frames +70 and +120 (60 fps from the move's start) and the
  last two numbers must agree (sent phase 0.07 .. 1.0, GTA's time within one frame's step of it); GTA's time -1 means the clip task is not playing.

- Checks run (tools/capped.sh): `ctest -R "enemy_host|melee_manager_host|syncanim|finisher|yank|melee"` 51 of 51 pass; the whole tree builds except 16 shader-compile steps
  of tests/render (`--target-env=vulkan1.3: command not found`, the worktree's glslang variable; not from this change); the mingw plugin (TrevorSwing, TrevorSwingCore
  from the snapshot of HEAD) builds.

## What was looked at (all [measured] unless marked)

Session data/gta/sessions/fin-fb-20261011-155003 (the clip the user saw), MSM2's take data/recordings/dev/finisher-feel-3 (Kill_v23 at frame 9410) and
finisher-feel-4 (cc_solve, 558 manager images), the install's React_Kill_v23 through the port, the bake's retargeted clip.

1. The baked clip: ruled out. The exported source `react_kill_v23_thug` (101 frames, 30 fps): a_body 0.84 m standing until frame ~45, then 0.29 / 0.09 m (lying), head
   0.1 m; mover travel 3.84 m forward and 1.7 m up (frames 15-35), mover rotation identity (the flip is in the pose). The baked ycd (read through ycdtool xml and
   `retarget.Retargeter("hunter").pose`): SKEL_ROOT z -0.17 standing to -0.8 lying, pelvis 0.84 m then 0.15 .. 0.30 m above the ground from frame 50, head 0.14 m at
   the end. The port's evaluation of the install's clip (melee_manager_host): pelvis 0.88 m at the start, lowest 0.07 m, head lowest 0.10 m.
2. Class and variant: ruled out for the host. Hero Kill_v23 = 0xbecabcde; the guest React_Kill_v23 = 0x6b29514c, one clip, no clip groups (hunter_clips.tsv: no
   variants), the bot's `shown()` is `react_kill_v23` (session `enemy` column). The install exports one hunter clip for it. What cannot be told: the take's enemy type
   (no hook records it); its lift is 1.43 m against the hunter clip's 1.75 m (about 20 % less), unexplained (a different enemy type's clip, or the take's anchor).
3. Timing: ruled out offline. The guest's clip time equals the hero's on all 183 joined frames (max difference 0.00000 s), the join at frame 15 (hero 0.25 s); the
   session's join was 14 frames in with the hero's phase 0.0701 (0.236 s). GTA's actual time: unknown (not recorded), see the diagnostic.
4. Placement: RULED IN, the cause. Session: the bot's MSM2 y is 29.68 for all 194 frames of the move, GTA's ped z 30.680 .. 30.688 (the hero rises 1.2 m). MSM2's
   take: hero y 1.21 -> 2.99 m at frame +68, enemy y 1.21 until +68, then up to 2.60 m at +92 (with the hero at 2.6 m), back to 1.53 at +116 (hero 1.46), the two within 0.1 m
   of each other from +98; the video shows Peter web-lifting the enemy, the enemy airborne, flat on the ground at the end. Offline before the fix (melee_manager_host
   Kill_v23, hero 0.65 m away): ped up 0.00 m, travel 0.84 m, guest flags 0x43 (no bit 7); after: ped up 1.76 m, travel 3.98 m, ends 0.61 m from the hero, flags 0xdb as
   the take's. In finisher-feel-4, 126 of 128 solves with a guest clip time above 0 carry flags bit 7 (only Motion sets it; the 2 others are the first frames); the guest
   actor equals xformCopy in the take (all joined frames of the 60e0258e pair: 0.000 m). `ParticipantReady` (0x16ec510) is false in the host (class 0xc247f40 is
   listed missing in syncanim_host.cpp) and the guest's kind is not 0, so only bit 7 makes `UpdateParticipant` place the guest's root motion.
5. GTA shows what the host sends: not decidable from the recordings (combat_bones.csv holds the hero's skeleton only). From the video: the ped stands hunched through
   the whole move (never lying, though the clip lies from hero time 1.7 s = frame +102), which the missing flight does not explain by itself: if GTA played the clip the
   ped would lie on the ground at the end. Open: the clip task may not play on the ped (a GTA hit reaction replacing it, SET_ANIM_PHASE ignored on a non-player ped).
   The diagnostic below tells.

## Changes

- `enemy.cpp` / `enemy.h`: `BotGraph::rootFromStart`; a driven bot's `GraphActor::setRoots` from its graph after each advance; the bot's last sent phase; `row()` ends
  with `:sent/gta`.
- `melee_manager.cpp`: Motion for every joined guest after the update and placement.
- `traversal.h` / `anim_gta.{h,cpp}`: `ClipSink::playTime()` (GTA: GET_ENTITY_ANIM_CURRENT_TIME when IS_ENTITY_PLAYING_ANIM, else -1).
- `tests/host/melee_manager_host.cpp`: `RunMove` and the Kill_v23 scenario.

## Guesses and open points

- The guest's Motion is called after the manager's update in the same frame (the engine's bot state runs after the hero's); the order was not measured. The returned
  travel is not applied (the take's actor equals xformCopy).
- The roots are those of the bot's previous advance (the host advances the bot after the manager's tick); whether the engine's component holds the same frame's roots
  was not checked (at most one frame of the clip's root motion, 0.13 m at 8 m/s).
- The hero rises 1.2 m in the session against 1.8 m offline and in the take: unexplained here (the offline hero moves by the manager's disp unconditionally; the host's
  state may clamp it against the ground or its gravity events). Not touched.
- After +128 the take's tracked enemy actor tilts (up.y to -0.48) and sits 0.7 m above the ground; the tracking may have switched to another actor; not used.
- The Kill_v23 test starts the hero 0.65 m from the ped (the take's 0.75 m), the session 1.8 m (`--dist 1.8`); other moves' guests were not run.

## Lead review and the live result (2026-10-11)
Rebased on main; melee_manager_host through tools/capped.sh: PASS (Kill_v23: the hunter's clip takes the pelvis from
0.88 m to 0.07 m, the ped carried 2.5 m or more).
Live, the plugin built from this branch (`combat_check.py --peds 1 --presses 1 --button Y,B --hold 0.15 --focus 300
--dist 1.8`), the new `sent/gta` pair of the enemy column:
- fin-ped-20261011-172518 (kill_v26) and -172534 (kill_v13): the host sent phases 0.22 .. 0.80 and 0.08 .. 0.75; GTA's
  clip time stayed 0.22 and 0.08 for the whole reaction. GtaClipSink::setTimes set the phase on the secondary task
  slot only; a taken AI ped runs TASK_SCRIPTED_ANIMATION as its primary task. So every bot reaction clip had been
  frozen on its first frame since the bot host exists (the poses seen were each clip's start).
- With the phase sent to both slots (commit "clip sink: a blend's phase goes to the primary task slot too"):
  fin-ped-20261011-172624 (kill_v20): sent / GTA 0.19 / 0.19, 0.31 / 0.31, 0.44 / 0.43, 0.56 / 0.56, 0.86 / 0.85.
- fin-ok-20261011-172703 (kill_v23), frames of the video looked at: the ped raises its arms at the first hit,
  staggers, is turned over with its legs up, comes down on its back and lies flat while Trevor stands over it. No
  fatal in six finishers (kill_v16, v23, v15, v6, v26, v14).
Delivered to the feedback folder as 03_finisher_kill_v23_sbs_v2.mp4. Not checked: the other ped reactions
(staggers, knock ups, the wall stick, the kick throw's guest) now that their clips run; the synced throw's guest has
the same two gaps this round fixed for the melee (Handoff).
