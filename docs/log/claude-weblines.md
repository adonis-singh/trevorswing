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

## Round two (2026-10-12): the cine webs read in the exe, ported and hosted; the stand-in deleted

Brief: MSM2's cine webs in finishers in place of round one's straight ropes; settle the trailing released strands. Everything is in docs/re/melee-weblines.md
(sections 4 to 9); this is the short account.

Mechanism (exe)
- The hero's AnimSpawnActorManager (0xad69160; handler 0x3bbff0, spawn callback 0x3bb8c0, entry setup 0x3bc820, per frame 0x3bd130 / 0x3bd960, behaviours 0x3bc380)
  spawns `prop_web_1.actor` at the hero's transform, attaches it to him, plays the event's driver of the prop's animset at the hero clip's phase (MatchParentTiming
  defaults to 1, init 0x20ff7d0) and destroys it at the hero's state change or when the driver is over (both behaviours default to Destroy, 0x20b530 / 0x20b570).
- The prop's SyncedAnimPropAlign (0xc24ec50 on ProceduralJointAlign 0xc1e2870): per joint a matrix that takes it from where the hero clip has the guest (the guest
  participant's sync locator) to where the guest is, blended by a weight that is the joint's place along web_1 -> web_46 (0 on the hand, 1 at the guest); job
  0x32664b0, applied to the listed joints' model matrices by 0x2b12ce0. Hex-Rays drops the auto weight's branch and shows 0x3265ac0 (a degenerate basis rebuilt
  and made orthonormal) as empty: both read from the disassembly; the first oracle run found the second (2,879 of 20,000 mismatching on scaled rows).
- The strand's 47 joints sit side by side under one parent and the clip moves each: the visible shape, the letting go and the disappearance (joints folded into
  the hand, then scaled to 0) are all the clip's.
- Corrected from round one: Kill_v23's second pair does not end on the guest but on the floor on either side of him; the first pair ends at the guest's shoulders,
  not the chest. Released web lines live 1 s (YankRopeConfig's ReleaseDropTime), not 2 (the 2 s are the WebShooterLine component's own timer).

Done
- port/include/msm2/prop_align.h, port/anim/prop_align.cpp: Init, BlendStep (0x3265520), BlendOut (0x3266290), RowLengths (0x40e0a0), FixBasis (0x3265ac0 with
  0x3128b70 and 0x3127690), Process (0x32664b0), Apply (0x2b12ce0). tests/anim/prop_align_oracle.cpp.
- gta/plugin/src/msm2host/cineweb.{h,cpp}: CineWebSpawnsOf (the hero clip's AnimSpawnActorEvents of a cine web actor), HostCineWebs (the prop's model, animsets,
  align data and clips from the install on first use; spawn, phase, end; the clip through the pose VM; the ported align; the strand's points in MSM2 world).
- The stand-in is deleted in the same commit: melee_weblines.{h,cpp} no longer make a rope of an AnimSpawnActorEvent (`cine`, kCineWebSeconds, IsCineWeb gone).
- Wiring, small edits to shared files: ported.cpp (include, the HostCineWebs member beside meleeWebEvents_, its reset, meleeWebFrameStep takes the hero's
  instance and dt and feeds the spawns, Output::cineWebs at the output), traversal.h (Output::cineWebs), melee.h / melee.cpp (HostMeleeSynced::propAlign: 0x36a0940,
  0x36a0c00, the placed transform, 0x36a0db0), host.h / host.cpp (webFrame passes the strands; none on the handed-back path), webdraw.h / webdraw.cpp (a strand built as
  the web line tube; its `_webs.csv` row has kind -1), engine/CMakeLists.txt, tests/host/CMakeLists.txt, port/anim/CMakeLists.txt, tests/anim/CMakeLists.txt.
  Not touched: wam.*, world.*, enemy.cpp, webwhip.*, anim/graph_data.py, PENDING.md (the finisher row still says "web lines not done": the lead's to change).

Tests (all through tools/capped.sh, `ulimit -c 0`)
- prop_align_oracle: 1,000,000 components, 9,000,000 checks, 0 mismatches (2.6 s); hand mutants at 300,000: 247,237 / 219,904 / 94,897 mismatches.
- melee_weblines_host: 35 checks, all ok (numbers in the doc, section 8).
- Unchanged and passing after the wiring: melee_manager_host, enemy_host, webropes_host, webdraw_host, finisher_feel_host, swingkick_kickweb_replay,
  webline_events_oracle. TrevorSwingCore.dll links in build-mingw.
- Import and bake times: none added; a prop actor's first use reads its model, animset and clip from the install (the whole test, two actors and seven clips
  with the hero's and the hunter's, runs in 0.05 s).

MSM2's take (dev/finisher-feel-3, Kill_v23 at 109.2 .. 113 s; at 30 frames a second, 32 frames across the stretch and every frame of 110.33 .. 112.10 s looked at): first pair 110.40 .. 111.30 s from
both hands to the enemy's shoulders (short, then long slack loops, then taut as he is pulled up, then short remnants), nothing at 111.33 .. 111.40 s, second pair
111.47 .. 111.90 s straight down from his hands to the ground beside the enemy, nothing from 111.93 s on and nothing trailing afterwards. Kill_v25 at 65.5 s: the
released web lines do hang from the enemy's head for a moment (MSM2's rope release).

MSM2's: the align (ported, oracle), the clips and their sampling, every datum read from the install, the manager's locator and placed transform. Read and hosted
without an oracle: the spawn manager's rules (spawn at the event, phase, end). Ours: the tube instead of the skinned model and its end cones; the driver as its one
clip; the prop on the hero's actor matrix; not drawing a folded or zero-scaled strand; the ped's body where the hunter's baked clip has it.

Not in a game: nothing here ran in GTA or MSM2. Not done: Kill_v6's prop webs (AnimPropActionEvent, SyncedAnimWebShow / Hide), still unread; a READY side by
side; the other cine web moves were not posed one by one.
Machine: load was 30 at 23:43 (other workers' builds); this round's own builds were -j 6 / -j 4 and its tests seconds long.

## Lead review of round two (2026-10-12 late)

Rebased on main 3734f4e97, whole tree built. prop_align_oracle: 1,000,000 components, 9,000,000 checks, 0
mismatches; three mutants of mine (the side minus weight reversed, the weight's upper clamp dropped, the blend left
off the translation's z) give 756,370 / 279,618 / 775,194 mismatches. melee_weblines_host and the eight host tests
round it pass.
Live (the kept GTA, the plugin of this branch; five finishers, the move is random): cw1-20261012-235154 Kill_v20 drew
cine strands on 221 frames (386 rows of kind -1, 47 points, radius 0.01235): a strand from Trevor's hand to the ped
through the opening, slack and curved while he goes up, gone by the slam; no rope hangs after the move. Kill_v24
(twice) and Kill_v15 drew none, Kill_v16 its kind-5 lines; no fatal in any. Kill_v23 itself did not come up.
What is off: the strand is drawn several times thicker than MSM2's (dev/finisher-feel-3 110.5 .. 111.9 s: thin
braided strands, about a finger's width or less at the same distance; ours reads as a white band in the close-up).
The radius is the farthest vertex of the strand's mesh, drawn as a solid tube; MSM2 draws the textured model. Round
three: the visible thickness (the material's alpha, or measured on the take's frames against a known length).
