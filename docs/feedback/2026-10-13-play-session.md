# The user's play session (item 5 of the final Phase 1 scope): notes as they come

## Verbatim (the user, 2026-10-13 late night, first start of gta/harness/play.sh)
The game doesn't work when I am alt tabbed to any other workspace other than it

## Triage (lead's reading; not the user's words)
- P1: the game stands still while its window is not the focused one. Found [read]: GTA's settings.xml in the prefix has
  `<PauseOnFocusLoss value="1" />` (GTA's default; the harness's headless display never loses focus, so it never showed). play.sh
  now sets it to 0 before every start (2d2ce1c4e). NOT verified in the game: the user's game was running, so no test start was made.
- Not ruled out: Xwayland gives a window on a hidden workspace no frame callbacks, and a vsynced game can then drop to about one
  frame a second. A measurement with a test window was not made (this Hyprland's dispatch syntax refused the command). If the game
  still crawls on another workspace after P1, this is next (Hyprland's renderunfocused rule for the game's window, or a nested gamescope).

## Verbatim (the user, 2026-10-13 late night, playing)
One thing I already noticed, stairs have trevor snap up and down on them, it is not smooth go up or down like either game.

Also, how the hell do I throw people? Whenever I try holding triangle on them, it just web zips to them and goes to their back and does the back finisher I can't throw them

Even when they're FACING me, I hold triangle, webs go to them, trevor doesn't even flip them, he just does some hand attack with his hands, the web stay there, and the ped just gets pushed back. theres no swing at all.

## Verbatim (the user, 2026-10-13 late night, playing; a second message)
Also some finishers where he puts the guys between his thighs and flips them doesn't animate with the peds/cops at all? The ped just stays standing

Also one takedown while it was happening the cop was still shooting me/ in his shooting pose

## Verbatim (the user, 2026-10-13 late night, playing; a third message)
Also it still takes inputs in the game when I have the menu open. b to close the menu just has him dodge.

## Triage of the three messages above (lead's reading; not the user's words)
- P2 stairs: Trevor's height snaps step by step on stairs. Worker claude-stairs (docs/log/claude-stairs.md). No MSM2 reference exists near stairs; a smoothing is ours.
- P3 the throw of a person: "holding triangle" gave the web strike and its back attack, or facing the ped the kick throw with no swing. Found [read, and run in
  webstrike_host]: (a) the swing was only taken with RB held as well; a hold without RB was MSM2's kick throw; (b) the host asked for the button being DOWN when the line
  fire asks (0.43 s in for an unaware ped, 0.83 s for an aware one), while MSM2's own rule is a hold of 0.26667 s: a hold let go before the question became the strike,
  and on an unaware ped that is the zip to him and the attack from behind. Fixed in bebddbc67: the hold is MSM2's 0.26667 s, kept through the line fire; an unarmed ped
  is swung round and thrown without RB (ours on MSM2's animation); the kick throw is left only for a ped the web throw declines. Offline: held 0.35 s and let go, aware
  and unaware, 1.5 / 5 / 10 m: the web throw in all six; held 0.2 s: the strike. NOT checked in the game (the user's game had the lock).
  Not looked at: "the web stay there" after the kick throw (the kick throw is no longer what a hold gives).
- P4 finishers whose enemy keeps standing ("between his thighs and flips them"): worker claude-fincover (docs/log/claude-fincover.md): every pickable move's enemy side.
- P5 a cop in a takedown still aiming / shooting: found [read] GtaThreats::frame never asked whether MSM2 drives the ped, so steer() kept giving the guest its aim task
  and apply() fired his job's shot. Fixed: a taken ped (GtaWorld::taken) is no attacker while taken; his job ends. Built; no offline test covers threats.cpp (natives);
  NOT checked in the game.
- P6 the settings menu: B closed it and the same press reached the game (a dodge). Found [read]: menuTick cleared Host::menuOpen in the frame of the closing press. Fixed
  in fa51b487b: the pad stays the menu's until every button of the closing press is up. NOT checked in the game. "it still takes inputs in the game when I have the menu
  open": no other leak was found by reading (the host reads a released pad while the menu is open); to ask the user what else reacted if it shows again.

## Verbatim (the user, 2026-10-13 late night)
You can let them start the game, I'll play when all is fixed, game is closed rn

## Live checks of P3, P5, P6 by the lead (main 9efffe065, the user's game closed; the play lock was left held with no game running and was released by hand)
- P3 [run: hold-d2, hold-d2--back, hold-d6, hold-d6--back -20261013-2102..2103; combat_check.py --peds 1 --presses 1 --button Y --hold 0.4 --dist 2|6 [--back]]: Y down
  25 / 26 frames, then in all four runs web_line_fire (50 frames facing, 26 unaware) and web_whip (167 .. 177 frames); the ped dead at 2.15 s (facing) / 1.73 s (unaware);
  no strike, no kick throw. Contact sheet of the unaware 2 m run looked at: the ped goes round Trevor on the line and is thrown.
- P6 [run by ctl]: menu open, B down 0.35 s: the hero's states through it and for 1.2 s after {idle}, the menu closed; the same press with the menu closed: {roll, idle}.
  (Found on the way: the ctl command `settings menu` throws "cannot write" in a harness session after `play 1`, which has no ini path. Harness only; not fixed.)
- P5 [run: coptake3-20261013-210858, threat_check.py --peds 1 --dist 1.8 --strike Y,B on a clean boot]: the gunman's warned shot at frame 4314, the finisher (move 676)
  from 4337, `taken attacker=274975` at 4338, no register and no shot of his after it; the hit at 4453. Contact sheet looked at: he is carried through the move and ends
  on the ground, not in an aim pose. (Two earlier runs, coptake1 / 2, hit a stray melee ped left from the runs before instead of the gunman: not evidence.)

## Verbatim (the user, 2026-10-13 late night)
Can you also add more finishers with the same bars I set for the already existing finishers, say like 5 more? It should more automatable now since you now the quality bars I want the issues I pointed out with the existing ones

## The bars, as the lead reads them from the user's notes on the existing finishers (not the user's words unless quoted)
From clips 03 v1 .. v4 (Kill_v23), 04 (Kill_v11), 07 (the takedown) and tonight's play:
1. The enemy plays his side for the whole move and is moved by his own clip ("the finished ped was just still"; tonight: "The ped just stays standing").
2. The pair is placed as MSM2's ("the ped is placed wrong ... he should be on trevors feet"): the enemy's place relative to the hero, frame by frame, against the MSM2 take.
3. The contact moments match ("the moment the kick lands looks different. spider mans lands on their chest"): the hero's height and place at each hit against the take.
4. The slow motion is the move's own, as MSM2 authored it (04).
5. The finisher's camera is in and shows both ("you asked for the finisher once its camera was in").
6. With sound ("Also do audio alongside all this"): the move's MSM2 sounds posted at the take's clip times, and the clip delivered with sound.
7. Nothing teleports: no entity steps more than about 0.3 m in a frame, also at the move's end ("the ped just teleports once the takedown is done").
8. A gunman in the move does not aim or shoot (tonight: "the cop was still shooting me/ in his shooting pose").
9. Delivered as a side by side with MSM2, one version, with what was measured.

## State of the play session's notes (lead, 2026-10-13 night; main ec15ac925)
- P1 focus loss: play.sh sets PauseOnFocusLoss 0. Not checked on the desktop.
- P2 stairs: merged (docs/log/claude-stairs.md with the lead's live before / after); clip 11_stairs_before_after__gta_only.mp4 in the folder. No verdict yet.
- P3 the throw on a held Triangle, P5 the gunman in a move, P6 the menu: merged and checked live (above).
- P4 the finisher's ped standing: one cause fixed (P5's), a watchdog added (docs/log/claude-fincover.md); the "thighs" case itself not reproduced on an unarmed ped.
- Five more finishers: worker claude-finbatch, running.

## Five more finishers delivered for a verdict (lead, 2026-10-13 night; main 5dab0de38)
Kill_v6, v13, v14, v16, v20 as side by sides with sound (12_ .. 16_ in the feedback folder), each run with the take's camera clip forced and checked by
gta/harness/finisher_bar.py (8 of 8; the runs fin-v6 .. fin-v20 -20261013-2340..2342; logs claude-finbatch, claude-fincam, claude-finsound with the lead's reviews).
Told to the user with the numbers: v20's placement is at the 1.0 m limit; v6's later hit sounds are 0.09 .. 0.12 s late; in play the camera clip is the host's own
pick and not every clip of every finisher passes (v6 camera3's 0.2 s direction blip is undiagnosed); the landing sound is about 0.2 s before the take's; the web
shot sounds inside finishers and the hard ground slam are not posted; single sounds' loudness was not measured. Not among the five: v17 (the 2.1 m jump at the
join), v15 / v26 / v24 (no clean reference). No verdict yet.

## Verbatim (the user, 2026-10-14 00:5x, after a second play session)
two things:

* the swing to throw things like vehicles, people etc animation is a bit unbaked and his hands sometimes move weird depending on where he was looking and where the target was. And the target doesn't get thrown where I am looking too, which is a bit unsatisfying
* closing gta doesn't close it fully? I tried closing it just now and its just stuck on exiting, force kill it and fix this

## Triage of the two notes of 2026-10-14 (lead's reading; not the user's words)
- P7 the web throw's aim and hands: worker claude-webthrow (docs/log/claude-webthrow.md). The accepted clip of the person throw was a run with the camera still and
  the ped straight ahead; in play the camera turns and the target stands at any angle.
- P8 the game stuck on exiting. The stuck game [run, read from /proc]: its main thread had ended (zombie) with 10 threads left, one a Wine thread in a wait, the
  rest the graphics driver's; killed with `wineserver -k`, the launcher and the lock ended with it. Reproduced headless on main de783b5f6 [run]: boot, Alt+F4,
  Enter at GTA's "quit" prompt: the same state for the 40 s watched. Cause [read, then shown by the fix]: at ExitProcess every other thread is ended and the
  DLLs' detach runs on the one left; the plugin core's static destructors wait for the sound engine's and the workers' threads, which no longer exist. Fix
  (aafd121c0): the core's DllMain ends the process at DLL_PROCESS_DETACH with the process exiting (reserved != nullptr), before the destructors; a hot reload
  (FreeLibrary) still runs them. After the fix [run, the same steps]: no process of the game left 5 s after Enter, watched 30 s; the hot reload before it
  worked (active=1 after it). The harness never showed this because it ends the game by killing gamescope and the Wine server.
  The first play session's stale lock ("held by play" with no game) was probably the same hang ended by hand; not shown.

## State of P7 (the web throw), lead, 2026-10-14 02:5x; main 476f2e457
- Where it goes: fixed and delivered (clips 17, 18): the cause was not the direction (0.2 degrees off the camera's heading) but the place it leaves from, 2.2 m
  (person) / 4.6 m (car) beside the screen centre's line; it now aims at what the screen's centre is on (throwaim.h, ours). Live: the person 0.5 m from the aim
  point (the lead's own run 0.53), the car 0.2 m (the worker's open-ground runs; the lead's car run hit a wall). No verdict yet.
- The hands: half done (the spin: forearm to web 91 -> 39 .. 49 degrees for a person); the throw's last half second not fixed (59 mean). Round three, worker
  claude-webthrow3, with a ped or vehicle in the middle of the picture as an aim.

## State of P7 after round three (lead, 2026-10-14 03:4x; main 75d283ed1)
- Where it goes: a ped or vehicle near the screen's centre is the aim now, else the centre ray's hit, else 30 m ahead (throwaim.h, ours). Clips 17 v2 / 18 v2
  (a person and a car thrown at a man 25 m away). Live by the lead: the car 0.81 m from his chest and he dies; the person 0.43 m, lands 0.5 m from him.
- The hands: the lead's target ("forearm along the web") was wrong: MSM2's whip clip holds the arm overhead with the web end circling below (the clip's own
  forearm is 90 degrees off its own web end). Fixed is only round one's turn with the circle. Open by eye: the throw's last quarter second (the hand whips on
  his left, the thing comes forward on his right). Asked the user whether the throw looks right now or what looks unbaked; nothing running until he says.

## Verbatim (the user, 2026-10-14, third play session)
Dude I am in the menu. I am pressing circle and it is not exiting and instead in the background I see trevor dodging.

Same with joysticks/wasd, even using keyboard doesn't fix it

## Triage (lead)
- P9 GTA's pause menu: [run, read-only on his game] IS_PAUSE_MENU_ACTIVE 1, the plugin's own menu closed, the host active (idle). Cause [read]: Host::tick ran on
  under GTA's pause menu: it read the pad (Circle = the dodge) and disabled GTA's player controls every frame, so the menu took neither the pad nor the keys.
  Fix 518bd70fd: while the pause menu is open the host does nothing (no pad, no disabled controls); after it closes the pad stays released for the host until
  every button is up. Reproduced and checked headless [run]: on main 5a2fa30a4, the menu opened by the pad's Start: the pad's B made the hero roll and neither
  BackSpace nor Escape closed the menu (his case); on the fix: B under the menu leaves the hero as he was, BackSpace closes the menu, the hero is idle after.
  Not checked: closing with the real controller's Circle (the harness's pad cannot reach GTA's menu: it is injected by the host, which now stands still).
  His game had ended (cleanly, nothing left, the lock released) by the time the fix was ready.

## Verbatim (the user, 2026-10-14, fourth play session, on main e0ddb1d58)
Dude now I can't even open the menu, the moment I press the option button it goes to menu for ONE frame and immideately goes back to the game

Also stairs are still snappy

Also still someones web a person and swing them around sometimes does the weird thing of attaching webs to them, not swinging them, then trevor does some claw swipe with his hands and it just pushes them back

Also please increase the distance where I can web zip to others with triangle or swing them, the range is too little

## P9 again: the pause menu open for one frame (lead)
- Cause [read]: the host opened the menu itself on the Start press (ACTIVATE_FRONTEND_MENU, GTA's pause being among the controls it disabled); since 518bd70fd
  it stops disabling under the menu, so GTA saw the still-held press and toggled its menu shut the next frame. The headless check of 518bd70fd missed it: the
  harness's pad is injected by the host, so it stopped reaching GTA once the menu was up, unlike a real pad.
- Fix aa249c5ae: GTA's pause controls (199, 200) stay enabled; GTA opens and closes its own menu; the host does nothing under it; the harness's injection now
  comes before the pause check so it reaches GTA under the menu as a real pad does.
- Checked headless on aa249c5ae [run, screenshots looked at]: the pad's Options held 0.25 s: the menu open at 1.5 s and at 3 s after; the keyboard's BackSpace
  closes it, Trevor idle after; Escape also closes it (on main e0ddb1d58 neither key closed it). Seen: while the menu is fully open the plugin's script does
  not tick (ctl gets no reply), so nothing of the mod can act under it. Not checked: the real controller's Circle.

## Verbatim (the user, 2026-10-14)
screw weapon grab, just person grab imo

- Done (c04d4a64c): a held Triangle at an armed ped swings him like an unarmed one; GtaWorld::carryable no longer refuses an armed ped (it did: an armed ped
  would have fallen to the kick throw); MSM2's Web Whip of the weapon is behind `g_weaponWhip` (off), on only in its tests. Live [run, arm1 / arm2]: web_line_fire
  50, web_whip 176 (the person's spin; the weapon whip is 113), the ped dead at 2.20 s.
- P2 stairs round two and P3's fallback / the Triangle reach (claude-stairs2, claude-yankrange): merged with lead reviews in their logs.

## Verbatim (the user, 2026-10-15, fifth play session, on main c37aa1a5e)
two things: the range for grabbing and swinging is still too low. also when I do that in the air, lets say I jump off a ledge and then do the swing thing, it should play it mid air, frozen for a moment. also i cant really do it on helis in the real game since they're so high up. make it easier to get helis with this and think about how it looks when i'm on the ground and it do that to something so high above me

## Verbatim (the user, 2026-10-15, on the stairs after round two)
Stairs still look extremely buggy/snappy in a way that might be hard to see in stills, but its very obvious in continious video

- P2 round three: worker claude-stairs3, measured against GTA's own Trevor on the same stairs and judged on continuous video, not on stills or the ped's origin.

## Verbatim (the user, 2026-10-15)
also really annoying that when I web zip attack some peds, they get hit and it makes the satisfying noise, but they only die like a few seconds later, they just crumple over after getting into a fighting pose. its funny but not what i want
- P10 (web strike victims die late) [run, main facac5b8d, headless]: a tap of Triangle at a pedestrian 8 / 14 m (web_rush_to_melee, melee_synced, React_Knockdown):
  kicked, flies, lies, dead at 1.39 / 1.60 s; at an unaware one (traversal strike, React_TraversalStrike_Ground, 141 frames): dead at the clip's end, 3.2 s;
  at gunmen shooting at Trevor (3 runs) and at fist fighters (2 runs): kicked, knocked down within 0.5 s, lying. GTA's clip time matched the host's on every row
  but the first. Not reproduced; sheets looked at. Asked the user which peds and what came before.
- Found on the way: the machine was rebooted on 2026-10-15 and the merge loop (tmux `merge`) did not come back: main had not moved since c37aa1a5e; restarted
  (`systemd-run --user --scope -q --slice=swarm.slice tmux new -d -s merge tools/merge_loop.sh`). And a kept harness game died with its boot's unit when no tmux
  server existed before it: gta.sh now starts the tmux server in its own scope (facac5b8d).

## Verbatim (the user, 2026-10-15, on clips 19 and 20)
19 is good. in 20, it highlights an important issue ive seen in other places too. the webs attached to the ground, not to the subject. this also happens when I'm very close to the target, it attaches web to the ground next to them, not on them but it still does the whole swing and looks weird

- ACCEPTED: 19 (the helicopter grab). P11: the grab's web lines end on the ground beside the target (from above, as in 20, and at close range); worker claude-weblineend.

## Verbatim (the user, 2026-10-22, answers; with a screenshot of clip 20: Trevor in mid-air, legs as if standing)
> Late web-zip deaths: I couldn't reproduce them. I need to know who the target was and what happened just before.

it was just normal peds, I triangle'd on them and it did the whole animation and noise, but they stood normally and then a second later, after, just fell over with no feedback

12-16 look all good anim wise, but some don't have webs where they should attaching to the enemy/elsewhere.

in 20, as in the screenshot, he also looks like he's standing midair. see if theres a more appropriate msm animation to use here thats more like throwing someone midair? ik he can do this with fire hydrants and boxes and stuff in places

for heli, it coming closer is way too boring and same-y. you put a web on it and it just moves in a straight line towards trevor at like 10 meters per second or whaetever, it feels bad.

throw arm looks fine in the clips i can see

## Triage (lead's reading; not the user's words)
- P10 again: the ped's reaction does not play at all ("stood normally"), then the death lands a second later with no reaction. Not seen with the harness's
  test peds (one male model, a_m_y_skater_01): first suspect, ped models whose skeleton or clip set the bake does not cover (women, other body types).
- Finishers 12 .. 16: ACCEPTED as animation. Open: MSM2's web lines in the finishers (to the enemy and to the surroundings) are not all drawn.
- P12 clip 20: the grab from mid-air plays the ground whip's pose (he "stands" in the air). Find MSM2's own air throw (the environmental-object throws in
  the air: hydrants, boxes) and use it for a grab made in the air.
- P13 the helicopter's pull: a straight line at constant speed "feels bad"; to redesign (ours).
- The throw's arm: fine (closed).

## Verbatim (the user, 2026-10-22, on clip 11 v2, then v3)
there is still snapping in stairs dude, in the video u sent. look deeper. in 11.
- Round four (docs/log/claude-phase1.md (50)): GTA's leg IK popped the drawn body a step per tread; off while the host has him. Clip 11 v3.
yeah walk is fine now
- P2 stairs: the walk accepted. Open, offered and not asked for: the camera's pull-in off a landing going down (MSM2's own collision).
