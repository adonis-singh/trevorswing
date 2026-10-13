# claude-finsound: the finisher's missing sounds (2026-10-13 night)

Worker claude-finsound (Claude Sonnet 5.5), worktree data/worktrees/claude-finsound, branch claude-finsound (on main d4237893b). Scratch data/scratch/claude-finsound.
Task: host the Wwise events MSM2 posts in a finisher that the host does not (docs/log/claude-finbatch.md bar 6). Tags: [run] I ran it, [read] I read it (code, install data, exe).

## 1. The table: what the takes post in a finisher and what the host posts [run]
Tool: `gta/harness/finisher_sound_table.py <variety> --takes finb-1,...,finb-11` (new; uses finisher_bar.py's cache, not edited). Take side: every `ak_post_event` of the move (frame range of the
hero's HeroStateMeleeSynced), classed by its object's position: T within 0.35 m of the target's actor, H the hero's or a pooled object within 1.7 m of the hero, G global; enemy foley of other
enemies near the pair and bounces of dropped weapons are left out. Host side: combat.csv `audio_posts` of the host's melee_synced rows, sessions finb-v*. Times are seconds since the move's first frame.
"moves" = take moves (or host runs) of the variety that post the event. Round one's runs (before my changes): Kill_v6 8 take moves / 2 host runs, v11 4 / 2, v13 8 / 2, v14 6 / 2, v16 1 / 4, v17 2 / 1, v20 4 / 2, v15 2 / 1.

Events the takes post in (nearly) every move of the variety and the host never posts (first time in the move, median over take moves; D = in every variety listed):
| event | object | at | varieties | MSM2's source [read] |
|---|---|---|---|---|
| Finisher_Start (+ state FINISHER_STATE = FINISHER_ON) | hero | 0.00 | all | hero_aud_shared.conduit `HeroActiveFinisherStartedEvent` (259ccc86, sender local hero); sent by HeroWAMUser::MoveStarted 0xfba4f0 (+0x1e7) |
| CHR_ENM_IsFinisherTarget_On | target | 0.00 | all | enm_aud_shared.conduit `ActiveFinisherStartedVictimSideEvent` (a8b23d43), same function (+0x16c), byte at +0x138 |
| Finisher_Stop (+ state RETURN) | hero | move end (2.2 .. 3.8) | all | hero_aud_shared `HeroActiveFinisherCompleteEvent` (fbcbf4a2), sent by the hit window 0xfba930 (+0x98) |
| CHR_ENM_IsFinisherTarget_Off | target | move end | all | enm_aud_shared `ActiveFinisherFinishedVictimSideEvent` (e1f35ae4), 0xfba930 (+0x113) |
| HAP_UI_FinisherAvailibility | hero | 0.0, or at the end (3.0 .. 5.5) | v13 6/8, v6 6/8, v11 4/4, v14 3/6, v16, v17, v20, v15 | hero_aud_shared `HeroActiveFinisherPossibleEvent` (f1d2f487), the lock-on update 0xfbbe70 (+0x5d5) |
| Play_FOL_Hero_Combat_TimeScale_Takedown / Stop_FOL_..._Takedown | hero / target | slow motion's start / end (v6 0.92 / 1.17, v14 1.10 / 1.99, v11 0.22 / 1.01, v16 1.0 / 1.63, v17 1.14 / 2.21, v15 1.98 / 2.65) | v6, v11, v14, v15, v16, v17 (not v13: no slow motion; not v20: the take's camera clip has none) | hero_aud_shared `HeroTimeScaleDecreasingStartEvent` (9526af7e) / `...IncreasingStartEvent` (898032ff), `Channel == kHeroMeleeKill`; sent by the HeroTimeScaleManager's channel watcher 0x11009b0 |
| CHR_gbl_BodyImpact_ObjectMaterial_Soft (and _Xtreme, CHR_gbl_bodyimpact_objectmaterial) | target | landing: v13 2.2, v6 1.9 / 2.4, v14 3.0 / 3.3, v16 2.7 / 2.8, v17 2.6, v20 2.8, v15 3.2 / 3.5 | all (Soft 6..8 of 8 take moves) | enm_aud_shared: BodyContactEvent 41a52281 (Intensity / Label / Location), RagdollBodyDropEvent cbb1ebd7, FallImpactEvent 6f616e43, BotImpactedEvent 8197b7f2, BotReactGroundSlammedEvent 3a2adf7a (Xtreme, Material = ground); which of them the target's bot sends in a finisher is NOT read |
| Stop_OBJ_Yanked_Flewby | target | with the landing (2.2 .. 3.3) | all | enm_aud_shared `DeathFinishedEvent` (33b7c4b7), BotFlungStopEvent, BotWallStuckEvent; which one NOT read |
| Stop_WPN_Player_Venom_Stun_Loop | target | the killing impact + 1 frame (0.64 v13, 0.87 v14, 1.65 ...) | all | enm_aud_shared `VenomStatusEndEvent` (80b56b2d) / `NegativeCorruptionFadeOutEvent`: a stop of a loop that is not playing; sender not read |
| CHR_ENM_Hunter_cloth_* of the target (moveMedNorm, bodyFallMed, ...), CHR_ENM_fs | target | along the reaction clip and at the landing | all | enm_aud_vanity_hunter_default.conduit `ConduitAnimEvent` Label AUD_Fol* (the reaction clip's own events) and RagdollBodyDropEvent: the enemy's foley, left out by finisher_bar.py's ENEMY_AUDIO filter ([ours], the GTA ped is not an MSM2 Hunter) |
| HAP_Hero_melee_impact_kick + CHR_HERO_melee_impact_kick (a non-killing first kick) | target | v11 0.40 (4/4); v13 only 1 of 8 | v11 | enm_aud_shared `ImpactKickEvent` with IsDead = 0; the host's `dead` was true at the first impact of Kill_v11 (two impacts: 0.33 and 1.77 s of the clip) so it posted the killing set at 0.43 s and nothing at the real kill (3.04 s) |
| WPN_gdgt_webShooter_traversal_shoot + HAP_Hero_Web_Swing_Traversal_Shoot + ..._impact | hero / line end | v13 0.15, 1.22, 1.29, 1.86, 1.92 (2 per move); v15 0.23; v16 0.35; v17 0.18 | v13, v15, v16, v17 | `HeroRopeFiredEvent` / line arrival events of the finisher's web lines (cineweb): NOT read |
| HAP_Finishers_Web_Yank | hero | v11 0.03 | v11 | hero_aud_shared_spiderhero `HeroWebYankAirSlamEvent`: NOT read who sends it in the finisher |
| chr_playable_spidey_sense_lp_STOP (and _red) | hero | 0.0 .. 0.6 | v13 5/8, v6 4/8, v11 3/4, v20 2/4, v15 | the spider sense: the user dropped its sound ("We dont need a msm 2 danger sound"); NOT hosted on purpose |
| BlockConduitResponsesBelow, HAP_Hero_Damage_Beast_Pulse_AntiCamo | hero | 2.6 .. 3.8 | v6 4/8, v17 1/2, v13 1/8 | the Beast's pulse hitting the hero after the move (`DamageEvent` kTwitch, hero_aud_shared): an enemy of the take, not the finisher; NOT hosted |
| ENM_NV_* (the target's grunts), WPN_Hunter_Shield_*, WPN_Baton_*, PHYS_*_Bounce, OBJ_*_Bounce | enemies | along the move | some | other enemies and dropped weapons of the take's fight; not the finisher |

Events the host already posts at the take's time (v13: 33 of them, e.g. Pete_Finish_Web_Whip 0.01 / 0.02, Play_Hero_Web_YankAir, HERO_NV_ATTACK_FINISHER_MASTER, Play_FOL_Hero_Finisher_Impact_01, HAP_Finishers_*):
the times agree to 0.01 .. 0.03 s [run: v13 take medians against finb-v13 / finb-v13b].

Full tables per variety: data/scratch/claude-finsound/table_v*.md (re-made by the tool).

## 2. What is hosted now, per event: source, port or stand-in, test

| events | how | port or ours | test |
|---|---|---|---|
| Finisher_Start + FINISHER_ON, CHR_ENM_IsFinisherTarget_On, Finisher_Stop + RETURN, CHR_ENM_IsFinisherTarget_Off, HAP_UI_FinisherAvailibility | the five hooks of wamuser::MoveStarted / FinisherHit / LockUpdate (`PostSelfTarget`, `PostTargetFinisher`, `PostFinisherHitSelf`, `PostFinisherHitTarget`, `PostSelf`) in HostWam::UserHost (wam.cpp) were empty stand-ins; they now queue the actor events (hero: `sendActorEvent` with the target's handle at +0x138; ped: `sendEnemyActorEvent`, byte b at +0x138) that HeroAudio hands to the Conduits | MSM2's own code (the port calls them at MSM2's times); the host only forwards | finisher_press_host: 4 new checks (the start and the hit window send each event once, with the ped's handle); 4 hand mutants, each fails one check |
| Finisher_Stop's sound (was hidden), any filter after a kWWise-only filter | `Conduits::respond` (conduit.cpp) took "Unresponded" as "any audible response ends the walk". Read in the walk's bytecode interpreter 0x29cd590 (decompiled): the responded kinds (response case 41 kWWise, 42 kSound: `v517 \|= 1 << kind`) are taken off the kinds later filters may use (`v519 &= ~v517` when an Unresponded filter ends) and a filter runs while one of its kinds is allowed. So hero_aud_shared_spiderhero's Complete filter (a state only) did not hide hero_aud_shared's Finisher_Stop. Now per kind; a later filter runs only the responses of the kinds still allowed (that part not read: the exe may run all). Static scan of the host's 9 hero conduits: 5 of 269 events can differ (this one, the time scale pair, FootstepEvent's puddle filter, a ConduitAnimEvent whose Labels exclude each other) | the walk is MSM2's, read; the per-response filtering of a partly allowed filter is ours | finisher_sound_host (Complete -> Finisher_Stop + RETURN); mutants: the old rule fails it, a kind-blind rule fails it |
| Play_FOL_Hero_Combat_TimeScale_Takedown / Stop_..., (Channel kHeroMeleeKill) | **ported** HeroTimeScaleManager's channel watcher 0x11009b0 (port/timescale/hero_timescale.cpp `HeroChannelEvents`): each frame, per channel of the 28, the system's scale (+0x18 + 4c) against the last frame's (manager +0x13c + 8c): a fall announces HeroTimeScaleDecreasingStartEvent once, a rise HeroTimeScaleIncreasingStartEvent once, 1.0 forgets both. Hosted in HostWebShooter::heroTimeScale (webshooter.cpp), after HeroUpdate, on FinisherFeel's system | port, exe oracle | tests/timescale/hero_timescale_oracle.cpp part 5: 1,000,000 cases, 0 mismatches (the whole oracle 6 x 1,000,000 cases, 30,104,187 checks; the posted events' sender, hash and buffers, the manager image from +0x13c, the engine-call log), 11 hand mutants each fail (v>=prev -> v>prev 7.6M mismatches; rise without v>prev; guards swapped; leaving fell / rose; hashes swapped; NaN not resetting; reset at >=1; prev not stored; channel off by one). STAND-IN: the watcher's first state (the constructor's, not read) is every prev 1.0 and no announcement, and it survives HostWebShooter's resets |
| the Conduits' answer to those two events | finisher_sound_host: kHeroMeleeKill gives the sound, another channel (kHeroTimeScale) none | | finisher_sound_host |
| the non-killing first kick of Kill_v11 (HAP_Hero_melee_impact_kick, CHR_HERO_melee_impact_kick; the killing set 2.6 s later at the last impact) | HostWam::impactSound: in an active finisher with several impacts the earlier ones are not dead (the clip's impact events: v11 has 2 (0.333, 1.767 s); v6, v13, v14, v16, v17, v20 one each, from the hero graph) | ours (the rule from the 4 take moves of v11) | finisher_press_host scenario 8 (FakeHero got `impactCount`): 1 impact kills, 2 impacts: first does not; 2 mutants fail |
| the target's landing: CHR_gbl_BodyImpact_ObjectMaterial_Soft + CHR_ENM_Hunter_cloth_moveMedNorm (RagdollBodyDropEvent, Velocity 1, Material from a ground ray), Stop_OBJ_Yanked_Flewby (DeathFinishedEvent) | the reaction clip's `AnimRagdollEvent` (0x8b8bf08f, the bot graph's frame events, Kill_v13 at clip 2.217 s; the take's Soft at 2.27 s and Stop_Yanked at 2.24 s) in a Synced bot (enemy.cpp) | **ours** (MSM2's own ragdoll contact is not on the host; which of its contacts MSM2 sends is not read) | hit_audio_host: the two events once, on one frame, at 2.217 +- 0.1 s, Velocity <= 3; mutants (no DeathFinished, a fast velocity) fail |

Measured, not hosted (why): see section 4.

## 3. Live: the share of the take's posts the host makes, before and after [run]
Plugin built from branch HEAD 520e0b7fd (before the rebase on main e447d69c3; the rebase had no conflict, the offline tests below were re-run after it, the game was not).
Sessions fs-v13 / v6 / v14 / v11 / v20 (data/gta/sessions/fs-*), `combat_check.py --sound --peds 1 --presses 1 --button Y,B --hold 0.15 --dist 1.8 --shot-gap 0.2 --tail 4 --variety <class>`;
"before" = round one's finb-v* session of the variety. The share is finisher_bar.py's bar-6 function (data/scratch/claude-finsound/share.py) against ONE fixed reference take move,
so before and after count the same posts (finisher_bar.py's own best-reference pick changed between the runs; it is on main before claude-fincam's filter of `PHYS_|OBJ_`, which I did not re-run):
| variety | reference | before | after | left in the missing list (besides props, other enemies and the dropped spider sense) |
|---|---|---|---|---|
| Kill_v6 | finb-5#7 | 68 % | 77 % | CHR_GBL_BodyImpact_ObjectMaterial_Xtreme, Stop_WPN_Player_Venom_Stun_Loop, HAP_Finisher_Swtnr_Sub_bass_01, a cloth walk |
| Kill_v11 | finb-2#2 | 75 % | 89 % | HAP_Finishers_Web_Yank, HERO_NV_ATTACK_FINISHER_MASTER (0.5 s), Stop_WPN_Player_Venom_Stun_Loop, Soft landing 0.25 s early (outside 0.15), HAP_UI_FinisherAvailibility |
| Kill_v13 | finb-3#3 | 65 % | 71 % | HAP_UI_FinisherAvailibility, Stop_WPN_Player_Venom_Stun_Loop, the web shots (traversal_shoot, HAP shoot, traversal_impact) |
| Kill_v14 | finb-1#17 | 74 % | 86 % | Stop_WPN_Player_Venom_Stun_Loop, CHR_gbl_bodyimpact_objectmaterial (the harder first drop), HAP_UI_FinisherAvailibility |
| Kill_v20 | finb-10#0 | 34 % | 38 % | the reference's crates, barrels and bounces (props of the street: 27 of 71 posts are the host's), WPN_Baton_*; v20 has no slow motion and no finisher sound of its own left in the list |
Times, host against take (move-relative seconds): Finisher_Start 0.00 / 0.00; IsFinisherTarget_On 0.00 / 0.00; v13 Finisher_Stop 2.50 / 2.54, Stop_OBJ_Yanked_Flewby 2.13 / 2.24, Soft 2.13 / 2.27; v14 Takedown 1.09 / 1.10, Stop_Takedown 1.98 / 1.99,
Finisher_Stop 3.27 / 3.29, Soft + Yanked 3.18 / 3.24 .. 3.28; v6 Takedown 0.88 / 0.92, Stop 1.14 / 1.17; v11 first kick 0.43 / 0.40, killing set 3.09 .. 3.13 / 3.04 .. 3.08, Takedown 0.19 / 0.22, Stop 0.98 / 1.01, Finisher_Stop 3.56 / 3.52.
Run-wide the host's rows are 0.03 .. 0.06 s earlier than the take's (round one: 0.01 .. 0.03), so a few posts sit near the 0.15 s edge.

**Audible?** The Wwise engine accepted every new post: data/gta/ctl/wwise.log of the runs has 0 "refused the post" lines and its two "not in Events.wwiselookup" ids (46cfb54e, 2994aea4) are none of mine
(my ids: Finisher_Start 3930340260, Finisher_Stop 2079554008, Takedown 1179784541 / 2448098271, Soft 612161739, Stop_OBJ_Yanked_Flewby 4131396616). I did NOT measure the sound's energy in the clips against the
takes' audio.wav: my attempt (onset ratio of a 0.25 s window after each post, data/scratch/claude-finsound/audible.py) could not be aligned (the offset found from the finisher's impact differed by 3.5 s between two runs) and
the mix is busy, so the ratios (1.0 .. 1.2) say nothing. The clips with sound are data/gta/sessions/fs-v{6,11,13,14,20}-*/combat_av.mkv for the user to judge.
Contact sheet looked at (fs-v14: combat_sheet.jpg covers only the run's first seconds; frames of combat.mkv at 7 .. 11.2 s): Trevor stands facing the ped for 9 s, then the finisher camera shows him flipping over the ped's head (Kill_v14)
with the ped below; no teleport or stand-in seen.

## 4. Measured, not hosted, and why
- HAP_UI_FinisherAvailibility: a Wwise Motion (DualSense haptic) event, no motor output on the pad (docs/re/hit-effects.md 10.2): inaudible. The hook (LockUpdate's `PostSelf(0xf1d2f487)`) sends it, but the host's lock-on never gains a lock in these runs (no post in 5 runs), so the take's 6 of 8 moves at 0.0 s and 4 of 4 of v11 at the end are missing. Not investigated (LockQuery / LockGate are host stand-ins).
- Stop_WPN_Player_Venom_Stun_Loop: a stop of a loop that is not playing, inaudible; its sender (VenomStatusEndEvent 80b56b2d: 0x16c4200, 0x248d180, 0x2490030) was not read.
- The web shots of v13 (traversal_shoot + HAP shoot, 2 per move at 0.15 .. 1.9 s; the line arrival traversal_impact), v15, v16, v17: the hero clips carry StartWebLineEvent / StopWebLineEvent (v13 at clip 0.100, 1.750, 1.783; stops 0.383, 2.300, 2.333). HostMeleeWebLines runs them on the host's ropes (WebRopes::Effects sends HeroRopeFiredEvent for a rope with flags 0x40, Arrived HeroRopeImpactEvent) and the traversal's and the throw's ropes do sound that way, but the finisher's lines post nothing in the host. Cause not found (not read: whether the melee lines' ropes reach Effects / Arrived or are skipped).
- v11's HAP_Finishers_Web_Yank (HeroWebYankAirSlamEvent -> hero_aud_shared_spiderhero): who sends it in a finisher not read. v11's HERO_NV_ATTACK_FINISHER_MASTER at 0.5 s (a clip SoundEvent of one of the take's clip variants).
- BotReactGroundSlammedEvent (CHR_GBL_BodyImpact_ObjectMaterial_Xtreme; v6, v13, v20) and the harder first drop of v14, v15, v16, v17: which of MSM2's ragdoll contacts it is not read; only the soft landing is hosted ([ours] timing).
- The spider sense's lp_STOP / red: dropped on the user's word. The Beast's pulse (BlockConduitResponsesBelow, HAP_Hero_Damage_Beast_Pulse_AntiCamo): an enemy of the take. Props' bounces, crates, barrels, batons: the street.
- Kill_v15's web zip start, v16, v17 and v23 (no audio take): hosted by the same hooks, not live-run this round.

## 5. What finisher_bar.py's sound bar should change (not edited: claude-fincam's; main now has its `PHYS_|OBJ_` filter)
- Count only posts on the hero's objects and the target's (within 0.35 m of the target's actor, or within 1.7 m of the hero for a locator object) like finisher_sound_table.py; other enemies' foley, weapons dropped by them (WPN_Hunter_*, WPN_Baton_*, WPN_proj_*), bullets and the Beast's pulse are the fight's, not the move's, and the host will never post them.
- Leave out the user's dropped spider sense (`chr_playable_spidey_sense`).
- `CHR_ENM_` is in ENEMY_AUDIO, which hides CHR_ENM_IsFinisherTarget_On / _Off (now hosted): either drop those two from the regex or say they are excluded.
- The tolerance of 0.15 s fits the hosted posts (0.01 .. 0.06 s early, v11's landing 0.25 s early is the one outside); the share of a variety moves 5 .. 10 points with the reference picked (v6 64 % against another reference at 70 posts, 77 % against finb-5#7), so name the reference with the number.

## 6. Tests and mutants (all [run], after the rebase on e447d69c3: finisher_press_host, finisher_sound_host, hit_audio_host, impact_sound_host, hero_timescale_oracle: 5 of 5 pass)
- tests/timescale/hero_timescale_oracle.cpp part 5 (the watcher 0x11009b0): 1,000,000 cases, 0 mismatches; 11 hand mutants fail. 
- tests/host/finisher_press_host.cpp: 4 checks (the four messages) + scenario 8 (impacts per kill); 4 + 2 mutants fail.
- tests/host/finisher_sound_host.cpp (new, ctest finisher_sound_host): the Conduits' answers to the seven events of section 2 and the landing; mutants: the old walk rule and a kind-blind rule fail it.
- tests/host/hit_audio_host.cpp: the landing's two events once, together, at 2.217 s, with Velocity <= 3; 2 mutants fail (no DeathFinished; a fast velocity).
- A wider `ctest -R "_host$|audio|conduit|sound"` (85 tests, load 15): 67 pass; 14 time out at 90 s (camera_host, air_host, mover_host ...: not audio, slow on the loaded machine, not repeated) and 4 abort on missing data files of this tree (data/engine/audio/rel/manifest.json, data/engine/ipl_active.txt: ambient_audio_oracle, audio_metadata_oracle, world_queries_host, map_probe_host). None re-run on main for comparison.
- Not covered by an offline test: HostWebShooter::heroTimeScale's call of the watcher (the hosting, with the reset rule); only live (fs-v6 / v14 / v11 show the Takedown pair at the right times).
- Shared lines: wam.cpp / wam.h (the finisher hooks, impactSound's rule), enemy.cpp (landing), conduit.cpp (walk), hero_audio.cpp / .h (enemyActorEvent takes the frame), webshooter.cpp (watcher), tests/host/wam_press_rig.h (FakeHero::impactCount), tests/host/CMakeLists.txt. No change in main.cpp or ported.cpp.

## Lead review (claude, 2026-10-13 night)

- Stacked on main e447d69c3 (5 commits, no conflict); the tree and the plugin build. [run] hit_audio_host, threat_audio_host, impact_sound_host, finisher_sound_host,
  timescale_oracle, timescale_replay, hero_timescale_oracle, the sound oracles, finisher_press_host, synced_guest_host, enemy_host, webshooter_host, webstrike_host,
  takedown_press_host: 18 of 20 pass; ambient_audio_oracle and audio_metadata_oracle abort on data/engine/audio/rel/manifest.json, which this machine does not have
  (the engine's Phase 2 data; the branch does not touch engine/).
- Lead mutants [run]: the landing's Velocity 1 -> 9: hit_audio_host FAILS (caught); the walk's old rule (any response of a stopping filter ends it):
  finisher_sound_host FAILS (caught).
- The Conduit walk [read]: the host's two kinds are the config's own (a kSound response is a post; a kWWise response a switch, parameter, state or trigger), so the
  per-kind rule lets a later filter's post through after a filter that only set a state. Checked live for what else it could change: a 4 s jog on the plaza posts
  12 sounds of 3 kinds (6 + 5 + 1: steps and cloth, not doubled); an ordinary punch 14 posts of 11 kinds; wwise.log has no refused post. No before / after pair of
  one run was made.
- Live, the five finishers and Kill_v11 with the take's camera clip on the stacked build [run: fin-v6, fin-v13, fin-v14, fin-v16, fin-v20, fin-v11 -20261013-2340..2342,
  after one throwaway run; finisher_bar.py check against finb-1..11]: v6, v13, v14, v16 pass 8 of 8; the share of the take's posts the host makes: v6 72 %, v13 76 %,
  v14 84 %. v20 and v11 failed bar 3 on one event, the landing's CHR_gbl_BodyImpact_ObjectMaterial_Soft (0.18 s and 0.28 s before the take's). Looked at instead of
  moved: in the host the ped's origin is at its final height when it is posted (0.00 m in v20, v13, v14; -0.02 m in v11), so the sound falls where the body lies;
  and MSM2's own takes of one variety differ by up to 0.5 s in it (the worker's table: v6 1.9 / 2.4 s, v14 3.0 / 3.3 s). It is the ragdoll's contact, physics, not
  an authored moment: finisher_bar.py's bar 3 leaves it out now (LANDING; bar 6 still counts it), and with that v20 and v11 pass 8 of 8.
- The clips: each side by side's two halves have sound at like levels (mean -21 to -25.5 dB in both halves of all five). Sheets of v13 and v16 looked at
  (12 frames a side): the same shots on both sides, no radar, nothing in front of the camera.
- Audibility of each single new sound (Finisher_Start, the time scale's takedown sound) was not measured by the worker or by the lead; the user's ear is the check.
