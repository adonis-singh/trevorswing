# claude-audio-combat: the sound and the controller rumble of a melee hit and of a knock-out

Worktree data/worktrees/claude-audio-combat. Tags: **[take]** read from a recording with a script that ran, **[install]** read in the install's data,
**[run]** a test or tool that ran, **[host]** the host's game sessions' csv, **[read]** read only, **[inferred]** concluded, not seen.
Earlier work on the same subject is docs/re/hit-effects.md sections 3, 4, 7 and 10 (claude-hitfx): the impact's Conduit sounds, the motors and the kill's
death voice were compared there and are on main.

## Knock-out sound and rumble, round one (2026-10-13)

**Asked**: the reference from the takes for five cases (a hit that does not kill, a killing hit, a launcher, an air combo hit, a finisher): events, frame
offsets, objects, switches, motors; the host's side offline; fix what differs from the same source; a host test.

### 1. The takes [take]

dev/hitfx-1 .. 7, dev/camera-4 and dev/camera-6 all have cond_sound, ak_post_event, ak_set_switch and the three rumble hooks (hit_effects.spec);
dev/kill-1 / kill-2 have none of them. No take has the RTPC setter, the state setter or the objects' names. Over the nine takes: 617 frames with a confirmed impact
(imp_vib): 252 hits with the hero's impact sound, 292 blocked, 19 kills, 54 without a sound. What they hold of the five cases:

| case | in the takes |
|---|---|
| a hit that does not kill | 65 Combo_Ground_1, 51 Combo_Ground_2, 20 Combo_Ground_3, wall and railing combos, 25 Air_To_Ground_Attack, 9 enders |
| a killing hit | 13 (Combo_Ground_1 x2, _2 x1, _3 x3, wall / railing x4, Air_To_Ground_Attack x2, Combo_Ender_Railing_v1 x1) |
| a launcher | **none that lands**: KnockUp_Attack starts three times (camera-4 3985, camera-6 3801 and 4178; hitfx-1's 8873) and hits nobody |
| an air combo hit | **none**: no Combo_Air_* class plays in any take |
| a finisher | one: Kill_Heavy_v1, hitfx-1 11702 .. 11865 (docs/re/hit-effects.md 10.2, 10.3) |
| a stealth takedown (not asked) | six: Stealth_Kill_v2 x3, _v3 x2, _v4 x1, the first move of six takes |

Reader: `gta/harness/hit_audio_ref.py <takes>` (per hero clip class and kind of impact: each post and switch within 30 frames, the count, the median and
range of its frames from the impact, the object, whether the Conduit Sound response posted it, the motors). Its object test is distance to the hero's
root: the hero's foot emitter sometimes reads as VICTIM (the kick whoosh), named in the tool's text.

**The reference, frames from the impact at 60 Hz (median; the hit pause of 0.068 s = 4 frames holds the clips after the impact):**

| case | hero's object (clip SoundEvents) | victim's object at +0 (Conduit, ApplySounds 0xaf6ac0) | victim's object later | motors |
|---|---|---|---|---|
| Combo_Ground_1 (kick), 65 hits | Play_Hero_Melee_Whoosh_Kick_Heavy -11; HERO_NV_ATTACK_MASTER +4 (54 of 65: the first frame after the pause) | switch Enemy_Impact_Intensity = kImpact_Light; switch HAPTICFOOTKICKPAN (51835e93) = 570f5d95; HAP_Hero_melee_impact_kick; CHR_HERO_melee_impact_kick; CHR_ENM_Hunter_Dmg_Med (the Hunter vanity's) | **ENM_NV_PAIN_MEDIUM_MASTER +5** (57 of 65; not a Conduit post) | one motor by the foot, 3 to 5 frames: 0.77 0.91 0.62 0.13 |
| Combo_Ground_2 (punch), 51 | HERO_NV_ATTACK_LARGE_MASTER -9; Play_Hero_Melee_Whoosh_Punch_Light -6 | Enemy_Impact_Intensity = kImpact_Heavy; HAPTICFISTPUNCHPAN (2bafc82b) = fcb7dfc8; HAP_Hero_melee_impact_punch; CHR_HERO_melee_impact_punch; Dmg_Med | ENM_NV_PAIN_MEDIUM_MASTER +6 (40 of 51) | one motor, 5 to 7 frames at about 1.0 to 1.2 |
| Combo_Ground_3 (kick), 20 | Play_Hero_Foley_Swoosh_Light -13; Play_Hero_Melee_Whoosh_Kick_Light -2; HERO_NV_ATTACK_LARGE_MASTER 0 | as Ground_1 with the other foot (51835e93 = ab1d2500) | ENM_NV_PAIN_MEDIUM_MASTER +9 (15 of 20) | one motor, 4 to 7 frames |
| Combo_Ender_Ground_v1, 4 | Play_Hero_Melee_Whoosh_Kick_Heavy -8; Play_Hero_Foley_Swoosh_Light -6; HERO_NV_ATTACK_LARGE_MASTER -2; Play_Hero_Melee_Whoosh_Kick_Light +15 | kick, Enemy_Impact_Intensity = kImpact_Extreme | - | one motor, 3 to 4 frames |
| a killing kick (Combo_Ground_1 x2, _3 x3) | the clip's, as above | **ENM_NV_DEATH_MASTER first**, Dmg_Med, Play_FOL_Enemy_Impact_Death, HAP_Hero_melee_impact_kick_killing_impact (no CHR_HERO_melee_impact_kick, no pan switch) | Stop_WPN_Player_Venom_Stun_Loop +1 (Conduit; a stop of a loop that is not playing); **ENM_NV_PAIN_MEDIUM_MASTER +6 / +7 (5 of 5)** | both motors at about 1.0 for 4 to 8 frames (hitfx-4 5672: 8; hitfx-5 12004: 3); the killing punch 18 frames (hit-effects.md 10.2) |
| the launcher that whiffs (camera-6 3801) | Play_Hero_Foley_Swoosh_Light +4; Play_Hero_Melee_Whoosh_Punch_Heavy +6; HERO_NV_ATTACK_LARGE_MASTER +8 from the clip's start | nothing | - | both motors 0.03 to 0.22 for 16 frames (the whooshes' own Motion part) |
| Air_To_Ground_Attack (not the air combo), 25 | Play_FOL_Player_Web_Yank -10; HAP_Hero_Web_Swing_Traversal_Shoot -10 (Conduit); Play_Hero_Foley_Swoosh_Medium -7 | Enemy_Impact_Intensity = kImpact_Extreme; punch haptic and impact | - | one motor, 5 to 6 frames at 1.0 to 1.2 |
| Stealth_Kill_v2 (3) | Play_Hero_Web_YankAir -21; HERO_NV_ATTACK_SMALL_FINISHER_MASTER -20; HAP_Melee_Takedown_Web_Yank -21 and +12 | Dmg_Med, Play_FOL_Enemy_Impact_Death, HAP_Hero_melee_impact_kick_killing_impact; **no ENM_NV_DEATH_MASTER**; kImpact_Extreme | Stop_WPN_Player_Venom_Stun_Loop +1; **ENM_NV_DEATH_TAKEDOWN_MASTER +7** (not Conduit); CHR_gbl_BodyImpact_ObjectMaterial_Soft +10 (Conduit) | both 1.0 for 3 to 4 frames from +2, then left 0.9 / right 0.45 for 2 to 3 frames at +12 |
| Stealth_Kill_v3 (2) | HAP_Melee_Takedown_Throw_LegSqueeze_Throw -14; HERO_NV_ATTACK_SMALL_FINISHER_MASTER -8; CHR_HERO_bodyFall_EnvMaterial -8; Play_WPN_Web_Impact_Fire +10; Play_WPN_Web_FullWrap +12 | HAP_Melee_Takedown_Enemy_Slam_Ground -7 (the victim's object, not Conduit); ENM_NV_DEATH_TAKEDOWN_MASTER -4; at +0 Dmg_Med, the killing punch haptic, the death foley | CHR_gbl_BodyImpact_ObjectMaterial_Soft +7 | both 0.6 to 1.1 for 20 frames |
| the finisher Kill_Heavy_v1 | hit-effects.md 10.2 / 10.3 (not read again) | | | |

The numbers per class are medians over the class's clip variants (the take does not name the variant) and over chained combos whose clip starts at
different times before the impact: good to a few frames, not to one.

### 2. Where the victim's pain voice comes from [install, run]

`ENM_NV_PAIN_MEDIUM_MASTER` 5 to 9 frames after a hit (and after a kill) and `ENM_NV_DEATH_TAKEDOWN_MASTER` are posted without the Conduit Sound response.
They are **SoundEvents of the victim's reaction clip** [install]: a scan of the install's 764 `react*_thug.animclip` (assets/clip_events.py's reader) finds
SoundEvents `ENM_NV_PAIN_SMALL_MASTER` (27 clips), `ENM_NV_PAIN_LAUNCH_MASTER` (21), `ENM_NV_DEATH_FINISHER_MASTER` (9), `ENM_NV_DEATH_TAKEDOWN_MASTER` (3) and
others, on the locator igLoc_head; `aggro_react_ground_combo_i30_{lefthit,rightdownhit,leftuphit}_thug` (the ground combo's reactions) each have
`ENM_NV_PAIN_MEDIUM_MASTER` 0.37 to 0.41 s into the clip. None of the thug clips sets UseNpcVersion (a boss's reaction clip names `HERO_NV_PAIN_MEDIUM_MASTER`
with UseNpcVersion: that mapping is not hosted and not needed for a ped). The same source explains hit-effects.md 10.3's last row. PENDING 52's
`ENM_NV_LAND_SMALL_MASTER` "source unknown" may be the same thing (a clip SoundEvent with UseNpcVersion) [inferred, not looked at].

### 3. The host, offline and in game [run, host]

`tests/host/hit_audio_host.cpp` (ctest hit_audio_host, 27 checks, 0.4 s): a synced move as melee_manager_host runs it (Peter's real graph, the real
manager, a ped on the bot host), reading the three sources the host posts from: the hero clip's SoundEvents (HeroAudio::clipEvent), the victim's Conduits'
answer to the clip's own impact payload for a hit and for a kill (HeroAudio::impactSound's two events), and the victim's reaction clip's SoundEvents
(new, section 4). The rig has no hit pause and draws its own clip variant; the check allows 4 frames.

| case | host, frames from the impact (rig) | MSM2 | |
|---|---|---|---|
| Combo_Ground_1 | hero: Whoosh_Kick_Heavy -11, HERO_NV_ATTACK_MASTER +0 (the impact's own frame); impact: Dmg_Med, HAP kick, CHR_HERO kick, HAPTICFOOTKICKPAN_LEFT; kill: ENM_NV_DEATH_MASTER, Dmg_Med, death foley, killing haptic; victim: ENM_NV_PAIN_MEDIUM_MASTER +2 (+6 with the pause) | -11, +4, the same set, +5 | same; the pain voice was **missing** before this round |
| Combo_Ground_3 | Swoosh_Light -16, Whoosh_Kick_Light -4, HERO_NV_ATTACK_LARGE_MASTER -1; kick set, pan right; victim pain +4 (+8) | -13, -2, 0, +9 | same events, same objects; 1 to 3 frames apart (below) |
| Combo_Ender_Ground_v1 | Whoosh_Kick_Heavy -12, Swoosh_Light -9, HERO_NV_ATTACK_LARGE_MASTER -5, Whoosh_Kick_Light +10; victim pain +0 and +1 (two clips of a blend) | -8, -6, -2, +15 (+11 without the pause); no pain in 4 hits | events same; 3 to 4 frames apart; the pain is **extra** against 4 hits on Hunters (their reaction there may be another class: not read) |
| Combo_Ground_2 | not run: its class picks its clip by graph tags the rig does not set (it plays a clip without events) | | the game sessions below |
| KnockUp_Attack | Swoosh_Light -20, Whoosh_Punch_Heavy -10, HERO_NV_ATTACK_LARGE_MASTER -8; impact: Dmg_Med, **CHR_SPIH_Melee_Impact_Punch_Launcher**, HAP punch, no pan switch; victim: nothing | no take | to compare when a take has it |
| Combo_Air_1 / 2 / 3 | Whoosh_Punch_Heavy -3 / Whoosh_Kick_Heavy -5 / Whoosh_Punch_Heavy -5; HERO_NV_ATTACK_MASTER 0 / 0 / -2; impact: the punch set with the pan; victim pain +0 / +3 / none | no take | to compare |

**In game** [host]: 51 session csvs of 2026-10-13 with impacts (`audio_posts` against the frame of the impact's haptic): kick: Whoosh_Kick_Heavy -12 (27 of
44), HERO_NV_ATTACK_MASTER **-1** (27 of 39); punch: HERO_NV_ATTACK_LARGE_MASTER -11 (23 of 30), Whoosh_Punch_Light -8 (23 of 24); Whoosh_Kick_Light -5;
ENM_NV_DEATH_MASTER +0 (55 of 55). Against MSM2's -11 / +4 / -9 / -6 / -2: **the host's impact sounds come 1 to 3 frames later relative to the hero clip's
sounds than MSM2's, in every pairing**, and the kick's effort voice comes just before the impact where MSM2 has it after the pause. The sounds are posted
from the same clip events, so this is the impact's frame against the clip's time, not a sound table: either the host confirms the impact a frame or
more late, or these sessions' clip variants differ from the takes' [inferred; **not resolved**: it needs the same variant on both sides, which a take with
sam_solve's clip key and a session's clip name give]. Whoever owns the impact's timing should look at it; 17 to 50 ms is audible as a soft hit.

### 4. Fixed [run]

**The victim's reaction clip's SoundEvents are posted on the victim's object**, from the same source as MSM2: the bot graph's frame events.
- `BotGraph::advance` (enemy.cpp) hands the graph the advance's native events (`pose::Events` -> `Graph::SetFrameEvents`, as GraphSwingAnim does for the
  hero); `BotGraph::events()`.
- `HostEnemies::frame`, after a bot's advance: each SoundEvent (type 0x3609711f, bound by `msm2::audio::BindAuthoredSoundEvent`, action 0) is queued
  (`sendEnemyClipSound`, actor_events.h); `HeroAudio::frame` posts it on the ped's object (`enemyClipSound`), `idle()` drops the queue.
- No function ported, so no oracle. Hand mutants of the host code, both caught by hit_audio_host: the queueing switched off (2 checks fail: Combo_Ground_1's
  and Combo_Ground_3's pain voice "not posted on the victim's object"); the advance's events not delivered to the graph (the same 2).
- Both plugin sources compile with the Windows toolchain (build-mingw: enemy.cpp.obj, hero_audio.cpp.obj). enemy_host, melee_manager_host,
  impact_sound_host, hit_effects_host, just_frame_host pass with it.
- Ours / stand-ins: the event's locator (igLoc_head) is not placed, the object stands at the ped's root as for the impact's sounds; a clip event's
  UseNpcVersion is not hosted (no thug clip has it); the bot's other audio clip events (the body's impact through its Conduit:
  CHR_gbl_bodyimpact_objectmaterial) are not sent.
- **Not run in a game.** What the ped's bot plays at a one-hit kill decides what is heard: in the rig (the ped alive) it is the synced reaction with its
  pain voice, as MSM2's killed Hunters still voice it (5 of 5 kills).

**The rumble**: nothing to fix that this round can show. The path is on main (WwiseEngine::rumble: MSM2's Wwise Motion output through MSM2's own motion sink
to the pad, since 3e4a48563); the hit's HAP_ events are the victim's Conduit responses, the same set as MSM2's for a hit and a kill (hit_audio_host,
impact_sound_host), and the motors were measured equal in hit-effects.md 10.2. The takes of this round agree with that table: a kick 3 to 5 frames on one
motor, a kill both motors for 3 to 18 frames by the sound's variant. From claude-polish, main still lacks docs/re/rumble.md (hit-effects.md points at it)
and the sink's port and oracle; neither changes what the pad does.

### 5. The spec and the plan for the missing cases

`re/specs/enemyreact/hit_audio.spec` (12 hooks; merges with hit_effects.spec and testset/hero_audio.spec: msm2.merge_specs ran; **not loaded in the
game**): the seven hooks as recorded so far line for line, and ak_set_state, ak_set_rtpc, ak_register_obj (testset/hero_audio.spec's), `imp_sounds`
0xaf6ac0 (the manager's target, move, clip, flags) and `src_post` 0x2d37b10 (the SoundSource post: tells a clip's SoundEvent from code's). 0xaf6ac0 is
read from hit-effects.md, 0x2d37b10 decompiled (a function start, six arguments); their dumps are not tried.
Plan: `fight:12,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,xhold,x@0.3*4,finisher,wait:6,fight:8,xhold,x@0.3*4,finisher,wait:6` with
hit_audio.spec, hit_effects.spec, finisher_feel.spec, hit_pause.spec, health.spec and the fight's nav spec, --video.
Two reasons the launcher has not landed, neither proven: `xhold` holds X 0.5 s while the launcher's impact is about 0.62 s after the press (KnockUp_Attack
starts 13 frames after it, its impact event 23 frames in), so the hold ends before the hit and the hero never follows the enemy up (the air combo needs
a hold of a second or more: `tap(B["X"], 0.5)` in harness/fight.py, the harness owner's line); and the yard's enemies are mostly shield and heavy
Hunters (the takes' blocks: 292 of 617 impacts), which a launcher may not lift.

### 6. Not done

- The launcher's, the air combo's and a second finisher's reference: no take (section 5).
- The 1 to 3 frames between the host's impact and the hero clip's sounds (section 3): found, not resolved, not mine to fix in the sound code.
- Combo_Ground_2 in the rig (graph tags); the wall and railing combos, the takedowns and the finisher in hit_audio_host (the takedown's
  ENM_NV_DEATH_TAKEDOWN_MASTER and HAP_Melee_Takedown_Enemy_Slam_Ground on the victim's object should now come from the bot's clip: not checked).
- The victim's body impact (CHR_gbl_BodyImpact_ObjectMaterial_Soft +7 .. +10, a Conduit answer to a clip event of the victim) is not hosted.
- RTPCs at a hit (Hero_Combo_Depth): no take has the setter; the spec has it now.
- Nothing of this round ran in a game or was heard.

**Shared files touched**: gta/plugin/src/msm2host/enemy.cpp (two includes, one constant, 2 lines in BotGraph::advance, 6 lines after the bot's advance in
HostEnemies::frame), enemy.h (BotGraph::events and two members), actor_events.h (EnemyClipSound and its queue), hero_audio.cpp / .h (enemyClipSound, two
lines in frame() and idle()), tests/host/CMakeLists.txt (one target).
**Mistakes of mine on the way**: the first table of the test took the hero's impact from the graph's frame events and compared frames to 2: it failed on
HERO_NV_ATTACK_MASTER (+0 against +4), which is the pause and the frame's phase, and on Combo_Ground_3 and the ender, which is the variant; the check now
says so and allows 4 frames, which also means it would not catch a 3 frame slip. My first reading of jf_failed used the wrong enum order.
**Build**: the whole tree does not build here (tests/render's shader step runs an empty compiler path: `--target-env=vulkan1.3: command not found`); the
targets named above were built one by one.

## Lead review of round one (claude, 2026-10-13)

Cherry-picked on main 241874d9e in data/worktrees/claude-phase1; whole tree built.
- [run] hit_audio_host (27 checks), enemy_host, melee_manager_host, impact_sound_host, hit_effects_host, just_frame_host and six press /
  web host tests: 12 of 12 pass.
- Lead host mutant: the clip SoundEvent posted only for an action other than 0 (enemy.cpp): hit_audio_host fails. Restored, passes.
- Live (GTA, plaza, `--peds 1 --presses 1 --button X --tail 3`, combat.csv's audio_posts): the pain voice 072fe4b0 is new and shows 5 to
  9 frames after the impact's row in all five runs of the stack (aud-kill-20261013-055020, aud-live-055032 with `--survive`,
  aud-kill1..3-0554xx); it is in none of main's runs (main-kill-20261013-0552xx, y20-*, r3-final).
- **Found live, older than this round (main has it: main-kill-20261013-055244)**: about one kill in three (aud-kill-055020, aud-kill2,
  main-kill run 1) the impact's row is on the SAME frame as the hero's effort voice and carries the non-kill set
  (f6a08e48;bc1ed18c;ac887b1a, no death voice f96e4388, no 09a2c0fe / c8a744da), and the hero's 6b07027c;8f91b385 repeat on the three
  following rows; the ped still dies at about 0.9 s. The other runs have the hero's voice one row before the impact and the kill set
  (f96e4388;f6a08e48;09a2c0fe;c8a744da). Not explained yet: handed to round two.
- Takes for the launcher and air combo (lead, fight.py's new `xhold@S` and `launch@S*N`): dev/hitaudio-1 (launcher held 1.2 s: lands
  twice, frames 4449 and 5340, left motor about 1.1 for six frames; no Combo_Air: the step walked before its taps), dev/hitaudio-2 (no
  Combo_Air either: a step's own 1.2 s pause came before the taps), dev/hitaudio-3 (launch@S*5: the taps follow the hold at once).

## Knock-out sound and rumble, round two (2026-10-13)

**Asked**: (1) the kill voiced as a hit that does not kill one time in three, with the hero's effort voice four times; (2) what the hero plays after a landed
launcher in dev/hitaudio-1 .. 3, the launcher's, air hits' and second finisher's reference; (3) round one's open items. Done: 1 whole, 2 as far as the takes
go, 3 not started (context spent).

### 1. The wrong sounds at a kill: two causes [host, run]

The sessions (combat.csv: aud-kill2-20261013-055451 against aud-kill1-055438, both combo_ground_1_v32faf816): the hero's clip sounds and the impact fall
on one step in the wrong runs and on two consecutive steps in the right ones; the impact's time lies at a frame boundary, so the frame's phase decides.
- **The kill voiced as a hit**: `HostWam::impactSound` took IsDead from the world's snapshot of the ped. The ped's death on the host is the state's release
  of the move's start packets (`HostMeleeSynced` releaseHits -> World::hitPed -> doomed), which the snapshot shows from the next frame on. Released a frame
  before the impact: dead, the kill's set. Released on the impact's own frame: alive, the non-kill set. MSM2's IsDead is the target after the impact's own
  damage request (0xaf55e0 comes before ApplySounds). Fix (wam.cpp, 3 lines): IsDead is also set when the move's packet for this ped kills it, by the rule
  `DamageIncoming` already uses (`g_oneHit`, else health - amount <= kPedDeadHealth).
  Test: hit_effects_host, two new checks over the press rig (the ped alive in every snapshot): IsDead set under the one-hit rule, clear without the rule
  and with health to spare. **With main's wam.cpp the first fails** (run). Mutant (the health test dropped): the second fails.
- **The effort voice four times**: in the hero's hit pause `Ported::animAdvance` ran `frameStart(0)`, and a step of 0 selects the last step's clip events
  again; the gameplay handlers were guarded (`eventsPending_ = !held`) but the audio reads the graph's frame events every frame (host.cpp). Harmless when
  the last step before the pause had no SoundEvent (the right runs), four posts when it had. MSM2 posts a clip's SoundEvent once across a pause (the
  takes: one HERO_NV_ATTACK_LARGE_MASTER per Combo_Ground_3 whose voice falls on the impact's frame). Fix: `SwingAnim::frameHeld()` (ported.h; GraphSwingAnim
  holds as frameStart(0) and delivers no event), called by `Ported::animAdvance` when held (ported.cpp, 2 lines).
  Test: hit_audio_host: the cause shown offline (a plain step of 0 on the voice's frame delivers it again), four held frames deliver none, the step after
  does not bring it back. Mutant (frameHeld without the clear): "4 delivered", fails. **No offline rig runs `Ported`**, so the two lines in
  animAdvance are covered by the Windows-toolchain compile and the live line only: this part of the fix has no test that fails on main.
- The same step of 0 held the bots' graphs (round one's enemy clip sounds): `HostEnemies::frame` now posts a bot's SoundEvents only on a frame with a step.
  Not covered by a test (the rigs' bots are never held on a frame after a SoundEvent).

### 2. After a landed launcher [take]

dev/hitaudio-1 .. 3: 10 KnockUp_Attack impacts. 2 are blocked by a shield, 4 are **tanked** (AttackFailedEvent kTanked: the launcher's own impact sound and
punch haptic play, the enemy is not lifted), and 3 **lift the enemy** (the victim posts ENM_NV_PAIN_LAUNCH_MASTER 3 to 6 frames later: hitaudio-1 5340,
hitaudio-2 7096 and 8343); one has neither mark. In none of them does the hero go into an air combo:
- No Combo_Air_* class plays anywhere in the three takes, and the hero never enters an air melee state after a launcher.
- After the lift the hero stays in HeroStateMeleeSynced on KnockUp_Attack to the clip's end (hitaudio-1: 5329 .. 5414, then HeroStateAlertedIdle), with X
  held 49 frames past the impact (hitaudio-1) or 13 (hitaudio-2 7096): **holding X does not make him follow the enemy up**.
- What the video shows going up is the hero himself: HeroStateHitReact / HeroStateAirHitReact / HeroStateWallFlop from the enemies' hits (hitaudio-3
  5157 .. 5300: his root 1.7 m, then 2.8 m up; hitaudio-2 7159: 2.4 m). hitaudio-2's taps at 8406 .. 8427 start Air_To_Ground_Attack
  (HeroStateMeleeTweakSync) from such a flight, not an air combo.
- In hitaudio-3 (the taps at once) no launcher lifts anyone, so the one take with the right presses has no lifted enemy.
So the air combo needs the hero put in the air next to the lifted enemy by something the plans do not press (the jump after the launcher is the obvious
candidate [inferred, not seen]) and an enemy that can be lifted (3 of 10 here).

**The launcher's reference** (8 impacts with its sound; frames from the impact): hero: Play_Hero_Melee_Whoosh_Punch_Heavy -7 (-9 .. -4),
HERO_NV_ATTACK_LARGE_MASTER -6 (-7 .. -3), Play_Hero_Foley_Swoosh_Light -7 (2 of 8); at +0 on the victim: RTPC Hero_Combo_Depth = 1 (global, 8 of 8),
Enemy_Impact_Intensity = kImpact_Heavy, HAP_Hero_melee_impact_punch, CHR_SPIH_Melee_Impact_Punch_Launcher (Conduit; the fist pan switch on 2 of 8); the lifted
enemy: ENM_NV_PAIN_LAUNCH_MASTER +3 .. +6 with Stop_ENM_NV_PAIN_SONIC_LOOP_MASTER, ENM_NV_PAIN_MEDIUM_MASTER +11; motors: one motor at 1.0 to 1.2 for 5 to 6
frames. Host (hit_audio_host, now checked): Whoosh_Punch_Heavy -9, HERO_NV_ATTACK_LARGE_MASTER -7, the same Conduit set without a pan switch.
**Difference, open**: the rig's ped posts no ENM_NV_PAIN_LAUNCH_MASTER after the launcher (which of the bot's clips carries it, and whether the bot plays
it, is not read).
**A second finisher**: none; no finisher starts in the three takes (the hero is being hit at both finisher steps).

### 3. Not done

- Round one's open items, untouched: the 1 to 3 frames between the hero clip's sounds and the impact (item 1 shows the impact's time sits on a frame
  boundary against the effort voice, which is where to start); the ender's extra pain voice; the victim's body-impact sound; the RTPCs (seen so far:
  Hero_Combo_Depth = 1 at each launcher impact, global; the host sets it from the move's def on the component's first sound: values not compared).
- The air combo's and a second finisher's reference: no take.
- Nothing of this round ran in a game.

**Shared files touched**: wam.cpp (impactSound, 3 lines), ported.cpp (animAdvance, 2 lines), ported.h (SwingAnim::frameHeld), swing_anim_graph.h
(its override), enemy.cpp (the step's name and one condition in round one's loop), tests/host/hit_effects_host.cpp (one function, two checks).

## Lead review of round two (claude, 2026-10-13)

Cherry-picked on main c649be879 in data/worktrees/claude-phase1 with claude-hitfx round twelve; whole tree built.
- [run] hit_audio_host (35 checks), hit_effects_host, just_frame_host, impact_sound_host, enemy_host, melee_manager_host,
  finisher_press_host, takedown_press_host and the neighbours: 15 of 15 exact names pass.
- Lead host mutant: `HostWam::impactSound`'s IsDead from the world's snapshot alone (the move's own packet not asked): hit_effects_host
  fails. Restored, passes.
- Live (GTA, plaza): `--peds 1 --presses 1 --button X --tail 2` sixteen times (a2-kill1 .. a2-kill16-20261013-06*): every run has the
  hero's `6b07027c;8f91b385` on one row, the kill set `f96e4388;f6a08e48;09a2c0fe;c8a744da` on the next and the pain voice 072fe4b0 five to
  ten rows later; the effort voice is never repeated; no fatal line. Before the fix 3 of 8 runs had the non-kill set (two of them on
  the stack with round one, one on main). The same-row form the worker predicted (`6b07027c;8f91b385;f96e4388;...`) did not occur in
  the sixteen, so that case itself was not seen live after the fix: sixteen right runs at an earlier rate of about one wrong in three.
- Open from the report: the launcher's missing pain voice on a lifted ped (handed to claude-yankport round twenty-two with the lifted
  bot's reaction), the 1 to 3 frame offset, the ender's extra pain voice, the body-impact sound, RTPC values.
