# claude-finbatch: more finishers on the user's bars (2026-10-13 night)

Worker claude-finbatch (Claude Sonnet 5.5), worktree data/worktrees/claude-finbatch, branch claude-finbatch (rebased on main 4bb30b72e). Scratch data/scratch/claude-finbatch.
Task (the user): "add more finishers with the same bars I set for the already existing finishers, say like 5 more". Tags: [run] I ran it, [read] I read it.

## What was built
- `gta/harness/finisher_bar.py`: one finisher's host run (combat_check.py session) against MSM2 takes of the same variety, one line per bar, PASS / FAIL / UNKNOWN, exit 1 on a FAIL.
  `finisher_bar.py check <session> --takes T1,T2,...`; `moves <take>` lists a take's synced moves. A take move is a reference when its variety name equals the host's clip name; every
  reference is run and the one with the fewest FAILs is printed (MSM2 picks the anim camera clip from the positions, so takes of one variety differ in camera and in the camera
  clip's slow-motion event; the host's clip is not logged).
- `gta/harness/finisher_sbs.py`: MSM2 left, host right, the clip twice (MSM2's sound, then the host's), from the session and the take named in finisher_bar.json.
- `re/specs/enemyreact/finisher_bar.spec`: the take hook for the picked variety (wam_mkmove with the variety's hero / react class).
- Harness only, labelled so in code: ctl `force_variety <hex hero class>` (msm2host::g_forcedVariety -> WamPickerEngine::forcedVariety, MSM2's own debug variable .data 0xba9ba1c; the
  port's ChooseVariety already read it), `combat_check.py --variety <hex>`; combat.csv column `enemy_yaw` (each bot's actor and GTA ped heading).
- Hero class ids = data/anim/graph/peter_classes.tsv (Kill_v6 c6c10a58, v11 7be98e31, v13 95e7ef1d, v14 0b837abe, v15 7c844a28, v16 e58d1b92, v17 928a2b04, v20 27c3ed64, v23 becabcde, v24 20ae297d, v26 cea04851).

## Inventory of MSM2 references
- Existing takes (finisher-3/-4/-5, finisher-feel-1..4, kill-1/-2) [run: ls, hooks from union.spec]: none has audio.wav or the Wwise hooks or the variety hook; the feel takes have video, ts_*, cc_*; the moves are named only in docs
  (finisher-feel-3: WAM_NonKill_1 4396, Kill_Heavy_v1 5111, v25 6789, v13 7718, Air_To_Ground_v1 8483, v23 9410 [read: docs/re/finisher-feel.md]). finisher-feel-3 is used as the Kill_v23 reference (KNOWN in finisher_bar.py).
- New takes finb-1 .. finb-11 (harness/fight.py --video, 8 finisher presses each; specs hit_audio, finisher_feel, finisher_bar, focus, health, testset/state; 4-8 min each) [run]: audio.wav, video, Wwise posts, impacts, variety.
  Finisher moves seen (count over the 11 takes): v13 8, v6 8, v14 6, v11 4, v20 4, v25 4, v15 2, v17 2, v26 2, v28 2, Air_To_Ground_v1 2, Kill_Beast_v1 2, v16 1, WAM_NonKill_1 10. **Never seen with audio: Kill_v23, Kill_v24** (v23 only in feel-3, without audio).
- The bars' data: hero / target transforms (nav_hero, wt_upd), time scale (ts_update), the anim camera actor (cc_mupd post xf), Wwise posts (ak_post_event + object position), variety (wam_mkmove). Host: combat.csv (enemy column `:sent/gta`, audio_posts, dt, cam_*, camera_written).

## The bars as computed (tolerances in finisher_bar.py TOL; numbers of the two accepted finishers, margin = limit against the worst accepted value)
Alignment: seconds since the move's first frame on both sides (take: Frame qpc; host: qpc_us). The hero's ground in the host = hero z less the guest bot's y before the move (1.01 m in every run).
1. Enemy clip: the guest joined; GTA's clip time never -1 for more than 3 frames in a row; largest |sent - GTA| <= 0.05. Accepted: v11 1 frame / 0.009, v23 1 / 0.005.
2. Pair placement: the enemy bot actor (MSM2 coordinates, the thing the take's WAMTarget transform is) in the hero's frame (right, up, ahead), from 0.1 s after the join: p95 of the 3D difference to the take <= 1.0 m (v11 0.46, v23 0.83: margin 17 %);
   enemy yaw minus hero yaw, only while the take's enemy is upright, p95 <= 45 deg (v11 0, v23 10).
3. Contact moments: the take's impact sounds (names with "impact", enemy foley excluded) that the host posts too: time difference <= 0.15 s (v11 max 0.05), hero-in-enemy-frame difference <= 0.6 m after the join (v11 max 0.32). UNKNOWN without an audio take (v23).
4. Slow motion: windows of >= 3 frames below 0.8 of the scale (host: frame time over the pre-move median): same count, start within 4 frames (v11 3 frames), length within 3 frames (v11 1 frame), lowest within 0.03 (v11 0.00).
5. Camera: hero and enemy (chest height) inside the host's 16:9 view of its final camera on >= 60 % of the move's frames (v11 69 %: margin 13 %, v23 99 %); the host wrote a camera when the take has an anim camera. **The camera position against the take is printed and NOT gating**:
   v11 (accepted) 1.40 m median, v23 (accepted, cam1 in the host against cam3 in the take) 6.5 m, so no limit follows from the two accepted ones.
6. Sounds: share of the take's Wwise posts within 6 m of the pair (an MSM2 enemy's foley / voice left out: regex ENEMY_AUDIO [ours]) that the host posted as the same event within 0.15 s >= 60 % (v11 75 %, margin 20 %; v23 UNKNOWN).
7. No teleport: largest one-frame step of hero / bot / ped over the move and 1.5 s after it <= max(0.3 m, 1.25 x the take's own largest step) (v11 0.28 against the take's 0.58; v23 0.32-0.37 against 0.36).
8. Gunman: no `evt shot attacker=<guest>` in ctl_out.txt (weak evidence on an unarmed ped; not run armed).
Accepted finishers on this script: **Kill_v11 passes all 8** (finb-v11, finb-v11b); **Kill_v23 passes 1, 2, 5, 7, 8; 3 and 6 UNKNOWN (no audio take); 4 FAILS** because the host's run picks the camera clip cam1 (its Base-prius slow-motion event, 0.09 for 0.2 s at 1.58 s, hosted from the install) in all four runs, and the only
reference (feel-3) played cam3 (no event). The host is consistent with the install data; a reference with cam1 does not exist. First-session artifact: 8 frames of half frame time at a move's start after a plugin reload (seen in finb-v23: window (0.03 s, 0.15 s, 0.63)).

## Ranking [run: 26 host sessions finb-v*, GTA headless, one boot; takes finb-1..11, feel-3]
Host runs: each variety forced with `--variety`, `combat_check.py --sound --peds 1 --presses 1 --button Y,B --hold 0.15 --dist 1.8 --shot-gap 0.2 --tail 4`; one run per variety in the first batch, repeats for v11, v13, v14, v6, v16, v23, v24, v26, v20.
| variety | runs | bars failing (best reference) |
|---|---|---|
| Kill_v6 | 2 | none (finb-5#7) |
| Kill_v13 | 2 | none (finb-3#3) |
| Kill_v14 | 2 | none (finb-1#17) |
| Kill_v11 (accepted) | 2 | none |
| Kill_v20 | 2 | 6 sounds 45-52 % (finb-10#0); with finb-7#19 also 2 place p95 1.7 m (that take's move had bullets whizzing: "spidey_sense_red_ranged") |
| Kill_v16 | 4 | 4 slow motion: host window +0.98 s (0.68 s long), take +0.57 s (0.5 s); one reference only; one run also 3 and 6 |
| Kill_v23 (accepted) | 4 | 4 (camera clip, above); 3, 6 UNKNOWN |
| Kill_v15 | 1 | 3 contact dt -0.16 / -0.11, 4 slow motion (+0.26 s late), 6 sounds 44 % (the take opens with a web zip: HAP_Hero_Web_Swing_Traversal_Shoot, WPN_gdgt_webShooter_traversal_* not posted), 7 hero step 0.54 m |
| Kill_v17 | 1 | 2 place (the ped is 1.6 m from the hero, jumps 2.1 m at the join to the clip's 4.0 m start offset; MSM2's take slides it there over 20 frames from the move's first frame: the host joins at the first hit), 4, 7 (that 2.1 m step) |
| Kill_v26 | 3 | 2, 3, 6 against finb-7#12 (that take: gunfire); finb-10#11 not better by the FAIL count; reference unclear |
| Kill_v24 | 3 | no reference (no take drew it) |

## Delivered side by sides (data/scratch/claude-finbatch/out/<variety>_sbs.mp4, _bars.txt, _sheet.jpg; not copied to the Desktop)
Passing all 8 bars: kill_v13, kill_v14, kill_v6. Closest: kill_v20 (sounds only), kill_v16 (slow-motion window only). Sheets of the MSM2-sound half (12 frames, 0.43 s apart) looked at for v14, v13, v6: both sides play the same move; the ped is carried, flipped and
ends lying while Trevor stands over it. What the look shows that the bars do not decide: MSM2's camera is lower and closer than the host's in v13 and v14 (camera place median 6.5 / 6.7 m against the reference, informational); the hero is small in the host picture for parts of v13.
Not looked at in the sheets: v20, v16 (made, not inspected beyond the bars).

## Changes in the plugin, and what is ours
Only harness switches and a log column: g_forcedVariety (+ ctl force_variety, default 0 = no effect), `HostEnemies::yawRow` / combat.csv `enemy_yaw`. No port changed, no oracle added. [ours]: ENEMY_AUDIO filter and every tolerance in finisher_bar.py (they are the script's, fitted as above).
Plugin built from the branch (gta.sh reload): compiled; the plugin's own unit tests were not run (no source of a port changed; wam.cpp's only change is `e.forcedVariety = int32_t(g_forcedVariety)`).

## Not done / unsure
- Five finishers on all bars: three (v13, v14, v6) pass; v20 and v16 are the closest and fail one bar each; v15, v17, v26 fail real or reference-bound bars; v24 and v23-with-audio have no reference. Not fixed: the late join (v17's 2.1 m step; the take's 20-frame slide), v15's web-zip start sounds, v16's slow-motion timing (its hero or camera clip event: not read from the install this round).
- Missing posts in every run (the audio bar's misses): `Finisher_Start` / `Finisher_Stop`, `CHR_ENM_IsFinisherTarget_On/Off`, `Play_FOL_Hero_Combat_TimeScale_Takedown` + Stop, `HAP_Hero_melee_impact_kick` and `CHR_HERO_melee_impact_kick` at the first impact, `chr_playable_spidey_sense_*` (the user's "no danger sound" stands), `HAP_UI_FinisherAvailibility`. Not ported or hosted.
- Camera: its position was never matched against a same-clip reference except by chance (v17: 0.13 m median, the one case); v13 / v14 / v6 sit 3 .. 6.7 m away from the references' cameras, which may be other clips or the unported 0x99f7c0 offset and ray (the finisher log's open item).
- bar 8 was not run armed; bar 3's pose test skips impacts before the join and after the take's target is gone.
- finb-1 .. finb-11 (about 6 GB) and the sessions finb-v* stay in data/ until the lead has reviewed; delete with the row.

## Lead review of round one (claude, 2026-10-13 night)

- Stacked on main 4bb30b72e (9 commits, no conflict); the tree and the plugin build; [run] synced_guest_host, finisher_press_host, finisher_feel_host,
  finisher_camera_host, takedown_press_host, melee_manager_host, enemy_host, webstrike_host, webthrow_host, stairs_host, ground_host, hit_audio_host pass. The plugin
  changes are the harness's (ctl force_variety, the enemy_yaw column); nothing under port/.
- Looked at the sheets of kill_v13 and kill_v6 (12 frames each): both sides play the same move with the ped carried and ending on the ground. Not deliverable as
  they are: (a) GTA's radar is drawn in the host's frames (hud 0 was not sent after the reload); (b) bodies of earlier runs lie in front of the camera in kill_v13's
  later frames; (c) the camera differs from MSM2's by 6.5 m in v13 / v14 and is not gated: MSM2 picks one of several camera clips per move and the host's pick is
  neither logged nor forced, so the two sides do not show the same camera; (d) "both in the picture on 67 %" passes a limit of 60 % that was set from v11's 69 %:
  a third of the frames without one of the two is not what the user accepted by eye; the take's own share is the measure to hold it against.
- The sounds: 65 % of the take's posts passes, with Finisher_Start / Finisher_Stop, the time scale's takedown sound and the first impact's kick posts missing in
  every run. The user asked for sound on new things: those posts are to be hosted before a finisher is shown.
- So round one gives the script, the takes and the ranking; no finisher is shown to the user yet. Round two: the camera clip (log, force, gate), the missing
  posts, v20 / v16 / v17, clean recordings.
