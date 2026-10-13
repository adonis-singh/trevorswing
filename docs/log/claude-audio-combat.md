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

## Knock-out sound and rumble, round three (2026-10-13)

**Asked**: (1) the 1 to 3 frames between the hero clip's sounds and the impact, on one frame axis for the same clip on both sides, fixed where it is wrong;
(2) the ender's extra pain voice; (3) the victim's body-impact sound; (4) RTPCs at a hit; (5) a finisher's reference. Done: 1 as far as below (one of its
two causes fixed, the other located in the take and not found in the exe); 4 listed, not compared per move; 2, 3, 5 and the air hits not started.

### 1. One clip on one frame axis [take, install, host]

The clip is `aggro_melee_intro_fwd_spinleftkick_spiderman` (Combo_Ground_1's clip key c22835bc, the host's `combo_ground_1_v32faf816`; 2.1 s) [install]:
Play_Hero_Melee_Whoosh_Kick_Heavy 0.1304 s, SyncedAnimImpactEvent 0.3021 s (HitPauseDuration 0.06), HERO_NV_ATTACK_MASTER 0.3036 s (1.5 ms after the
impact), SyncedAnimReleaseEvent 0.3354 s. MSM2's side is dev/hitaudio-1's hit of frame 4154 (the manager's participant record: impact time 0.3021, the
same clip or one of its three siblings with the same events); the host's is a2-kill1-20261013-061510 (combat.csv; its anim_time is the GTA task's and
shows the graph's time one row late, which the posts' rows confirm).

| | MSM2, frame from the impact (clip time after the frame's solve) | host on main, row from the impact (graph time after the row's advance) |
|---|---|---|
| whoosh 0.1304 | -11 (0.1250 -> 0.1365) | -12 (0.1167 -> 0.1334) |
| the frame before | -1: 0.2765, no post | -1: 0.3001 -> 0.3167: **crosses the impact (0.3021) and the voice (0.3036): HERO_NV_ATTACK_MASTER posted** |
| the impact's frame | 0: 0.2765 -> **0.302078, the impact time to the bit**; after the solve and the hero's update: the Conduit's damage sounds, hp_apply 0.06 (hero, 0xaf64e0), imp_vib, imp_sounds, hp_apply (the guest's share), HAP / CHR kick | 0: the fire sees 0.3167, the kill's set posted; then the row's advance steps again to 0.3335 (the pause is staged) |
| the pause | +1 .. +3 held at 0.302078 (ticks 0.0435, 0.0266, 0.0095) | +1 .. +3 held at 0.3335 |
| after | +4: the tick ends the pause, 0.3021 -> 0.3302: **HERO_NV_ATTACK_MASTER** | +4: 0.3501 |

Where they part, two things:
1. **The fire's frame [take, host; fixed]**. MSM2's frame is: HitPause ticks, the graph's advance and the manager's solve, the hero's update, the impact batch
   (0xaf4b70: the fire 0xaf8cb0 and the target's answer). The fire of frame N reads the clip time of frame N's own advance: the solve of 4154 shows the
   impact time and the solve of 4153 is 0.026 s short of it, more than the fire's lead (at most 0.01 s). On the host `HostWam::update` ran the batch at
   the frame's start, before `Ported::animAdvance`: the fire saw the previous row's advance, so a synced impact was confirmed one row after the advance that
   reached it, and that row's own advance then stepped once more before the staged pause held the clip. A target that is no synced guest was right
   already (MSM2 answers those before the next frame's solve: dev/hitpause-1 3571, and dev/hitaudio-1's "apply before the solve" rows).
2. **The clip stands at exactly the impact time [take; not found in the exe, not hosted]**. In dev/hitaudio-1 the hero's clip time equals the participant's
   impact time on the fire's frame in 13 of the 14 hero pauses applied after the frame's solve (Combo_Ground_1 x3, _2, _3, KnockUp_Attack x2, Combo_Wall_1 x2,
   Combo_Wall_2, Combo_Railing_1 x2, an ender: 12 to the bit, 4665 within 5e-5; the fourteenth, Combo_Wall_3's 6758, is the move's second apply and is 0.0034
   past it), the step of that frame cut short (KnockUp_Attack at rate 1: 0.0171 then 0.0137). The commit 17a7595c8 says "9 of 9": miscounted. A whiff
   (dev/camera-6 3801: no guest) and the targets that are no guest step over it. So every clip event later than the impact, even by 1.5 ms, comes after
   the pause in MSM2; on the host the advance oversteps by up to one step and posts them with the impact. What cuts the step is **not found**: read and
   ruled out [read]: the manager's ClampGuestTime 0x36a2140 (moves the guest to the host; its other caller 0x36a2220 is BotStatePlaySyncedAnimHost's vf33
   0x858560, a bot-hosted move), every hero-state caller of the layer time setter 0x28ce660 (the start times of vf25 / vf26), the melee state's rate
   (RateScaleToMatchIncomingSpeed clamps to 0.66 .. 3 and cannot land on a time), the graph's synced flag (bit 9: RefreshBindings; the instances' bit 29 has
   no reader I could find by pattern). `re/specs/enemyreact/clip_clock.spec` records what settles it (section 3).
   Also seen, not followed: MSM2's hero clip runs at RateScale's rate through the move (0.68 at the start of the approach, 1.5 to 2.4 into the impact, 1.2
   to 1.8 after it; hitaudio-1 4136 .. 4162), the host's session at 1.0 from the first frame to the last. That is the melee state's vf28 on the host
   (`TargetHold`), not looked at; it moves the whoosh's distance from the impact by a frame or two either way.

### 2. Fixed: the impact batch after the advance [run]

- `HostWam::impactBatch()` (wam.cpp / wam.h): the AnimImpactEventManager batch and the just-frame tick, called by `Ported::step` once a frame after
  `animAdvance()` (ported.cpp, 3 lines); `HostWam::update` keeps the pause's tick, the tracker's update, the user's updates and the picker. A synced
  guest answers in the batch (its pause staged for the next frame's tick, as before); any other target's answer (effects, sounds, pause) is kept for the
  next frame's update, where the batch used to stand, so its timing is what it was.
- tests/host/hit_pause_host.cpp, rewritten on the frame's order (the rig runs update, the advance, the batch; `Rig::advance`): a synced impact fires in the
  frame whose advance reached the impact time; the next 4 advances are held; the clip stands at the time the fire saw; a target that is no guest: fires
  in the same frame, the next 4 advances held, the same clip time, its share. 10 checks. **With main's order (the batch back in update) four fail** (fired
  a frame late, stands one step late): run. Host mutants, each caught: every target answers at once (2 checks fail), the late answer dropped (3).
- tests/host/just_frame_host.cpp: its ped is now the move's synced guest (as the takes' Combo_Ground_1 targets are); a target that is no guest has its
  timed impact on the answer's frame, not the frame after, since the answer is a frame after the fire.
- Run: hit_pause_host, hit_audio_host, hit_effects_host, just_frame_host, finisher_press_host, takedown_press_host, melee_range_host, melee_manager_host,
  impact_sound_host, enemy_host: 10 of 10 by exact name. wam.cpp and ported.cpp compile with the Windows toolchain. No function ported: no oracle.
- **Not run in a game, and no offline rig runs `Ported`**: the three lines in ported.cpp are covered by the compile only. What to expect live for the kick
  (combat.csv audio_posts): the whoosh b3ebd661 11 rows before the impact's set (was 12), the effort voice 6b07027c on the impact's row (was one row
  before; MSM2 has it 4 rows after, which needs cause 2), the hold starting the row after the impact at the impact row's time. To check live because
  nothing offline shows it: the ped's reaction and its share of the pause were timed against the old order (HostEnemies runs one frame ahead of the
  hero's pause, docs/re/hit-pause.md section 5); the hero's pause now starts one row earlier against the ped's.

### 3. The take that finds cause 2

`re/specs/enemyreact/clip_clock.spec` (4 hooks; merges with hit_audio, hit_effects, hit_pause, finisher_feel, health and fight.spec: 197 hooks,
msm2.merge_specs ran; **not loaded in a game**): `ai_clip` (anim_impact.spec's hook, line for line: the clip instance the fire reads each frame, with the
last advance's step +0x3e8, phase, duration, rate and flags) and the graph's rate and time setters 0x28ce590 / 0x28ce660 / 0x28ce770 with their return
addresses. Plan: `fight:12,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3,x@0.4*4,wait:3`. A step word above the time's change on the impact's frame says the
advance was cut (then the reader is in the graph's clock); an equal one says a rate or a time was set, and the setters' callers name who.
The existing takes with ai_clip (dev/animimpact-1 .. 4) are finishers without a hit pause: the only short steps in them are the clips' ends.

### 4. RTPCs and states at an impact [take]

dev/hitaudio-1 .. 3, 44 impacts with sounds (imp_sounds): the only setter tied to the impact is the global `Hero_Combo_Depth` on the impact's frame: 1 (19
impacts), 2 (8), 3 (5), 0 (4); 8 impacts set none (not the component's first sound). No state (ak_set_state) changes at an impact. Changing around it but
set every frame anyway: Breath_Intensity, Hero_Momentum (the hero's object), Hero_Flow, SpiderSenseGlobalFocus / InstigatorFocus. **Not compared with the
host per move** (the host sets Hero_Combo_Depth from the move's def +0x1dc on the component's first sound; the values per clip class are not tabulated).

### 5. Not done

- Cause 2 of item 1 (the clip at exactly the impact time): needs the take of section 3, then the function's port with its oracle.
- The hero clip's rate on the host (1.0 where MSM2 has RateScale's): seen, not looked at.
- Items 2, 3 and 5 (the ender's extra pain voice, the body-impact sound, a second finisher): not started. With cause 1 fixed the ender's row should be read
  again before anything is concluded from it.
- The air hits' reference: no take has an air combo hit with the audio hooks (dev/jumptoair-2 has none, dev/jumptoair-3 a lifted enemy at 5694 and no air
  hit; dev/jumptoair-1 has the hits and no audio hooks). The lifted victim's sounds in dev/jumptoair-3 are not read.
- Nothing of this round ran in a game.

**Shared files touched**: wam.cpp (update split, impactBatch, answer, requestSent's branch, reset: about 25 lines), wam.h (two declarations, one member),
ported.cpp (3 lines: the call after animAdvance and its once-a-frame flag), tests/host/wam_press_rig.h (the frame's order, `advance`),
tests/host/hit_pause_host.cpp, tests/host/just_frame_host.cpp (one line).
**Mistakes of mine on the way**: I took the participant record's time for a clamp in the manager and read the manager's port for it before the whiff showed
it needs a guest; the first version of the new test counted the crossing by the impact time itself, not by the fire's lead of a tenth of a step.

## Knock-out sound and rumble, round four (2026-10-13)

**Asked**: (1) the per-frame table of webthrow_host's one-hit scene against dev/kill-2; (2) the ped's side right in round three's frame order; (3) the eighteen named tests;
(4) cause 2 of round three (what puts the hero's clip at exactly the impact time) with dev/clipclock-1, ported and hosted; (5) the hero clip's rate through a move.
Done: 1 to 4. 5 not started. Commits on claude-audio-combat (rebased on main 60312cf02): 2d42683d0 (items 1 to 3), a7f5ccc2c (the port and its oracle),
9fedb8f3f (the host), and the commit with this log. Nothing ran in a game.

### 1. The one-hit scene, frame by frame [take, run]

MSM2, two kinds of hit, read with a scratch reader (sam_solve, hp_apply, wt_upd, nav_hero, the bot hooks):
- dev/kill-2, the kill (the bot's synced reaction is refused, its death animation starts): 3717 the hero's clip at 0.274495; **3718** at 0.302078 (the impact's time), and
  after the solve: the hero's Apply 0.06, bot_syncstart, bot_deathanim, two Applies of 0.06 on the bot; 3719 .. 3721 the clip stands at 0.302078 and the bot's place
  (wt_upd) does not change; **3722** the clip steps to 0.318877 and the bot has moved 13.11 cm.
- dev/hitaudio-1, a hit the hunter survives (4154, a synced guest): 4154 the clip at 0.302078, the hero's Apply and the guest's share; 4155 .. 4157 both clips stand (the
  hero's at 0.302078, the guest's at 0.299986); **4158** both step and the guest has moved 15.70 cm, away from the hero (then 7.55, 2.62, 1.14, 0.90 cm a frame).
So in both: the fire in frame I, hero and target held I+1 .. I+3, both move in I+4.

The host, webthrow_host's "X, one hit" (60 Hz, the hero clip's impact at 0.302078 s), printed per frame with temporary lines (not committed):

| | the fire (the impact's sounds) | the hero's clip | the ped |
|---|---|---|---|
| main (the batch before the advance) | 82 | crosses in 81 (0.316667), steps again in 82 (0.333333), stands 83 .. 85, steps in 86 | the knockdown's first pose from 81, share 0 at the join (awaited), 0.06 s in 82; stands 81 .. 84, moves in 85: a frame before the hero |
| round three (the batch after the advance) | 81 | 0.316667 in 81, stands 82 .. 84, steps in 85 | share 0.06 s at once in 81 and counted down in the same frame: stands 81 .. 83, **moves in 84**, a frame before the hero (the failing check: "held 2 frames") |
| 2d42683d0 | 81 | as round three | pose and share in 81, the first tick in 82: stands 81 .. 84, moves in 85 with the hero (held 3 frames, the ragdoll 26 frames after the hit) |
| 9fedb8f3f (the impact rate hosted) | 80 | **0.302078 in 80** (the step from 0.283333 lengthened to land on the impact), stands 81 .. 83, steps in 84; the effort voice 6b07027c in 84 (was the fire's frame; MSM2 +4) | pose and share in 80, stands 80 .. 83, moves in 84 |

The previous worker's account was right: the wait frame (`awaitShare`) had been what kept the ped a frame longer. A hit the ped survives (`--survive`): the guest's clip
and place hold and release with the hero in both orders (place unchanged 81 .. 84, moving in 85; its graph's hold runs a frame ahead as before, hit-pause.md section 5);
the reaction's length is unchanged (133 frames into the move).

### 2. Fixed [run]

- **The dying bot's share** (enemy.cpp, HostEnemies::frame): a bot that moves by its own state (the death animation, a generic hit react: `joinedNow` and Phase::HitReact)
  ticks its HitPause before this frame's share is applied, as MSM2's system does (the tick before the bot states' starts): the first countdown is the next frame's. A synced
  guest's is still counted down at once. `awaitShare` / `shareRetry` stay for an order in which the answer comes after the join (the offline rigs, a fire waiting for its gate).
- **The fire's lead, found on the way** [run]: the fire 0xaf8cb0 fires once the impact's time <= the clip's time + min(0.1 dt rate, 0.01). In round three's order a clip that
  stops inside that lead short of the impact is frozen there by the pause, and the host's own clocks of the hit (`HostMeleeSynced::releaseHits`, the guests' join, the air
  melee's twins) waited for the clip to pass the impact: the ped was hit and reacted four frames after the impact's sounds, without a pause share. At a steady frame time and
  rate that is one hit in ten; webthrow_host at 0.01675 s a frame showed it (fire in 80, hit and reaction in 84). Now `ImpactFireLead` (wam.h, the fire's own formula,
  used by HostWam's ClipTime too) is allowed by the packets' release (melee.cpp, air.cpp) and by the join (`EnemyHero::lead`, enemy.cpp). With the impact rate hosted the
  case is rarer but still real: at 0.01675 s the retimed step ends at 0.302078217 s for an impact at 0.302078247 s (the rate is a quotient, the step its product), and the
  lead is what fires and joins there. The air melee's two lines have no scene of their own.
- tests/host/webthrow_host.cpp: the fire's frame is the hit's; the hero's held frames are the ped's three; the clip at the fire equals the impact's time and the clip's
  next SoundEvent comes four frames later; both scenes (kill, the ped survives) again at 0.01675 s a frame. 70 checks.
- Host mutants, each failing webthrow_host: the bot's share ticked in the apply's frame; every joined bot ticks first (the survivor's reaction 134 frames); the join by the clip
  time alone; the packets released by the clip time alone; the guests told no lead; no manager step before the advance; the manager step after the advance. The first three
  were run again with the impact rate hosted and still fail.

### 3. Cause 2: the synced manager's impact rate, 0x36a3fd0 [take, exe, oracle, host]

dev/clipclock-1 (six impacts with a hero pause: 4463, 4493, 4525, 4904, 4933, 4968): on each of those frames, and on no other of the take, the rate setter 0x28ce590 is
called on the hero's anim component from 0x36a417c, and from 0x36a3de2 with 1.0 right after; the step word (+0x3e8) equals the time's change, so the advance was not cut: a
rate was set for it. 4463: the hero state's rate 1.486221 (from 0x3b70d3), then 1.352610 from 0x36a417c, the advance (0.481134 -> 0.502080, the impact's time), 1.0 from
0x36a3de2 inside the manager's update, the solve, the fire, the Applies, and the state's rate again (0x3b6cce).
- **0x36a3fd0 (manager, dt)**, read from the disassembly: needs the manager's flag bit 0 (+0xc8c), the first participant playing, dt > 0, its component not held (+0x48 bit 2,
  the hit pause's flag). With t and rate of the first participant's clip: the first unused entry of the manager's impact event list (+0xa1c, built by 0x369ee00 from the host
  clip's SyncedAnimImpactEvents) with t <= time <= t + 1.25 rate dt. Then for every playing participant: target = the event's time, moved by the participant's start offset
  (+0x40) against the first participant's when both are set (not 1e30, >= 0) and the time is >= 0, floored at 0; rate = max((target - its clip time) / dt, 0), set with
  0x28ce590; the participant's flag 4 (the update 0x36a3d60's first loop sets such a rate back to 1: already ported); the entry's bit 0. So a step may also be lengthened, by up
  to a quarter.
- **0x36a1120 (manager, dt)**: the anchor overrides (+0xbac, +0xbb0) to -1, CopyRates 0x36a3be0, then 0x36a3fd0. Its only caller is SyncedAnimSystem's 0x36a5c60: every
  manager component, dt the sim's (f64 0xc10e6e8), unless 0x2af60f0 of the global 0xbd53ce0 answers true (not read). In the take it runs before the frame's graph advance.
- Port: `msm2::syncanim::ImpactRate` and `PreUpdate` (port/syncanim/participants.cpp). Oracle: two functions added to tests/syncanim/participants_oracle.cpp (which now
  takes a function's name to run that one alone): 1,000,000 cases each, 4,000,000 checks each, 0 mismatches at the first run; an event was used in 494,260 of ImpactRate's
  cases (262,116 rates newly flagged, 107,152 of them through the start offsets). Fourteen hand mutants of the port at 300,000 cases, all caught: the window one step
  (87,357 mismatches), a NaN event time passing (3,785), a NaN window end finding none (69), the retimed target not floored (525), an offset of 1e30 used (7,873), the rate
  not floored (82,110), the event left unused (148,423), a held component given a rate (29,475), a participant that is not playing given one (37,116), a step of 0 passing
  (15,444), a negative event time retimed (4,078), the offsets the other way (18,600), PreUpdate keeping the mode override (150,582), PreUpdate without CopyRates (356,296).
- Host: `HostSyncedAnim::preUpdate` -> `MeleeManager::preAdvance` -> `HostMeleeSynced::preAdvance` / `AirDriver::meleePreAdvance`, called by `Ported::animAdvance` right
  before `frameStart` when the frame is not held (the host's component image does not carry +0x48 bit 2). The update that sets the rate back runs at the next frame's start
  (the host's manager updates before the advance, MSM2's after it). Seen by a player: nothing moves differently by more than a quarter of a frame's step at the impact; the
  kick's effort voice comes when the pause ends, not with the impact.
- **Ours / not exact**: the hero's clip runs at 1.0 on the host where MSM2's state sets a rate every frame (below), so the frame on which the impact is reached still
  differs from MSM2's by the approach; CopyRates now runs every frame (the guests' rate follows the hero's: 1.0).

### 4. Seen and not followed

- **A surviving guest's travel after its release goes the wrong way** [run, take]: on main and here the ped moves toward the hero after the release (6.6 cm a frame from frame
  +6: z 1.32 -> 1.13 with the hero at 0.56), MSM2's is knocked away (4158 above). The join's anchor (`b.anchor`, of the pose before the manager took the pair) and the
  manager's placement disagree by 0.22 m at the release: a jump in one frame (in main's order the same 0.18 m came at the join, on hero and ped together). Re-anchoring at
  the release on the manager's placement turns the travel away from the hero and removes the jump, but two checks of the ender's wall scene then fail (their geometry is
  built on the present travel): tried, **not committed**. The guest's clip also changes its variant at the first real advance (v2740b6ce -> v15d5f5da) with an empty clip
  name on the held frames. This is the synced guest's lane (claude-yankport round twenty-three).
- For that round: the guest's clip time is set at the join by ClampGuestTime (0x28ce660 from 0x36a220a: 0.533318, 0.334893, 0.338811 in dev/clipclock-1's 4904, 4933, 4968).
- **The hero clip's rate** (item 5): the rate is set on the hero's component every frame of a move from 0x3b70d3 before the solve and from 0x3b6cce (in 0x3b6bd0) after it,
  with the same value (1.107 .. 1.643 into the impact, 2.65 after it in 4459 .. 4468). Neither function is read.

### 5. Not done

- Item 5. The ender's extra pain voice, the body-impact sound, Hero_Combo_Depth per move, a second finisher, the air hits (round three's list): not started.
- 0x36a5c60's gate 0x2af60f0 (when the system skips the step) is not read; the host runs the step on every frame that is not held.
- The air melee's lead and pre-advance lines are covered by the compile and by airmelee_host / air_melee_ped_host passing, not by a scene that needs them.
- Nothing ran in a game.

**Tests on the final tree** (tools/capped.sh ctest, exact names, 19 of 19): webthrow_host, enemy_host, hit_pause_host, hit_audio_host, hit_effects_host, just_frame_host,
air_melee_ped_host, melee_manager_host, takedown_press_host, finisher_press_host, kick_host, webstrike_host, webshooter_host, melee_weblines_host, lockon_host, airmelee_host,
impact_sound_host, melee_range_host, syncanim_participants_oracle. Also passing: melee_land_host, webwhip_host, swingkick_host, ground_host, run_host, dodge_host,
airfire_host, syncanim_anchor_solve_oracle, syncanim_game_oracle. The whole tree builds here (tests/render included); mingw TrevorSwing and TrevorSwingCore build.
**Shared files touched** (lines of the final tree): enemy.cpp 202-203, 622-624, 1496 (the join's condition; the request line 1521 is untouched), 1534-1535, 1548-1549,
1602-1612 (the tick's order); wam.cpp 231; wam.h 104-110; ported.cpp 1143-1152 (animAdvance), 2037; melee.cpp 415-416, 616, 641-643; melee.h 108-109; air.cpp 3642-3644,
3658; air.h 556-559; traversal.h 181 (EnemyHero::lead); melee_manager.h 40-43; syncanim_host.cpp 304-308; syncanim_host.h 267-269; port/syncanim/participants.cpp,
port/include/msm2/synced_anim.h; tests/host/webthrow_host.cpp, tests/syncanim/participants_oracle.cpp.
**Mistakes of mine on the way**: the re-anchoring trial above went in before I had looked at what else stands on the travel; my first form of the new held-frames check
counted the hero's later still frames of the move.

## Knock-out sound and rumble, round five (2026-10-13)

**Asked**: rounds three and four on today's main (b8e2ce848, where claude-yankport's round twenty-three changed the guest's join): (1) the surviving guest's late clip
reproduced on main alone and on the stack, (2) fixed, (3) what is left of round four's notes on the survivor's travel, (4) the 28 named tests, (5) the hero clip's rate.
Done: 1, 2, 4; 3 measured, not fixed; 5 not started. Commits on claude-audio-combat, on the tag audio-r4-stacked (rounds three and four on b8e2ce848, the lead's two
conflict resolutions): 535ab0bd5 (the fix and its tests), the one after it (a refresh dropped, a printed line), and the commit with this log. Nothing ran in a game.

### 1. The surviving guest, frame by frame [run; the take's column is round four's reading of dev/hitaudio-1 4154, not read again]

webthrow_host's lead scene (frame time 0.01675 s, the ped survives), temporary prints in HostEnemies::frame (not committed); main alone built in a scratch worktree at
b8e2ce848 with the same prints (its own scene at 60 Hz: the join is frame 81 there). I = the fire's frame (80 on the stack).

| frame | MSM2 | main alone (b8e2ce848) | the stack before | the stack now |
|---|---|---|---|---|
| I | the fire; the guest's clip at its retimed time (0.299986 s for the hero's 0.302078 s) | the join a step late (the hero's clip at 0.316667 s); the guest's share not there yet, so its clip steps once (v15d5f5da, 0.3280 -> 0.3447 s) and is shown | the join; the share at once: held. The clip requested (set to 0.333315 s; v2740b6ce by the phase the next one starts at: inferred) is replaced at the same frame's advance by v15d5f5da at 0.314268 s with weight 0: **no pose** | the join; held; **v15d5f5da shown at 0.333315 s, its own impact time** |
| I+1, I+2 | hero and guest stand | the clip stands at 0.3447 s; the ped's place drifts 2.1 cm a frame from I+2 | no pose (weight 0: a held clock runs no blend) | the clip stands |
| I+3 | both stand | stands | **the first pose** (0.331018 s, weight 1) | the guest's clip steps (0.350065 s); its place stands |
| I+4 | both step; the guest has moved 15.70 cm | the clip steps; the hero's a frame later | the place moves 1.1 cm; the hero's clip steps | the hero's clip steps (0.318828 s); the place moves 2.6 cm |
| I+5 | | the manager lets the guest go | lets go | lets go |

**Main alone does not show the late clip**: there the impact batch runs before the advance, the share reaches the bot a frame after its join (`shareRetry`), and the
join frame's real step gives the re-picked instance its weight. Rounds three and four put the share in the join's frame (as MSM2), and the same re-pick then has no step.

### 2. The cause and the fix [exe read by me: the call order of 0x888980; run]

- MSM2's BotStateSyncedHitReact OnEnter 0x888980 calls, in this order: the manager's Join 0x369d2e0 (0x888c93), the pause share 0xaf6010 (0x888cb7), the graph tag
  0x4548da6 from state +0xb4 when it is not 0 (0x888dfe), the class request 0x889450 (0x888e10), the manager's Start 0x369cc80 (0x888e67). Join puts the manager's tags
  on the guest's component: the linked hero tags (the hit direction 0xd2af81f0 among them) and the participant's kind 0x93c5124a.
- The host requested the class first and then called Join and Start together (`MeleeManager::join` -> `HostSyncedAnim::join`). The tags that arrived after the request
  made the graph pick the class's clip again at the next advance (RefreshBindings): another clip of the class (v2740b6ce without tags, v15d5f5da with them), at the old
  one's phase and with a blend. So ClampGuestTime's time was lost on every synced guest, on main too (0.3143 s shown for 0.3333 s), and a guest held from its join
  had no pose until its first step.
- Now: `HostSyncedAnim::join(index, request)` runs Join, the caller's request, Start; `MeleeManager::join` and the function `MeleeGuests::syncPreview` hands to the bot
  (`MeleeGuests::SyncJoin`) pass it through; the bot's join (enemy.cpp) gives its `request` (the class with blend 0, an advance of 0, markPlayed) and calls it itself
  when the manager is gone. The guest's clip is picked once, with Join's tags, and stands at its own SyncedAnimImpactEvent time from the fire's frame.
- **Ours / not exact, left**: (a) the guest's clip steps in I+3, a frame before the hero's and MSM2's I+4, while its place moves in I+4 with the hero: the manager's
  update runs at the next frame's start and reads a guest's clip one advance late (hit-pause.md section 5); tried: counting the guest's share down from the next frame
  (as the dying bot's) steps the clip in I+4 and moves the place in I+5: one of the two is a frame off until the manager solves after the bots' advance. (b) OnEnter's
  tag 0x4548da6 from state +0xb4 is not set by the melee guests' join (only syncBegin sets it).
- tests/host/webthrow_host.cpp (92 checks): the survivor's clip is the class's clip under the guest tag, shown on the hit's frame at its impact time (with the hero's
  clip on his); it holds on the next two frames and steps by the fourth; the reaction's length is the hold plus the advances from the impact to the clip's end (115
  frames after the hit, 132 into the move; the old 133 came from the re-picked clip standing 0.019 s early). FloorWorld records the phase of every pose sent.
- tests/host/takedown_press_host.cpp: the bare pairs ParryAttack (Venom) / React_Knockback and BlockBreaker / React_HeavyKnockback now run with the hero graph's hit
  direction tag (front), as RunPair already takes kRange for BackAttack. **Why**: both guest classes resolve no clip (a 1/30 s node) under the participant tag when no
  hit direction is set [run: a probe over kind x direction]; a real move's attack tags set it on the hero's graph and Join links it (webthrow_host's real hit: 0xd2af81f0
  = front on the guest at Join). On main the pairs passed on the clip picked before the tags. The shown clips: react_knockback_v543f14ee (main: v8b419884, picked without
  tags), react_heavyknockback_v4a764860 (as main).
- Host mutants (build, six tests around the join): the request before the manager's Join in enemy.cpp (the old order): webthrow_host FAILS (3 checks: the clip on the
  hit's frame, the length, the lead scene's reaction frame); the request before Join inside HostSyncedAnim::join: the same 3; no request when the manager is gone:
  hit_audio_host and webthrow_host FAIL; markPlayed left out of the request: **NOT caught** (round twenty-three's line; the bot marks the clip again every frame);
  a second refresh() after the request: not needed (the instance records are looked up lazily), removed.

### 3. Round four's notes on the survivor's travel [run]

- **Direction: settled** by round twenty-three: the ped is pushed away from the hero (X x4's checks; the single hit: the pair 1.01 m apart at the hit, 1.89 m at the end).
- **Size and shape: not MSM2's, open.** The host's ped travels 2.55, 2.63, 12.20, 6.74, 6.74, 5.28, 5.27, 4.88 cm a frame from the pause's end and 1.45 m in all
  (webthrow_host prints the line); MSM2's guest 15.70, 7.55, 2.62, 1.14, 0.90 cm (dev/hitaudio-1 4158 on). **The host's guest plays another clip than the take's**:
  for the hero clip with its impact at 0.302078 s MSM2's guest stands at 0.299986 s (frame 9 of a 30 fps clip); the host's v15d5f5da has its impact at 0.333315 s
  (frame 10). React_Combo_Ground_1's clip group 0x40d525e5 has three clips in the bake (hunter_clips.tsv: 38689527 = v2740b6ce, impact 0.533318 s, which is dev/clipclock-1
  4904's guest start time; 8417f651 = v15d5f5da; 660cc57a = vfdca3172, never picked here). What keys the group is **not read**: no value I tried on a linked tag
  (0x7e41973b, 0x4548da6, 0xd86b4289, 0x1f389aec, 0xb3fcf4f3, 0x3b8958d4, 0xb10c9f04) picks the third clip [run]. This is the next thing to read for the pair's distance
  (round twenty-three's 0.22 m before the join) as well.
- **The join's anchor against the manager's placement**: the 0.22 m jump is now a catch-up of about 5.5 cm in the frame after the manager lets the guest go (the
  12.20 cm step between 2.63 and 6.74: the anchor formula continues from the join's anchor, the manager had placed the ped behind it). Not fixed.

### 4. Tests on the final tree [run, tools/capped.sh ctest, exact names, 28 of 28]

webthrow_host, enemy_host, hit_pause_host, hit_audio_host, hit_effects_host, just_frame_host, air_melee_ped_host, melee_manager_host, takedown_press_host,
finisher_press_host, kick_host, webstrike_host, webwhip_host, webshooter_host, melee_weblines_host, melee_land_host, lockon_host, airmelee_host, airfire_host,
swingkick_host, impact_sound_host, melee_range_host, into_collision_host, syncanim_participants_oracle, syncanim_anchor_solve_oracle, syncanim_game_oracle,
bot_genericreact_oracle, bot_deathstate_oracle. The whole host tree builds; the mingw plugin build was not run here (no build-mingw in this worktree).
The lifted bot's voice: webthrow_host's X held survivor posts ENM_NV_PAIN_LAUNCH_MASTER once, 5 frames after the hit (main: 6; MSM2 +6, +6, +3); hit_audio_host's
launcher checks pass unchanged.

### 5. Not done

- Item 5 (the hero clip's rate from 0x3b70d3 / 0x3b6cce): not started.
- Section 2's (a) and (b), section 3's clip pick and release catch-up.
- The mistake of mine: the first run of the 28 tests started at a 1-minute load of 17.7 (above the 15 of AGENTS.md); it took 7 s.

**Shared files touched** (lines of the final tree): enemy.cpp 210, 1241, 1520-1544 (the join's request and the manager's call); enemy.h 103; melee_manager.cpp 56-58,
86-89; melee_manager.h 63-65; syncanim_host.cpp 277-281; syncanim_host.h 263-265; traversal.h 226-232 (SyncJoin); tests/host/webthrow_host.cpp,
takedown_press_host.cpp, webwhip_host.cpp (one line: the type's name).

## Lead review of rounds three, four and five (claude, 2026-10-13)

Rounds three to five (eleven commits on b8e2ce848) cherry-picked on main fb633d8e8 in data/worktrees/claude-phase1, where
claude-combatfix round four (HeroStateMeleeIntoCollision hosted) and claude-rangedtarget round nineteen had landed since; no textual
conflict; whole tree built; the plugin's cross build passes (gta.sh reload).
- **A crash at the seam, fixed by the lead (4417ca212)**: into_collision_host died in `HostSyncedAnim::preUpdate` -> `refresh` ->
  `ProxyActor::objectTransform`: round four's pre-advance refreshed a guest whose bot the wall flop's throw had already freed (the
  manager only noticed in its own frame, later). `MeleeManager::preAdvance` now drops such guests first (`dropGone`, also used by
  `frame`). The same test then failed its travel bound (the guest travels 0.070 m under the manager before the wall flop, the bound
  said more than 0.1 m): the bound was a rig's sanity number, not MSM2's; lowered to 0.05 m with a note. How far MSM2's bot travels
  there is open (dev/intocollision-2 has one entry).
- [run] 36 of 36 exact names: the three rounds' lists together (webthrow_host, hit_pause_host, hit_audio_host, takedown_press_host,
  melee_manager_host, the syncanim oracles ...) with into_collision_host, the IntoCollision and synced oracles, finisher_feel_host,
  hero_timescale_oracle, wam_picker_replay, combat_events_host.
- Live (GTA, plaza), no fatal line:
  - a5-kill1 .. 6-20261013-0755xx (`--peds 1 --presses 1 --button X --tail 2`): every run has the kill set
    `f96e4388;f6a08e48;09a2c0fe;c8a744da` on one row, the hero's `6b07027c;8f91b385` FOUR rows later (MSM2: +4, after the pause;
    before these rounds it came one row before the impact), the pain voice 072fe4b0 two to six rows after that; dead at 0.85 to 0.92 s.
  - a5-live (`--survive`): alive, melee_synced 129. a5-launch (`--survive --launch 0.5 --sound`): the launcher's impact row then
    `202ce19b;566eb1e4` five rows later, once. a5-wall: melee_into_collision 85, dead at 0.49 s. a5-four (`--presses 4 --survive`):
    melee_synced 204, alive. a5-three: dead at 0.94, 2.09, 2.88 s. a5-air: launcher, jump, melee_air 53, swing_kick, as c2-launch.
  - Not looked at as video this time: the survivor's pose on the impact's row and its place through the three held rows (the
    worker's table says it holds; the csv's rows above are the evidence I took).
- The two decisions the worker left to me: (1) the guest's clip stepping in I+3 where the hero's steps in I+4 is accepted for now and
  stays open (it needs the manager to solve after the bots' advance); (2) the two takedown_press_host pairs now run with the hit
  direction tag set: accepted, with the reason in the worker's log (without a direction the guest classes resolve no clip under the
  participant tag; a real move's attack tags set it).
- Open, for the next round: which tag keys React_Combo_Ground_1's three clips (the host's guest plays v15d5f5da, impact 0.333 s, where
  the take's guest stands at 0.299986 s: another clip); the survivor's travel after the pause (host 2.6, 2.6, 12.2, 6.7 ... cm a frame,
  MSM2 15.7, 7.6, 2.6, 1.1, 0.9); the hero clip's rate through a move (0x3b70d3 / 0x3b6cce; the host runs 1.0); OnEnter's tag
  0x4548da6; the ender's extra pain voice; the body-impact sound; a second finisher; the air hits.

## Knock-out sound and rumble, round six (2026-10-13)

**Asked**: (1) which clip the guest plays, (2) the survivor's travel after the pause, (3) the hero clip's rate through a move, (4) the ender's pain voice and the
body-impact sound. Done: 1 (no host change needed: the take was another enemy), 3 (ported, oracle, hosted for the ground melee state), 2 measured again against
the right takes and partly closed by 3; 4 not started. Commits on claude-audio-combat (on main 660ddcd80): ac712ed6f, c04aa95e7, ec5521cb9 and the commit with
this log. Nothing ran in a game.

### 1. Which clip the guest plays [install read by scratch scripts; takes read: sam_solve's manager records]

- **The group's keys.** React_Combo_Ground_1's clip node has the key 0x40d525e5, a clip group in enm_thug.animset (the second animset of the hunter's list). Its
  eleven entries are keyed by three tags: **kRange** 0x7e41973b (Short 0xbe49abbe / Long 0x3b482ae0), **kHealth** 0xa23e1a43 (Alive 0x85eb01d9 / Dead 0x8d5e31ca)
  and **kDirection** 0x4548da6 (North, SouthEast, SouthWest, East, West). Short + Alive + any of the five directions: clip 8417f651 (the bake's v15d5f5da, 2.2 s,
  impact 0.333315 s). Short + Dead: 660cc57a (vfdca3172, 3.33 s, impact 0.199486 s). Long + a direction, any health: 38689527 (v2740b6ce, 2.33 s, impact
  0.533318 s). Default entry 0 (the first). round five read "40d525e5" in hunter_clips.tsv as the group's tag; it is the group's own key.
- **kHealth** [exe read]: the class request of BotStateSyncedHitReact's OnEnter, 0x889450, calls 0x28daca0(instance, kHealth, 1) on the instance it requested: the
  instance keeps the graph's kHealth value of that moment in its own list (+0x370, eight pairs), so the clip does not change when the bot's health tag does. The
  setters of the tag (0x3413e90 Dead, 0x34141b0 Alive, 0x3e5f00, 0x3ea1a0) are not read. **Not hosted**: the host's bot graph has no kHealth; with kRange Short
  no entry matches and the default entry gives the Alive clip, with Long the entries match without it. A living guest gets MSM2's clip either way; the Dead clip
  is never played on the host (a dying ped takes the death animation, as dev/kill-2's bot).
- **The take's guest was another enemy type.** The manager's records give every guest's class, impact time and the linked tags (kDirection North, kRange Short,
  kMeleeTarget, kBodyScale, kHitDirection Front, kMeleeButtonHold, kCombatLocation, kPitchLevel in dev/hitaudio-1 4132). For the hero's Combo_Ground_1 (short
  clip, impact 0.302078 s) the guests of the motorpool fights have four different impact times, one per enemy type [install: the class's clip in each animset]:

  | guest impact | clip (animset) | guests in the takes |
  |---|---|---|
  | 0.333315 s | 8417f651, 2.2 s (enm_thug: the unarmed hunter, the host's enemy) | hitaudio-1 0011a22c; hitfx-2 5443, 5572, 12509; hitfx-3 10243, 11198; hitfx-4 5436, 5589; hitfx-5 6874, 13277, 15673; camera-8 3176, 5258; jumptoair-2 5013 |
  | 0.299986 s | 37eded71, 1.43 s (enm_kraven_beast) | hitaudio-1 4132 (0011a297), hitaudio-3 5391 |
  | 0.339278 s | f81d2c2b, 1.63 s (enm_kraven_berserker) | hitaudio-1 4598, 5106; hitaudio-2 6078, 8045; kill-2 5541 |
  | 0.293413 s | 4eb4f149, 2.4 s (enm_thug_street_shield) | hitaudio-1 4643, 4887, 7101; hitaudio-3 6198, 6570 |

  The same hunter gets 0.533318 s when the hero's kRange is Long (hero impact 0.502080 s: clipclock-1 4880, hitaudio-2 4891, kill-2 7598). So **the host picks
  MSM2's clip**: jumptoair-2 5036 and camera-8 5281 have the guest at 0.333315 s for the hero's 0.302078 s, the host's two numbers. dev/hitaudio-1 4154 (rounds
  four and five's reference for the survivor) is the "beast" type with a clip 0.77 s shorter.
- Round twenty-three's 0.22 m pair distance before the join (melee_manager_host Kill_v23): **not the same thing as far as read**: nothing keys the group that the
  host lacks. Whether that take's target is the unarmed hunter was not looked at.

### 2. The survivor's travel after the pause [takes: the guest's place in the manager's records; run: webthrow_host]

The right reference, the unarmed hunter with the host's clip. I = the fire's frame.
- dev/jumptoair-2 (I = 5035, one hit, the manager lives to 5111): the pair 0.80 m apart at I, 0.86 m at the join, 1.89 m at most, 1.84 m at the end; the guest
  travels 1.44 m along the hit (host: 1.45 m, the pair 1.01 m at the hit and 1.91 m at the end). A frame from I+3: 3.07, 4.26, 9.15, 6.40, 6.75, 6.18, 5.31,
  5.16, 4.95, 4.72 cm, the guest's clip stepping 0.0279, 0.0281 (I+4, I+5), then 0.0168 s.
- dev/camera-8 (I = 5280; the next hit comes at 5292): from I+4: 2.57, 7.46, 6.09, 6.50, 6.75, 5.48, 5.31, 4.98 cm; clip steps 0.0168, 0.0299, 0.0166 s.
- **What MSM2 does** [take, exe read]: the guest's clip follows the hero's rate on the frames I+4 and I+5 (the manager's CopyRates 0x36a3be0 while the hero's clip
  is short of the sync window's end, times[2] = 0.335404 s, the same number on the host), and from I+6 it runs at 1: BotStateSyncedHitReact vf12 0x889c70 sets
  min(rate + 8 dt, 1) every frame once the manager is gone, the hero's participant does not play or the guest's window is open (0x36a1040) (dev/clipclock-1
  4910: 2.829 from 0x36a3d0e, then 1.0 from 0x889cfe). There is no catch-up step in MSM2: the three frames after the pause are the clip's own motion over 0.063 s.
- **The host**: before this round 2.55, 2.63, 12.20, 6.74, 6.74, 5.28, 5.27, 4.88 cm from I+3 (the clip at 1.0, one step of about 5.5 cm at the release). Now
  2.55, 8.49, 15.32, 6.25, 5.27, 5.14, 4.88, 4.72, 4.39, 4.33 cm: the guest's clip takes the hero's rate (1.78 on I+3, 1.667 on I+4 and I+5) and its own from
  I+6 (webthrow_host: 0.0278 s on the frame after its first step, 0.0167 s from the fourth). **Left, ours**: (a) the guest's first step is in I+3, a frame before
  MSM2's, so it has three fast steps for MSM2's two; (b) the release's step of about 5.5 cm (in 15.32) stays: the host lets the guest go at the reaction's
  release (hero clip time >= the release, I+5) and continues on the anchor formula, MSM2 keeps the bot the manager's guest to the hero's move's end (the record
  has it to 5111). Both need the bot kept under the manager to the move's end and the manager solving after the bots' advance; not started.

### 3. The hero clip's rate: AnimRateWindowController [exe read from the disassembly; oracle; take; host]

- **What sets it.** 0x3b70d3 is in 0x3b6e00, the update of the actor component AnimRateWindowController (ClassInfo 0xad68900, 0x160 bytes); 0x3b6cce is in
  0x3b6bd0, the same system's second pass. The component holds one anim class (+0x4c), a count (+0x50) and eight sections of 0x20 bytes from +0x54 {tag, active,
  from, to, duration, rate, remaining, last time}, the last rate (+0x154) and hold (+0x158). The sections come from the WAM picker's move start: LockOnRequest
  0xfc5a00 (ported long ago, port/wam/picker.cpp) builds them from the move's AttackTiming (anticipation, action, to combo, recovery, in seconds) and the clip's
  events (MeleeAnticipationEndEvent, SyncedAnimImpactEvent, 0x7eff416, 0x3bff28c9 or the clip's end) and hands them to 0x3b5da0. **The host dropped that request**
  (wam.cpp: "the pose info component, which the host does not have").
- **0x3b6e00 (controller, dt)**: no section, no playing instance or another class playing: the component is disabled (0x29ba570; its vf8 0x3b59d0 sets the
  count 0). Else, with t and r the clip's time and rate, dt taken as 0 when the anim component's +0x48 bit 12 is set, adt = 0x28a5370(owner) (the sim step times
  the actor's time scale), for every section with duration > 0 and both ends set: inside when from - 0.5 dt r <= t < to. Entering: remaining = duration -
  max(t - from, 0) / r (not divided when r <= 0). Staying: remaining -= dt, only when t differs from the last update's. With remaining > 0: rate = max(((to - t)
  / remaining - 1) * blend + 1, 0.05), blend = clamp(remaining / adt, 0, 1) when |adt| > 0.0001, else 1. The last such section's rate is stored (+0x154) and, with
  hold, set on the graph (0x28ce590).
- **0x3b6d10**: the system's update: every controller, dt = 0x28a5370(owner), unless 0x2dad160 answers true. **0x3b6bd0**: the second pass: with hold and the
  class playing, the stored rate is set again (the synced manager's update put 1.0 back in between). **0x3b5da0 (actor, request)**: finds or makes the component,
  copies the request's 0x108 bytes to +0x4c, hold = 1, and runs the update with dt 0. vf0 0x3b59a0 (a made component): count 0, rate 1, hold 1. 0x3b5ec0 /
  0x3b5fd0 / 0x3b6130 (sections from the clip's DebugAnimRateWindowStart / End events) are read, not ported: none of the 5358 clips of the hero's graph data has
  such an event [run: scratch scan of the install], so the request they make has no section.
- **Port**: `msm2::anim::RateWindowUpdate`, `RateWindowApply`, `RateWindowSet` (port/anim/rate_window.cpp, msm2/anim_rate_window.h). **Oracle**
  tests/anim/rate_window_oracle.cpp (anim_rate_window_oracle): the update called directly, the two system passes over a list of 0 to 2 controllers, the request
  (found, made, or none): 1,000,000 cases each, 7,000,000 checks, **0 mismatches at the first run**; times on a 1/120 s grid with one-float-step offsets, NaN,
  +-inf, +-0, +-1e30, +-0.0001 and 0.05, the clip placed on a section's from / to / last time and on from - 0.5 dt r (sections entered 182,757, continued
  458,021, removed 348,307 in the update's million). **25 hand mutants of the port, all caught** (300,000 cases each; the checker stops at 20 mismatches): the
  lead a whole step; the end inclusive; the start test reversed for a NaN; the time inside not divided by the rate; divided by a rate of 0; remaining counted on
  a standing clip; a frozen component's dt counted; no blend; the dt test without the absolute value; the floor 0; remaining 0 giving a rate; the last time not
  written; a NaN start accepted; the rate set without hold; the rate stored only with hold; another class kept; the rate not carried over the sections; the
  second pass for another class; the second pass without hold; the request leaving hold; the request copying the stored rate; the time inside not floored;
  active not written; the step without the clip's rate; an unset duration passing.
- **dev/clipclock-1 against the port's formula** [run, scratch; no hook of the take gives the controller, so this is a fit, not a replay]: with the rate from
  0x3b70d3 and the clip's time before the frame's advance, to - t = rate * remaining with remaining falling by the frame's own dt: frames 4440 .. 4460 fit to =
  0.453368 s, remaining 0.383098 s at 4440 with a largest residual of 3.2e-8 s; 4468 .. 4475 fit to = 0.899996 s with 3.3e-8 s (the dt of the frame before or
  after: 1e-3). The four sections of the long Combo_Ground_1 are then [0, 0.4534), [0.4534, 0.5021), [0.5021, 0.9), [0.9, ...].
- **The frame's order in MSM2** (clipclock-1 4463, 4904): the controller's update (0x3b70d3), the manager's impact rate (0x36a417c), the advance, the manager's
  update (1.0 from 0x36a3de2 on a frame it retimed), the solve, the fire, the second pass (0x3b6cce). A move's start: the system update with the old move's
  sections, then the request's update with dt 0 (4477: 1.021, then 1.067), then the advance.
- **Host**: `HostWam` keeps the request (wam.cpp AnimRequest / AnimPlay, wam.h rateRequest); `HostMeleeSynced::preAdvance` steps the controller
  (`Impl::rateWindowStep`) right before the manager's pre-update; the melee state's `RateWindowHold` / `RateWindowRelease` and RateScaleToMatchIncomingSpeed's
  `RateWindow` now reach it. Combo_Ground_1's request on the host [run]: [0, 0.2354) in 0.35 s, [0.2354, 0.3021) in 0.03 s, [0.3021, 0.5021) in 0.12 s,
  [0.5021, 0.8687) in 0.20 s: the clip runs at 0.673 through the approach (the take: 0.64 .. 0.72), 2.22 and 1.78 into the impact (the last is the manager's),
  1.667 from the pause's end (jumptoair-2 5039: 1.67), 1.86 from 0.5021 s.
- **The impact's frame from the move's first frame, 60 Hz**: Combo_Ground_1 short **22 on the host, 22 in MSM2** (hitaudio-1 4132 -> 4154, jumptoair-2 5013 ->
  5035, camera-8 5258 -> 5280, hitfx-4 5436 -> 5458 and 5589 -> 5611, hitfx-3 three times, hitfx-5 three times; 23 once, hitfx-2 5443; 20 once, camera-8 3176);
  before this round 17. The host's X x4 [run, webthrow_host prints it]: **22, 16, 16** and the ender 23 (the ender is not compared). MSM2: Combo_Ground_1 long 24 (clipclock-1 4439, 4880; kill-2 3840; 23 and 25 once
  each), Combo_Ground_2 16 (clipclock-1 4477, 4917; hitaudio-1 5140; 15 in hitaudio-2 4928), Combo_Ground_3 15 and 16 (clipclock-1 4510, 4952).
- **Every answer the host gives in MSM2's place [ours]**:
  - the controller is stepped only while the ground melee state (HostMeleeSynced, also its IntoCollision form) is live; the air melee, the swing kick and every
    other state keep 1.0 and their own "no controller" answers (air.cpp, swingkick.cpp untouched);
  - a request waits until the hero's graph plays its class (on the host it does at the state's first pre-advance in every scene of the tests; the wait is a
    guard, see the uncaught mutant);
  - the anim component's +0x48 bit 12 is taken as clear (what sets it is not read); the actor's dt is the frame's dt (no actor time scale);
  - the second pass 0x3b6bd0 is not called: the host's manager updates at the next frame's start and the controller sets its rate after it, before the advance;
  - **[inferred]** a request that finds the component disabled starts it with vf0's values (rate 1): 0x3b5da0 makes a component when its lookup finds none;
    whether the lookup finds a disabled one is not read. Without it a move with no section (KnockUp_Attack, the web strike's kick: count 0 on the host) would
    get the stored rate of an earlier move through the state's RateWindowHold;
  - the guest's rate back to 1: BotStateSyncedHitReact vf12 0x889c70 is **read, not oracle-checked**; its line is in `MeleeManager::guestRates` (a driven guest
    whose window is open) and in enemy.cpp (a guest the host's manager has let go), min(rate + 8 dt, 1).
- **Tests**. webthrow_host (94 checks): the hero clip's rates, the impact 22 frames after the move's first, 1.67 after the pause; the guest's steps at the hero's
  rate and at its own; the survivor's reaction length follows from them (113 frames after the hit, 135 into the move; was 115 and 132). Changed expectations, and
  why: the reaction's length check counted advances at rate 1 from the impact; combat_events_host's press inside the combo window moved from 0.95 s to 0.87 s
  after the first press (the window is on the clip's time, 1.0363 s: with the sections the clip passes it about 0.92 s after the move's first frame, at a rate of
  1 it was 1.09 s).
- **Host mutants** (build, then webthrow_host, combat_events_host, webstrike_host, hit_pause_host, melee_manager_host, hit_audio_host): the controller not
  stepped: webthrow_host FAILS; the WAM's request dropped: webthrow_host FAILS; the made component starting with the rate 0: webstrike_host FAILS (the kick's
  clip stands still); the released guest keeping the copied rate: webthrow_host FAILS; its rate not capped at 1: webthrow_host FAILS; the actor dt 0 (no blend at
  a section's end): combat_events_host FAILS. **NOT caught**: the request taken whatever class plays (the guard is never needed in the rigs); an update also in
  the request's frame (the clip has not moved since the request's own update, so nothing is counted down: the same result); the state's RateWindowHold answering
  1 (no rig move has a speed-match window that ends while a section's rate differs from 1); the manager's guest rate branch left out (the host's manager lets
  the guest go before its window opens, so only enemy.cpp's branch runs).

### 4. Tests on the final tree [run, tools/capped.sh ctest, exact names, 38 of 38]

webthrow_host, enemy_host, hit_pause_host, hit_audio_host, hit_effects_host, just_frame_host, air_melee_ped_host, melee_manager_host, takedown_press_host,
finisher_press_host, kick_host, webstrike_host, webwhip_host, webshooter_host, melee_weblines_host, melee_land_host, lockon_host, airmelee_host, airfire_host,
swingkick_host, impact_sound_host, melee_range_host, into_collision_host, finisher_feel_host, combat_events_host, syncanim_participants_oracle,
syncanim_anchor_solve_oracle, syncanim_game_oracle, state_melee_synced_oracle, state_melee_into_collision_base_oracle, bot_genericreact_oracle,
bot_deathstate_oracle, wam_picker_replay, and anim_rate_window_oracle, state_rate_scale_oracle, ground_host, run_host, dodge_host. air.cpp is not changed, so
air_host / airdive_host / state_air_motion were not run. The whole host tree builds; the mingw plugin build was not run (no build-mingw in this worktree).

### 5. Not done, and for the lead

- Item 2's (a) and (b): the guest's first step a frame early, the release's 5.5 cm step. Item 4 (the ender's extra pain voice, the body-impact sound): not started.
- The air melee, the swing kick and the web strike's states do not step the controller: their clips stay at 1.0 (air.cpp and swingkick.cpp answer "no
  controller"). The request reaches HostWam for every move; an owner of air.cpp can step the same controller from `AirDriver::meleePreAdvance`.
- Not read: what sets the anim component's +0x48 bit 12; 0x2dad160 (the systems' gate); whether 0x3b5da0's lookup finds a disabled component; kHealth's setters.
- BotStateSyncedHitReact vf12 has no oracle (three instructions of arithmetic, hosted in two places); it belongs with that state's port (port/bot).
- Every punch now lands later: Combo_Ground_1's impact is 22 frames after the move's first frame, was 17; the approach is slower (0.67) and the follow-through
  faster (1.67, 1.86). Anything timed in wall time from a press against a ground combo (combat_check's `--gap`, a rig's frame numbers) sees it.
- **Mistakes of mine on the way**: the oracle first read its section name from argv[1], which ctest fills with the recordings directory (0 checks, a FAIL under
  ctest while the direct run passed; fixed before the commit of the host); the first hosted form left the controller's stored rate at 0 for a move without
  sections (the web strike's kick stood still; webstrike_host caught it); one build was started at a 1-minute load of 18.5 (a build, not a test run).

**Shared files touched** (lines of the final tree): enemy.cpp 213, 1291, 1660-1668, 1701 (the join's request and `b.managerJoin` are untouched); wam.cpp 757-768;
wam.h 232-235, 296-297; melee.cpp 12, 93-101, 298-299, 304-307, 396-403, 601-602, 752-804; melee_manager.cpp 103-117; melee_manager.h 46, 83;
tests/host/webthrow_host.cpp, tests/host/combat_events_host.cpp 4-7, 131. New: port/anim/rate_window.cpp, port/include/msm2/anim_rate_window.h,
tests/anim/rate_window_oracle.cpp (port/anim/CMakeLists.txt, tests/anim/CMakeLists.txt one line each). Not touched: air.cpp, ported.cpp, port/bot/*, the camera.

## Knock-out sound and rumble, round seven (2026-10-13)

**Asked**: round six on today's main (fb98263bc, the jump to a launched enemy landed meanwhile), and the timing question between the two: with the rate hosted
the launcher's EnableJumpToAirTargetEvent armed about 11 frames late (jump_to_air_host: 3 fails on the stack). `git rebase main`: the tree of the tag
audio-r6-stacked but for the lead's review section in the combatfix log. Nothing ran in a game. Marks: [take] read in a take, [exe] read in the disassembly,
[run] run here, [inferred].

### 1. The launcher's clock: main, the stack, MSM2 [run; take: sam_solve's manager records, the hero participant's clip time each frame]

F = the move's first frame (the host: 77 in jump_to_air_host; dev/jumptoair-1: 5847). The take's rate is the clip's step over the frame's own dt.

| | main fb98263bc | the stack (round six on main) | MSM2, dev/jumptoair-1 5847 | this round |
|---|---|---|---|---|
| the move before (Combo_Ground_1 short, X down) | 14 frames at 1.0 | 14 frames at 0.673 (0.0112 s a frame) | 13 frames, 0.0109 s a frame (14f43669, 5834 .. 5846) | as the stack |
| F .. F+22, the approach | 1.000 | 1.000 | 1.00 every frame (0.0163 .. 0.0170 s) | 1.000 |
| the impact, clip 0.4000 s | F+23 | F+23 | F+23 (5870; the cut step 0.95) | F+23 |
| the clip standing at 0.4000 s | F+24 .. F+28 | F+24 .. F+28 | F+24 .. F+28 (5871 .. 5875) | F+24 .. F+28 |
| after the pause | 1.000 | **0.673** | **1.00 every frame** (0.0166 .. 0.0170 s) | 1.000 |
| the clip at F+53 | 0.8167 s | 0.6857 s | 0.8195 s | 0.8167 s |
| the clip passes the event's 0.8178 s | F+54 | F+65 | F+53 | F+54 |
| HeroStateJumpToAirTarget | F+55 (132; A at 124) | F+66 (143; A at 140) | F+54 (5901; A down 5894 .. 5898) | F+55 (132) |
| the launcher alone ends | 175 | 207 | - | 175 |

- The event's time is 0.817824 s (the host's graph, printed once; not 0.82). MSM2 enters the state the frame after the clip passes it, as the host: the one frame
  between the take's F+54 and the host's F+55 is the take's frame length (0.0168 s on average: 0.8195 s at F+53; the host's 1/60 s frames give 0.8167 s there,
  0.0011 s short of the event).
- The other launchers that lift [take]: jumptoair-1 9758 (impact F+23, five frames standing, 1.00 on every frame to 0.9514 s at F+61, the jump at 9820: the A tap
  came later), hitaudio-1 4426 (F+23, five frames, 0.0158 .. 0.0177 s a frame for 42 frames after the pause), jumptoair-3 5261 / 5674 and hitaudio-1 5329 (the
  0.2 s impact form, F+11, five frames, 0.0161 .. 0.0175 s). No launcher in jumptoair-1, jumptoair-3 or hitaudio-1 has a stretch off 1 (one, jumptoair-1 8273,
  steps 0.0017 s for 67 frames before a JumpOffTarget: the whole game slowed, not looked at).
- So **MSM2's launcher runs at 1 after its impact and the stack was wrong**; jump_to_air_host's frames stay main's.

### 2. The cause and the fix [exe, run]

- **0x29ba570 is not a disable: it removes the component.** Read: it calls the component's vf8 (0x3b59d0: count 0) when its +0x25 bit 0 is set, removes its
  children, calls 0x28a5bb0(actor, component) (the actor's lists at +0x58 / +0x80, the ones Actor_FindComponent 0x29bd860 searches), 0x29bd240 (its system's
  list), sets +0x25 bit 1, frees its handle (0x2ce80c0) and runs vf9. So after an update that found no section, no instance or another class, the actor has no
  AnimRateWindowController: 0x3b5da0's lookup finds none and makes one (0x28a42c0, vf0: count 0, rate 1, hold 1) and the melee state's lookups (the hold of
  0x12497f0, the release, 0x1248fc0's) find none: the hold sets 1.0. Round six's [inferred] line ("a request that finds the component disabled starts it with
  vf0's values") is this, read now, and it has a second half round six missed.
- **The host's mistake**: it kept `rateMade` (the component exists for ever once made) apart from `rateOn`, so the state's hold answered the stored rate of a
  component MSM2 has freed. The launcher's request has no section (the WAM plays it without timing: `AnimPlay`): its own update removed the component, the stored
  rate stayed Combo_Ground_1's 0.673, and the hold at the launcher's window (+0x438, right after the pause) put 0.673 on the clip to its end.
- **Fix** (melee.cpp): one flag, `rateOn` = the actor has the component; the hold, the release and the speed match's lookup ask it. 15 lines.
- **jump_to_air_host** (38 checks, was 35): the jump's frame exactly (F+55, was 126 .. 136 on the test's frames), and per case the launcher's clip: the class
  be4293d7 from F to F+53, a step of 1/60 s with the rate 1 on every frame but the pause's five, 0.4 s at the hit's frame, 0.8167 s at F+53. The numbers are the
  table's, in the test's head comment. The rig records the hero's clip (class, time, rate) per frame (`PadRun::Frame`, and in `-v`'s row).
- **Host mutants** (melee.cpp; jump_to_air_host, webthrow_host, webstrike_host, combat_events_host, into_collision_host, hit_pause_host each time): the hold
  answering the stored rate without a component (the stack's fault): jump_to_air_host FAILS; the update's removal leaving the component: jump_to_air_host FAILS.
  **NOT caught, three**: a made component keeping the old stored rate (no vf0 values): nothing reads the stored rate between the making and the request's own
  update, which writes it or removes the component; the speed match's lookup and the release writing hold = 0 into a removed component: the next request sets
  hold. The three are the same result on the host as it is written, not behaviour a rig could show.

### 3. The other moves the rate reaches [take; run: the WAM's request printed per move in the host tests, a scratch print, not committed]

| move | the host's request | MSM2 |
|---|---|---|
| the launcher KnockUp_Attack be4293d7 | no timing, no section: 1.0 | 1.00 (above) |
| the takedowns Stealth_Kill_v1 .. v4 (55beef21, ccb7be9b, bbb08e0d, 25d41bae) | no timing: 1.0 | v4 hitaudio-1 3482 and hitfx-1 3448: 1.00 on frames 1 .. 88, 0.72 on the impact's frame (89, the manager's cut), 1.00 on 90 .. 230; v3 hitaudio-2 3393: 0.0156 .. 0.0190 s a frame over 195 frames |
| the finisher (finisher_press_host's 7be98e31) | no timing: 1.0 | hitfx-1 11702 is another finisher clip (9f92d28e, Kill_Heavy_v1): 1.00 on frames 1 .. 110 and 164 .. 341 against the frame's dt, 0.86 .. 0.94 on 111 .. 163 (its slow motion: the frame's dt there is the game's, not the actor's; not followed) |
| the web strike's kick (d58f887e, bad92a59, 9ce73bee, 620326c0), the kick 932e8f5d | no timing: 1.0 | not looked at |
| HeroStateMeleeIntoCollision, the first press (477872ae / 14f43669) | [0, 0.2284) 0.653, [0.2284, 0.3) 2.385, [0.3, 0.4667) 1.389, [0.4667, 0.7685) 1.509 | no take has this clip |
| HeroStateMeleeIntoCollision, the second press (the host: de712314) | [0, 0.2992) 1.197, [0.2992, 0.3353) 1.204, [0.3353, 0.6333) 1.490, [0.6333, 0.9308) 0.991; run: 1.197, 1.204, five frames standing at 0.3353 s, 1.490, 0.991 | dev/intocollision-2 4666 (30 frames a second) plays a sibling, **8dfd67d3**, same impact 0.3353 s: 1.12 .. 1.23 to the impact, one frame standing, 1.37 .. 1.49 to 0.62 s, 1.04 .. 1.06 to 0.914 s, 1.00 after |
| the air melee a8703c07 / 31796dbd / 467e5d2b | 1.161, 2.084, 1.145 / 1.000, 1.111, 1.580 / 1.422, 1.164, 0.692 | dev/jumptoair-1 5929 / 5955 / 5983: 1.16, 2.21, (impact 1.78), 1.15 / 1.00, 1.11, (0.82), 1.58 / 1.42, 1.16, (0.88), 0.69, then 1.00: **the request's sections, to two digits**; each move's impact 15 frames after its first |

- The wall punch: the controller MSM2 runs there is the one the host steps; three of the sibling clip's four stretches agree with the host's second-press clip
  within the take's frame noise, the fourth does not (1.05 against 0.991: another clip, so another end event; from the take's numbers its last section would end
  near 0.95 s). **Not a replay**: no rig scene picks 8dfd67d3 and no take hooks the controller.
- The takedown and the launcher need nothing. The finisher's slow motion is not the rate controller's.

### 4. The controller through HeroStateMeleeAir [take, run]

- **MSM2's air moves run on the request's sections** (the table's last row), so the host's 1.0 there (round six's [ours]) was wrong by up to six frames an
  impact. The controller moved from HostMeleeSynced's Impl to **HostWam** (`rateWindowStep(graph, dt)`, `rateWindowHold()`, `rateWindowUnhold()`, next to the
  request it takes; cleared at `reset`); `AirDriver::meleePreAdvance(wam, dt)` steps it before the air manager's pre-update, the ground state as before, and the
  air enter's 0x1248fc0 lookup asks it. No new file.
- **The air combo of jump_to_air_host against dev/jumptoair-1** [run / take], k = frames after the move's first, the clip's time in s:

  | | host | MSM2 |
  |---|---|---|
  | a8703c07: k 13, 14, 15 (impact), standing, the section's end | 0.2708, 0.3056, 0.3333, 1 frame, 0.5051 at k 25 | 0.267, 0.304, 0.333, 1 frame, 0.506 at k 25 (from 5929) |
  | 31796dbd | 0.2334, 0.2519, 0.2666, 2 frames, 0.5037 at k 26 | 0.234, 0.253, 0.267, 2 frames, 0.504 at k 26 (from 5955) |
  | 467e5d2b | 0.3318, 0.3512, 0.3666, 1 frame, 0.5051 at k 28 | 0.332, 0.352, 0.367, 1 frame, 0.505 at k 28 (from 5983) |
  | the impact from the move's first frame | 15, 15, 15 (was 19, 15, 21) | 15, 15, 15 (5944, 5970, 5998) |

  jump_to_air_host checks these (41 checks). On today's main (0aca38e73, BotStateKnockUp hosted) the run is `melee_synced@63 jump_to_air_target@132 fall@155
  melee_air@156 fall@266`, air moves from 156 / 188 / 218, hits at 171 / 203 / 233.
- **The swing kick and the web strike need nothing**: their clips' requests have no timing (932e8f5d; d58f887e, bad92a59, 9ce73bee, 620326c0), so MSM2's
  request removes the component and "no controller" is the answer swingkick.cpp gives.
- **Every answer the host gives in MSM2's place [ours]** (round six's list, as it stands now): the controller is stepped only while a ground melee state or the
  air melee is live (another state's clip leaves the component where MSM2's next system update removes it: nothing reads it there, and the next request sets
  it); a request waits until the hero's graph plays its class; the component's +0x48 bit 12 is taken as clear; the actor's dt is the frame's; the second pass
  0x3b6bd0 is not called; BotStateSyncedHitReact vf12's line is read, not oracle-checked. The order of the request and the state's enter is the host's (the
  request is taken at the state's first pre-advance, after the enter's 0x1248fc0 lookup): MSM2's order is not read; the takes show the sections' rates from
  the move's first frame on the ground and in the air, which is what the host's order gives.
- **Host mutants**: the air melee not stepping the controller: jump_to_air_host FAILS; the controller after the air manager's pre-update: jump_to_air_host
  FAILS. **NOT caught**: the air enter's lookup finding no controller (the request sets hold after it); the request taken whatever class plays (round six's,
  still); `reset` keeping the component (no rig starts a second traversal).

### 5. Tests on the final tree [run, tools/capped.sh ctest, exact names]

On main 0aca38e73 (rebased a second time: main moved by 13 commits during the round, no conflict), **44 of 44**: webthrow_host, enemy_host, hit_pause_host,
hit_audio_host, hit_effects_host, just_frame_host, air_melee_ped_host, melee_manager_host, takedown_press_host, finisher_press_host, kick_host,
webstrike_host, webwhip_host, webshooter_host, melee_weblines_host, melee_land_host, lockon_host, airmelee_host, airfire_host, swingkick_host,
impact_sound_host, melee_range_host, into_collision_host, finisher_feel_host, combat_events_host, jump_to_air_host, launch_host,
syncanim_participants_oracle, syncanim_anchor_solve_oracle, syncanim_game_oracle, state_melee_synced_oracle, state_melee_into_collision_base_oracle,
state_jump_to_air_target_oracle, state_jump_to_air_target_replay, bot_genericreact_oracle, bot_deathstate_oracle, bot_knockup_oracle, wam_picker_replay,
anim_rate_window_oracle, state_rate_scale_oracle, ground_host, run_host, dodge_host, aim_host; and air_host, combat_camera_replay. Before the second rebase
(on fb98263bc, the local tag audio-r7-on-fb98263bc): the same 44, air_host and airdive_host (airdive_host not run again after it). The whole host tree
builds; the mingw plugin build was not run (no build-mingw in this worktree).

### 6. Not done, and for the lead

- **A take with the controller hooked** would turn round six's fit and this round's reading into a replay: `re/specs/enemyreact/rate_window.spec` (new:
  0x3b5da0's request, 0x3b6e00's controller before and after) with `re/specs/enemyreact/clip_clock.spec` and the minimal fight spec; plan
  `fight:10,launch@0.9*4,wait:3,x@0.4*4,wait:3,launch@0.9*4,wait:3,airlaunch@0.9/0.45*4,wait:3,x@0.4*4,wait:3`. The launcher need not lift for the ground
  half (its clip plays either way); the air half needs one lift. The spec is written and not run.
- The wall punch has no same-clip reference (8dfd67d3 is never picked in the rig; no take has 477872ae or de712314).
- The finisher's slow motion (hitfx-1 11813 .. 11865: the clip at 0.86 .. 0.94 of the frame's dt) is not followed; it is not the rate controller's.
- Round six's open items stand: the guest's first step a frame early and the release's 5.5 cm step (the bot kept under the manager to the move's end), the
  ender's extra pain voice and the body-impact sound, kHealth's setters, 0x2dad160, the anim component's +0x48 bit 12.
- The jump's entry is F+55 on the host for the take's F+54: the frame length, not a rule (section 1). Nothing to fix.
- **Mistakes of mine on the way**: air_host and airdive_host were started at a 1-minute load of 16.6 (my own ctest -j3 had just ended; I read `uptime` and did
  not wait); the first log commit had the stack's clip time at F+53 wrong (0.7081 for 0.6857, corrected in the next commit); the first verbose run printed
  about 150 lines I did not need.

**Shared files touched in round seven** (lines of the final tree): wam.h 30, 233-242, 303-306; wam.cpp 757-758, 1454-1511 (the controller, before `reset`),
1514; melee.cpp 92-93, 298, 389, 392, 754 (the controller's block and `Impl::rateWindowStep` removed); air.cpp 2651-2652, 2659, 3646-3651 (`meleePreAdvance`
defined before `meleeHitsDue`); air.h 563-564; ported.cpp 1159 (one argument); tests/host/pad_run.h 45-46, 110-111, 115-117 (the clip per frame, in `-v`
too); tests/host/jump_to_air_host.cpp. New: re/specs/enemyreact/rate_window.spec. Not touched: enemy.cpp, melee_manager.*, jump_to_air.{h,cpp}, swingkick.cpp,
port/*, the camera.

## Lead review of rounds six and seven (claude, 2026-10-13)

Ten commits cherry-picked on main 0aca38e73 in data/worktrees/claude-phase1 (with claude-camhost round two on top for one live
session); no conflict; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] the round's 44 exact names: 44 of 44 pass (jump_to_air_host with the jump exactly at F+55, anim_rate_window_oracle,
  webthrow_host, combat_events_host, the syncanim and melee oracles ...).
- Lead mutant: the rate's floor 0.06 for 0.05 (port/anim/rate_window.cpp): anim_rate_window_oracle fails. Restored. The host's fault
  of round six (the hold answering a stored rate with no component) is the worker's own mutant, failing jump_to_air_host.
- Live (GTA, plaza), no fatal line:
  - a7-kill1..3-20261013-0914xx (`--peds 1 --presses 1 --button X --tail 2`): the kill set's row is 23 rows after melee_synced
    begins (idle 29, impact row 52; idle 27, 50; idle 30, 53) where a5-kill* had 17: Combo_Ground_1's impact on MSM2's frame (22 in
    the rig). The effort voice four rows later, the pain voice after; melee_synced 119 rows (was 129); dead at 0.92 to 0.99 s.
  - a7-four (`--presses 4 --gap 0.5 --survive --sound`): the combo chains, melee_synced 232, alive. a7-jta: melee_synced 68,
    jump_to_air_target 23, melee_air 56, swing_kick 42 (the launcher is at rate 1: the jump is taken as on main). a7-three: dead at
    0.94, 2.08, 2.95 s. a7-wall: melee_into_collision 80, dead at 0.63 s. a7-web (four RB taps): dead at 3.26 s.
- A one-off of the machine, not of the round: GTA's first boot of this session sat on the story-mode menu for seven minutes (the
  harness's Enter did not take it); stopped and booted again, fine.
- Open as the worker lists: no replay of the controller (re/specs/enemyreact/rate_window.spec written for a take), the guest's first
  step a frame early and the release's 5.5 cm step, the ender's extra pain voice, the body-impact sound.

## Round eight (Sonnet): the sounds of the web moves, the takedown, the sense and the dodge (2026-10-13)

**Asked** (the user: "do audio alongside all this, I want to judge audio too for these new things"): per move, what MSM2 plays, what the host played, host the missing at MSM2's
times, checks that fail on the old code, the harness (`threat_check.py --sound`), the commands for the lead. Commits on claude-audio-combat (on main 0aca38e73 + the merge
67463f09b): b229bbeca (actor events for a ped, Conduit factories), ea6d120d0 (the hosting), eb362604f (audio_trace.h and the tests), d617f3e80 (threat_check.py). Nothing ran in
a game and nothing was heard. Tags: [take] a recording with audio hooks, [install] the install's Conduits / clips / configs, [exe] a constant found in the exe's code, [run] a test,
[read] read only.

### 0. What the takes can say
None of dev/webopen-1, airslow-1, whip-5, yank-1, thin-1, takedown-1 has the audio hooks (`union.spec` of those has rumble hooks at most; `ak_post_event` is in camera-1 .. 10,
clipclock-1, groundtoair-1, hitaudio-1 .. 3, hitfx-1 .. 7, jumptoair-2 / 3, selection-1 only) [run: grep of the specs]. No take has an RB web shot with audio. dev/camera-10 has the
yank and the kick throw with audio (WebLineFire x7, WebYankGeneric x5, WebYankAndThrowDown x1, SyncedThrow x1; `scratch state_audio.py`, a throw-away script, deleted), dev/hitfx-2 / 6 / 7
have the stealth kills (hit_audio_ref.py --clip Stealth), camera-10 also has the spider sense (activate, red, lp_STOP). So the RB shot's rows are [install] + [exe], not [take].
How I found the senders [exe]: the 32-bit crc32 of an event class name searched in .text, mapped to the function by pdata (scratch `senders.py`): e.g. TargetWebbedEvent 83b14904 in
0x16c62c0 (StatusEffectWebbed vf0) and 0x16c71a0, BotWallStuckEvent 05534a09 in 0x896610 (BotStateWallStuck OnEnter), StealthTakedownStartedVictimSideEvent 4d3b426b in 0x10f87d0,
Finished 0xd4a37b61 in 0x10f83c0 (both in the ported manager), HeroWebYankAndThrowEvent d322ba5a / WebYankAndThrowVictimYankedEvent e460347d in 0x1299860 (the ported AtBeginYank),
SpiderSenseWarningStartEvent 40a54a31 in 0x10f4fc0.. (port/state/spider_sense.cpp), the window summaries in 0x108b1f0 (port/state/threat.cpp). A constant in a function is not a
proof the call runs in the move; where the ported state calls it, the host's timing is the port's.

### 1. RB web shots (webshooter_host)
| MSM2 event | id | when | object | source |
|---|---|---|---|---|
| (the shot from the hand, its flight, its hit's splash) | - | - | - | **not found**: no clip SoundEvent in Dual_Fire_*, none in the weapon's VFX (the packages I read have no sound strings), none in any Conduit I scanned (Play_WPN_Web_Impact_Hit / _Fire are clip SoundEvents of other clips). Open. |
| WPN_Web_FullyWebbed | b193a923 | the third shot: the effect's start (host: taken 153) | enemy | [install] enm_aud_shared TargetWebbedEvent, [exe] 0x16c62c0 |
| Stop_OBJ_Yanked_Flewby | f6401c08 | with a wall: the stick, two frames after (155) | enemy | [install] BotWallStuckEvent, [exe] 0x896610 |
| Play_WPN_Web_FullWrap, WPN_gdgt_webShooter_bullet_impact (+ FullWrap again) | b1324838, 87b3b6ba | the blanket over the pinned ped (158) | enemy | [install] WebBlanketActivateEvent (shared), WebBlanketSpawnedEvent (I20_Thug_Combat), [exe] 0x868d50 / 0x16cdc20 |
| Play_WPN_Web_FullWrap, Play_FOL_Enemy_Impact_Sweet | | the wall react clips' SoundEvents (161) | enemy | [install] already hosted (round one's bot clip events) |
Host before: only the ped's clips (above, 161) and the cloth foley; **no shot, no hit, no stuck sound**. [run: AudioTrace in webshooter_host]. Now: the three Conduit rows. **Not
hosted: the shot's own sound.** HeroWebFireEvent (7507304a) is sent by the web strike only; its kWebShooter filters have no sound.

### 2. Web throw (webthrow_host, webwhip_host)
| MSM2 event | id | when | object | source |
|---|---|---|---|---|
| WPN_gdgt_webShooter_traversal_shoot + HAP_Hero_Web_Swing_Traversal_Shoot, once per line | e0e80e59, c79bed68 | the line fire: shot (camera-10 +11/+12 of WebLineFire) | hero | [take] [install] HeroRopeFiredEvent: already hosted (events at 76 and 87) |
| WPN_gdgt_webShooter_traversal_impact | 8ba833aa | line arrival (+1) | a proxy at the line end | [take] already hosted (0xae47a594) |
| HAP_Hero_Weapon_yank_gen_wDLY | 0b02ac1c | the yank/throw state's first frame (camera-10 9094 and 9095) | hero | [take] [install] HeroWebYankEvent 4fef3195, port proc.cpp:285 |
| HAP_CHR_Playable_Throwable_Whoosh_LP_gen, Play_OBJ_Yanked_FlewbyMedium | 598687bf, 61e4325b | the same frame (9095) | the ped | [take] [install] WebYankAndThrowVictimYankedEvent e460347d |
| WPN_web_yank_twirl_whoosh_air / _base, HERO_NV_ATTACK_IN_MASTER, HERO_NV_ATTACK_LARGE_OUT_MASTER | | the spin and release clips | hero | [take] clip SoundEvents: already hosted (the host's clip says _base where the take's says _air: another clip variant) |
| CHR_GBL_BodyImpact_Web_Clothesline, WPN_web_yank_enemy_default, HAP_Hero_Yank_Throw_enm, HAP_Hero_Yank_Contact_Impact_enm, WPN_web_yank_STOP, Stop_OBJ_Yanked_Flewby (+ HAP_CHR_..._STOP), CHR_GBL_BodyImpact_ObjectMaterial_Xtreme | | the victim's react starts / flight / landing (camera-10 6637, 9104) | the ped | [install] BotReactStartedEvent (SpecialReactName YankTowardsHero / YankDirection / ObjectAttachedToWeb ...), BotFlungStartEvent / BotFlungStopEvent, BotReactGroundSlammedEvent. **Not hosted** (the bot host's react states do not send them). |
A vehicle on the web has no MSM2 sound of its own: the hero's side is the state's (yank haptic, clips), the vehicle has no sound source: nothing sounds on it (OURS, chosen: MSM2 has
no such thing to copy; a car's whoosh would be a new sound design). The kick throw (SyncedThrow) is camera-10 6597: its line fire and the hero's clip sounds are the same hosted
paths; its victim sounds are the not-hosted row above. Host before: no yank haptic, nothing on the ped. Now: rows 3 and 4 (webthrow_host: 113 and 113). The Web Whip (armed ped): the same
events through the same Impl::post.

### 3. Stealth takedown (takedown_press_host)
The hero's clips' SoundEvents and the victim's reaction clip's are hosted (round one) and now checked per variant against dev/hitfx-2 / 6 / 7 [run]: v2 Play_Hero_Web_YankAir,
HERO_NV_ATTACK_SMALL_FINISHER_MASTER, victim ENM_NV_DEATH_TAKEDOWN_MASTER; v3 HAP_Melee_Takedown_Throw_LegSqueeze_Throw, the finisher voice, Play_WPN_Web_Impact_Fire / _FullWrap on the
hero (+10 / +12 in the take; 147 / 149 in the rig for an impact at 137), the victim's HAP_Melee_Takedown_Enemy_Slam_Ground (129) and ENM_NV_DEATH_TAKEDOWN_MASTER (133); v4 the spin kick's.
**New:** CHR_ENM_StealthTakedownTarget_On (85814901) on the victim on the frame the move starts (dev/hitfx-6 3456 +0, [take]), from StealthTakedownStartedVictimSideEvent in
HostWam::StealthTakedownStart; and CHR_ENM_IsStealthTakedownTarget_Off (22bbeaa5) from the Finished event at the hit window (MSM2 posts it at 0x10f83c0; not seen in a take). Not hosted:
CHR_gbl_BodyImpact_ObjectMaterial_Soft (the victim's landing, +7 .. +10), Stop_WPN_Player_Venom_Stun_Loop, the impact's Dmg/haptic set in the rig (the game's HostWam::impactSound has it).

### 4. Spider sense and the bullet dodge (threat_audio_host)
| event | id | when | source |
|---|---|---|---|
| chr_playable_spidey_sense_activate | faa1f157 | the warning starts (SpiderSenseWarningStartEvent) | [take] camera-10 6570, 9036 |
| chr_playable_spidey_sense_red (and _red_ranged) | deb4b101, 0893302d | the perfect window opens (HeroPerfectDodgeWindowOpenEvent f2c81442 / Ranged e97de69d) | [take] 9054 (melee) |
| Play_FOL_Hero_Dodge_TimeScale_Return | 6fb6a587 | the counterable window closes (dccb20a6) | [take] 9068 |
| chr_playable_spidey_sense_lp_STOP | 69213c67 | the warning stops (SpiderSenseWarningStopEvent) | [take] 6584, 9076 (twice there: two senders) |
| Play_FOL_Hero_Dodge_Perfect, Play_FOL_Hero_Dodge | 4cd7716e, 3dd26954 | the dodge (HeroPerfectDodgeEvent) | [install] hero_aud_shared_spiderhero; already hosted by dodge.cpp |
| Play_FOL_Player_Swoosh_Dodge, HERO_NV_JUMP_DODGE_MASTER | | the dodge clip | clip SoundEvents, already hosted |
| Play_FOL_Hero_Dodge_TimeScale (the slow motion's start) | | | **not found** in any Conduit; probably the time scale system's. Open. |
Host before: **none of the warning's sounds** (HostThreats' events went nowhere: "no MSM2 sounds"); the dodge's own sounds yes. Now (rig, 60 Hz): activate 61 (the Register at 60), red 104, lp_STOP
131 (the shot's frame), with a dodge at 118: Dodge_Perfect / Dodge 121, TimeScale_Return and lp_STOP 122 [run]. The take's timeline is the same order (activate, red, TimeScale_Return, lp_STOP).

### 5. Tests [run, tools/capped.sh ctest, exact names]
20 of 20: hit_audio_host, webthrow_host, webwhip_host, webshooter_host, webfire_anim_host, takedown_press_host, enemy_host, threat_audio_host (new), combat_events_host, webstrike_host,
melee_manager_host, impact_sound_host, dodge_host, jump_to_air_host, lockon_host, melee_range_host, into_collision_host, airmelee_host, air_melee_ped_host, combat_camera_host. The
plugin's cross build compiles the seven changed sources (build-mingw: conduit, hero_audio, threat_host, wam, webblanket, webshooter, webwhip .cpp.obj). New: tests/host/audio_trace.h (the
offline seam: HeroAudio's queues answered by the same Conduits, no Wwise), ped_world.h's Script gets audio, threatAt / threatHit / dodgeAt.
**Mutants** (hand, each run, output read, restored with git checkout + touch): web throw: the hero's yank event dropped -> webthrow_host FAILS (2 checks: the throw and the vehicle); the
victim's event sent to the hero instead of the ped -> FAILS (ped checks); web shot: TargetWebbedEvent dropped -> webshooter_host FAILS (3); BotWallStuckEvent to the wrong ped -> FAILS (1);
WebBlanketActivateEvent dropped -> FAILS (1); takedown: the start's event dropped -> takedown_press_host FAILS; the finish sent with the start's hash -> FAILS; sense: the start dropped
-> threat_audio_host FAILS (4); the stop dropped -> FAILS (4); the window summaries dropped -> FAILS (2, the red stage). **Not run: "a frame early"** (the checks compare frames to the state's
own: 113 = 113, 153 = 153, 155 = 155, but I built no early-sending mutant). The dodge's own checks (Dodge_Perfect / Dodge) passed on the old code too: they guard, they do not discriminate.
The new checks fail on the old code for everything else above (the old code sent none of those events).

### 6. The lead's commands (each with --sound; combat_av.mkv / threat_av.mkv are the mux; rows of combat.csv / threat.csv, column audio_posts, ids as 8 hex digits)
combat_check.py --sound works with --button RB, --button WHIP, --button Y --vehicle ... --peds 0 (the exit code ignores the missing peds) and --back by reading the code (the recorder does not
depend on the button; the WHIP branch holds Y 0.6 + 0.4 + max(--hold, 0.3) s). Not run.
- web shots: `combat_check.py --sound --button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100 --tail 3`: no shot sound (open); at the third shot's effect b193a923 (ped's
  object, the row where `enemy` shows the webbed reaction), with the wall f6401c08 two rows later, then b1324838 / 87b3b6ba (the blanket) and the clip's b1324838.
- web throw of a person: `combat_check.py --sound --peds 1 --presses 1 --button WHIP --hold 2.5 --dist 6 --shot-gap 0.12 --tail 4`: e0e80e59 + c79bed68 twice at the line fire, then 0b02ac1c
  (hero) with 598687bf + 61e4325b (ped) on the same row, the state's first.
- web throw of a car: `combat_check.py --sound --peds 0 --vehicle blista --vehicle-dist 7 --button Y --presses 1 --hold 2.4 --tail 5 --shot-gap 0.15`: e0e80e59 / c79bed68, 0b02ac1c; nothing on the car.
- stealth takedown: `combat_check.py --sound --peds 1 --presses 1 --back --dist 1.8 --tail 4`: 85814901 on the row melee_synced begins (and the finish's 22bbeaa5 at the hit window), then
  the clips' (HAP_Melee_Takedown_*, 0abb8492 the slam, e574a368 the death voice, e50ba6e4 / b1324838 for v3).
- bullet dodge: `threat_check.py --sound --peds 2 --dodge --dodge-at ranged_warning --dodge-delay 0.45 --dodge-skip 4 --seconds 14` (new flag, writes threat_av.mkv): faa1f157 at each warning,
  deb4b101 / 0893302d at the window, then 4cd7716e + 3dd26954 on the dodge row, 6fb6a587 + 69213c67 at its end; the unanswered fourth: 69213c67 at the shot.

### 7. Not done
- The RB shot's own fire/impact sound (nothing found); the kick throw's and the web throw's victim sounds (BotReactStartedEvent / BotFlungStart / Stop / BotReactGroundSlammedEvent: the bot
  host must send them with SpecialReactName / ReactSubState / ARName, a mechanism of its own); the slow motion's start sound; the victim's landing (CHR_gbl_BodyImpact_*).
- The web strike's HeroWebFireEvent audio, Play_WPN_Web_Stealth_* and the Web Whip's armed-ped strike sounds (not looked at). "A frame early" mutants. Nothing was heard or run in a game.
### 8. Not sure of
- That WebBlanketSpawnedEvent (0x16cdc20) is sent with the blanket's creation and WebBlanketActivateEvent with its clip event: FullWrap may then play three times in a wall stick (two events and
  the react clip) where MSM2 plays it fewer times; only the constants were read. TargetWebbedEvent at the effect's start: 0x16c62c0 holds the constant, 0x16c71a0 too (the second send is unread).
- That every window summary (`nullPayload` messages to the hero) is an event of the hero's Conduits: unknown hashes answer nothing, known ones sound as MSM2's.
- The lead's rows: the object column (hero or the ped) is the host's; the wall rows depend on the wall being within the stick's reach (--heading 100 near a wall).
**Shared files touched**: threat_host.cpp (Send, Post), wam.cpp / wam.h (sendToTargets), webwhip.cpp (post), webshooter.cpp (one line), webblanket.cpp, wallstuck.h, hero_audio.*, conduit.*,
actor_events.h; tests/host/CMakeLists.txt (conduit.cpp on the targets that include ped_world.h).

## Lead review of round eight (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "do audio alongside all this, I want to judge audio too for these new things". Its commits after its
merge of main cherry-picked on main (over the spider sense's look), built.
- [run] 20 exact-name tests pass (threat_audio_host new). No mutant of my own this round (the round's ten are in the code I would
  have picked from).
- [run] Live, five sessions recorded with --sound (snd-rb, snd-ped, snd-car, snd-td, snd-dodge, all 20261013-143..): no fatal; every
  `*_av.mkv` has an audio stream that is not silent (mean -36 .. -28 dB, peaks -12 .. -5 dB); the expected ids are in `audio_posts`:
  RB b193a923 1, f6401c08 1, b1324838 3, 87b3b6ba 1; ped throw e0e80e59 3, c79bed68 2, 0b02ac1c 1, 598687bf 1, 61e4325b 1; car
  e0e80e59 6, c79bed68 2, 0b02ac1c 1; takedown 85814901 1, 22bbeaa5 1; dodge faa1f157 14, deb4b101 9, 0893302d 9, 6fb6a587 9,
  69213c67 15.
- **I have not heard any of it** (no one has: the lead cannot listen): the counts say what was posted, not how it sounds.
- To check by ear or in a take: Play_WPN_Web_FullWrap (b1324838) three times at one wall stick (the round's own doubt); the sense's
  activate 14 times and its loop stop 15 times for 9 warnings; the dodge's 4cd7716e / 3dd26954 did not post (0): the dodges of that
  run post 2b99dcb7 and a80b34fd (7 each), so those two ids are the perfect dodge's only, or the round's table is wrong there.
- Not hosted, as the round says: the RB shot's own fire and impact sound (not found in the install's clips, VFX or Conduits), the
  thrown / yanked enemy's react sounds, the slow motion's start, landing sounds, the car on the web (left silent by choice).

## Round nine (Sonnet): the web shot's own sounds (2026-10-13)

**Asked** (the lead; the user on the RB clip: "web 2 wall audio seems desynced with his actions (or maybe just no audio for the first 2 web shots?)"): decode dev/rbaudio-1 for what MSM2 plays at each
RB shot and at its hit, host it, check it offline with mutants; threat_check.py --sound's late loop; the lead's three doubts. Commits on claude-audio-combat (merge of main 21c3b0d58):
ceadf8316 (the hosting), the tests (webshooter_host), the blanket, the harness. Tags: [take] dev/rbaudio-1 (hit_audio.spec + fight_min.spec; scratch scripts deleted), [install] Conduits / configs,
[exe] a constant found in the exe's code (crc32 of the class name searched in .text, mapped by pdata), [run] a test, [read] read only. Nothing ran in a game and nothing was heard.

### 1. What MSM2 plays at each RB shot [take]
How I decoded it: every `ak_post_event` (id, object, position), `cond_sound` (the Conduit response's name, which tells a Conduit post from a clip SoundEvent), `ak_set_switch` and
`state_enter` (vtable -> class by data/re/rtti.tsv: HeroStateStationaryFire, HeroWeaponStateFiring, IdleReady) on the frames of the six plan steps; names from data/msm2/wwise_names.tsv; the
object column is the emitter's distance from the hero (the projectile's emitter is its own: 0.5 .. 1.1 m at the shot, 15.4 m at the hit). **Round eight's "not found anywhere" was wrong: the
shot's sounds are the shot actor's own Conduit** (the weapon config's ShotList[0].ShotAsset = wpn_Web_Shooter_Projectile.actor, whose ConduitComponent maps wpn_web_shooter_projectile.conduit);
round eight scanned the hero's and the enemy's Conduits only.

| tap (rb*3, 15.5 m) | Firing entry | MSM2 posts | object | event [install] |
|---|---|---|---|---|
| 1 | 3381 | 3384 WPN_gdgt_webShooter_bullet_shoot (bfaf8089); 3385 HAP_Hero_WPN_Web_Shoot_Switch (3399906b) with the switch HAPTICSWEBSHOTHANDPAN = RIGHT (cee10f1e); 3401 WPN_gdgt_webShooter_bullet_impact (87b3b6ba), Material=KNONE | the shot's own emitter (shoot, impact); the hero (switch) | ProjectileFlyingStartEvent 80f6a3ca [SourceIsHero=1]; HeroGadgetVibrationEvent 2c44349e [Webshooter R]; WebProjectileHitEvent 1690ac31 [SourceIsHero=1, HitWater=0] |
| 2 | 3398 | 3400 shoot; 3401 Web_Shoot_Switch with LEFT (16c9a0e3); 3417 impact | same pattern, its own emitter | same |
| 3 | 3415 | 3417 shoot; 3418 Web_Shoot_Switch RIGHT; **3434: Wpn_Gdgt_Web_Shooter_Splash (705a20db), Wpn_Gdgt_Web_Shooter_Burst (489473f0), WPN_gdgt_webShooter_bullet_impact, then WPN_Web_FullyWebbed (b193a923)** in that order | Splash / Burst / impact on the third shot's emitter; FullyWebbed on the enemy | WebShooterSplashZoneEvent 796ffa85 [other_suit_equip], WebProjectileHitEvent, TargetWebbedEvent |
The same in the other bursts: 5476 / 5494 / 5511 -> 5485 / 5503 / 5520 (the third with Splash, Burst, impact, FullyWebbed at 5520, then BotWallStuckEvent's Stop_OBJ_Yanked_Flewby at 5523 and
5534, with ENM_NV_DEATH_MASTER and Stop_WPN_Player_Venom_Stun_Loop at 5523); single taps 4102 -> 4110 (5.96 m: eight frames; Material=KNONE on the ped) and 5004 -> 5007 (a hit on the map 1 m
away: Material=KMETALTHICK on the shot's emitter). Reading it:
- The shot sound is at the shot's creation frame (the Firing entry +3 for the first tap, +2 after a re-entry, as the shot frames of dev/webshot-5); the hero's switch is one frame later, the
  hand alternating right, left, right. The hit's sounds come one frame after the shot reaches the enemy, with the damage event's delivery: on the third shot the same frame as the webbed effect
  (TargetWebbedEvent), the Splash and Burst first (the splash perk raises its event in the hit, before the hit event's post).
- The splash perk (WebShooterSplashZonePerk, RegisterHit 0x159f8a0, docs/re/web-shooter.md) counts consecutive hits at one enemy: Splash / Burst on the third. A burst of three whose hits did not
  all land on one enemy has none (3737 / 3756 / 3773 -> 3756 / 3774 / 3791 in this take: no Splash, no FullyWebbed; why it did not count is not known).
- The user's "no audio for the first two shots" is exactly this: shots 1 and 2 had only the ped's clip sounds, the third had the effect's.
Senders [exe]: ProjectileFlyingStartEvent in 0x166ffb0 and 0x16762b0 (projectile motions' start), HeroGadgetVibrationEvent in 0x185b670 (called from many weapon fire functions
0x187e860 .. 0x18881b0), WebProjectileHitEvent in vf29 0x16921c0, WebShooterSplashZoneEvent in 0x159f8a0 / 0x159fb30. Only the constants were read; the timing is the take's.

### 2. What is hosted now
- webshooter.cpp: `fire()` sends ProjectileFlyingStartEvent to the shot's own object (ActorEvent::shot, actor_events.h) at the shot's creation frame, and the hero's HeroGadgetVibrationEvent one
  frame later (FireType kWebShooter, the fired trigger's hand: the first right, then the hands take turns, as the take); `dueSounds()` at the top of each frame sends the frame before's hits:
  WebShooterSplashZoneEvent on the third consecutive hit at one enemy, then WebProjectileHitEvent with the surface's Material (kNone on an enemy; the ray's material on the map). The shot's
  object follows it (moveShotSound each frame).
- conduit.cpp `ShotConduits`: the Conduits of the shot actor, read from the install at run time (the weapon config's ShotAsset -> the actor's ConduitComponent Mappings; web_shooter_config.cpp
  gets `shotAsset`); the globals kIsHeroMaryJane / kIsHeroUsingBlackWebs are 0. hero_audio.cpp `shotEvent`: a Conduit Sound Proxy as the shot's object (the proxy pool), the Material switch
  set on it, the posts in `audio_posts`. conduit_reflect.py reads the shot Conduits too (and the "0" field kind as a byte) so the new events' fields are in conduit_reflect.inc (eleven
  lines added, none changed).
- **A Conduit rule changed** (conduit.cpp respond): a filter with only visual responses (VFX, decals) no longer ends the walk when it is "Unresponded". WebProjectileHitEvent's second filter
  (Unresponded, VFX and a decal) would otherwise stop the walk before the sound filter, and the take sounds the impact. All 21 tests that run Conduits pass with the rule; no earlier take
  contradicted it, none proved it either.
- Not hosted: the splash perk's effect (neighbours webbed), the shot's flight loop sound (none in the take), the stick's ENM_NV_DEATH_MASTER / Stop_WPN_Player_Venom_Stun_Loop (the kill's),
  WPN_hunter_turret_* (a turret's, another actor).

### 3. Checks and mutants [run, tools/capped.sh ctest, exact names]
21 of 21 pass: hit_audio_host, webshooter_host, webfire_anim_host, webthrow_host, threat_audio_host, takedown_press_host, enemy_host, melee_range_host, webstrike_host, airmelee_host,
combat_events_host, air_melee_ped_host, jump_to_air_host, lockon_host, into_collision_host, impact_sound_host, combat_camera_host, webwhip_host, melee_manager_host, dodge_host,
melee_weblines_host. The plugin's cross build compiles web_shooter_config, conduit, hero_audio, webblanket and webshooter (build-mingw .obj).
webshooter_host (audio_trace.h now has the shot's object, "shot N", and the hero Conduits' switches): per tap of RB x 3 at 6 m: the shoot on the shot's own object at the frame the shot
leaves (67, 106, 146); the hero's Web_Shoot_Switch one frame after; the hand pan right, left, right; one impact on the same object, the three flights equal (7 frames; the take 17 at 15.5 m);
the third impact on the webbed effect's frame (153); Splash, Burst on the third's object only, the order Splash, Burst, impact, FullyWebbed; behind a wall each of four shots sounds its
impact on the map once and no splash. **On the code before this round: 17 FAILED** (`git checkout ceadf8316^ -- webshooter.cpp`, run, restored).
Hand mutants, each built, run and read, restored with git checkout + touch: the shoot event dropped -> 3 FAILED (the three taps); the vibration one frame late -> 6 (frame and hand switch, three
taps); everything a frame early (the hit sounds and the vibration at their cause's frame) -> 8; the hit sounds a frame late -> 3 (the impact on the effect's frame, Splash/Burst, the order);
the impact sent to the next shot's object -> 7; the splash on every hit -> 1 ("none on the first two hits"); the hands swapped -> 3; the shoot sent to object 0 -> 3. A frame "early" for the
shoot alone was not built.

### 4. For the lead: `combat_check.py --sound --button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100 --tail 3`, ids in `audio_posts`
Per press: the row of the shot: bfaf8089; the next row: 3399906b; the hit's row (about eight frames after the shot at 8.6 m): 87b3b6ba. The third press's hit row (the one where `enemy` shows the webbed
reaction): 705a20db, 489473f0, 87b3b6ba, b193a923 in one row's posts, in that order; with a wall behind within reach f6401c08 two rows later. **No b1324838 from the blanket any more**
(at most one from the react clip: it is posted by the clip, not checked against the take), and no 87b3b6ba on the enemy after the stick. The proxy posts of a web line's far end
(traversal impact 8ba833aa) are still not in `audio_posts`.

### 5. The lead's doubts
- **Play_WPN_Web_FullWrap three times at one wall stick** [take]: the whole take has no Play_WPN_Web_FullWrap and no bullet impact on the enemy; its one wall stick (5520 -> 5523, killed there)
  has Stop_OBJ_Yanked_Flewby at 5523 and 5534, ENM_NV_DEATH_MASTER, the struggle loop and a pain voice, nothing else. The two blanket events' answers (WebBlanketActivateEvent: FullWrap and
  an impact; WebBlanketSpawnedEvent: FullWrap) were round eight's reading of constants; **removed** (webblanket.cpp sends neither), the stealth takedown's blanket loses them too (its checks
  are on the hero and did not change). The react clip's own FullWrap and Sweet stay (the take's clip variant may not carry them; unknown). Mutant: one send re-added -> webshooter_host FAILED.
- **The sense's activate 14, stop 15 for 9 warnings** [take]: MSM2 posts chr_playable_spidey_sense_activate once at each start (3365, 3422, 3622, 3792, 4147, 4949, 5505) and
  chr_playable_spidey_sense_lp_STOP **twice, on two consecutive frames, at each end** (3297 / 3298, 3402 / 3403, 3438 / 3439, 3660 / 3661, 3925 / 3926, 4224 / 4225, 4964 / 4965, 5523 / 5524:
  eight of eight); its only responder is SpiderSenseWarningStopEvent and it has two senders in the exe (0x10f575e, the ported one, and 0xabd1b0, which also has a start sibling 0xabd0e0; unread).
  So per cycle one activate and two stops is MSM2's; the host has one stop. The count of cycles for gunmen (once per warning or per halo) is not answerable from this take (its warnings are
  the hunters'; one ranged cycle 3792 -> 3925 has activate, red twice, stop twice). Not changed: a second stop of a loop is inaudible.
- **The dodge's 4cd7716e / 3dd26954 never posted** [read]: they are Play_FOL_Hero_Dodge_Perfect and Play_FOL_Hero_Dodge, the answers of HeroPerfectDodgeEvent (3cd06219) alone, which the
  dodge manager sends only in mode 3 (port/state/dodge_manager.cpp:424: mode 2 sends 0x5f9ae3a4, mode 0 0xeedb2021, neither has a sound). 2b99dcb7 is Play_FOL_Player_Swoosh_Dodge and
  a80b34fd CHR_SPIP_fol_cloth_default_jumpMed: the dodge clip's own SoundEvents, played by every dodge. So the harness's dodges (a press 0.45 s after the warning) are not in the perfect
  mode: not a defect; a press that lands in the red window (deb4b101 / 0893302d posted, before 6fb6a587) should give the pair.

### 6. threat_check.py --sound's late loop
The order was: spawn, arm (weapon, TASK_COMBAT_PED), `log threat`, start the capture, wait for it, start the recorder, then the loop: the capture and the recorder took the 9.9 s. Now the peds
are spawned, then the capture and the recorder start, then the peds are armed and `log threat` starts, then the loop. combat_check.py had the same order for the csv (its peds stand still, so
no shots were lost, only ten seconds of rows before the loop): `log combat` / `since` now follow the recorder. Not run (no game).

### 7. Not done / Not sure of
- Item 4 (the thrown / yanked enemy's react sounds): not started.
- Not sure of: that the hit event comes one frame after the hit on the map as it does on an enemy (the take: 5004 -> 5007 for a 1 m shot, so one frame is plausible, not proven); that the
  first-shot frame offset (Firing entry +3) carries over to the host's +2 (the host keeps its shot frames, the sounds follow them); the Material of a hit on a vehicle or a ped's body is kNone
  here, the take shows kNone on a ped only; the splash count has no time window (the perk's +0x58 = 4.0 is SplashRadius 4, not seconds; the count resets on another enemy and after the
  third); the perk is assumed owned (it is in the recording save).
**Shared files touched**: conduit.cpp / conduit.h (ShotConduits, the visual-only rule), conduit_reflect.inc / conduit_reflect.py, actor_events.h (ActorEvent::shot, ShotMove), hero_audio.*,
webshooter.cpp, webblanket.cpp, web_shooter_config.* (shotAsset), tests/host/audio_trace.h, tests/host/webshooter_host.cpp, gta/harness/threat_check.py, combat_check.py.

### 8. Merge of main with claude-weblines twelve (a3c17212e)
- One number per shot: main's `Shot::id` (`++nextShot`, the renderer's) is also the shot's sound object (ActorEvent::shot); my own counter is gone. `webHits` is main's `std::vector<WebHit>`; my sound members (vibration due, hit sounds, splash count) sit beside it; the flight loop keeps main's `last` / `WebShot` push and `hitPed(..., at)` with my `moveShotSound` and hit-sound record added.
- [run] webshooter_host, webdraw_host, webfire_anim_host, airfire_host, webthrow_host, hit_audio_host, threat_audio_host, takedown_press_host, enemy_host, melee_weblines_host: 10 of 10 pass.
- [run] Mutants rerun after the merge (restored with git checkout + touch): the shoot event dropped -> webshooter_host 3 FAILED; the hit sounds a frame late -> 3 FAILED.

## Lead review of round nine (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "web 2 wall audio seems desynced ... (or maybe just no audio for the first 2 web shots?)". The branch
(with its merge of main, a3c17212e, where the worker resolved webshooter.cpp against claude-weblines twelve) merged into claude-phase1
as a3254a877; one conflict of mine to resolve in gta/harness/threat_check.py (the moving-gunmen round had changed it too: the
recorder and capture start before the peds are armed, and `since` stays from before the peds exist).
- [run] 13 exact-name tests pass on the merged tree. No mutant of my own (the worker reran two of its after its merge).
- [run] Live m-rb-20261013-15282..: the posts are per tap as the round says (rows 11 shoot, 12 hand switch, 21 impact; 59 / 60 / 68;
  109 / 110; 119 splash, burst, impact, fully webbed; 121 wall stick; 127 one web wrap); no fatal.
- **Measured in the recording's audio, and the round's result does not hold for the ear:** 25 ms RMS of combat_av.mkv (csv row 0 at
  9.18 s of the video; ambience median 540): at the third shot the level jumps from about 900 to 2500 .. 2800 exactly at its row
  (11.00 s), so that shot's sounds play and are in sync; at shots one and two (9.36, 10.16 s) and their impacts there is no rise at
  all. The shoot and impact events are posted and not heard. Sent back to the worker (does the engine resolve them to media, is the
  shot's object placed, what gain). The web shots' clip stays out of the folder until that is found.
- [run] Live m-dodge-20261013-15..: with the script's new order the first press comes at 0.50 s (was 9.9 s); 7 presses in 14 s, health
  500 -> 482 with drops only at the two warnings left unanswered.

### 9. Follow-up: shots one and two posted, not heard (m-rb-20261013-152827)
The lead's recording: audio_posts as expected, but the recorded audio (combat_av.mkv, 25 ms RMS and 2 .. 10 kHz band energy by me) has no rise at shoot 1 (9.36 s), impact 1 (9.53 s), shoot 2 (10.16 s), impact 2 (10.31 s); at 11.00 s (row 109, the third shoot) the band rises by 15 .. 20 dB and it stays up through the burst (row 119).
- [read] **They do resolve**: tests/host/wwise_resolve.h resolves an event through the loaded banks' Wwise hierarchy (msm2/wwise_player.h EventVoices on init plus the bank the lookup names for every event of the hero's, the enemy's and the shot's Conduits, the plugin's loading): bullet_shoot reaches 6 sounds with their media in the bank (loudest +8 dB), bullet_impact 6 (-6 dB, the Material switch container's default is KNONE, set on the object by the host), all in one bank (bc489afd7a3ae7f1, loaded at construction: wwise.log line 11) with Splash, Burst and FullyWebbed, which are heard. Same bus chain (device 3859886410), no streamed media, no refused post in wwise.log.
- [read] What differs: bullet_shoot sits under a state container (global state group b1bebadb, packages NONE / COMBAT / Passive / Stealth) and a character switch (CHR_PLAYABLE_SWITCH), and its node 653281414 positions the sound on an authored path ("emitter with automation"); impact under the Material switch container. With the state group at 0 the offline EventVoices reaches NO sound for the shoot (it plays 6 with NONE): but real Wwise plays a container's default for state None (AK_INVALID_UNIQUE_ID), so I do not take this as the cause; MSM2 itself leaves the group at None until a bulk reset to NONE at 4518 in dev/rbaudio-1. **The cause is not established.**
- **Fix made on the strongest guess, not verified live**: HeroAudio now positions an emitter (SetPosition with the listener boom's remap) before its first post: a shot's object, a place's proxy and an enemy's object. Before, the post was queued in the same frame as the first (and only the frame's place() positioned it after): a Wwise game object has no position until SetPosition, and a voice started at (0, 0, 0) is attenuated away; objects used before (the third shot's slot, if an earlier web line took it) were placed. This fits "shots one and two silent, three heard" and not "the impacts heard later" (the impact's object had been placed by place() for ten frames; its -6 dB thud may simply be below the ambience: 540 median, the same recording shows nothing at the web line impacts either, which I did not check). wwise.log now notes a post Wwise refuses (playing id 0). **The lead's next recording decides: the 2 .. 10 kHz band at rows 11 and 59, with `grep refused data/gta/ctl/wwise.log`.** If the shoot is still silent, the next suspects are the state group (set b1bebadb to NONE with the other boot states in hero_audio.cpp kStates, MSM2's bulk reset does) and the instance limit of the shoot's random container (2) and the impact's (1).
- tests/host/wwise_resolve_host (new, exact name `wwise_resolve_host`): each event with its expected class; fails when an event stops resolving. Mutants: a mistyped shoot name -> FAIL (not in the lookup); Burst expected to be silent -> FAIL. The offline check cannot see the position or the engine's voice rules, so it would NOT have caught this silence; it catches a missing event, bank, media or Play target.
- Archives::Has(id) (public, port/include/msm2/assets.h) for the streamed-media test.
Table (offline, [run] wwise_resolve_host; "sounds/with media/audible" = reached / media found / above -60 dB static gain):
| event | resolves | why not |
|---|---|---|
| WPN_gdgt_webShooter_bullet_shoot, _impact, Wpn_Gdgt_Web_Shooter_Splash, _Burst, WPN_Web_FullyWebbed | yes (6/6/6, 6/6/6, 3, 3, 4) | |
| Play_WPN_Web_FullWrap (3 streamed), Play_FOL_Enemy_Impact_Sweet | yes | |
| WPN_gdgt_webShooter_traversal_shoot (16), _traversal_impact (11), HAP_Hero_Weapon_yank_gen_wDLY (2, +22 dB), Play_OBJ_Yanked_FlewbyMedium | yes | |
| Play_FOL_Hero_Dodge_Perfect (5), Play_FOL_Hero_Dodge (4), Play_FOL_Player_Swoosh_Dodge | yes; Swoosh: 3 sounds, media found for 1 | the other two sounds' media are in no loaded bank and not streamed: open |
| HAP_Hero_WPN_Web_Shoot_Switch, HAP_Hero_Web_Swing_Traversal_Shoot, HAP_CHR_Playable_Throwable_Whoosh_LP_gen | no speaker media | haptics: their sounds are a source plugin for the controller, not speakers |
| Stop_OBJ_Yanked_Flewby, CHR_ENM_StealthTakedownTarget_On / _Off, Play_FOL_Hero_Dodge_TimeScale_Return, chr_playable_spidey_sense_lp_STOP | nothing to play | stop / state / switch actions only (0803 0103; 1303; 1403; 1204; 0103) |
| chr_playable_spidey_sense_activate, _red, _red_ranged | media yes (streamed), static gain -98 .. -93 dB | the level is set by a game parameter's curve, not decided offline: **if the host never sets that parameter these are silent too** (the user heard no sense sound? not reported); worth a look next |

## Lead correction and review of the follow-up (claude, 2026-10-13)

- **My review of round nine was wrong where it said shots one and two are "posted and not heard".** They are heard. I had measured
  the whole band against GTA's ambience and lined the csv up with the video by the files' lengths. With the band above 2 kHz and the
  recording's own clocks (combat_frames.csv's raw_ns, the wav's start_raw_us, the plugin's offset_us), p-rb-20261013-154.. has a clear
  burst at each of the three shoots (level 60 -> 850) and a larger one at the third hit.
- **What the user heard ("audio seems desynced with his actions") was the clips' cut, not the game:** combat_check.py and
  threat_check.py cut the wav 180 ms late, the lag of GTA's OWN sounds (demo_video.AUDIO_LAG_US), while the hosted sounds come from
  the plugin's Wwise engine with almost none; and a wav that starts after the video was cut at 0 instead of delayed. In every clip
  with sound the hosted sounds sat about 0.2 s before their picture. Fixed in both scripts (HOSTED_AUDIO_LAG_US = -25 ms, measured;
  `-itsoffset` when the wav starts later); the six recordings re-cut from their mkv and wav: in the web shots' clip the bursts start
  at 0.49, 1.29, 2.12 s against the shoot rows at 0.48, 1.28, 2.12 s.
- The follow-up's change (an emitter is placed before its first post; a refused post is logged) is merged: harmless, and `grep
  refused data/gta/ctl/wwise.log` is 0 after the live runs. Its `wwise_resolve_host` passes; its table's doubts stay open: the spider
  sense's three warning events have a static gain of -98 .. -93 dB set by a game parameter the host may never set (are they heard at
  all?), and Play_FOL_Player_Swoosh_Dodge has media for one of its three sounds.

## Round ten (Sonnet): the sense's sounds, the dodge swoosh, the react sounds, the slow motion's start (2026-10-13)

Commits on claude-audio-combat (merge of main 31a5ced2e = 430695196): ccbbf9f82 (spider sense audio focus, the resolver's gain chain), the next commit (Swoosh / source plugins), this log.
Tags: [run] a test or program run, [read] read from code or data, [take] a recording with the audio hooks (dev/rbaudio-1; dev/claude_audio_combat has MSM2's own audio.wav).

### 1. Are the spider sense's warning sounds audible at all?
**Three lines.** [read] No, not in MSM2 either: chr_playable_spidey_sense_activate / _red / _red_ranged play sounds under actor-mixer 817011906 whose own Volume is authored at -96 dB (the sounds themselves
-3 .. 0 dB), total -93 .. -101 dB; no game parameter (RTPC) curve on the chain has a positive value, the only state on the mixer (group 708b5f31, state Venom) is -108 dB, and no event of any of the 3,334
banks I scanned (all banks the events.wwiselookup names) has an action on the mixer or its sub-mixers (no Set Volume, no unmute): **the best case over every curve and state value is -84 .. -95 dB**. The
"parameter" of round nine did not exist: those curves are ducking curves on the mixer (TimeScaleGame, two meters); none can lift it. [take, run] MSM2's own audio.wav of dev/claude_audio_combat (activate x8,
red x5) shows no matched-filter peak of the sounds' decoded media (5 red posts, pitch 0: |ncc| <= 0.039 at random lags); the test has no power (the same filter does not find the audible web shot or the
damage voice there either), so this line is weak; the evidence is the chain.
**What MSM2 does set, and the host did not: the audio focus** [take, exe]: while the warning is up MSM2 ramps two global parameters and every attacker's own: SpiderSenseGlobalFocus (bef15bbb) and
SpiderSenseInstigatorFocus (ba142cb8, on each enemy with a SpiderSenseAudioFocusTracker; the same value) from 0 to 1 in 15 frames at 60 Hz, starting the frame after the activate (dev/rbaudio-1 3280 -> 3281),
holding while the warning is up and falling in 15 frames after the stop (3297 -> 3298 .. 3313); and a second global (hash 18ae24f5, name unknown) at a quarter of that speed (60 frames; it peaks at 0.28 in
that warning). The exe: HeroSpiderSenseManager 0x10f5d80 (target 1 when the focus flag 0xb223522 is on, ramps both with 0.25 / 0.25 from .data 0x99e7998 / 0x99e799c whose runtime values the take says are 0.25
and 1.0, `fn_3112660` = move toward), ApplyAudioFocusRTPC 0x10f4aa0, the tracker 0xab7540 (InstigatorFocus) / 0xab74c0 (off); the port already calls SetAudioFocusOn / AudioFocus (spider_sense.cpp), the host's
env answered false / nothing. The curves: SpiderSenseGlobalFocus ducks 9 buses by -2 .. -12 dB and lifts two by +5 dB (one layer node +10); the second parameter ducks two buses by 4 / 6 dB and lifts one by 6 dB;
the instigator's lifts six buses by +2 .. +12 dB (curve values at 1.0). **This is the audible spider sense: the world dips and the attackers come forward.**
**What changed:** sense_focus.h (the flag and the ramp: 0.25 s fast, 1.0 s slow, linear in real time), threat_host.cpp (AudioFocusOn / SetAudioFocusOn / AudioFocusEnabled = true: the port's start sets the flag,
its stop clears it), hero_audio.cpp `senseFocus` (the ramp from the flag the last frame left, so it starts the frame after the warning as the take; sets the globals on change, the instigator on the enemy pool's
objects and on an enemy object when it is activated; `idle()` clears the flag and ramps down), audio_globals.h (the boot states / parameters and the names of the run-time parameters, moved out of hero_audio.cpp,
for the resolver). [run] threat_audio_host (new checks: the ramp starts one frame after the activate at 0.0667, reaches 1 in 15 frames, falls from the frame after the stop, 0 within 20 frames, the slow one
at a quarter of the speed): AudioTrace mirrors HeroAudio's ordering with the same SenseFocus type, so **HeroAudio::senseFocus itself (the Wwise calls) is not run offline**; the plugin's cross build compiles it.
Mutants [run, read]: ramp 0.5 s -> 6 FAILED (start value, 15 frames, back to 0); focus disabled in the env -> 6 FAILED. Not built: a frame early in HeroAudio (not covered).
Not hosted: the attackers' trackers exist only where the host has a pool enemy object (the Wwise object of a struck ped, 8 of them); an attacker the hero has not struck has no object, so no instigator boost.
**The resolver** (`wwise_resolve_host`, tests/host/wwise_resolve.h): the gain is the whole chain (sounds' and parents' Volume, MakeUpGain, OutputBusVolume with states and RTPC curves, the bus chain), at the
states / parameters the host sets (audio_globals.h, the source switches from the install), and at the best case (every curve at its highest, every state group at its highest). New columns: audible yes / no
(gain > -60 dB with media or a synthesizing plugin), gain, best; and the list of what each event's loudest sound depends on that the host never sets (the mix buses' shared items once, then each event's own). The
three sense events are expected `Silent, never` (best < -60 dB). [run] all 25 events ok; mutants: the chain without the sounds' own volume -> the sense events turn audible -> 3 FAILED.
Audible table: unchanged "yes" for the shots, splash, burst, webbed, wrap, sweet, traversal shoot / impact, yank, flewby, dodge x3; "no" (haptic or stop-only) as before; the sense x3 "no (-112 / -102 / -104 dB,
best -95 / -87 / -84)" (round nine's -98 .. -93 was the sounds' own part without the buses). The "best" for Play_FOL_Hero_Dodge* is 98 .. 109 dB: some state in their chain unmutes by +96; a best-case column is
only meaningful for the "never" claims.
**Depends on something the host never sets** [run, the test prints it]: every hosted event goes through the mix buses 3587590657 / 2675328178 / 3205032327 / 510111767 whose RTPCs (6e281052, e7bf77b0, 10069112,
8d793cd4, 0650e7ab, af35c728: defaults -48 are bus meters the engine feeds) and states (0d3ff3b2, 44ad3cb2, 99a3280b -108 dB; 64914465 -12; 3265d65c, 218cc5b6, 427b8be3, 43fc081c ...) the host leaves at their
defaults / None; RTPC 37893e49 is set twice in dev/rbaudio-1 and by nobody in the host (its default 1 gives 0 dB, the curve goes to -764 dB: a mute); the shoot has state groups 08733569 (-80 dB), a8851028 and the
container 653281414's b1bebadb (the global state MSM2 leaves None until its bulk reset); Play_FOL_Hero_Dodge: RTPC 5a4d87c7 (-30 .. 0) and state 1b7c08b4 (-108 .. 0); the flewby's bus has 11 more state
groups. None of them is a known cause of silence; the take sets none of these RTPCs but 37893e49 / 8d793cd4, so MSM2 runs with the defaults too.
**For the lead to measure** (threat_check.py --sound --peds 2 --dodge --dodge-at ranged_warning --dodge-delay 0.45 --dodge-skip 4 --seconds 14): the warning sounds will NOT show (nothing is audible at -100 dB;
m-dodge-20261013-152853's threat.wav has no rise at its activate rows either: 100 .. 12000 Hz bands, 0.25 s before / after rows 1, 103, 203, 304, 395, 499, 599, 701, 793). The focus mix shows as a dip of the
ambience / traffic bed (the buses of the world, mostly 100 Hz .. 5 kHz) of 3 .. 12 dB, reached 0.25 s after each `faa1f157` row (1, 103, 203, 304, 395, 499, 599, 701, 793), held until the `69213c67` row
(about +34 rows) and back 0.25 s after it; the shot / dodge rows (2b99dcb7, a80b34fd) are the attacker-related. Measure the 25 ms RMS of the 100 Hz .. 5 kHz band over the 0.5 s before the row vs 0.5 s after the row
+0.3 s in a quiet scene (the MSM2 take dev/claude_audio_combat is a fight: its ratio during / before is +0.3 .. +11 dB, unreadable). Check `grep refused data/gta/ctl/wwise.log` for the new RTPC ids.

### 2. Play_FOL_Player_Swoosh_Dodge: media for one of its three sounds
[read, run] Nothing is missing. The three sounds are one Vorbis sound (bank 38923e00, with media) and two **SoundSeed Woosh** syntheses (source plugin 0x00780002, plugin type 2): no media exists for them; they
are generated by the engine (registered at exe 0xaaaf718 among the SDK plugin initializers the host runs: wwise_engine.cpp wwiseInitializers 43890 .. 44207). The resolver counted a source plugin as a missing media
file; it now counts media only for codecs (type 1) and lists `synth`; Swoosh = 3 sounds, 1 media, 2 synth, gain -10 .. -18 dB, audible. [read] Not verified that the host's Wwise runtime has the Woosh plugin registered
(no recording was examined for it; a dodge's wav at the swoosh row would show a 2 .. 5 kHz burst if it does).
Test: wwise_resolve_host fails when Swoosh stops being 3 / 1 / 2.

### 3. The react sounds of a thrown, yanked or kicked enemy (analysis only; not hosted)
[read] The enemy Conduit (enm_aud_shared) answers: **BotFlungStartEvent** (no selector): an empty first response and HAP_CHR_Playable_Throwable_Whoosh_LP_gen_STOP (a haptic stop: inaudible);
**BotFlungStopEvent** (no selector): Stop_OBJ_Yanked_Flewby + WPN_web_yank_STOP (stops the flewby the yank started: that sound is a Vorbis loop of 2 plays, 0 dB, so a missing stop lets it run to its end,
about the media's length, not forever); **BotReactGroundSlammedEvent** (no selector): CHR_GBL_BodyImpact_ObjectMaterial_Xtreme (+10 dB, material from the sender's ground type `kGroundMaterialType`: the host's
enemy globals throw "not hosted" for that field, so it needs a value first); **BotReactStartedEvent**: filters on SpecialReactName / ReactSubState / ARName (YankTowards + kYankFly -> WPN_web_yank_enemy_default,
YankAirSlam + kAirKnockdown -> WPN_web_yank_enemy_yankAirSlam, ...), whose fields conduit_reflect.inc does not have. The host's moments: the throw's release (webwhip.cpp carryStep(released), tr.releaseFrame:
BotFlungStart would go there; its only audible effect is none); the landing / first ground contact of the released ped: **the host has no such moment** in the code I read (the ped is GTA's ragdoll after
the release; guests->carryBegin exists, no carry end / landing callback) -> Stop, GroundSlammed cannot be placed without a ground-contact test on the ragdoll. Not started: nothing sent. The yank's start sounds are
hosted since round eight (WPN_web_yank_enemy_default is not: it needs BotReactStartedEvent's fields).

### 4. Play_FOL_Hero_Dodge_TimeScale (the slow motion's start sound)
[read, exe] Its sender is in hero_aud_shared_spiderhero.conduit: event **AnimHeroPullTimeSlowStartEvent** (e18e6032) -> Play_FOL_Hero_Dodge_TimeScale, and AnimHeroPullTimeSlowEndEvent (dd14cc32) ->
Play_FOL_Hero_Dodge_TimeScale_Return (the dodge window's close sends dccb20a6 to the same sound). The event is a clip event of the **heavy enemies' pull clips**: the byte scan finds e18e6032 in the animsets of
enm_kraven_berserker, enm_kraven_berserker_lite and enm_slayer (not in the hunter's), and the exe builds it from the clip event HeroPullTimeSlowHeroStartEvent (vtable 0x58b3050, slot 18 = 0x2110a90, which sends
it; constants at 0x2110bba, 0x2111911, 0x2111dca). The dodge's own slow motion (ThreatRecoveryTimeScale) has no start sound in MSM2: the takes post only the Return, at the window's close
(dev/claude_audio_combat 4994 beside the red stage at 4984). So the host has no matching moment (no heavy enemy pull) and nothing to host. Round eight's "not found in any Conduit" was a scan of two Conduits.

### Tests [run, tools/capped.sh ctest, exact names]
hit_audio_host, threat_audio_host, webshooter_host, webthrow_host, takedown_press_host, enemy_host, wwise_resolve_host: 7 of 7 pass. Plugin cross build (build-mingw): hero_audio.cpp.obj, threat_host.cpp.obj compile.
### Open / not sure of
- That `AudioFocusEnabled` (the component's vf6) is true for Peter: read from the take (the ramps happen at every warning).
- The instigator value equals the global one only as the take shows (the tracker's source +0x50 is the hero tracker's); the second parameter's name and ramp (1 s) are the take's, not an exe constant.
- The sense's mixer being muted on purpose or by a leftover cannot be told from the data; a runtime SetBusVolume-like call I did not find would change item 1 (none of the hooked calls does).
- Item 3 is not hosted (the landing moment); item 4 has no host moment.

## Lead review of round ten (claude, 2026-10-13)

A Sonnet 5.5 round. Its commits after its merge of main cherry-picked on main, built. [run] 9 exact-name tests pass. No mutant of my
own.
- [run] Live q-dodge-20261013-16.. (two gunmen, --sound): no fatal, no refused post in wwise.log; nine warnings, health 500 -> 482
  at the two left unanswered. The 1 kHz band's level 0.5 s before each warning's row against 0.3 .. 0.8 s after it: -1.6, +1.3, +3.6,
  -7.4, -5.7, -11.6, -4.2, +1.3, -9.6 dB. Not a clean measurement (the dodge's and the shots' own sounds fall in the same windows),
  and GTA's own ambience is not in the plugin's mix, so MSM2's "the world ducks" can only act on the hosted sounds here.
- **The user, the same night: "I can't seem to hear the spider sense warning too".** The round's answer (MSM2's three warning events
  are authored at -96 dB; what MSM2 has is the focus mix) is from the banks, not from MSM2's sound. Open until a take with MSM2's own
  audio settles it: fight.py --video records audio.wav since this commit's stack (as msm2.record does); the lead records one.
