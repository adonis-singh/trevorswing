# GTA workstream log

## Handoff

(updated 2026-10-01 02:00, gta-host in the swarm; see swarm/board.md)

- Works: headless boot to Trevor downtown (~75 s); lock `data/locks/gta5` (`gta/harness/gtalock.py`); one-shot
  `gta/harness/session.py --owner O [--name N] script.py [args] [:: script2 ...]` (no Proton log). Build
  `gta/plugin/tools/build.sh`, offline check `gta/plugin/tools/airtest.sh` (ALL PASS).
- Handover: RT press -> MSM2 Jump (ground) or Fall (airborne, GTA's airtime counts as Fall time) -> ported air
  CheckTransitions -> swing (stand-in motion until port-swing lands). Entry from the air clears GTA's tasks.
  Ragdoll hold in GTA mode until 0.1 s before GTA's impact-ragdoll height (host.cpp gtaImpactHeight).
- Voice (`msm2host/voice.cpp`) follows gta-re's code-level rules (`docs/re-gta/speech.md`): scream 11 frames after
  vz < -1 m/s when more than 8 m up (HIGH_FALL, SUPER_HIGH_FALL from 15 m) through GTA's final Say call (GTA's
  skydive state cuts PLAY_PAIN screams, pain1); stop on web attach; landing from 2.7 m: stop + PLAY_PAIN 31 after
  2 frames; GTA's pain audio off during traversal; host silent in GTA mode; near miss with GTA's driving rule
  (20 m/s, p 0.15). CSV column `pain` (pain sound slot in use). Evidence voice7 (all screams play until attach or
  landing, clips -22 to -27 dBFS).
- Jolt (`msm2host/crossgame.cpp`): J = 80 kg x approach speed along the lost-velocity direction on the first
  impact frame, gain 9, lever 0.5, split over two frames. Peak 0.68-1.20 m/s against GTA's ragdoll reference
  0.73-1.02 (cal11, cross11). GTA halves about a third of impulses at random (halve1), hence the spread.
- Oracle shots: `gta/harness/oracle_shots.py`, 132 PNGs in `data/gta/oracle_shots/` (cal1).
- Peds: watching only, as GTA's tuning sets (film chance 0 for the weird-ped event). Fall references: MSM2
  fall_rt170 and high_swings; GTA terminal run 31.4 m/s (voice8).
- Others' claims touching the plugin: swing-host (ported swing, host.cpp/standin.cpp), anim-blend (anim.cpp),
  sidebyside (padscript, main.cpp), attach-port (hunter.cpp).
- Known limits: the stand-in swing drags Trevor along the ground (no ground exit; port-swing); a 22-frame GTA pain
  sound 100 frames after skydive landings (not ours); jolt spread about +-25%.
- Sessions queued: demo9 = demo_video :: fall_swing :: demo_host on the f5eb465 DLL (first build without aligned
  vector moves).

## 2026-10-01 11:30: plugin crash root cause: aligned AVX stack spills under MinGW (demo8-20261001-103258)

- Plugin fault reporter (ceac68e): a vectored exception handler writes `evt fatal fault code rip=core+off stack=...`
  for faults in TrevorSwingCore.dll or stack overflows; the DLL is no longer stripped; session.py copies the DLL
  next to ctl_out.txt and `gta/harness/fault_sym.py <session>` names the frames from the symbol table.
- demo8 crash: `vmovdqa %ymm0,0x1b0(%rsp)` in msm2::state::Motion (AirMotion, from the host's Jump motion), access
  violation at address -1 (#GP). MinGW GCC does not realign the stack to 32 bytes (GCC PR 54412), so aligned ymm
  spills fault whenever the call path arrives 16- but not 32-byte aligned. That is why demo1, host8 and demo8 died at
  different places. Fix f5eb465: cmake/mingw.cmake assembles aligned vector moves as unaligned
  (`-Wa,-muse-unaligned-vector-move`, identical results). The demo8 DLL had 4456 aligned vmov* to stack slots; the
  rebuilt one has no aligned vmovdqa/vmovaps/vmovapd.
- Boot builds the DLL from HEAD every time (5e14778), after a tuning-file format change met an older DLL (demo6).
  build.sh builds HEAD only (71d1e59). init_error and fatal events end boot/scripts at once with the message.
- PipeWire was down 05:56-07:2x (earlyoom); demo7 failed on it. Orphan capture.py of demo1/demo4 killed.

## 2026-10-01 03:40: boot camera fix (switchprobe-20261001-030840); ported swing runs in GTA (demo4-20261001-033522)

- core_tick catches exceptions and writes `evt fatal frame=N <what>` before aborting (6114b4f); gtactl raises it
  instead of timing out.
- Boot: some character-wheel switch scenes (Trevor at 131,-1296; 434,-1463; 488,-1342) keep their script camera
  after the switch completes (switch_state 12, no cutscene flag, control on). switch_probe.py tried in order: hold W
  2 s (no change), RENDER_SCRIPT_CAMS off (no change), DESTROY_ALL_CAMS (script cam gone, screen still on the scene
  view), STOP_CUTSCENE_IMMEDIATELY (gameplay camera renders). boot.py runs the last two after the tp on every boot
  (3a0eb7d) and fails the boot if IS_GAMEPLAY_CAM_RENDERING is still 0 (51d54ad; demo3-20261001-023114 failed it in
  2 min instead of running on a dead camera). The clock is not the cause (demo3 switched at noon).
- demo4 (HEAD 3a0eb7d): the ported swing ran at Legion Square with no crash (demo1's crash did not reproduce after
  swing-host's later commits). Street: 5 swings, line 1, up to 30.7 m/s; fall from z 60 into a 110-frame swing at
  40.5 m/s. In the street swings z stays at 33.4-33.5 (ground + 3 m) and never rises on the far side: reported to
  swing-host. demo_video's truck segment failed on an empty state list (fixed, 1606044).

## 2026-10-01 02:30: demo video pipeline; first GTA run of the ported swing crashes (session demo1-20261001-021359)

- `gta/harness/demo_video.py` (commit de5e727): one capture with video, GTA audio and the plugin CSV; segments
  street, zip_launch, truck, cut by their marks (qpc to capture mono_ns and wav time, as fall_compare). demo.mp4
  has titles and a footer with the commit and the plugin's `traversal` status. demo.json holds marks, state
  sequences and cuts.
- demo1 ran swing-host's ported swing (42c732a, `traversal=msm2swing+standin_air`). The game exited 15 frames
  after the RT press on Legion Square (host in jump, frame 3587, z 32.67, v -1.54,0.80,4.79), where the swing
  should start. No Wine exception text. Reported to swing-host on the board; the demo, fall_swing and demo_host
  re-runs wait for the fix.

## 2026-10-01 02:00: swarm (gta-host); ped reactions from GTA's tuning; fall references (session voice8-20261001-015536)

- Peds: `shockingevents.ymt` (update.rpf, converted with the new `gta/harness/psoxml`) gives
  CEventShockingWeirdPed, the event GTA raises for the traversal ped, a filming chance of 0, a 4 m range, 1-2 s of
  watching and fear 0.25. Watching without filming or fleeing is GTA's own reaction (`docs/cross-game.md`).
- Fall references: `fall_compare.py` now takes MSM2 `fall_rt170` and `high_swings` (press frames from each pad)
  and pairs each GTA run by fall speed at the press. `fall_rt100`/`fall_rt130` do not swing on the press.
  `fall_swing.py` adds `terminal` (300 m, RT 60 m up): GTA's terminal speed is 31.4 m/s; swing 3 frames later,
  0 ragdoll frames, `fall_terminal.mp4` against fall_rt170. All 6 runs swing 1-3 frames after the press (roof_jump
  16), 0 ragdoll frames.
- MSM2 fall_rt170 attach: the velocity turns in one frame by 19.3 m/s, speed 46.2 to 41.4. The stand-in catches
  over 0.3 s and keeps speeding up after the attach (fall_speed.png); swing-host's port replaces it.
- PENDING rows (gta) updated. Commit e425803 also contained the lead's uncommitted PENDING.md rewrite (posted on
  the board).

## 2026-10-01 00:55: voice on gta-re's rules; skydive cuts PLAY_PAIN (sessions voice6-20261001-004132, pain1-20261001-004729, voice7-20261001-005037); jolt defaults (cal11-20261001-002646, cross11-20261001-003018, halve1-20261001-003245)

- Jolt defaults gain 9, lever 0.5, split: cal11 peaks 0.70 and 1.20 m/s, cross11 impulse_cal 1.105, 0.695, 0.685
  against the native 0.924 +- 0.079 (16 runs); demo_crossgame car 0.53 and 0.27 m/s (0.1 s samples) against
  car_native 0.50, displacement 0.016/0.013 against 0.014 m. halve1: GTA applies 7/20 and 8/20 impulses at half,
  with and without the time-warp flag. docs/cross-game.md table updated (vehicle row now "calibrated").
- Voice rewritten on gta-re's `docs/re-gta/speech.md` (the earlier values were measured from outside): fall-task
  scream rule, landing grunt with interrupt, host silent in GTA mode, GTA's pain audio off during traversal,
  near miss on GTA's driving rule. Plugin CSV column `pain`: [ped+0x10e0]+0x240..0x270 in use.
- voice6 (PLAY_PAIN 1 for the host scream): the scream lasted 1 frame in every run where GTA had Trevor in
  skydive (parachute state 0, falling 0; GTA starts it 3 frames into a 30 m traversal drop and keeps it through
  swings), 85 frames in trav_drop_14m (fall task). pain1 (`pain_skydive.py`, 60 m drops): 1 frame with nothing,
  after CLEAR_PED_TASKS, after CLEAR_PED_TASKS_IMMEDIATELY; 113 frames in a 14 m fall task.
- The host now calls what GTA's pain code ends in: `PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE(ped, HIGH_FALL or
  SUPER_HIGH_FALL, "WAVELOAD_PAIN_TREVOR", "SPEECH_PARAMS_FORCE")`.
- voice7: every scream plays until the attach (stop on the attach frame) or the landing grunt (2 frames after
  touchdown); legion_short GTA's own scream stopped on the attach frame, silent after; trav_drop_6m no scream +
  grunt; gta drops: GTA speaks, the host does not; 45 m impact line at 6.32 m. Clips -22 to -27 dBFS against a
  -31 dBFS background. fall_compare: press to swing 2-3 frames (roof_jump 17), 0 ragdoll frames, max_dv_attach
  0.79-1.51 against MSM2 0.51; fall_<run>.mp4, fall_speed.png. demo_host all pass (jump->swing 0.250 s, phase
  error 0 over 249 frames, 10 clips, traffic 10/10).
- Files: gta/plugin/src/msm2host/{voice.h,voice.cpp,host.cpp,host.h}, gta/plugin/src/main.cpp,
  gta/harness/{fall_swing.py,fall_voice.py,pain_skydive.py}, gta/NOTES.md, docs/cross-game.md.
- For gta-re: which code cuts a pain sound in the skydive state; the pain sound 100 frames after a skydive landing.

## 2026-10-01 00:25: jolt calibration cal5-cal10 (sessions cal5-20261001-000521 ... cal10-20261001-002353)

Native reference every session: parked Mule hit by the ragdolled GTA ped at 20 m/s, peak 0.77-1.02 m/s,
0.17-0.21 rad/s, final displacement 0.014-0.028 m, max 0.068-0.086 m, 3-4 frames above half peak (13 runs).

- cal5, J = 80 kg x approach speed on the first impact frame: J 1037-1111 kg m/s (before: 505-1080). Best
  4:0:0:1 (0.729 m/s, score 0.81), but repeats of one shape still spread (3:0.7:3:0.3: 0.306 and 0.538).
- cal6: 4:0:0:1 x3 0.313 +- 0.007, 5:0:0:1 x3 0.440 +- 0.037; cal7: 4:0:0:1 0.73 / 0.83, 6: 1.22 / 0.50,
  8: 1.52 / 1.62, 10: 1.95 / 1.99. The contact point (1.58, 0, 0.66 in the Mule frame) and |J| are the same in
  every run: the Mule answers the same impulse in two regimes, about 0.19 m/s per unit gain and about 0.08.
- cal8 (ACTIVATE_PHYSICS before the impulse): unchanged, removed again.
- cal7/cal8 against cal9 (impulse one frame later): the regime follows J's vertical part, the frame phase of the
  flight (low with Jz -32..-37 on the impact frame, low with Jz -20..-23 one frame later).
- cal10 (impulse split over the impact frame and the next): the low/high ratio rises from 0.45 to about 0.6
  (7:0:0:1: 0.58, 0.52 at Jz -36, 0.88 at Jz -22; 8:0:0:1: 0.95, 1.31). Best score 7:0:0:1 0.81.
- Where the peak matches (gain 8), angular speed (0.31-0.41 rad/s) and displacement overshoot the native jolt;
  cal11 tries lever 0.5 and 0.3.

## 2026-10-01 00:05: voice5 passes; impulse rule rework (sessions voice5-20260930-235257, cal3-20260930-235621, cal4-20261001-000034)

- voice5 (fall_swing :: demo_host, rc 0):
  - fall_swing: all five traversal runs swing 2-3 frames after the press (roof_jump 18), 0 ragdoll frames.
    legion_short: HIGH_FALL cut by the web attach on frame 41, nothing after (the pain-audio block works).
    gta_drop_45m: GTA's own impact ragdoll at 6.94 m and its line the next frame.
  - `fall_voice.py` writes `fall_voice.json` and `speech_clips/<run>_<frame>.wav` (10 clips).
  - `fall_compare.py`: `fall_<run>.mp4` side by side with MSM2 high_swings Fall->Swing, `fall_speed.png`,
    `fall_compare.json`. Press to swing: MSM2 2 frames, GTA 2-3 (roof 18). Largest per-frame speed change at the
    attach: MSM2 0.50 m/s, GTA 0.82-1.37 m/s.
  - demo_host: all checks pass. jump->swing 0.250 s at 2.70 m; the full air sequence; phase error 0.00000 over 250
    frames (against last frame's swing time); 11 clips played; traffic rays 10/10.
- cal3: the "wait for the whole loss" rule never fired (0 impulses in 10 runs): the traversal keeps pressing into
  the Mule and loses speed every frame.
- cal4 (J = the loss of the first two frames): J 505-970 kg m/s, and the peak no longer follows J (5:0.7:3:0.3:
  J 505 -> 0.491 m/s, J 971 -> 0.481). Rule peaks 0.21-0.66 m/s against native 0.84-0.98.
- Rule now: on the first frame the ped loses 1 m/s, J = 80 kg x (last commanded velocity . lost direction),
  applied at once to the vehicle the ped touches or is within 0.6 m of (box gap). No dependence on when GTA
  reports the touch. cal5 queued.

## 2026-09-30 23:55: voice4 and cal2; attach-cut restart, jolt J clusters (sessions voice4-20260930-234458, cal2-20260930-234204)

- voice4 fall_swing (build with the hold lead, fall-task clear, rope contact):
  - gta_drop_45m (mod on, no press): GTA ragdolls at 6.70 m, 22 m/s, and speaks the next frame (native voice2:
    6.72 m). The impact ragdoll is back.
  - legion_short: no launch. The web attach at frame 39 stops HIGH_FALL the same frame; the flag comes back at
    frame 40 for 1.7 s. The host said one line only (lines counter), and the second window fingerprints as
    HIGH_FALL (0.69; the host's own window 0.74), clips in `speech_clips/legion_short_*.wav`. The standing stop
    test (voice2) stays silent after the stop, so this is GTA's restarted fall task queueing its own scream. Fix:
    GTA's pain audio is off while the traversal drives Trevor (`Voice::entered/exited`); the traversal landing
    grunt lifts the block first.
  - legion_short and the demo_host ground swing drag Trevor along the ground (59 and 14 frames, in_air 0): the
    stand-in swing has no ground exit. Left for port-swing (MSM2's rule is not recovered yet).
  - The other runs as in voice3: all `fall swing swing_release gta`, 0 ragdoll frames while driven.
- voice4 demo_host: the kick fix holds (no release clip in a swing). The phase check failed at 0.0227 on one frame
  where the swing phase stepped 0.023. The status reads the clip time before this frame's set applies: on all
  254 frames it equals last frame's swing_time exactly (error 0.0). The check now compares with last frame's
  value at 0.001 (voice4 passes with 0.0; voice3's kick bug still fails with 0.1185).
- cal2 impulse_cal: native 0.942 / 0.919 m/s (cal1 1.009 / 1.003). The cal1 best shape 8:0.9:1:0.3 gave
  0.423 / 0.408 (cal1: 1.529). The host's J falls in two clusters, 680 and 1080 kg m/s, for the same flight, and
  the peak follows J (680: 0.26-0.63 m/s, 1080: 1.1-3.1 m/s). GTA stops the ped over about two frames and the
  touch is reported after one or two. Fix: the impulse waits until the loss stops. cal3 reruns the grid.

## 2026-09-30 23:40: voice3 fall runs, fixes; impulse calibration (sessions voice3-20260930-233147, cal1-20260930-233505)

- voice3 fall_swing (`fall_voice.json` has the per-run timeline):
  - All five traversal runs `fall swing swing_release gta`; no ragdoll while driven.
  - legion_short (14 m, RT 0.45 s in): HIGH_FALL at fall frame 18 (11 after takeoff); the web attach at frame 38
    cut it the same frame. The speech flag came back on the next frame for 67 frames, and Trevor kept falling at
    GTA's rate while the stand-in commanded up to 63 m/s; on touching the ground he was thrown 50 m up. Cause: GTA's
    fall task after the refused early ragdoll ignores SET_ENTITY_VELOCITY. Fix: CLEAR_PED_TASKS at every air entry,
    and the stand-in rope lengthens on contact instead of pulling back.
  - legion_high: DEATH_HIGH_MEDIUM at 7.57 m, 30.7 m/s (fit 7.71 m). heli_bail: at 3.76 m (the release fall
    reached the fit height late).
  - gta_drop_12m (mod on, no press): the host line at frame 18, ended on its own before landing (frame 94 of 97).
  - gta_drop_45m (mod on, no press): the hold released on GTA's trigger frame (6.67 m, fit 7.07 m) and GTA never
    ragdolled; Trevor landed at 24 m/s with only a landing line. Native (voice2): ragdoll at 6.72 m. Fix: the hold
    ends 0.1 s of fall earlier (kHoldLead).
  - Voice `speaking_` now follows IS_ANY_SPEECH_PLAYING (stops were counted on lines that had ended).
- voice3 demo_host failed one check: after a kick one frame before a release, the reswing kept the release clip
  for 4 frames (phase error 0.125). The kick's 0.6 s hold outlived the swing; a state change now ends it.
- cal1 impulse_cal (reference: the ragdolled GTA ped thrown at 20 m/s into a parked Mule, 2 runs; rule: the traversal ped into the same Mule, 7 shapes gain:back:delay:lever):
  - native: peak 1.009 / 1.003 m/s, 0.182 / 0.199 rad/s, final displacement 0.025 / 0.028 m, max 0.071 / 0.075 m,
    4 frames above half peak.
  - best rule 8:0.9:1:0.3: 1.53 m/s, 0.177 rad/s, 0.027 m, 0.074 m, 2 frames (score 1.03, sum of |log ratio|
    plus width error). Others 1.67-4.04. The pulse is too short and too high; cal2 tries delays 2-3.
- Commits: 4b99b23, cb74907, 0e52ba6, 4efa0dd, 99a21ad, 5b82e3c.

## 2026-09-30 23:40: speech probe and free fall into swing (session voice1-20260930-230305)

- speech_probe:
  - GTA's audio stream was recorded (`speech_probe.wav`, sink-input found by the gta5 Wine prefix).
  - The audio lags the plugin marks by 1.82 s: pulse's default ~2 s record fragment. The lag is fitted against
    the speech flags (overlap 0.71), and `audio.py` now asks for 20 ms.
  - Renders on Trevor: the pain-voice fall contexts play through PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE.
    PLAY_PAIN 6/7 (falling, super falling) are silent on Trevor. STOP_CURRENT_PLAYING_SPEECH cuts at once.
  - Native falls: the speech flag comes on one frame after GTA's ragdoll starts.
    - 8 m and 15 m: at 0.2 s into the fall.
    - 30 m, 60 m, 250 m heli bail, 400 m skydive: 0.25-0.33 s before impact.
    - 4 m: a short line after landing, no ragdoll.
  - Fingerprints did not separate the lines: one random variation per render, and wind in the falls. voice2
    renders every candidate many times. Details in gta/NOTES.md "Trevor's voice".
  - For gta-re: confirm the high-fall ragdoll condition (fall height or time to impact) and which pain-voice
    context it plays, and whether landing stops the line.
- fall_swing:
  - legion_drop (31 m, RT 0.8 s in), legion_high (59 m, 1.6 s in), roof_jump (Legion roof at z 74.7, RT 0.65 s
    after leaving it): all three `fall swing swing_release gta`, the swing 3 frames after the press (18 on the
    roof: attach gates). No ragdoll from the press to the end.
  - Speed continuous at the mode switch. The stand-in rope jerked at the attach (6.2 / 10.9 m/s in one frame)
    and now catches over 0.3 s.
  - heli_bail failed: with the parachute from the probe Trevor was skydiving, IS_PED_ON_FOOT false, entry
    refused. Now accepted, and the skydive task is cleared at entry.
  - Side-by-side against MSM2 high_swings (`fall_compare.py`): `fall_legion_drop.mp4`, `fall_legion_high.mp4`,
    `fall_roof_jump.mp4`, `fall_speed.png`, `fall_compare.json`.
- Host voice at that time used PLAY_PAIN (silent). Rewritten to the pain-voice contexts under the measured
  conditions; voice2 checks it.

## 2026-09-30 22:25: handover and clips in game (sessions host3, host4)

- `host3-20260930-215434` (demo_host):
  - Ground handover: GTA -> jump -> swing after 0.217 s at a height of 2.57 m. That is the ported gates: 0.2 s
    settle + 0.05 s hold, at least 0.5 m up.
  - The swing clip stopped once the ped started falling (clip time -1). GTA's in-air fall task replaced the
    scripted primary task. Fix: clips on the secondary task slot (flag 32).
- `host4-20260930-221638` (impulse_cal + demo_host):
  - Ground: `gta jump swing swing_release gta`.
  - Air: GTA falling ped 30 m up -> `fall swing swing_release swing swing_jump swing swing_jump gta`, so the reswing
    goes through the ported air check.
  - Swing clip: playing on 217 of 240 swing frames (the rest are the first frames after a start). Clip time equals
    Swing_Time within 0.007 on all 213 frames that report a time; it lags by one frame because the time set this
    frame applies at the next animation update.
  - Kick (41 frames), release, swing jump, air_toland and land_tocrouch played. Screenshots `host_05_air_swing.png`,
    `host_07_reswing_swing_release.png`, `host_09_swingjump_swing_jump.png`.
  - The zip step failed on the script: RT was still held after the swing jump, so the air check reswung. Fixed in
    demo_host.
- Impulse (host4, per-frame `trace` of the Mule, 90 frames):
  - GTA ragdoll reference: peak 0.94-1.08 m/s, peak angular 0.17-0.18 rad/s, displacement final 0.024-0.026 m and
    max 0.070-0.074 m, 3-4 frames above half the peak, roll 2.1-2.3 degrees. The 0.1 s samples used before
    underestimated the peak (0.6).
  - The rule fired about 13 impulses per impact. With gravity 27, a ped resting against the truck loses more than
    1 m/s vertically every few frames. Fixed: one impulse per contact episode (10 frames without touching end it).
    Added a `lever` parameter because the rule's angular speed was 2.5-6x the reference.

## 2026-09-30 21:50: fixes, Jump/Fall handover, clip driver, oracle and jolt tooling (code; in-game runs pending)

- gtalock: `pgrep -f GTA5_Enhanced.exe` also matched shells and missed the game (under Wine its process name is
  `-nobattleye`). `game_running()` now scans `/proc/*/environ` for `WINEPREFIX=~/Games/prefixes/gta5`, which
  every game process carries (umu, Proton, wineserver, the exe). Checked: false with no game, true with a
  process started in that prefix.
- `gta/harness/run-gta5.sh`: same environment as ~/Games/run-gta5.sh but `PROTON_LOG`/`PROTON_LOG_DIR` unset;
  `gta.sh start` uses it.
- Handover (gta/NOTES.md "Mode switch entry", docs/cross-game.md "Handover"): `air.h/.cpp` hold a JumpLocal and
  a TransitionManager and implement AirExitEnv + SwingStartEnv. The stand-in keeps the motion and the attach
  pick. `airtest.sh`: jump -> swing after 14 frames (0.233 s) at 1.70 m, fall -> land, RT released -> no swing,
  ALL PASS.
- Clip driver: swing clip phase = Swing_Time from the ported Swing_ArcAngles; one-shots for release, swing
  jump, kick, zip, launch pull/air, air_toland, land_tocrouch. The CSV log gained swing_time, anim_clip,
  anim_playing and anim_time.
- Build from a snapshot: port/ had uncommitted edits by another workstream that did not compile
  (`msm2::sf` in port/attach).

## 2026-09-30 16:00 — Headless boot to story free roam as Trevor

- `gta/harness/gta.sh` (start/stop/shot/key/reload) runs GTA in tmux `gta5`, identifies its own gamescope by PID
  and finds its Wayland socket and X display from the sockets that PID listens on (`ss -xlp`). Another agent's
  MSM2 gamescope ran at the same time on `gamescope-0` / `:0`; ours was `gamescope-1` / `:1`.
- Fresh profile starts in the Prologue. Fix: 100% story save "Uncalculated Risk" (legacy 2015 PC save,
  https://gtasnp.com/lJ9Ss0, md5 `9e8b6da0f1a381097048b6018651fbed`) kept in `~/Games/gta5-saves/lJ9Ss0/`.
  The RUNE crack does not use `Documents/Rockstar Games/GTAV Enhanced/Profiles`; it stores profile and saves in
  `C:\users\Public\Documents\Socialclub\RUNE\GTAV Enhanced\101001101010\` (found by the `pc_settings.bin` it
  wrote). Legacy saves load in Enhanced 1.0.1158.13 unchanged. `boot.py` resets that folder to only this save,
  so the landing page's "Resume Story" always loads it.
- Menus: Display Calibration only on the very first run. Landing page tabs ONLINE / GTA+ / STORY; `boot.py`
  presses E until the STORY tab box is the bright one (pixel check) and only then Enter, so Online cannot be
  entered. Save loads as Franklin on Mt Chiliad in first-person; switch to Trevor with the real character wheel
  (hold Alt, mouse flick to the bottom-right slot; Alt+F7 does not work), then plugin teleport to Legion Square,
  third-person camera, 12:00 frozen, EXTRASUNNY.
- Boot-to-free-roam as Trevor downtown: 81.9 s, 72.9 s, 73.4 s, 74.3 s, 73.8 s over five boots (launch to
  teleport done). Screenshot `data/screenshots/gta/boot_freeroam.png`.

## 2026-09-30 16:30 — ScriptHookV plugin

- `gta/plugin`: mingw build of `TrevorSwing.asi` (stub registered with ScriptHookV) plus `TrevorSwingCore.dll`
  (all logic), hot-reloaded in 2 frames by the `reload` command (`gta.sh reload`). ScriptHookV's own Ctrl+R
  reload did not trigger under gamescope/xdotool. NativeTrainer.asi moved to
  `~/Games/tools/scripthookv/NativeTrainer.asi.disabled`.
- ScriptHookV exports MSVC-mangled C++ names; resolved with GetProcAddress (`src/shv.cpp`).
- Natives: header generated from alloc8or/gta5-nativedb-data (`gen_natives.py`). 5155 of the 5180 hashes of the
  SDK's 2016 `natives.h` are in NativeDB (the 25 missing ones are natives removed from the game). ScriptHookV
  translates these original hashes at runtime; calling an unknown hash is fatal (modal "FATAL: Can't find
  native", game ends), observed once with a made-up hash. So every native the plugin calls without that error is
  verified against 1.0.1158.13. The generic `native` command therefore takes NativeDB names only.
- Finding: shape tests return a handle for map buildings (entity type 0); `GET_ENTITY_MODEL` on such a handle
  crashes inside GTA5_Enhanced.exe+0xFE9A2D. The plugin only queries models of peds/vehicles/objects.

## 2026-09-30 16:50 — Raycast demo

- `gta/harness/demo_raycast.py`, log `data/gta/raycast_demo.log`, screenshots
  `data/screenshots/gta/raycast_car.png`, `raycast_overview.png`, `raycast_traffic.png`.
- `START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` + `GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL`, player ignored,
  flags -1, options 7. Buildings: 8/8 fan rays from Legion Square hit (e.g. heading 0: pos 195.00,-903.91,32.19
  normal -0.574,-0.819,0.000 dist 29.1 m material 0x962C3F7B), roof probe from z=200 hits z=30.12 normal +Z.
  Spawned SULTAN 9.3 m ahead: hit, entity type 2, model 0x39DA2754. Live traffic from 12 m above each car:
  FELON, PRIMO, FUTO hit (type 2, normal ~+Z on the roof).
- Finding: AI traffic that GTA currently simulates as a "dummy" vehicle has no collision; probes pass through it
  (92 misses in that run, hit/miss for the same car flips between rounds, independent of include flags and
  options). Web-attach to cars needs either real-physics cars (near the player) or an analytic test against
  vehicle bounding boxes.

## 2026-09-30 17:00 — Driving demo: launch, rope swing, release, arc onto a roof

- `gta/harness/demo_swing.py --shots --timescale 0.35`, log `data/gta/swing_demo.log`, per-frame CSV
  `data/gta/ctl/swing_demo.csv` (2181 frames), screenshots `data/screenshots/gta/swing_00..83.png`,
  `swing_roof.png`, summary `swing_summary.png`. Same result at time scale 1.0 (landing 137.5,-921.6 vs
  138.8,-921.4).
- Finding: a non-ragdoll ped in the air has its horizontal velocity braked by GTA at a constant ~31.6 m/s^2
  (12 m/s to 0 in 23 frames), and `IS_ENTITY_IN_AIR` stays 0 while it flies. The plugin therefore integrates the
  velocity itself (gravity 9.81, rope constraint) and sets it every frame; GTA does collision. A frame whose actual
  displacement differs from the set velocity by >4 m/s counts as a contact and the measured velocity is taken.
  Landing = driven vz <= 0 and `GET_ENTITY_HEIGHT_ABOVE_GROUND` < 1.3 m.
- Path chosen offline: `gta/harness/swing_sim.py` (same integrator) against a 2.5 m height map recorded with
  2337 downward raycasts (`data/gta/heights_legion.json`); 3459 of the 6048 searched trajectories are clear, 1784 of
  them land in the open square and stay clear with the release moved +-10 and +-20 frames.
- Run: launch (4,-12,24) m/s from 170,-835; apex 179.66,-863.98,60.83; attach ray hits the 133 m tower's east
  face at 126.12,-883.74,121.15 (building, normal 0.94,-0.34,0), rope 83.04 m; release at 162.60,-903.85,49.31
  with vel (-15.35,-11.29,-4.66); landed 138.79,-921.36,30.37 with 0 contacts. The kinematic arc to the brick roof
  was raycast in 24 segments per candidate apex: apex 5-20 m hit the facade (110.7,-927.0,72-84), apex 25 m clear;
  `arc_done` at 100,-928,85.29, landed on the roof at 99.27,-927.99,85.05.
- CSV checks (asserted by the script): modes none/free/rope/free/none/arc/free/none; all 1738 driven frames have
  `CAN_PED_RAGDOLL`=0 and `IS_PED_RAGDOLL`=0; after landing `CAN_PED_RAGDOLL`=1. Re-integrating the 525 rope frames
  from the first logged state with the logged frame times reproduces the game positions within 0.076 m.

## 2026-09-30 19:20-19:50 — Lock, sessions, port build, host adapter

- `gta/harness/gtalock.py lock|unlock|status|require` on `data/locks/gta5` (same stale rule as `harness/msm2.py`:
  owner file > 45 min and no `GTA5_Enhanced.exe`). `gta.sh start` and `boot.py` require `GTA_OWNER` to hold it.
- `gta/harness/session.py --owner O script.py [args] [:: script2.py ...]`: lock (exit 3 if held), boot, scripts,
  collect `data/gta/sessions/<name>-<time>/`, stop, unlock.
- Build moved from the Makefile to CMake: `cmake -S . -B gta/plugin/build -G Ninja
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake && cmake --build gta/plugin/build`. msm2port (port/math: vec, trig,
  slerp, crt + vendored Wine libm) builds with the top-level flags (-ffp-contract=off -mavx2 -mno-fma) under
  mingw 16.2 and links into TrevorSwingCore.dll; no plugin-side warnings.
- `portcheck` / `gta/plugin/tools/selftest.sh`: 896 port results hashed. Linux (clang): game MXCSR
  `9a52ffe94560e956`, default MXCSR `c56ae46ea19dc535`; `Len(1e-39,0,0)` is 0 with DAZ and NaN without
  (1/m overflows), so the MXCSR guard is observable.
- Host adapter `gta/plugin/src/msm2host/` (see gta/README.md): traversal.h interface, host.cpp mode switch,
  input.cpp pad from CONTROL natives + injection, world.cpp volumes/vehicle boxes/rays, coords.h, mxcsr.h,
  standin.cpp (stand-in, not MSM2 code).

## 2026-09-30 19:45-20:05 — IPL state, portcheck in game, Windows difftests under Wine

- Session `data/gta/sessions/host_ipl-20260930-194409` (boot 78.8 s): host loaded 10,547 volumes from
  `gta_swing_volumes_v1.tsvol`; `portcheck` MXCSR host 0x9FBF (FTZ on, DAZ off, sticky flags set), inside the
  guard 0x9FFF, restored 0x9FBF afterwards.
- portcheck hash differed between GTA and Linux. Reproduced with the same self-test as a mingw exe under Wine,
  so not a GTA effect: the self-test's own host code computed `x<0?-x:x` on denormals, which gcc and clang
  compile differently (branch vs andps), and DAZ changes the result of the branch. Changed to `msm2::fabs_bits`.
  Now Linux clang, mingw-gcc under Wine and clang-mingw under Wine all give game MXCSR `56bae41d346f7ada`,
  default MXCSR `c56ae46ea19dc535` (0 of 896 values differ; `selftest.sh dump` writes them). Rule for host code
  that runs under the game MXCSR: no compiler-dependent float idioms on values that may be denormal.
- `gta/plugin/tools/wintests.sh [session-list]`: builds the differential tests with the plugin's mingw toolchain
  (`-DTS_WINDOWS_TESTS=ON`, static exes), runs each under Wine and the native build on the same sessions, and
  compares the outputs line by line (sorted). On the 14 `dev/` sessions (d8d0ac6): `state_release` 9898 checks,
  `zip_setup` 448, `zip_duration` 32, `zip_motion` 8766, all 0 mismatches, output identical Windows vs Linux;
  `launch_*`, `math_rec`, `smoke_dt`, `zip_driver`, `zip_exit` have identical output (data-limited or recording
  errors, same on both); `state_swing_exit` has the same 1421 mismatches on both (porter work in progress);
  `camera_swingcam` crashes on both. The PE-oracle tests (`math_oracle`, `swingoracle`, `swing_shadow`) are
  Linux-only (mmap of the game binary) and are not built for Windows.

### IPL state in story mode (for the volumes workstream)

`gta/harness/ipl_state.py` queried `IS_IPL_ACTIVE` for all 382 groups from the volumes index (map groups and
scripted ymaps), in story mode with the 100% save lJ9Ss0, as Trevor at Legion Square, 12:00. Result:
`data/gta/ipl_state.json` (`groups[name] = {active, source, in_region_records, in_region_tris}`).

- 32 groups active, 37 groups have in-region collision, 8 of those are active:
  fiblobbyfake (1,416 tris), fbi_repair (732), rc12b_fixed (714), bh1_16_doors_shut (435), facelobbyfake (432),
  bh1_16_refurb (36), dt1_05_woffm (24), fbi_colplug (20).
- Inactive, so correctly excluded from the default state: sf_musicrooftop (148,567), dt1_05_rubble (3,950),
  m24_2_legacy_fixes (3,936), m23_2_sc1_03_reds (2,820), dt1_05_hc_req (1,664), coronertrash (1,588),
  m25_1_carwash (1,176), and the other 22 in-region groups.
- For `default_mask()`: include the 8 active groups above; everything else in region stays out. Caveat: this is
  one save at one position; some groups are toggled by mission scripts, so the state holds for free roam with
  this save, which is what the demo uses.

## 2026-09-30 20:10-21:05 — Host adapter verified in game, cross-game rules

- Sessions (all `data/gta/sessions/`): `host-20260930-201444` (padsweep, crossgame, demo_host until the attachdb
  order check), `host2-20260930-203427` (all three scripts pass), `cross3` to `cross10` (car/truck/ped cases).
- Pad: injected sticks/triggers read back as (|v| - 0.25) / 0.75; `input.cpp` inverts it; after the fix lx=0.5
  reads 0.500, -0.3 reads -0.300, 0.2 reads 0 (inside the dead zone).
- attachdb: the ordered check compared pointers across the static file and the per-frame vehicle array; now
  `GtaWorld::storageIndex` (static in file order, then vehicles). 12/57/94/267 volumes, equal to brute force,
  ordered.
- Mode switch: CSV `host_swing.csv` host column gta -> standin_swing -> standin_fall -> gta, 521 driven frames,
  365 with a line, `can_ragdoll` 0 in all driven frames and 1 after.
- Cross-game: GTA passes no momentum from the velocity-driven ped to a vehicle -> `msm2host/crossgame.cpp`
  (impulse from the momentum lost over the contact frames, `kImpulseGain` 4 set against a ragdolled-ped
  reference). Truck ride, heli attach, ped ragdoll, shocking reactions, wanted: GTA's own, no host code.
  Details and numbers in `docs/cross-game.md`.
- Test fixes on the way: the stand-in leaps (12 m/s up) when entered within 1.3 m of ground and reports grounded
  when its probe finds a vehicle roof, so contact tests start 1.8-2.2 m above ground and use a box truck.
