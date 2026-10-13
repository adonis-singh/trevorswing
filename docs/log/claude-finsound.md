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

## 2. What I changed
(filled as the work goes; see the sections below)
