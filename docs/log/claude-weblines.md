# claude-weblines

## Round one (2026-10-12): the web lines of hosted melee moves

Brief: finishers and combo moves show Spider-Man's webs in MSM2 and nothing on the host. Recon in docs/re/melee-weblines.md.

Findings
- Three mechanisms, not one. Kill_v25 and ~230 combat clips use StartWebLineEvent / StopWebLineEvent (the hero's WebLineEventManager, which the melee manager adds at every move's
  start, init 0x1031e60: template = first target, synced 1). Kill_v23 and Kill_Air_To_Ground_v1 use AnimSpawnActorEvent of the cine web prop (prop_web_1.actor, driven by the clips
  kill_v23_spiderman_web01 .. 04); Kill_v6 uses AnimPropActionEvent props. Kill_v23 has no StartWebLineEvent (brief's premise corrected).
- web_1 of each `_web0N` clip tracks one of the hero's hands (01 RT, 02 LF, 03 LF, 04 RT), the strand extends 0.5-1.7 s (01, 02) and 1.6-2.1 s (03, 04).
- ParticipantType defaults to kGuest1 (vf10 0x20f5470 stores 1 at +0x28).

Done
- melee_weblines.{h,cpp}: HostMeleeWebLines (the ported manager over the host's WebRopes), MeleeWebEventsOf / ClipMeleeWebEvents (events from the install at run time),
  the cine web stand-in. Wired in Ported (component start / end from HostWam, events by the hero clip's clock, line batch, hand-back).
- Small edits to shared files: port/assets/assets.cpp (ClipEvents keeps the payload of the three event types), port/include/msm2/ledge.h (RefLookup::joint, default false),
  gta/plugin/src/msm2host/{traversal.h (World::pedBone, default false), world.h/.cpp (GtaWorld::pedBone: MSM2 locator -> GTA bone), webropes.cpp (EntityJoint asks RefLookup::joint),
  wam.h/.cpp (WebLineEvents returns a handle and records starts / ends), ported.cpp}, engine/CMakeLists.txt, tests/host/CMakeLists.txt.
- tests/host/melee_weblines_host.cpp: 24 checks (numbers in the doc, section 6). Ran with melee_manager_host, webropes_host, webdraw_host, finisher_feel_host, enemy_host,
  swingkick_kickweb_replay: all pass. The plugin objects (world, ported, melee_weblines) compile in build-mingw.

MSM2's: the manager, its events, the locations, ropes (width, sway, cone), rope kind / hand slots, the release and the 2 s death. Ours: the cine web (straight rope, hand to chest, 1.0 s),
the ped joints (GTA bones for MSM2 locators), the guests = the melee manager's targets, events fired by the clip's clock, no HeroWebFireEvent.

Not in a game: nothing here ran in GTA. Live checks: lines appear at the right moments from the hands; whether GET_PED_BONE_COORDS follows the synced ped (it plays GTA clips);
the ropes' look against the take (thin cine strands vs rope kind 5); no double web with the web whip's own line (webwhip.*) in Kill_v6.
Missing: the cine web actor (Rig of prop_web_tip_cine.model + `_web0N` clips + SyncedAnimPropAlign), hero-joint locations (59 + 4 events), Kill_v6's prop web, the yank / kick-throw clips'
lines through this manager (they are HostSyncedThrow's), RopeConfig assets of the combo clips.

## Lead review of round one, and the first live look (2026-10-12)
Rebased on claude-phase1 (main feb00de04 plus the hero's scaled clock, the bake's whip perk classes and
combat_check --back). Through tools/capped.sh: melee_weblines_host 24 ok, melee_manager_host 50 ok / PASS,
finisher_feel_host 67 ok / PASS.
Live (plugin from this branch, clean plaza, twelve finishers fin-web-20261012-2053..2056: Kill_v13 x3, v11 x2, v17 x2,
v6, v23, v20, v16, v15; every ped dead, no fatal): combat_webs.csv has web rows in the two Kill_v17 runs (197 frames
each) and the Kill_v23 run (222 frames), none in the others. Kill_v23 (fin-web-20261012-205520), the 28-frame sheet
looked at: white strands run from Trevor's hands to the ped's chest while he flips and pulls in, more strands at the
slam; released strands trail to the ground beside the pair and thin strands still hang from his hand to the floor for
about two seconds after the move (the manager's 2 s death after release). So the finisher is no longer web-less; the
strands are the rope look (ours for this move, where MSM2 plays the skinned cine web), and the dangling released ends
want a look against MSM2's take before this is shown as done. Kill_v25 (the hosted StartWebLineEvent family) did not
come up in the run.
