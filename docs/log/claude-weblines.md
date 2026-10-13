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

## Round three (2026-10-13): the strand's thickness, the stealth takedown's web blanket; Kill_v6 looked at

Brief (lead): the strand reads as a white band; the ground stealth takedown has no web on the downed enemy; Kill_v6's prop webs if time is left. Details in
docs/re/melee-weblines.md section 10.

1. Thickness: it is the model, not a texture's alpha. prop_web_tip_cine.model has a core tube (784 triangles, vertices 2.0 .. 2.8 mm from the axis) and six ribbons
   wound round it (13,188 triangles, out to 12.4 mm), plus the end cones in another material. Round two had drawn the outermost ribbon's radius as a solid tube. Now
   the host skins the core and the ribbons on the strand's joints (WebMesh::buildStrand, the cone's skinning code generalised) and draws them like the web lines. The
   take enlarged (dev/finisher-feel-3 111.6 s): a zigzag cord about 3 pixels wide against a forearm of about 50, about 1.5 cm overall. MSM2's: geometry and skinning.
   Ours: unlit white 0.66 without the material's noise and web colour, one-sided, no cones.
2. The takedown's web is MSM2's **web blanket**: the guest clip's WebBlanketActivateEvent (v1 .. v4 at 2.068 / 2.733 / 2.514 / 2.849 s), delivered by
   BotStateRagdollGame (0x868d50, 0x868ef0) to 0x3ee560, which spawns enm_webblanket_attachedtowall_rigged.actor (0x16cd0a0 / 0x16cd110): a 6 x 6 joint sheet of
   IdealLength 2.75 m whose net is a shape texture, laid over the victim and the collision by the WebBlanket component (0x16cdc90, 0x16ce770, 0x16ced50: about 2,700
   lines of Hex-Rays). **Not ported**: I read the trigger, the spawn and the data, not the component's placement; the drape on the host is ours and says so. It is the
   same component the web-to-wall's webbing needs (the wall as the surface), so porting it serves both.
   Hosted: webblanket.{h,cpp} (event, model, Prius, shape texture from the install; our drape; 1 s of following, 12 s of life, the Prius' dissolve) and
   WebMesh::buildBlanket (the skinned sheet cut into pieces, drawn by the net's cover).
3. Kill_v6: AnimPropActionEvents on named prop slots of the hero (Prop_WebLine1 / 2), prop_web_syncedanim.actor without an animset or align: another mechanism, its
   handlers (0x33b4ed0, 0x33b7700) not read. Not hosted.

Files: new gta/plugin/src/msm2host/webblanket.{h,cpp}; cineweb.{h,cpp} (the strand carries its model, meshes and joints; AnimsetClassClip / AnimsetClipAsset
shared), webmesh.{h,cpp} (buildStrand, buildBlanket), webdraw.{h,cpp}. Small edits to shared files: ported.cpp (include, the HostWebBlankets member with its world,
reset, guest and frame in meleeWebFrameStep, Output::blankets), traversal.h (Output::blankets), melee.{h,cpp} (guestClass()), host.{h,cpp} (webFrame passes the
blankets), engine/CMakeLists.txt, tests/host/CMakeLists.txt. Not touched: world.*, enemy.*, webwhip.*, webstrike.*, wam.*.

Tests (tools/capped.sh, ulimit -c 0): melee_weblines_host 44 checks all ok; webdraw_host passes with the strand (13,972 triangles, vertices within 13.4 mm of the
joints' line) and the blanket (14,778 of 57,600 pieces, 23.6 % of the sheet's area); TrevorSwingCore.dll links in build-mingw. No new oracle: nothing new was ported
this round. Reading the blanket actor (model, material, 2048 texture's 512 mip) on first use and the whole test: 0.1 s.

MSM2's takes looked at: dev/finisher-feel-3 110.9 and 111.6 s enlarged; dev/thin-1 143.6 .. 147.2 s, 36 frames (the spray at 144.5 s, the net from 144.6 s, still
there at 145.9 s; no line held from the hands after the spray).

Not in a game: nothing here ran in GTA. Open: the WebBlanket component's port (drape, dissolve senders, the wall case), the muzzle flashes, Kill_v6.
Shared data, 00:13 on 10-13: data/anim/graph/{peter,miles,hunter}.tsag were rewritten as TSAG0005 (the worktree claude-animdata writes that tag; main and this
branch read TSAG0004), so enemy_host and melee_manager_host abort at "not a TSAG0004 file" on this branch and on main alike. They passed on this branch at 23:45
(round two's wiring) and could not be run on round three's tree; melee_weblines_host, webdraw_host, webropes_host, finisher_feel_host and prop_align_oracle pass on
it. A plugin built from a TSAG0004 tree will not load those files either.

## Lead review of round three, merged (2026-10-13 00:50)

Picked onto main cae7f1701 with three other rounds (cineweb.cpp: the ClipDef lookup of the animdata merge kept, with
this round's AnimsetClassClip). melee_weblines_host, webdraw_host, webropes_host and prop_align_oracle pass.
Live (the stacked build): s4-td, a ground stealth takedown (Stealth_Kill_v4 this run): 130 rows of kind -2 are drawn,
but on the frames the net is a few faint strands round the ped's head and shoulders, nothing like MSM2's
(dev/thin-1 video 144.6 .. 145.9 s: a dense white net over the whole body and the ground round it). Not ready; round
four: the net as MSM2 has it (the WebBlanket component's own placement, which the web-to-wall needs too).
The thinner strands were not looked at live in this pass.

## Round four (2026-10-13): the blanket laid out as MSM2's setup has it and made visible; the wall confirmed and hosted; the component's update still not ported

Brief (lead): port the WebBlanket component's placement with an oracle and host it; draw it so it reads as MSM2's; confirm and host the web-to-wall; Kill_v6 if
time is left. Details: docs/re/melee-weblines.md 10.2b.

Before (frames cut and looked at): ours (s4-td, combat.mkv 2.6 .. 5.5 s, six frames): a few faint strands at the ped's head, nothing on the ground; MSM2 (thin-1
144.6 .. 145.9 s, four frames): a dense white net over the whole body and the ground round it, still there as Peter walks off. The cause on our side was not the
drawing first: the sheet lay 0.6 m under the pavement (the floor ray missed and the fallback was GTA's ped origin minus 1 m).

What I did
- Read 0x16cdc90 (the component's setup) from Hex-Rays: the centre, the shot, the reference, the two frames by 0x311dec0, the skewed 6 x 6 grid, the eye ten
  metres up the direction, each joint's ray and nudge. The host's placement now follows it; each joint is thrown along its ray onto the world (World::ray) and the
  victim's body (a CollisionRadius sphere swept on spheres along GTA's bones).
- Confirmed from the exe that BotStateWallStuck (0x897d60 -> 0x16cd010 -> 0x16cd110) spawns the same WebBlanket component, and hosted the web-to-wall's blanket
  with the wall's normal as the direction (HostWebShooter::takeWallSticks, consumed in Ported; enemy.cpp untouched).
- Read the end: no fixed life; the actor goes with its victim or after the dissolve 0x16cd5d0 that five callers start (not traced to their causes).
- Drawing: every piece wound to face the eye (both layers draw), kept from 12 % cover, alpha 4 x cover. Offline picture of the pieces from a camera like the
  take's: a dense white twelve-spoked net; jagged at 2.3 cm.

**Not done, plainly**: item 1 as asked. 0x16cdc90, 0x16ce770 and 0x16ced50 are **not ported and there is no new oracle** this round: I read the first, the head
of the second and the structure of the third (about 14 KB of code together; the third alone is 10 KB). What is hosted of them is the setup's geometry as read; what
the rays hit, the joints' states, the neighbours and the stretch limits are ours. The layout's constants and order are therefore unchecked against the exe (the
pairing of the two nudges with centre and rim is by their names). Kill_v6: not looked at further.

Small edits to shared files: ported.cpp (the blanket world answers through World::ray and World::pedBone, a ped whose chest bone is at the origin counts as gone;
the wall sticks handed on; the hero's position into frame()), webshooter.{h,cpp} (WallStick, takeWallSticks: six lines). Not touched: enemy.*, world.*, webwhip.*,
webstrike.*, wam.*.

Tests (tools/capped.sh, ulimit -c 0): melee_weblines_host 45 checks all ok; webdraw_host passes (blanket 15,672 pieces, mean alpha 0.91 of the web's); enemy_host,
melee_manager_host, webropes_host, finisher_feel_host, prop_align_oracle pass on the rebased TSAG0005 tree; TrevorSwingCore.dll links in build-mingw.
Not in a game: nothing here ran in GTA; the after picture is an offline rasterisation of the built pieces, not a GTA frame.

## Lead review of round four, merged (2026-10-13 01:15)

Rebased on main 1841b2c2a, whole tree built; melee_weblines_host, webdraw_host and the five host tests round them
pass. No port in the round, so no oracle and no mutants.
Live (GTA booted 01:04, this build): net1-20261013-010828, a ground stealth takedown, Stealth_Kill_v3: 151 rows of
kind -2 at 15,662 drawn triangles, and on the frames a clear white net over the downed ped and the ground beside him
from the low pose on, where round three had a few strands. Against dev/thin-1 144.5 .. 146.1 s: MSM2's net lies
flatter and covers more ground, ours stands like a dome over the body with a more regular pattern (the placement is
ours until 0x16ce770 / 0x16ced50 are ported). No fatal.
Side by side to the feedback folder: 07_stealth_takedown_v3_sbs.mp4 (MSM2 from 141.78 s of thin-1's video, GTA from
0.05 s before the move's first row; lined up by eye to about 0.15 s; sheet of 22 pairs looked at).
The web-to-wall's blanket was not looked at live (claude-rangedtarget round nine is changing the RB shooter's path).

## Round five (2026-10-13): the WebBlanket component ported, piece by piece

(1) The setup 0x16cdc90, from the disassembly (port/include/msm2/web_blanket.h, port/webline/blanket.cpp; tests/webline/blanket_oracle.cpp): 1,000,000
setups, 12,000,000 checks, 0 mismatches; hand mutants at 300,000: the two nudges exchanged 298,071, the eye on the other side 1,328,586, no skew 269,008.
What the disassembly settled against round four's reading: a zero direction becomes up (cdd3e); the component's +0x1ac is the Prius' CenterJointNudge and +0x1b0
its OuterJointNudge (0x16ca2e0 copies them crosswise), so the nudge runs from the centre's value to the rim's; the sheet's two axes are the frame's rows 0 and 2
(the column with row 0, the row with row 2); the reference is the shot unless the cross with the direction is 1e-10 or less squared; each joint keeps the frame at
the spawn point (+0x90). Found on the way: the port of 0x311dec0 (launch wall's BasisFromUpRef) differs from the exe in the signs of NaNs when an argument is not
finite (231 of a million setups with non-finite points; never with finite ones); the oracle keeps those arguments finite.

(2) The frames, cut and looked at (ours net1-20261013-010828 combat.mkv 4.2 s; MSM2 dev/thin-1 145.0 and 146.0 s). MSM2's net is thin strands one sees the
body through, tight on the bot's back and on the ground right beside him, about a metre across, not a 2.75 m square; ours of round four was an opaque white
dome over the body. The reason is in the update, not in the layout: see (3).

(3) The update 0x16ced50, from the decompiler and, wherever Hex-Rays dropped a condition, the disassembly (msm2::blanket::Update; tests/webline/
blanket_update_oracle.cpp): 1,000,000 updates, 7,000,000 checks, 0 mismatches (24,073,540 placed joints, 3,011,243 by their own hit, 8,423,180 by a
neighbour's, 2,517,782 second and third rays, 1,109 dissolves started); hand mutants at 300,000: no second and third rays 368,569, the two limits exchanged
837,880, every joint still flying 300,000. The first run had 2,013 mismatching cases of 2,000, all from one constant (0x530c284 is 0.33, not a third).
What it does, which round four had guessed otherwise:
- a hit is taken when it is within MaxDistFromIdealInitial of the joint's ideal place (as guessed); the joint then lies on the world, on an entity or on an
  entity's joint, and its target is that point now LESS ITS NUDGE ALONG ITS RAY (not along the normal);
- a joint whose ray hit nothing lies where a placed neighbour does (the eight neighbours, those towards the middle first; joints taken from the middle
  outwards by the table 0x99f1fe0), so it does not stay at its ideal place: that is why MSM2's net is no square;
- once 0.175 s have run (+0x1bc) such a joint gets a second ray: its ideal place moved down the first ray by 0.5 x IdealLength x 0.33 x its rim value, the ray
  along the sheet towards the middle, as long as its distance plus half IdealLength (its two limits grow with it); and then a third straight to the centre:
  the rim is tucked in round the body;
- a joint farther than MaxDistFromIdealStretch from its ideal place, or whose entity is gone, asks for its ray again;
- the joints' matrices (+0x90, at the spawn point after the setup) fly to the targets at 1 to 18 m/s by the distance (0x3113c10 per axis), their up turned
  to the surface's normal (for a joint on the victim's own joint: the normal across its placed neighbours), their reference towards the next joint; once
  within 0.05 m a joint is held to its target;
- THE END: when every query is answered (+0x1b4 run out, no query pending) and no placed joint lies on the victim, the blanket starts its dissolve itself
  (+0x1d4 = DissolveTime, message 0x43e5c4c6). There is no timer.
The model's joints: 0x16ca510 fills the name table with "r%d_c%d" of (slot + 1, row + 1), so the component's joint (i, j) is the model's r<j+1>_c<i+1>; the
bind has a joint's z towards the next r and its y against the sheet's normal, which is what the update's matrices have (up = normal, reference = next j).

(4) The issue 0x16cb860 (WebBlanket::AsyncIssueCollision; msm2::blanket::IssueCollision; tests/webline/blanket_issue_oracle.cpp): 1,000,000 issues,
25,283,338 sweeps, 5,842,618 checks, 0 mismatches at the first run; hand mutants at 300,000: half the lead 404,926, no tries 502,703, the timer run out
579,837. While +0x1b4 (0.25 s) runs every joint's sweep and the centre's are issued again each update; afterwards only those asked for. A first ray starts
+0x1d0 before the ideal place (1 for Coverage 0; 0 for 1; 0.15 for 3 and 4: 0x16ca4b0; half of it at a hinted joint), a later one at it; a sphere of
CollisionRadius is swept (a ray when it is 0).

(5) The collection 0x16ce770, its joints' part (msm2::blanket::CollectResults; tests/webline/blanket_collect_oracle.cpp): 1,000,000 collections, 3,000,000
checks, 0 mismatches at the first run (5,909,791 hits on the world, 1,208,031 on the victim, 11,107,628 on other entities); hand mutants at 300,000: any
character's body counts 166,998, a weapon counts 186,769, invalid hits taken 226,693; a fourth, the hits' normals reversed, is no mutant: the
collection turns every normal against the ray. The first hit that counts: the world, the victim, or an entity that is no character (0xad6ec60 /
HeroCharacter 0xb1e7120) and no WeaponBase 0xc25c5e0 or BotWeapon 0xae07bf0.
Read and ported WITHOUT an oracle (said so in the header): 0x16cbd70 for a blanket without a surface entity (the two timers; for 0.25 s the frame is at the victim's centre and every joint's ideal place and
ray go with it). NOT ported: the centre query's result (the surface entity and its joint), the frame following a surface entity, the hints given to the
joints nearest to them (0x16cbd70 cc571..cc942: so no joint has a hint and the actor's eight JointHints do nothing in the host), the body lookup 0x3535590
of a hit on an entity without a joint, the model's pose write (the host takes the joints' matrices as they are).

(6) Hosted in place of round four's layout, ground and wall (webblanket.cpp): per update collect, follow, issue, update, as the original's batches do with
its asynchronous queries (a sweep's answer is collected one update later). OURS, named in webblanket.h: what a sweep meets (the world by World::ray, a ray
where the original sweeps a sphere; the victim's body as spheres along GTA's bones, each a joint of his with a place only; no other ped), the victim's
centre from GTA's bones, two blankets at most. MSM2's now: the direction of a downed victim's blanket is his actor's forward (0x3ee560, type 0: the object's
third row over its scale; the takedown's bot is animated, not a ragdoll, at the event), not up and not the body's facing; with a level direction the first
rays run along the ground and meet little, and it is the second and third rays that bring the net onto the body. The 60 s rule is gone: a blanket ends with
its victim (0x16ca970) or by (3)'s end; kBlanketSeconds and kSettleSeconds are deleted. The actor's scale (+0x140) is taken as 1.

(7) Item 2's second half, the wall's delay: BotStateWallStuck's update 0x897d60 spawns the blanket once (+0x115) when its byte +0xf4 is 1 or its clock +0xe4
is not below +0x1d0. +0x1d0 has one writer in 0x896000..0x898400, the state's enter 0x896610 (896d31): a sign-extended 16-bit value of the enter data
(+0xd4) stored as an integer. Read as the float the test compares, a value of 0 or more is zero (a denormal) and the blanket comes at the first update; a
negative one is a NaN and the blanket waits for +0xf4. So it is no time in seconds. Who sets +0xf4 I did not find. The host spawns it when the ped is
stuck, as before.

(8) Item 3, the dissolve's callers (0x16cd5d0): (a) the update itself, above (hosted); (b) 0x16ca970 when the victim is gone (hosted); (c) the request
+0x1a0 (1: dissolve, 2: dissolve and unstick the bots) that 0x16d1380 applies, set by the handler 0x16ce6b0 it registers on every entity the blanket
lies on (events 0xc1405e8 / 0xba667e0, classes not in data/re) and by 0x16cdc70 on the victim (event 0xba92058); (d) 0x7805f0 and 0x77f9b0 -> 0x7817e0,
which the static registrars 0x69ab0 and 0xa87f0 install as handlers, and 0xae22c0 -> 0xae2800, reached only through a pointer: the events behind (c)
and (d) are NOT named, so the host follows (a) and (b) only.

(9) Two things of ours kept or changed in the host, both named in the headers: each joint is lifted 0.02 m along its own up (a joint that a near-level
ray laid on the ground is otherwise the nudge along that ray, a millimetre, over it: GTA's depth fighting), and the drawing's gain is 2 where it was 4
(webmesh.h kBlanketGain): the component gathers the sheet to about a metre round the body, five times the pieces per area, and MSM2's net is see-through
(mean alpha of the drawn pieces 0.61 of the web's, was 0.91). The gain is the first thing to turn if the live net reads too faint or too solid.

Tests on the rebased tree (main 102b676c0): webline_blanket_oracle 12,000,000 / 0, webline_blanket_update_oracle 7,000,000 / 0, webline_blanket_issue_oracle
5,842,618 / 0, webline_blanket_collect_oracle 3,000,000 / 0; melee_weblines_host all ok (the net flies from the spawn point and lies about the body: 36 places, 17 on the body's top, 5 at the floor,
within 0.81 m of the chest; a 0.2 m move takes the 33 joints on the body along, the 3 on the floor stay; whole 62 s on; a blanket with no joint on its
victim is whole 0.28 s and gone after 0.77 s; the wall's corners on the wall, its middle 0.38 m off it on the body); webdraw_host passes (a blanket thrown
flat: 15,672 of 57,600 pieces, within 1.32 m, 0.021 .. 0.084 m over the floor, longest edge 0.046 m; 0.060 m with the model's joints exchanged);
enemy_host, melee_manager_host, webropes_host, finisher_feel_host, prop_align_oracle pass; TrevorSwingCore.dll links in build-mingw. Nothing ran in a game.
Not done: Kill_v6's prop webs (item 4); the drawing (the pieces' alpha and size against MSM2's thin strands) is as round four left it.

## Lead review of round five, merged (2026-10-13 02:50)

Rebased on main 5805f4712, whole tree built; the four blanket oracles (12,000,000 / 5,842,618 / 3,000,000 /
7,000,000 checks, 0 mismatches), melee_weblines_host, webdraw_host and the six host tests round them pass.
The worker's mutants changed inputs, so four of mine in the port's code: the hinted joint's half lead dropped:
1,195,362 mismatches in the issue oracle; the excluded hit accepted: 622,990 in the collect oracle; the fly speed
without its -1 and the arrival test made >=: 896,564 in the update oracle; the eye at 9 m: 987,211 in the setup's.
Live (GTA of 01:44, this build), no fatal:
- n5td3-20261013-020035 (Stealth_Kill_v3; v4 and v1 came up first, each with its net): 147 rows of kind -2, 15,639
  triangles. On the frames the net is a tight wrap about a metre across over the downed ped's upper body, thin
  strands with the body showing through: MSM2's look at thin-1 145.0 / 146.0 s, where round four had a dome.
- n5wall-20261013 (four RB at the plaza's wall): the ped pinned, 327 rows; the net wraps the pinned ped against the
  wall from head to feet, two corner strands up the wall.

## Round six (2026-10-13): what MSM2 shows on an enemy hit by web shots; the impact web and the floor blanket hosted; items 2 and 4 not done

Rebased on main e9c10eb64 (TSAG0006), whole tree rebuilt.

(1) What MSM2 shows, from the take and the exe. Frames of dev/webwall-1 (the second rb x 3 step, video 19.3 .. 21.9 s in 0.3 s steps, the enemy cropped):
after the first hit (20.2 s) a grey-white web on the enemy's torso and right arm with the shot's line still on it; after the second (20.5 s) more of it
on his chest; at the third (20.8 s) a white burst and flying shreds; from 21.1 s the net against the vehicle behind him with shreds in the air. All four
steps of that take are beside vehicles, so it has no enemy webbed in the open. What makes these:
- THE WEB ON THE BODY is a "web shell": the enemy's status effects config (kraven_base_enemy_statuseffectsconfig, a WebShellEffectsConfig) names
  CocoonImpactWebTorso `objects/fx/i20/ig_webshell_impactweb.actor` (model ig_webshell_sculptedtopose: 63 joints of the enemy's skeleton, 5,178 triangles,
  THE WEB BLANKET'S MATERIAL gdgt_webblanket_blanket_01) and FullShell `characters/enemy/enm_webrap/enm_male/enm_male_webwrap_anim.model` (107 joints,
  8,934 triangles, the same material); StatusEffectTrackerWebbedPrius has InitialShell, FullShell, OnlyUseFullShellForFullStatus, the Destroy/Dissolve
  flags and Front/BackMaterialMappings. A shell is matched joint by joint to the bot. What applies and removes each (0x16e7120, 0x16e8160, 0x16e8010)
  I did not read.
- THE NET ON A PRONE ENEMY: the react graph's WebBlanket node 0x4bb140 (BotReactWebBlanketNodeDef 0xb019c55b) requests a state with the attacker, a
  vector (0, -1, 0), the node def's +0x80 and a mode by the webbed tracker's +0x43a, and the blanket itself comes as in a takedown: BotStateRagdollGame
  finds the WebBlanketActivateEvent of the playing clip (0x868d50) and delivers it to Bot vf131 0x3ee560 (0x868ef0). Which clip that node plays and its
  event's payload I did not read.
- NOT the shot: ShotWebFX vf27 0x1690240 does spawn a blanket on what it hits (Coverage 0, 3 or 4 by its +0x188; point the hit; direction up), but that
  is WeaponWebFX's shot class; the RB shooter's ShotWebShooter has its own vf27 0x1691d40 and vf29 0x16921c0 (the splat effect).
(2) Hosted (webblanket.{h,cpp}; webshooter.{h,cpp}: two recorded events, takeWebHits and takeWebbedOpen, ten lines, as wallSticks):
- shell(): from a ped's first web hit the install's CocoonImpactWebTorso model on his torso, drawn by the blanket's drawer (its shape mask, its pieces;
  WebBlanketSheet::cut = 1: the shell's triangles whole). OURS: GTA gives bone places, not matrices, so the whole shell goes rigidly with the torso frame
  (chest, spine_B, the upper arms) at the ped's shoulder width and 8 % wider; it stays while the ped is there, three peds at most.
- floor(): a ped webbed without a wall gets the blanket from above once he lies (his chest within 0.5 m of the ground, or 2 s on). OURS: the moment
  and the direction (up), until the node's clip and event are read.
- NOT hosted: the full shell of a webbed bot (needs the 107 joints' matrices on a GTA ped: World::pedBone gives places of 14 bones), the splat effect
  and the flying shreds (visual effects, not models).
(3) PENDING 27 and 28 on main today: nothing is missing in code. 27: kick_host passes with the kick's web line from kick+3 to the state's end
(HostKickWeb: MeleeSwingPointHunter and the WebLineEventManager, merged 48f867b35); the row's first cell ("the host does not send the event") is stale
and what is open is the user's verdict. A player sees a thin line from Trevor's hands to the point the hunter's rays find while he kicks, straight up
over open ground. 28: every clip's HeroRopeAttachEvent / ReleaseEvent goes to the rope manager (ported.cpp 1181); the air dodge's and the wall jump
dodge's webs are drawn and accepted; the roll and the ground wall dodge have no web in MSM2 either (claude-dodges, sbs-dodgeweb-20261006-133404).
(4) Not done: item 2 (the hints' assignment, the pose write, the surface entity) and item 4 (Kill_v6).

Tests: melee_weblines_host all ok (new: the impact web: one shell of 63 joints with its chest joint on the ped's chest, moving with him, gone with
him; a ped webbed in the open: no blanket while he stands, 4 joints on the body and 32 on the floor out to 1.99 m once he lies, after 2.02 s on one
who stays up); webdraw_host passes (web shell: 4,080 of 5,178 pieces, x -0.35 .. 0.35, y 0.93 .. 1.68, z -0.33 .. 0.21 about a chest at 0, 1.3, 0);
webshooter_host and kick_host pass; TrevorSwingCore.dll links in build-mingw. No new port, so no oracle and no mutants this round. Nothing ran in a game.

## Lead review of round six, merged (2026-10-13 04:20)

Rebased on main 901baa06c (webshooter.cpp: claude-rangedtarget's new order kept, webbedOpen recorded in its two
no-wall places: the window spent, and the World's stand-in). Whole tree built; melee_weblines_host, webdraw_host,
webshooter_host, kick_host and the host tests round them pass. No port, no oracle, no mutants.
Live (GTA of 02:10, this build), no fatal: w6-open (four RB at a ped 6 m ahead, 5 s recorded after): 753 rows of
kind -2. On the frames: from the first hit a white web cast lies on the ped's torso and follows him through the
knock-back; once he is down a net lies over him and the ground. The first time a web shows on a ped webbed in the
open. w6-wall: pinned, as before.
PENDING defects 27 and 28: the worker finds nothing missing in code for either (the swing kick's web is HostKickWeb
since 48f867b35; the dodges with a web in MSM2 draw theirs): both wait for the user's eye, not for work.

## Round seven (2026-10-13): the web shell as the tracker applies it, on the ped's own limbs; items 2 to 4 not done

Rebased on main d40a8039c, whole tree rebuilt.

(1) The tracker's shell code, read (Hex-Rays, the call sites in the disassembly):
- StatusEffectTrackerWebbed vf11 0x16e5d60, at an add that finds the tracker empty (+0x54 == 0, the amount above 0): the shell asset is the Prius'
  InitialShell (+0x370); when that is unset and OnlyUseFullShellForFullStatus (+0x3a0) is false, its FullShell (+0x388); the bot's look data
  (0x3f0cc0 of the bot component) overrides both the same way; with an asset, 0x16e7120(tracker, "_webImpact_initial", asset), then 0x16e8160
  and 0x16e8010. At the limit (16e62e0..16e636f): 0x16e7120(tracker, "_webImpact_full", FullShell), then 0x16e7830.
- 0x16e7120 (only with the tracker's byte +0x438): first a look variant of the bot's OWN model whose name ends in the given suffix (0x2b16da0 /
  0x2afc810, switched on with 0x2b1e4f0; +0x408 keeps its index); without one it spawns the shell actor from the asset (+0x400) and a helper
  (+0x404); +0x3fc is the shell either way; then the colour (0x16e8010: the attacker's web colour or the override +0x43a through 0xa97a40 /
  0xa980d0, as a blanket's).
- 0x16e8160, each update: the spawned shell is joint-matched to the bot's object (0x2b13db0; to the head manager's with UsesHeadManager) and set
  to its transform and bounds; while the status is not applied (+0x48 == 0) the Front / BackMaterialMappings (+0x3c8 / +0x3d8) are driven by the
  amount over the limit (+0x54 / +0x58). That last part I read to its head only.
- 0x16e79e0 removes it (the spawned actors released, the look variant switched off). Its callers: 0x16e7660 and 0x16e7740, two handlers the
  tracker's init 0x16e5890 registers, and 0x16e7c60 (from 0x7d9250 and 0x16dc270). The events behind them are NOT traced, so what ends a shell
  (the status running out, the ragdoll / finisher / death flags of the config) is not followed.
- The config (BotConfigStatusEffects, reflected at +0x5f0 InitialShell, +0x608 FullShell, +0x620 / +0x630 the mappings): the Kraven base
  enemy's has FullShell `enm_male_webwrap_anim.model` and no InitialShell, no mappings, no OnlyUseFullShellForFullStatus. So for the hunter the
  shell from the first hit IS the full wrap. CocoonImpactWebTorso, which round six hosted, is a field of the WebShellEffectsConfig beside
  CocoonStealthBehind / CocoonStealthPerch / CocoonSurrender: a cocoon of another consumer (by its name the Impact Web gadget's), not the web
  shooter's shell. Round six's asset was wrong; replaced.
(2) Hosted: shell() now loads InitialShell, else FullShell, from the hunter's config at run time (107 joints, 8,934 triangles, the web blanket's
material; drawn whole, WebBlanketSheet::cut 1). The pose is OURS and from bone PLACES, not matrices: the torso's joints rigid with the torso frame
as before; each upper arm, forearm, thigh and shin (its own joint, its twist joints; the hand with the forearm, the foot with the shin) turned
about its first joint to point along GTA's bones, so a raised arm takes its web along. Why not the bone-matrix accessor the lead asked for: a
GTA bone's rotation is of no use to MSM2's skin without the two rigs' rest poses matched bone by bone (anim/retarget.py has them for the baked
clips; the host has them for the hands only), whereas places need nothing: five names more in GtaWorld::pedBone's table (world.cpp, one hunk:
both elbows, both hips, the left knee). No twist of a limb about its own axis, no fingers.
(3) Not done: item 2 (the hints' assignment, the pose write, the surface entity and its scene), item 3 (the shot's splat effect is spawned by
ShotWebShooter vf29 0x16921c0, not read; the install has visualeffect/equipment/gadget/gdgt_impactweb_projectile_impact_splash/*, unverified
as the shooter's), item 4 (Kill_v6). What applies the removal of a shell, above.

Tests: melee_weblines_host all ok (the web shell: one shell of the FullShell model, 107 joints, its chest joint on the ped's chest, moving with
him, gone with him); webdraw_host passes (web shell: 7,228 of 8,934 pieces; the left arm held out to the side: the forearm's joint on the
ped's elbow, the wrist's on the line to his hand, pieces out to x -0.98; the right arm down); TrevorSwingCore.dll links in build-mingw. No port,
no oracle, no mutants. Nothing ran in a game.

## Lead review of round seven, merged (2026-10-13 05:15)

Rebased on main d40a8039c and later, whole tree built; melee_weblines_host, webdraw_host, webshooter_host and the
host tests round them pass. No port, no oracle, no mutants.
Live (GTA booted 04:58, stacked with claude-rangedtarget twelve in the lead's tree), no fatal: s6-open (four RB at a
ped 6 m ahead): from the first hit a web wrap lies over the ped's torso and both arms and stays on them through the
knock-back; a net over him once he is down; dead at 3.10 s. s6-wall: the wrap and the net on the pinned ped.
Not done by the round and still open: the blanket's JointHints, pose write and surface entity (a net on a moving
car does not follow it), the shot's splat, Kill_v6's prop webs, what ends a shell.

## Round eight (2026-10-13): the centre query's result ported; the worker's context ends here

Rebased on main 4e7c0b65b. One piece of item 1 only, as the lead allowed for a worker near the end of its context.

0x16ce770's tail, the centre's sweep (msm2::blanket::CollectResults; Env::centre; tests/webline/blanket_collect_oracle.cpp): it runs whenever the
setup is done, with or without pending joint queries; with a result, flags +0x2cc5 |= 2, +0x19c = the first hit's joint, +0x60 = its entity (0 for
the world) and +0x17c = the point: the world's for the world, the hit's local point for an entity's joint, and for an entity without a joint the
world point through the inverse of its object matrix's ROTATION only (no translation; the identity without an object). Oracle: 1,000,000
collections, 7,000,000 checks, 0 mismatches at the first run. Mutants in the port's code at 300,000: the point moved as well as turned 52,731, the
centre only with pending queries 123,684, joint 0 taken as none 20,650.
The host's Env answers no centre result, so nothing changes on screen yet.

NOT done, for whoever takes this on (the blanket's fields are named in port/include/msm2/web_blanket.h):
- 0x16cbd70's surface path (cbf6a..cc095: the entity +0x5c, its joint +0x198 / +0x19c, the frame through 0x16cda80's surfaceFrame, flags2 bit 0)
  and who copies the centre's entity +0x60 to the surface entity +0x5c (not found in the five functions read); msm2::blanket::Follow has no oracle
  at all. The setup oracle's stubs (0x39c130, 0x2b16f20, 0x2b16f60, 0x2b15dc0, 0x2b15fe0) are what an oracle of 0x16cbd70 needs.
- the hints' assignment (0x16cbd70 cc571..cc942: per hint the nearest joint within 1e30, joint +0x38), the pose write (0x16ced50 d0fb0..d1312),
  the moving-surface scene in melee_weblines_host.
- item 2 (what ends a shell: 0x16e7660 / 0x16e7740 registered by 0x16e5890, 0x16e7c60 from 0x7d9250 and 0x16dc270; the drawer's choice over
  its 40,000 triangles) and item 3 (Kill_v6) are untouched.

Tests: webline_blanket_collect_oracle 7,000,000 / 0; webline_blanket_update_oracle and webline_blanket_issue_oracle pass at 200,000;
melee_weblines_host all ok; TrevorSwingCore.dll links in build-mingw. Nothing ran in a game.

## Lead review of round eight, merged (2026-10-13 06:25)

One commit (the collection's centre result, no change on screen): rebuilt on main 4e7c0b65b, the four blanket oracles
(the collect oracle at 7,000,000 checks, 0 mismatches), melee_weblines_host and webdraw_host pass; the worker's three
mutants are in the port's code. Merged as is. The worker's context is spent: a fresh worker takes the branch with
round eight's list (the surface path and who sets the surface entity, the hints, the pose write, what ends a shell,
the drawer's budget, Kill_v6).

## Round nine (2026-10-13): a fresh worker: 0x16cbd70 whole, the pose write, the blankets' own limit, what ends a shell; hosted; Kill_v6 not reached

Rebased on main fcc7d05f7. Details: docs/re/melee-weblines.md 10.2e.

(1) 0x16cbd70 whole (msm2::blanket::Follow, from the disassembly; tests/webline/blanket_follow_oracle.cpp): 1,000,000 updates, 129,000,000 checks, 0
mismatches at the first run (562,706 with the frame to the victim, 467,678 on a surface entity, 263,064 both, 6,764,111 hints on a joint afterwards). Mutants in
the port's code at 300,000: the surface product's order exchanged 6,062,417; rays turned on a surface-only move 2,227,569; a hint also to a joint that has
one 1,611,014; a taken-back hint's query keeps its tries 488,353; flags2 bit 0 not set 140,336.
(2) The pose write (msm2::blanket::Pose; the update oracle now gives the blanket an object of its own in half the cases): 1,000,000 updates, 9,000,000 checks,
0 mismatches (6,681,758 pose matrices written, and none other touched). Mutants at 300,000: the product's order 123,301; the actor's matrix in place of the
frame 123,301; rows and columns exchanged 122,526.
(3) Who copies the centre's entity +0x60 to +0x5c: nobody. +0x5c is set at the spawn from the victim's MovingSurface (0x35357e0) or the caller's wall
entity; the centre's result places one effect (0x16cd7b0 -> message 0x6b24f1f6 of 0x16d1380). 0x16d1380 also sets the actor's transform to the frame.
(4) The blankets' own limit 0x16cc990 (msm2::blanket::Crowd; tests/webline/blanket_crowd_oracle.cpp), found as the only writer of the dissolve request:
1,000,000 lists of 0 .. 8 blankets, 11,994,246 checks, 0 mismatches at the first run (203,884 pairs made one, 90,309 asked to dissolve and unstick). Mutants at
300,000: the 0.5 m limit exclusive 18,134; the steep rule reversed 382,640; three later ones in place of two 12,133; a near one not counted as far 1,282;
the newer by >= 4,614; Coverage 2 counted 28,076. The update oracle's note on 0xb87ad90 ("the debug draw's switch") was wrong: it is that list's count.
(5) The events named: WebBlanketDeactivateEvent (the victim's; dissolve), DestroyedStateEvent and TransformationCompleteEvent (a touched entity's; the joints on
it are laid again, NOT a dissolve: round five's (8)(c) corrected); ActiveFinisherStartedVictimSideEvent and StatusEffectTrackerWebbedBlockWebShellEvent (the
shell), and the tracker's update 0x16e7c60 (no build-up and no effect: the shell is removed).
(6) Hosted. Before: a net on a moving thing stayed where it was thrown; nets and wraps stayed while the ped existed and the host dissolved the oldest net
beyond two; with three wraps and two nets the farthest sheets were not drawn at all. After: a net whose victim is pinned to or lies on a vehicle keeps its
frame in the vehicle's space and its joints on the vehicle go with it; the eight JointHints act (head, upper arms, spine, lower legs, feet: a grid joint is
thrown at each); two nets within half a metre become one and a third within 1.5 m ends the oldest, as MSM2; a wrap goes half a second after the ped's web
status has decayed to nothing (a ped who was hit and not webbed down); every sheet is drawn, the large ones thinned when the budget is short.
OURS, each named in webblanket.h / webmesh.h: which entity is the surface (a ray from the centre, 1.5 m); a hint's place (GTA's bone); the limit's bounds'
centre (the pose joints' box); the wrap's half second and that a dead ped keeps his (the host drops a dead ped's tracker; what MSM2 does at death without
DissolveWebShellOnDeath was not read); the drawer's rule (MSM2 has no budget).
(7) NOT done: item 3 (Kill_v6's AnimPropActionEvent webs: a recon note only, docs/re/melee-weblines.md 10.3: the slots are PropItems of the PropConfig that
SharedHeroConfig names, by the reflection data; not opened in the install, nothing read of the handlers' callees, nothing ported or hosted); the effect of message 0x6b24f1f6 at the blanket's centre; WebBlanketDeactivateEvent
(which bot clips carry it; the host does not send it); the unsticking of a blanket's stuck bots; the shell's finisher and block events and the config's three
shell flags; six of the tracker's eight handlers; 0x7805f0 / 0x7817e0 / 0xae2800; the bounds 0x292c210. The oracle of 0x16cbd70 keeps matrices finite (timers
and hints' places are also infinite and not a number).

Shared files: traversal.h (World::entityMatrix, 2 lines), world.{h,cpp} (GtaWorld::entityMatrix, 10 lines; three bone names), ported.cpp (the blanket world's
adapter: the ray's vehicle, entity, webbed: 6 lines), webshooter.{h,cpp} (shellHeld, a const accessor, 9 lines).
Tests (tools/capped.sh, ulimit -c 0): the six blanket oracles pass (setup 12,000,000 / 0, update 9,000,000 / 0, issue, collect 7,000,000 / 0, follow
129,000,000 / 0, crowd 11,994,246 / 0); melee_weblines_host all ok (new: the moving surface 14 of 14 joints along and the frame 0.000001 m off, the map's
wall none; two nets 0.3 m apart become one in 0.5 s, 2 m apart both lie; the wrap gone 0.5 s after the status; 3 hinted joints); webdraw_host passes (new:
53,500 facing triangles into 40,000: rope 500, shells 7,000 each, blankets 7,500 each; six blankets 5,000 each); webshooter_host, enemy_host, kick_host,
melee_manager_host, webropes_host, finisher_feel_host pass; TrevorSwingCore.dll links in build-mingw (the target alone: build-mingw's tse_winenls does
not compile, port/wine/nls/wine_sort.c:47 `wcsncmp` against mingw's string.h, untouched by this branch). Nothing ran in a game.

## Lead review of round nine, merged with claude-rangedtarget fourteen (2026-10-13 08:50)

Stacked on claude-rangedtarget fourteen in the lead's tree (no conflict), whole tree built; the six blanket oracles
(follow: 129,000,000 checks, crowd: 11,994,246, 0 mismatches), melee_weblines_host, webdraw_host and the host tests
round them pass. A mutant of mine in the blankets' limit (the newer blanket taken as the older, the stuck list's
bound made inclusive): webline_blanket_crowd_oracle fails.
Live (GTA booted 08:35, the stacked build), no fatal: s7-td (a stealth takedown): 138 net rows; s7-open: 726;
s7-wall: 566; s7-two (melee): none. s7-one (one RB hit on a ped that lives, 8 s recorded after): the wrap is drawn
on 30 frames only, half a second: the worker's own warning (the host's web status decays at once; the config's decay
delay is not known). Before the round the wrap stayed for good; MSM2's lasts as long as the build-up does. First
item of the next round. A net on a moving vehicle is covered by the host test only.

## Round ten (2026-10-13): the one-hit wrap's half second fixed; the hunter's shell flags read; items 2 and 3 handed over

Rebased on main 499ca88b9. The worker's context ends here; the hand-over is at the end.

(1) The regression (s7-one: the wrap drawn on 30 frames). The cause was NOT the config: the hunter's status effects config authors WebbedThreshold 30,
WebbedDecayDelay 2 s, WebbedDecayRate 10 a second, and the takes' trackers hold exactly these (status_webbed_config_replay on dev/webshot-3 .. 5: 28, 28 and
14 checks, 0 mismatches). It was round nine's own test: the host puts the shell on at the shot's hit (takeWebHits) while its tracker gets the hit's amount an
update later (the queued event), so on the hit's frame the tracker had a record, no build-up and no effect, the shell began to go and never came back. Fixed
in webblanket.cpp: the end test counts only once the web status has taken the hit; a shell whose hit the status has not taken within 0.1 s (a blockout)
goes (OURS, named). A single hit's wrap now lasts as MSM2's build-up: 10 of 30, 2 s of delay, 1 s of decay.
Also: status_config.h's "not known (0)" defaults replaced by the class's own, from BotConfigStatusEffects' SetDefaults (vf10 0x1d261c0, vtable 0x572b430):
WebbedThreshold 100, the two resistances 0, WebbedRepeatedlyResetTime 20, WebbedDecayRate 10, WebbedDecayDelay 1, WebbedRefreshMinTime 0, WebbedDurationMod 1,
WebbedBlockoutTime 0 (the hunter authors threshold and delay, so nothing changes for him).
Frame count: webshooter_host scene 1b, one RB tap at a ped that lives: the shell is whole on frames 68 .. 247, 180 frames (the tap at 60), then goes;
melee_weblines_host: a shell whose status takes the hit two updates late is whole 3 s on, one never taken is gone after 0.58 s. NOT done of the brief: no
frame count from a take. The takes' plans are rb x 3 bursts (no single hit on a bot that stays unwebbed), and I did not cut dev/webwall-1's video.
(2) The hunter's shell flags, read from the install and equal to the takes' tracker images (+0x3a2 .. +0x3a4, +0x3a8; the same replay):
DissolveWebShellOnDeath 0, DestroyWebShellOnRagdoll 0, DestroyWebShellOnFinisher 0, WebbedCanBeIncapacitated 1 (class defaults 0, 0, 0, 1). So for the GTA
peds' MSM2 enemy a finisher's start does not remove the wrap (handler 0x16e7660 does nothing) and the update 0x16e7c60 does not end a dead bot's effect: the
wrap of a dead or finished hunter is NOT taken off by any of the three flags. Whether a dead bot's tracker still runs and decays (which would take the wrap
off 3 s after the last hit unless the effect is applied) was not read; the host keeps "a dead ped keeps his wrap" (it drops a dead ped's tracker).
(Tracker +0x3a7 is NeverDecayFullStatus, 0 in the takes; +0x3a8 is CanBeIncapacitated.)

Shared files this round: tests/host/ped_world.h (the test world's ped has a chest, a lower spine and shoulders besides the neck, so a shell can be worn;
Result::shellFirst / shellLast), port/include/msm2/status_config.h and port/assets/status_config.cpp (the defaults, four flags),
tests/status/webbed_config_replay.cpp (the flags checked). webshooter.{h,cpp} untouched.
Tests: webshooter_host, melee_weblines_host, webdraw_host, melee_range_host, takedown_press_host, webstrike_host, enemy_host, kick_host,
status_tracker_oracle, the six blanket oracles pass; status_tracker_replay 180 checks, 0 mismatches; TrevorSwingCore.dll links. Nothing ran in a game.
A mistake of mine to know of: a ctest filter `_host$` started the heavy host tests (camera_host, air_host); I stopped my own ctest after ten minutes.

HAND-OVER (nothing below is started unless it says so):
- Item 2, the net: WebBlanketDeactivateEvent (0x72636819; KillDecal +0x138, UnstickBot +0x139; handler 0x16cdc70 -> 0x16cd5d0). Which bot clips carry it:
  data/anim/graph/hunter_clips.tsv lists the hunter's clips; a scan of each clip's events (assets::ClipEvents, as WebBlanketEventsOf in webblanket.cpp) for
  that type and for StatusEffectTrackerWebbedBlockWebShellEvent 0x711a5c33 answers it. Hosting: where enemy.cpp plays such a clip on a ped, the ped's net
  starts its dissolve (a HostWebBlankets call; Impl::crowd shows how a request is applied).
- Item 2, the wrap on a dead bot: read who pauses or stops a dead bot's StatusEffectTrackerWebbed (flags +0x25: bit 0 running, bit 1 paused; the batches
  0x16dc270 / 0x7d9250 skip a paused one), 0x34711b0, the other six handlers of 0x16e5890 (0x16e76f0 on 0xc26e438, 0x16e75e0 on 0xba4d818, 0x16e74e0 on
  0xba4d830, 0x16e7560 on 0xba4d918, 0x16e77b0 on 0xba66858, 0x16e7780 on 0xba91e48: name each by the descriptor {id slot, base, name, fields} whose id
  slot it is, see 10.2e), and WebbedCanBeIncapacitated's reader ("permanently webbed" at a finisher: the hunter has it set).
- Item 2, the unstick: 0x16cd5d0 with its third argument frees the bots of the blanket's stuck list (their 0xad6ec60 component's +0x3dd bit 0 cleared,
  0x3f4f30, 0x3f4d30); the host has no stuck bots to free.
- Item 3, Kill_v6: docs/re/melee-weblines.md 10.3's recon note is all there is.

## Lead review of round ten, merged (2026-10-13 10:35)

Rebased on main 5147aa781, whole tree built; webshooter_host (with the one-tap wrap scene), melee_weblines_host,
webdraw_host, enemy_host, status_tracker_oracle and the host tests round them pass. No port, no oracle.
Live (GTA booted 10:25, this build), no fatal: w10-one (one RB hit on a ped that lives): the wrap is drawn on 209
frames, rows 35 .. 243 (3.5 s; 30 frames in s7-one); w10-two (two hits 0.7 s apart): 319 frames; w10-open (four
hits): wrap and net to the end, dead at 3.11 s.
The worker's context is spent. Left: WebBlanketDeactivateEvent, the shell's block event, whether a dead bot's
tracker decays, Kill_v6's prop webs.

## Round eleven (Sonnet): the user's notes on clips 05 and 06

Merged main (e944d6206; two conflicts, status_config.h and webshooter_host.cpp, both other workers' files: taken from main). Commits a135e98f7 (the fixes and the tests),
f3acce934 (the tests' independent tangent and the turning-camera throw). Changed: whipcarry.h, webwhip.{h,cpp}, melee_weblines.{h,cpp}, ported.cpp,
tests/host/webwhip_host.cpp, webthrow_host.cpp. No port, no oracle. Nothing ran in a game: [run] below is the offline tests or the csv of an existing session, [read] the code.

The sessions the clips were cut from: 06 from s4-spinped-20261013-004746 (00:48; the video is 00:53); 05 has no csv (spin_check writes a sheet only).
k13-spin-20261013-014721 is the same move on the build of round 13, which is what main had when I started.

### 1. The lines go with the target
Measured before: [run] k13-spin (the ped): a drawn line ends up to 5.39 m from the ped: from the frame the ped lies on the ground (58501) the two released lines stay at one world
point (-8.4,-12.9,-2.1 from Trevor) for 28 frames. The vehicle: [run] webthrow_host scene 3 on the old code: the let-go lines end 124.6 m from the vehicle (the screenshot's line
standing in the plaza).
Cause: [read] the end of a rope is a handle that must resolve every frame, and a rope whose handle stops resolving keeps its last point. (a) The vehicle's lines end on
`kYankWebTarget`, which resolved only while HostWebWhip::webPoint answered (the state, target not thrown): at the release it returned false and the two released lines (they die
2 s after: Stop 0x1034720) stayed where the car had been. (b) The ped's lines (the line fire's, kept for the yank) end on HostWam's handle; HostWam drops a ped that died or left
GTA's list, which is when the ragdoll lands.
Fix: (a) Ported::yankTrail_ (the vehicle, webWhip_.carriedObject(), while the state holds it): kYankWebTarget resolves to GTA's own position of the entity (World::entityMatrix)
while the lines live or die. (b) Ported::ropePed: the ped and bounds centre a handle last named, so the far end and the joint lookups go on with GTA's matrix of the ped.
After: [run] webthrow_host: farthest a line ends from the ped 0.14 m, from the vehicle 0.00 m (it flies 490 m in the test); scene 6 (GTA stops listing the ped 12 frames after
the release): 0.14 m (before: fails). Tests: webthrow_host scenes 1, 3, 6; mutants 2 and 3.

### 2. One line a hand
Measured before: [run] webthrow_host scene 3 (old code): 5 ropes at once, 3 on one hand (2 held, 3 let go). The ped: [run] k13-spin 2 rows a frame (one a slot); [run]
s4-spinped (the clip's build) 3 rows from the frame the spin_yank clip starts (the yank manager's line on slot 1 beside the line fire's two): gone on main since round 13
(strikeLinesKept_: `on` is false for a ped).
Cause: [read] the vehicle's lines are the yank manager's, started by the hero clips' StartWebLineEvents: WebSling (right hand), the prepare clip (left, right), the heavy yank
(left, right, left). MSM2's manager (0x1032d90) stops the hand's older line before it makes the new one, and a stopped line stays drawn, released and dissolving, for its 2 s
(Stop: timer 2.0): two held plus the older ones dying beside them = five. (MSM2 itself has no vehicle on a web.)
Fix: the manager's `single` flag (+0x54, "a start does nothing while the hand has a line"): HostMeleeWebLines::onePerHand, set for the yank manager only. The first start of each
hand keeps MSM2's time; later starts of a hand that has a line do nothing; a stop event still stops and the next start makes a new line.
After: [run] 2 ropes at once, 1 on a hand, for the vehicle and the ped, held and let-go counted together. Tests: webthrow_host scenes 1 and 3; mutant 1.

### 3. The throw goes where he looks
"Looking" today is [read] the camera: WebWhipHooks::throwAim = Ported's cam_ forward, horizontal, asked every frame from the spin phase until the release; HostWebWhip writes it to
the state's throw vector (+0x314); throwDir() is the velocity of the release (ped: the react graph's fly back along it; vehicle: WhipCarry::throwVelocity) and the heading the
Local turns the hero to in the throw clip (0x129a670's angle: a fraction of the angle left every frame, ending on the vector at the clip's time to +0x348).
Measured before: [run] k13-spin: camera 147.4 deg, the ped thrown along it, Trevor's heading at the release 113.6 deg: 34 deg off, and it stays (the throw clip's turn is over).
Offline (webthrow_host scene 7, old code): the hero faces 36 deg (ped) and 61 deg (vehicle) off the aim at camera 0, up to 62 deg at camera 34.
Cause: [read] the Local's fractions assume the mover applies each facing as given; Ported::moverFacing(.., turn=false) leaves the mover's spring (FacingTurn, facingRates), which lags
the requested turn, and the Local's turn ends at the release. The velocity itself was along the aim already.
Fix: WebWhipHooks::face(facing, exact): exact in phase 4 of a web throw (not the whip); Ported::moverFacing(.., exact) sets the mover's snap bit for that call only.
After: [run] webthrow_host scene 7, camera at 0, 34, -51 deg (ped) and 0, 34, -51, 126, -166 deg (vehicle; a ped behind the camera is not picked): the velocity is 0.0 deg off the
camera and the hero faces 0.0 deg off it at the release (the test asks 5). webwhip_host: a throw with the camera turning 0.14 rad in the throw phase ends along the final aim
(mutant 8). Tests: webthrow_host scene 7, webwhip_host; mutants 4, 6, 8.

### 4. The swing is a circle
Measured before: [run] webthrow_host scene 1 (old code), the ped from 20 frames after the lift to the release: 78 frames, distance from the hero 0.66 .. 2.39 m, 22 steps of the bearing
against the sense, the largest step 0.67 rad, 0.57 turns in 1.3 s. [run] k13-spin (csv, the ped's GTA coordinates, lift 58337 to release 58444): radius 0.3 .. 3.97, 54 steps
against the sense, largest 2.19 rad, 0.08 net turns: the "short area left of Trevor". Duration: lift to release 107 frames = 1.8 s; the whole move, first line (58285) to Trevor idle
(58549), 264 frames = 4.4 s: the intro clip's 0.6 s with the ped still on the ground, the spin and the throw clip's wind-up are MSM2's animation lengths and untouched; the throw clip
plays on about 100 frames after the release with the ped gone.
Cause: [read] + [run] the carried target followed the pose's right web end (igLoc_RT_webEnd, seen from the hero). In the spin clips the hero's root turns only about 47 deg a loop
(heading 150 -> 102 in k13-spin); the arm swings the rest, so the web end wanders in a sector of about 80 deg (the jitter, the target on one side) and sweeps round him only in the
wind-up of the throw. The vehicle's path had the same cause.
Fix (OURS, whipcarry.h; MSM2 has no bot or object on a web): a circle about the hero. The pull goes from where the target was, along its bearing, to the circle whose radius and
height are the pose's web end's (a vehicle's pushed out to its half length + 2.5 m and up); then constant radius and height, the bearing advancing in one sense only (kSense -1, the
sense the pose's web end sweeps through the throw clip): in the spin phase one turn per loop of the spin clip, by its phase (the speed gains with the loops as MSM2's rate does); in
the throw phase on to the release at the clip's time to +0x348, ending where the circle's tangent is the aim (WhipCarry::releaseBearing), the whole turns chosen so the speed goes on
as it was (kOmegaMax 24 rad/s caps it); the camera turning in the throw phase moves the goal and the plan follows. The ped is still the bot host's pelvis on that point, facing him
(holdMatrix); the lines end on the ped as before.
After: [run] webwhip_host (hero fixed): carry 56 .. 94 frames, radius and height constant to 0.0001 m, no step against the sense, the largest step 0.20 .. 0.28 rad (16 deg a frame
at the spin's 2.3 turns a second), the first carry place 0.00 .. 0.02 m from the pull's last, the tangent at the last place 0.000 rad off the aim; lift to release 78 .. 134 frames (the
animation's). [run] webthrow_host scene 1 (whole host, the ped's origin): 78 frames, 2.05 .. 2.19 m from the hero, 0 steps against, the largest step 0.24 rad, 2.34 turns.
Tests: webwhip_host (circleChecks: three vehicles, the turning camera, the ped), webthrow_host scene 1; mutants 5, 6, 8, 9.

### Tests and mutants
[run] ctest by exact name, each Passed: webwhip_host, webthrow_host, melee_weblines_host, enemy_host, hit_audio_host, into_collision_host. TrevorSwingCore.dll links (build-mingw).
The new checks FAIL on the old code (webthrow_host built with the old gta/ sources): the ped's swing (4 checks), the vehicle's lines (2), the ped gone from the list (1), the hero's
facing at the release (9 of 10 pairs). Hand mutants, each run and its output read, then `git checkout` + `touch` after the commit:
1. ported.cpp onePerHand(false): webthrow_host FAIL "Y, vehicle: one line per hand ... (5, 3)": caught.
2. ported.cpp the vehicle trail removed: FAIL "Y, vehicle: every line ... ends on the vehicle": caught.
3. ported.cpp the lost-ped fallback removed: FAIL "ped gone from the list: the lines go on ending on it": caught.
4. ported.cpp face() ignoring `exact`: 6 FAILs "the hero faces the camera's heading at the release": caught.
5. whipcarry.h the circle's radius and height taken from the pose each frame: webwhip_host FAILs "the radius is constant", "the height is constant" (5 in all): caught.
6. whipcarry.h releaseBearing mistaken: 4 FAILs "the circle's tangent at its last place is the aim": caught. The first run of it was NOT caught: the test used releaseBearing itself;
   the test now computes the tangent apart from WhipCarry.
7. whipcarry.h the spin phase's wrap (`if (dp < 0) dp += 1`) removed: NOT caught, an equivalent mutant: the wrong step is -2 pi * 0.97, the same bearing modulo 2 pi (only omega and
   the vehicle's turn rate are wrong for that one frame, and no test reads them).
8. whipcarry.h the aim's change not followed in the throw phase: FAIL "car, the camera turning in the swing: the circle's tangent ... is the aim": caught. The first run was NOT; the
   turning-camera throw was added for it.
9. whipcarry.h the spin at half speed: FAIL "it goes round the hero at least once per full spin loop" (4): caught.

### For the lead: the live checks
Ped (the clip's input): `gta/harness/session.py --attach --owner lead gta/harness/combat_check.py --peds 1 --presses 1 --button WHIP --whip-rb 0.15 --hold 2.5 --dist 6 --shot-gap 0.15`
Vehicle: `gta/harness/session.py --attach --owner lead gta/harness/combat_check.py --peds 0 --vehicle blista --vehicle-dist 7 --button Y --presses 1 --hold 2.4 --tail 5 --shot-gap 0.15`
(also `--vehicle rhino --vehicle-dist 13`; spin_check.py --vehicle blista still gives the thrown distance and the sheet). Not run by me: combat_check with --peds 0 and --button Y
is untried; if it refuses, spin_check.py plus a combat_check on the same dir is the fallback.
This reads the three csvs of a session S (save it as a file under data/scratch/lead and run `python3 file.py S p`, or `v` for a vehicle; the target is the one that moves most):

```
import csv, math, sys, collections
d, kind = sys.argv[1], sys.argv[2]
w = collections.defaultdict(dict)
for r in csv.DictReader(open(d + '/combat_world.csv')):
    if r['kind'] == kind: w[r['id']][int(r['frame'])] = (float(r['x']), float(r['y']), float(r['z']))
tid = max(w, key=lambda i: max(math.dist(p, next(iter(w[i].values()))) for p in w[i].values()))
tp = w[tid]
rows = collections.defaultdict(list)
for r in csv.DictReader(open(d + '/combat_webs.csv')): rows[int(r['frame'])].append(r)
print('max rows/frame', max(map(len, rows.values())), 'max on one slot', max(max(collections.Counter(r['slot'] for r in v).values()) for v in rows.values()))
print('farthest a drawn line ends from the target', round(max(math.dist((float(r['far_x']), float(r['far_y']), float(r['far_z'])), tp[f]) for f, v in rows.items() if f in tp for r in v), 2))
```

What each number should be:
- Item 2: `max rows/frame` 2 and `max on one slot` 1 (combat_webs.csv; before: 5 and 3 for the vehicle).
- Item 1: `farthest a drawn line ends from the target`: a ped at most about 1.6 m (its lines end on its centre and neck, the csv's coordinate is its root), a vehicle at most about 0.5 m
  (its origin), over every frame including the 2 s after the throw (before: 5.39 m for the ped in k13-spin).
- Item 3: in combat.csv at the release frame (the last frame with anim_clip websling_spin_throw before the target's speed jumps; for the vehicle the frame it leaves) `heading` and
  `cam_rz` within 5 deg (before: 113.6 vs 147.4), and the target's direction of travel in combat_world.csv over the 10 frames after (GTA heading = atan2(-dx, dy)) within 5 deg of `cam_rz`.
- Item 4: the target's (x,y) about Trevor's from the lift to the release: bearing monotonic, radius spread a few decimetres (the GTA root of a ped lying along the web), lift to
  release 100 .. 110 frames (k13-spin: 107, the same animation).

### Not sure of
- Nothing of this ran in the game. The circle's radius is the pose's web end's (about 2.1 m for a ped, 4.8 m for a car), the height the web end's at the pull's end; whether it looks
  right with the hero's arm pose (the arm swings the clip's own way; the target no longer follows the hand) is the lead's look: the lines run from his hands to the ped wherever it is.
- kSense (-1) is the sense of the pose's web end in the throw clip (MSM2 axes). The live k13-spin trace is clockwise in GTA's axes (heading falls); the axes are mirrored, so these
  agree, but I did not check the sign against a frame of the video.
- The spin is one turn per loop of the spin clip: at the clip's rate 1.66 .. 3 that is 14 .. 18 rad/s; a vehicle's turn is capped at 12 rad/s (kTurnMax, as before), so it lags the
  circle in the fastest loops; a ped has no cap.
- The first frame of a rope in the offline rig has its far end at the origin (made before its first update); the live csv has no such row, so the test skips it.
- The live camera drifts 2.5 deg during the throw (k13-spin); the aim is the camera at the release, so the hero faces the camera at that frame and the camera moves after it.
- The "5 seconds" of the note I could not pin on one cause beyond the lengths above (the move is 4.4 s, the swing 1.8 s).

## Lead review of round eleven (claude, 2026-10-13)

A Sonnet 5.5 round on the user's notes on clips 05 and 06. Its three commits after its merge of main cherry-picked on main
0fa1a5e43; two commits of mine on top (eb013d905, 52cf49000).
- [run] 11 host tests by exact name pass. Lead mutant: the circle's sense reversed: webthrow_host fails.
- **Live, the ped (clip 06's input, f06b-20261013-120734): fixed as the round says.** Two lines at once, one a hand; the lines' ends
  0.78 .. 0.93 m from the ped's root through the swing and the flight; the swing 2.06 .. 2.18 m from Trevor at a constant 0.77 m,
  the bearing advancing one way, about 2.3 turns in 108 frames; thrown along the camera's heading (Trevor's heading 152.2 = the
  camera's at the release). The round's own live command had `--whip-rb 0.15`, which is before the line is out and gives the kick
  throw; the clip's command has no --whip-rb.
- **Live, the vehicle (f05-20261013-120601): NOT fixed by the round.** Two lines, one a hand (was five): yes. But both lines' far ends
  stayed at one world point (192.1, -938.0, 30.5: where they first met the car) for the whole swing and after the throw: up to 10.6 m
  from the car on the web, 74 m after. The round's offline check said 0.00 m.
  Cause [read: port/webline/manager.cpp at the end cone's hit, webropes.cpp `Hit`]: when a rope's end ray hits something, the port
  takes the hit's entity (`r.entity = hit.entity`) and with none the end becomes a world point. The host's hit never carried an entity
  ("the World's hits have no entity"), so the moment a line's tip met the car's body the line was pinned to the world there. The test's
  fake vehicle has no collision for the ropes' rays, so offline the line kept its target and followed it.
  Fix (52cf49000, webropes.cpp): a ray's hit on a GTA vehicle is a rope entity (handle 0x7e000000 | slot, resolved through
  World::entityMatrix and the new World::entityLead, GTA's velocity times the frame); the port then keeps the end in the vehicle's
  frame, so it goes and turns with it. eb013d905 (the lines' target as the vehicle's own place rather than the carry's place) is what
  holds before the tip arrives; alone it changed nothing live.
- [run] Live after it: blista f05c-20261013-121542: line ends 1.24 .. 2.35 m from the car's origin through the swing and the flight
  (the hit point on its body), two lines; rhino f05-rhino-20261013-121615: 1.1 .. 4.0 m; maverick f05-maverick-20261013-121634:
  1.1 .. 3.6 m. Sheets looked at: the lines run from his hands to the vehicle in every frame, and trail to it after the throw.
- Open: **no offline test has a vehicle the ropes' rays can hit** (the fix is checked live only); props are not given an entity
  (a web on a carried prop will still pin to the world where its tip meets it); the lead's `entityLead` is one frame of GTA's
  velocity and is not measured against the picture.
- Ours, as the round says: the circle (whipcarry.h), the throw's speed, the wrecking.
- Later the same day (lead): tried to close the offline hole and did not. webthrow_host's ropes now get the drawer's assets and the
  World (they had neither), and scene 3b gives the vehicle a body in the World's rays; the scene passes with the vehicle entity
  switched off too, because in the rig no line casts the end ray (in GTA the pinned lines were the rows with rope flags 0x01, the
  ones that follow the hand's web end; the rig's keep their target). So the fix's only evidence is still the three live runs. Next:
  find why the rig's event ropes keep flags 0x03 where GTA's fall to 0x01, then make 3b fail without the entity.


## Round twelve (Sonnet): the web shots seen, the web on the body

The user's note on clip 10 ("it takes like 3 to actually web them to the wall, the first two just web their bodies up ... I want to see the web balls"; his answer (a): the count of three stays, ours must SHOW it as MSM2 does).
Logic untouched (the tap rule, hit counts, wall test, wall state, net). Only what is drawn. Final session `data/gta/sessions/w12d-20261013-145018` (HEAD a16daff83 plugin; stills there: `stills_sbs_wide.png`, `stills_sbs_body.png`, `stills_sbs_wall.png`, MSM2 left, GTA right).

(1) What MSM2 draws, read off dev/webwall-1's video (the second rb x 3 step, 60 fps frames from 19.2 s; frame numbers below are of that cut), and the install:
- THE BALL. The weapon's shot actor `equipment/gadget/wpn_Web_Shooter_Projectile/wpn_Web_Shooter_Projectile.actor` (ShotAsset of the config's default shot, configs/equipment/wpn_Web_Shooter_Weapon.config) holds only a
  conduit, `conduit/equipment/weapon/wpn_Web_Shooter_Projectile/...conduit`, whose ProjectileFlyingStartEvent plays `visualeffect/equipment/weapon/wpn_ImpactWeb_Projectile/wpn_ImpactWeb_Projectile.visualeffect`
  (model `objects/fx/webs/gadget_impactweb/ig_impactweb_projectile_01.model`: 1 mesh, 3,072 triangles, 0.055 x 0.07 m across, 0.42 m long, nose at the origin and the body along -z; material
  gdgt_impactweb_projectile_web; plus the smoke trail material gbl_smoke_sim_trail_no_heat_00) and, at ProjectileHitEvent, `gdgt_ImpactWeb_Projectile_Impact_Splash.visualeffect` (web debris pieces,
  a smoke puff, a liquid splash, gdgt_webbomb_explosion_webline.model). The effect format is not read: the ball's model and size are from the install, the rest from the footage.
  Footage, shot 1: a small round grey-white ball at the hand (frame 51), the stretched capsule from the next frame (52 .. 55), at the arm of the enemy 56, gone at 57; 5 to 6 visible frames. Shot 2: ball 69 .. 72;
  shot 3: 85 .. 89. The flight in game frames is MSM2's own (dev/webshot-5: created on 4108, first move 4109, hit on the eighth move 4116: nine frames of the list).
- THE TRAIL. A thin grey-white line from the hand to the ball (frames 54 .. 56) that stays from the hit back to the hand and fades slowly: still there at 70, 13 frames after the hit, faint.
- THE IMPACT. Hits 1 and 2: a few sparks and the web shell beginning; hit 3 (the one that sticks him): a white mist and flying shreds, frames 93 .. (the net follows).
- THE WEB ON THE BODY. Not constant: after shot 1 a translucent mesh on the struck arm and the side of the torso (58), spreading over the torso and arm within about 10 frames (66, moderate), denser after shot 2
  (76 .. 84), dense blue-white over the whole upper body at 86, then the third's burst. So it grows from the hit and steps up per hit.
- THE PED. The hunter is not idle (see (5)).
GTA before (w10 / f10b-20261013-135020): the shot was `DRAW_LINE` of each frame's one-metre segment (a one-pixel dash near the ped, 28 .. 32 in the clip); the shell was the whole FullShell from the first hit with
the mask-gated pieces, which showed on the arms only (the torso's pieces lay inside GTA's shirt: the chest bone is behind the surface by more than the model's), the same after every hit, and no impact.

(2) Now (all OURS where not named MSM2's; webshot.{h,cpp}, webblanket.cpp, webmesh.cpp):
- WebShotFx (webshot.h): per shot (WebShot now has id, origin = the firing hand, direction, ended, hitPed; webshooter.cpp's fire() / shots(), the hand is the fire animation's: 'the hands take turns', as before) the ball = the install's
  3,072 triangles placed nose at the shot's position, shaded by one light (two-level grey to white, alpha 240); OURS: it starts at a quarter of its length (0.105 m, the footage's round ball) and reaches 0.42 m after 0.42 m
  of flight; not drawn on the hit's frame. The trail = a camera-facing ribbon 1.2 cm wide, alpha 170, from the hand to the nose and after the hit to the hit point, fading over 0.3 s. The burst = shreds (6, 1.2 .. 3.7 m/s, 0.12 .. 0.32 m long,
  0.3 s) and, for the third hit on a ped within 4 s, 30 shreds up to 6 m/s (0.5 s) and seven round puffs (octagon fans, alpha 60 fading, radius 0.1 to 0.55 over 0.4 s). Replaces Host::webFrame's DRAW_LINE. combat_webs.csv rows:
  kind -3 ball, -4 trail, -5 burst (rope = the shot's number, radius = the ball's length / the trail's alpha / the burst's age).
- The shell's build-up (HostWebBlankets::shell(ped, point)): the shot's end point is carried (WebShooter::takeWebHits now returns {ped, point}); the shell draws the pieces within a radius of that point (kept in the torso's frame, goes with the ped),
  radius = 0.05 + 1.3 grow^1.3 m, ragged by a hash of the piece; grow starts 0.2, goes towards 0.6 / 0.92 / 1.0 after the first / second / third hit with a time constant 0.15 s, a hit lifts it to 0.8 of the ceiling it left (kGrow*, kPatch*:
  fitted by eye to the frames above, OURS). The shell's torso depth axis is scaled 1.45 (kShellDepth) so its front lies outside a GTA ped's chest.
- Frame counts, GTA w12d: shot rows (hand to hit): shot 1 from (195.05, -932.49) the right hand, 2 left (-933.08), 3 right (-932.83); ball rows 9 / 8 / 9, trail rows 27 / 25 / 26 (to 0.3 s after the hit), burst rows 19 / 18 / 30;
  nine frames of flight from creation to the hit, as MSM2's; visible in the video 6 frames (25 .. 30, the first ones behind Trevor's head), the web patch from 31. The ped ends pinned to the wall at the third tap (react_webbed_wall, net on the wall).

(3) Stills, what still differs (w12d/stills_sbs_*.png): flight: GTA's camera is behind the hero so the ball flies away along the view, small and above the foreground trail; MSM2's is from the side. Ball: MSM2's has shading and a blue-grey sheen and
a tapered trail, ours a two-level grey capsule and a plain ribbon. Impact 1: MSM2 sparks, ours one patch. Bodies: MSM2's web is a strand mesh with blue sparkles over the back and arm; ours the model's own pieces, white unlit, so on a white shirt it
barely shows and it hangs off the arms like sleeves (the limbs' pose is places only). Burst: MSM2's mist is bigger and bluer. The enemy's pose differs: see (5).

(4) Tests: webshooter_host (new: one shot per tap with its hand, nine frames, ended on its last, ends at the ped, the hands take turns; the drawer fed that list: ball 8 frames with the first 0.105 m, trail >= 25 frames, burst per hit, only the third
big; the shell's growth 0.25 .. 0.88; every polygon faces the eye), webdraw_host (the patch: a radius, only pieces of the whole, a wider patch more), melee_weblines_host, webfire_anim_host, airfire_host, webthrow_host, enemy_host, six blanket oracles:
all pass. The new checks cannot build on main (WebShot has no id / origin / ended, no WebShotFx), and main's combat_webs.csv (f10b) has no kind -3 / -4 / -5 row. Hand mutants (each built, run, restored): ball always full length (3 checks);
trail fade 0.1 s (3); ball drawn on the hit frame (6); big burst from the second hit (1); `ended` never set (13); origin at the target (8); shell ceilings all 1 (1); the shell's hit count not kept (2); the patch filter removed (4); the patch centre at the origin (3).

(5) The ped after hits 1 and 2 (the lead's note: "the ped just stands normally when webbed up?"). MSM2 (take webwall-1 frames 57 .. 90, dev/webshot-3 .. 5 hooks): the hunter does not stand: after the first hit he turns to the shooter (the "?" alert marker at 61), hunches
and steps (61 .. 80: forward lean, one foot forward at 73 .. 77). The take's hooks (docs/re/web-shooter.md rows 3962 / 3996): the first tap of a volley on an unaware bot gets BotStatePlayAnim class 0xcf81507a `StandToTense` (144-byte params, speed 1, blend -1), the same call plays `Idle_Fidget`
on a second hunter; the second tap nothing; the third (effect start) BotStateHitReactGame twice and `React_Webbed_Partial` (0x5ebf400e, requested by the effect, return address 0x16c702c; clip react_dazed_armpartial_thug via React_Webbed_Partial_Group), then the AI's own states (BotStateGoto, BotStateFace).
GTA: the host skips it. A hit only does World::webImpact (struck_: marks the ped as in the fight) and the ped keeps GTA's idle AI; MeleeGuests::webImpact (HostEnemies, enemy.cpp 1281) runs only at the tracker's effect start (the third hit), and no PlayAnim state exists in the host.
Not a small fix, so not made. What it needs: (a) the requester of StandToTense: hook bot_setstate with a stack dump (`pre stk rsp 0x40`) in a new spec on the take (not recorded; the lead's dev/rbaudio-1 was recorded with audio hooks, so presumably without it), candidates the awareness code that turns an unaware bot to alert at a hit; (b) bake the clips of the classes
StandToTense (cf81507a), StandToTense_Move (00f152ba), Idle_Fidget group and React_Webbed_Partial's clip: data/anim/graph/hunter_clips.tsv bakes only the react_* classes, and the groups' clips are in the thug animset (characters/enemy/enm_thug_street/enm_thug.animset: StandToTense_Group, React_Webbed_Partial_Group),
not in enm_Kraven_unarmed.animset; (c) a PlayAnim state for the bot host (HostEnemies takes the ped on the first web hit and plays the class once, then lets GTA's ped go before the third's react), and the face-the-shooter turn of the AI.

(6) Open: the web's look on the body (strand mesh, blue, sparkle; a light or lit tint so it shows on a white shirt: the drawer is unlit white, the accepted ropes use it too); MSM2's per-hit sparks; the burst's size and colour; the pose (5).
The trail's and shreds' numbers are by eye. Wall-clock: the plugin build took about 12 minutes from cold (the snapshot tree), 40 s after.

## Lead review of round twelve (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "I want to see the web balls or whatever what shoot out" and his answer "(a)" (the first two shots must
visibly web the body up). Nine commits cherry-picked on main (one conflict in tests/host/CMakeLists.txt with the audio round: both
sources kept on webshooter_host's line), built.
- [run] 18 exact-name tests pass (webshooter_host, webdraw_host and the six webline_blanket oracles among them). Lead mutant: the
  build-up's levels swapped (more web after the first hit than after the second): webshooter_host and webdraw_host both fail.
- Stills looked at (w12d-20261013-145018: stills_sbs_wide.png, stills_sbs_body.png; MSM2 left): the ball and its trail in flight, a
  burst at the hit, the big burst at the third; web across the torso and arms after shot one, more after shot two. Before: a
  one-pixel line and web on the arms only.
- Merged on the round's own live run and stills; the lead's live run of the merged tree (with the audio round and the smaller sense ring)
  waits for GTA (claude-spidersense has it).
- Open, as the round says: the ped's pose after hits one and two (MSM2: StandToTense on the first tap, hit reacts, then
  React_Webbed_Partial; the host plays nothing: needs the requester found in a take with a bot_setstate hook, the clips baked from
  enm_thug.animset's groups, a PlayAnim state on the bot host); the web's lit, blue look; sparks on hits one and two.
- My mistake while stacking: after resolving the conflict I ran the pick for the rest again though `--continue` had already applied
  it; aborted the second pick.

## Round thirteen (Sonnet): the shot from the wrist, the web's look

The user's note on the web shots clip (2026-10-13): the shots do not come from the wrists (chest?), and the webbed-up texture looks low quality. Logic untouched (tap rule, flight time, hit counts, stages' timing); only where the shot is drawn from and how the web looks. Merged main first (round twelve's files taken from main).

(1) The shot from the wrist. MEASURED first (p-rb-20261013-154716, combat_webs.csv kind -3 / -4 rows against combat_bones.csv, SKEL_R_Hand / SKEL_L_Hand of the firing hand per the fire_anim column R, L, R; scratch script):
| shot (hand) | ball first point to the wrist | to the chest | trail near end to the wrist over its life |
| 1 (R) | 0.163 m | 0.560 m | 0.159 .. 0.423 m |
| 2 (L) | 0.339 m | 0.354 m | 0.282 .. 0.666 m |
| 3 (R) | 0.334 m | 0.243 m | 0.266 .. 0.541 m |
Cause: the flight starts at the graph's pose locator igLoc_*_webEnd (webshooter.cpp hand(), MSM2's pose, not a locator of the wrist) and GTA's arm, which plays the fire animation 2 to 4 frames behind the graph's with a thrust of 0.2 .. 0.3 m, is somewhere else; the trail's near end stayed at that fixed point.
MSM2's emitter is `igLoc_webShooter_R / _L` (docs/re/web-shooter.md line 306, the string in the exe), the joint RT_ / LF_webShooter on the wrist (rig: 3.2 mm from igLoc_*_webStart; tests/host/webshot_origin_check.py checks that on both sides). Now (webshot.h/.cpp, host.cpp webFrame):
- every frame the host reads each hand's web shooter point as GTA draws the ped: GET_PED_BONE_COORDS(hand bone, kShooterInHand), the offset of webStart through retarget.py's wrist alignment (the table host.cpp kLocators already had for the web lines, now one table: host.cpp reads it from webshot.h);
- WebShotFx::frame(shots, dt, eye, &hands): the ball is drawn where the flight is plus the gap between that point and the flight's origin at the creation, fading over the first 1.5 m of flight (OURS: kLeadDistance); at the creation frame the ball is at the hand; the trail's near end is the firing hand's point on every frame it is drawn, after the hit too. The flight itself (origin, direction, nine frames, the hit) is as before: the same webshooter_host checks pass unchanged.
AFTER (w13a-20261013-163958 and w13k-20261013-165910, same recipe): ball first point to the hand bone 0.032 m on every frame of every shot (that is the offset's length: the point is the bone plus kShooterInHand), trail near end to the bone 0.032 m over its life (min = max); to the chest 0.43 / 0.53 / 0.53 m. Audio posts unchanged: bfaf8089 on frames 20780 / 20828 / 20878 = each shot's first ball row (before: three rows too). No `fatal` in script.log.
Stills (LOOKED at): w13a-20261013-163958/stills_shot_origin.png (Trevor zoomed): shot 1 = a round ball sitting on the right fist at the frame it leaves; shots 2 and 3 are the frames about 4 frames after the leaving frame (the video-to-frame mapping is tail-aligned, so +-4 frames): the trail runs from the left / right hand. The GTA arm barely moves in shot 1 (the thrust is small, as round 22/23 found); the arm is out by shot 2 and 3, the ball is already a metre ahead then. What is not changed: that the GTA arm lags the graph's by 2 .. 4 frames.
OURS: the start point (hand bone + the offset) and the lead's fade; MSM2's: the emitter's name and place on the wrist, the flight.

(2) The web on the body. The shell (FullShell enm_male_webwrap_anim.model, 107 joints, 8,934 triangles) has one material, gdgt_webblanket_blanket_01 (graph enm_webshot_impact_growing_01/gdgt_webblanket_blanket_01.materialgraph, 64 constants, 11 slots: noise tiles, the realistic webbing tile + its normal, the swirl noise, the shape texture webblanket_fullshape_02 (2048 BC1: green = the strands as the model's uv lays them, red = their shading) and its normal map, a cube map). tests/host/webshell_material_host.cpp reads it from the install (checks + dumps the textures, 0.03 s); gta/plugin/tools/web_fx.py turns mip 1 of the shape texture into `web_shape` (white shaded by the red channel, alpha = the strands) and spidersense_fx.py --web-dump puts it in trevorswing_fx.ytd (A8R8G8B8 1024^2 with mips, ycdtool; the step 0.7 s wall-clock; a rebuilt ytd needs a cold boot: done, 1 min boot). NOTE data/gta/spidersense is shared: a rebuild without --web-dump drops web_shape (the drawer then draws no shell triangles).
Drawn now (webmesh.cpp buildBlanket, webdraw.cpp): DRAW_TEXTURED_POLY with web_shape's uv, alpha by the texture (x255), colour lit by one sun (OURS: a fixed direction, a normal per triangle toward the eye) between a blue shade (88, 106, 154) and a blue-white light (206, 219, 248); the shell hugs the ped (kShellLoose 1.08 -> 1.0).
THE LIMIT (measured, crashed GTA twice): DRAW_TEXTURED_POLY at 281, 526, 921, 1514 polys in four frames (w13c) and 292, 545, 956, 789 (w13e) crashed GTA on the fourth frame; with at most 500 a frame (w13f) it ran; 1,728 in three frames also ran (w13a-c). So the shell is a COARSE mesh (OURS): the model's vertices clustered by (11 cm position cell, 0.5 uv cell), one representative per cluster (its skin, its uv), the original triangles on the clusters, about 400 triangles on a whole shell (webdraw_host prints 397); the drawer submits at most kTexturedMax = 500 textured polys a frame (a second shell in view is thinned). Before the clustering, every-nth-triangle thinning left a few specks (w13f). Whole-triangle 1-2 cm drawing (8,934) cannot be drawn textured.
Stills (LOOKED at): w13k-20261013-165910/stills_sbs_body.png, MSM2 above (dev/webwall-1 after hits 1, 2, 3), GTA below (4 to 10 frames after each hit). MSM2: a dense translucent grey-blue net over the whole upper body, the torso as thick as the arm, blue sparkles at the edge, lit. GTA now: the real net texture in blue-white on the arms and the chest, growing with the hits, shaded; on a dark shirt it reads, on a white shirt it is fainter (w13h). Still differs: MSM2's is denser on the torso and has the sparkle and the normal-mapped sheen (the normal maps and the webbing tile are not used); our arms' net is a wide sleeve of 11 cm cells; the third hit is the wall blanket (unchanged: the cut pieces, not textured).
MSM2's: the model, its uv, the shape texture, the material's slots and constants (read, not all used). OURS: the colour ramp, the sun, the coarse mesh, the polygon limit's cap.

(3) Tests (tools/capped.sh, ulimit -c 0): webshooter_host (new: the first point of the ball and trail is the firing hand's point on every frame, also after the hit; the first ball is at it, not at the flight's origin; the last ball is on the flight's line), webdraw_host (new: the shell's triangles all whole with uv, lit colours within the ramp, the sun side lighter; 150 < tris <= 480), webshot_origin_check (new, offline: the emitter joints within 5 mm of webStart, one constants table, mirrored hands, the bone ids, web_fx's source), webshell_material_host (new: the shell's material and slots from the install), webfire_anim_host, airfire_host, webthrow_host, melee_weblines_host, enemy_host, the six webline_blanket oracles: all 15 pass. Hand mutants (built, run, read, restored): trail from the flight's origin (fails: a polygon faces away); the hand not followed after the first frame (3: 0.075 .. 0.1 m); no lead (3: the ball first at 0.27 .. 0.75 m from the hand); the other hand's point (3); the sun inverted (1: the sun side not lighter); a fine clustering 3 cm (1); not textured (3); cover threshold 0.9 (3); hands not mirrored in webshot.h (origin check). 
(4) Open: MSM2's torso density and sparkle; a second or third hunter webbed at once shares 500 polys; the wall blanket and the takedown's blanket still the cut-piece look (white, unlit); the leave-frame stills of shots 2 and 3 are +-4 frames; the ped's pose after hits 1 and 2 (round twelve (5)) untouched. Sessions: p-rb-20261013-154716 (before), w13a (origin), w13k (look); w13b-j include the crashes (w13c, w13e) and a ped that died at 0.14 s (w13b, w13d: GTA, not the plugin).

## Lead review of round thirteen (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "the web shots don't come from his wrists ... They come from his chest" and "the webbed up web texture
looks low quality" (items 1 of the final Phase 1 scope). Nine commits cherry-picked on main, built.
- [run] 18 exact-name tests pass (webshot_origin_check and webshell_material_host new).
- Stills looked at (w13a-20261013-163958/stills_shot_origin.png, w13k-20261013-165910/stills_sbs_body.png): the ball sits on his
  fist on the frame it leaves and both trails run from the firing hand; the web on the arms and chest is MSM2's net texture, shaded
  blue-white, growing with the hits. The round's own numbers: the shot's first point 0.032 m from GTA's wrist bone on every frame
  (was 0.16 .. 0.34 m, and 0.24 .. 0.56 m from his chest).
- **Lead mutant, not caught: `kTexturedMax` 5000 for 500.** The cap is what keeps GTA from crashing (the round saw two crashes with
  789 .. 1514 textured polys in a frame), and no test checks that the drawer never submits more. For item 4 (crash safety): a check
  of the cap in webdraw_host with two shells, and a live run with two or three peds webbed at once.
- Merged on the round's own live runs and stills; my live run of the merged tree waits for GTA (claude-yankport thirty-three has it).
- For the play build: `web_shape` lives in the shared `data/gta/spidersense/trevorswing_fx.ytd`; a rebuild without `--web-dump` drops
  it and then no shell is drawn. The play launcher must build the ytd with it.
- Open, as the round says and inside the cut scope only where the user notices: the torso's density, the wall and takedown blankets'
  old white look, the arm's 2 to 4 frame lag on the first tap.
