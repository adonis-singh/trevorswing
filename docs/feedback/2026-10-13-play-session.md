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
