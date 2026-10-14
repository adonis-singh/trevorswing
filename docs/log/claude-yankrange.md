# claude-yankrange (2026-10-14): a held Triangle at a person that gave no swing, and the web strike's reach

Branch claude-yankrange (on main e0ddb1d58). The user's two notes from the fourth play session (docs/feedback/2026-10-13-play-session.md, verbatim):
1. "Also still someones web a person and swing them around sometimes does the weird thing of attaching webs to them, not swinging them, then trevor does some claw swipe with his hands and it just pushes them back"
2. "Also please increase the distance where I can web zip to others with triangle or swing them, the range is too little"

Tags: [run] ran in a test or the game, [read] read in code.

## Task 1: the cases in which a held Triangle at a person did not give the swing

How the hold is decided [read]: Y starts the line fire (HostWebStrike). The line fire's Local (port/state/web_line_fire_local.cpp) asks the yank through
TM +0x268 (WebStrikeHooksImpl::yank, ported.cpp) in its yank mode 1 (the button held kYankHold 0.26667 s, `YankButton` 0x128c250) or through TM +0x4f0 for an unaware
ped, and takes the strike only in its mode 3 (the button let go before the hold). The hook gave the swing (requestObject, unarmed) or the whip (an armed ped), else MSM2's kick
throw.

Found with the rig of tests/host/webstrike_host.cpp (the whole traversal over a floor, GTA's World faked; the harness is not needed to see states) [run]:

| # | case | before | cause |
|---|---|---|---|
| A | Y let go 18 .. 20 frames (0.30 .. 0.33 s) after the press, standing or running, aware, unaware or armed ped | web_line_fire 51 frames, then idle: the lines out, nothing after (swing and strike both missing) | the host counted the hold from the line fire's entry (four frames after the press) with its own sum and compared it with 0.26667: 14 .. 16 frames x 1/60 < 0.26667, so the hook declined the yank; the Local counted from the press (its ButtonHeld on the cache's hold time) and was in mode 1, so it never took the strike either |
| B | Y held (any length past the Local's hold) while the hero is off the ground: in a jump, or in a fall | web_line_fire 51, then `fall` and the landing: the lines out, nothing after (`jump 12, web_line_fire 51, fall 18, jump_land_idle`) | Ported's yank hook declined for `contactTime < 0` and the Local, in mode 1, took no strike |
| C | the ped dies after the pick while the lines are out, Y held | MSM2's kick throw on a dead ped | World::carryable declines a dead ped; the hook went on to HostSyncedThrow |

Hold lengths 4 .. 17 frames are the strike (tap), 18 and more the swing, in the rig after the fix; before it 18 .. 20 were case A.

Which one the user most likely met [read + run, not seen by him]: A and B both end as "lines out, nothing after, the hero plays the line fire's yank-intro clip with both hands, the web
hit pushes the ped": "attaching webs to them, not swinging them". A is the likelier for "sometimes": docs/play.md tells him "a third of a second or longer" (0.333 s), and a hold of 0.30 ..
0.33 s, the way a person holds a button he means to hold, fell in the gap; B needs a jump or a fall. Not a kick throw: the kick throw (synced_throw) was never reached by a live, unarmed,
listed ped in the rig (requestObject declines only through World::carryable: a dead or dying ped, a ped in a vehicle, an armed one, and the armed one is whipped first). The armed case is
the whip as designed: the weapon is taken, spun and thrown; he said on 2026-10-10 he wants that. It is not changed.

What gives the swing now:
- A: `yankHeld` is the Local's own test (`msm2::input::ButtonHeld(cache, kWebYankBot, kYankHold, -1, true, true)` on the button's age from the press) evaluated each line fire frame and latched
  (webstrike.cpp HostWebStrike::check). The own accumulation (`yankDown`) is gone.
- B: the hook gives the swing in the air up to `kAirYankHeight` 10 m above the ground (ours, ported.cpp; the web throw's state lowers the hero and ends on the ground from 10.5 m up in the rig,
  higher is not shown); above it a hold is the strike: HostWebStrike's TmVf268 falls back to the rush (MSM2's own TM +0x4e8, the zip and the kick) when the hooks decline a held press.
- C: the hook declines a dead ped (webstrike.cpp yank); the line fire ends.
The kick throw is now reached by no case I could make; it stays as the hook's last fallback (a live listed unarmed ped whose carryable is none).

Tests (tests/host/webstrike_host.cpp, all ok): "1d" every hold length 4 .. 40 frames, hero standing and running, aware, unaware and armed ped: the line fire ends in a swing or a strike, the first swing at 18
frames (36 + 36 + 36 checks); "1e" the ped dead 5 / 15 / 25 / 40 frames after the press; "1f" Y held in a jump at five moments, and in a free fall 4 .. 18 m up (swing up to 12 m, air strike above), tapped at the same
heights. Rig additions (ped_world.h): Script::jumpAt, Script::startHeight, Result::heroHeight, a dead ped is not carryable (as GtaWorld).
Mutants [run]: old hold count (webstrike.cpp of e0ddb1d58): 22 FAIL; no `p->dead` refusal: 4 FAIL; no air swing (`contactTime < 0` declines): 7 FAIL; no TmVf268 fallback: 3 FAIL; no height limit: 3 FAIL. Each restored.

## Task 2: the reach

Limits found [read]:
1. The peds the host lists for the WAM and the pick: Ported's `kWamPedRadius = 16 m` (the air melee's reach, "HeroEnemyHalo's radius"), `world.peds(pos_, 16 m)` in the hero frame; the ranged target
   (HostRangedTarget) only knows those peds, so no ped farther than 16 m (3-D, from the hero's origin) was ever a candidate, whatever the config says. The enemy list (kEnemyRadius 50 m) is not it.
2. MSM2's own: `configs/hero/hero_rangedtargetuserconfig.config`, TargetSelection: DefaultRangesXZ WebStrikeRange 30 m, DefaultRange 30 m, DefaultRangesY the same 30 m (YankBotRange 20 m is not in the
   exe's layout and is ignored); the web strike pick is type 1 (WebStrikeRange), the traversal strike's type 2 falls back to DefaultRange (GadgetRange unauthored, -1).
3. Angle: the pick is on-screen and in view only (the rig: 30 degrees off the camera picks, 60 does not at any distance, in both before and after); not changed.

Change [ours, rangedtarget.h `kWebStrikeReachScale = 2.0`, the user's words in the comment]: the list radius becomes 16 x 2 = 32 m (ported.cpp), and the install's WebStrikeRange (XZ and Y) is read as before
and multiplied by 2 where HostRangedTarget loads it (60 m, above the list). DefaultRange (the shot's pick and the type-2 fallback) is MSM2's. Rig result [run]: before, a tap and a hold pick a standing
ped to 30 m (the rig ignored the radius); with the rig honouring the list radius as GtaWorld does: before 16 m, after 32 m; 31 m picks (0 and 30 degrees, tap and hold, aware and unaware), 34 m does not.
Mutants: the radius left at 16: fails; scaleReach removed: fails (31 m past MSM2's 30); WebStrikeRange unscaled: fails. Scaling the type-2 range was a mutant that changed nothing at 31 m
(the line fire's type 1 target takes the unaware ped all the same), so it is not scaled.

Live (below) shows the 16 m list was the limit: the reach was 14 m, now 31 m.

## Live [run] (gta/harness/yank_check.py, new: a ped stands still DIST m away, Y pressed for an exact number of game frames by a pad script, states read from the per-frame csv)
Setup note: session.py boots the game with TREVORSWING_CORE pointing at the worktree's own build, so `gta.sh reload <other tree>` does not change what the game runs; the "before" plugin (e0ddb1d58, built in a
scratch worktree, since removed) was copied into this worktree's gta/plugin/build and reloaded; my first "before" rows were really the after build and were thrown away. Sessions: data/gta/sessions/reachB6, reachB7, reachA4,
reachA5, reachA6, afterT1, afterT2, clip1.

Reach, Legion Square (tp 195 -933), a standing skater straight ahead of the camera, tap = 5 frames, hold = 24:
| distance | before tap | before hold | after tap | after hold |
|---|---|---|---|---|
| 10, 14 m | strike | swing | strike | swing |
| 16 m | line fire 27 frames, then nothing (the ped at the list's edge) | - | - | - |
| 17, 18, 20, 24, 28 m | none (the 31 m row struck an ambient ped, not mine) | none at 17, 24 | strike at 17, 20, 24, 28 | swing at 20, 28 |
| 31 m | - | - | strike (web_rush_to_melee 75 frames) | swing |
| 33, 34, 38, 44, 50, 56, 64 m | none | none | none (32: line fire 28 frames, nothing, the edge) | none |
So today's reach was 14 m (the 16 m list), after: 31 m, about 2.2 times. Angles (from Trevor's heading; the plaza has walls and trees, so this is geometry as much as range): before 30 degrees right: 14 m ok; 45: 8 ok, 12 none;
60: 8 and 12 none. After: 30 right: 14 ok, 16 and 18 none; 30 left: 12 and 20 ok, 28 none; 15 left: 28 ok; 15 right: 28 none; 45 right: 20 and 28 none; 60: none at 12. The rig without geometry picks 30 degrees to 31 m and 60 never.
Beyond 32 m nothing starts: the list radius. What breaks first if raised: not tried (the next limits are MSM2's 60 m scaled range, GTA streaming ambient peds in at 50 .. 100 m).
A ped at the 32 m edge flickers in and out of the list: the line fire starts and ends with nothing (the same "target gone" ending as test 5): seen at 16 m before, 32 m after.

Task 1 live: hold 12 .. 16 frames strike, 17 jitters (before: whip; after 1 of 5 whip, 4 strikes: MSM2's 0.26667 s in real frame times 0.0165 .. 0.0169), 18 .. 24 swing: standing, armed (web_whip 113 frames then idle),
after a jump (jump, hold 24 .. A held 30 frames), in a fall 4 m up: all the swing, before and after. NOT reproduced live: case A (no hold length 12 .. 24 gave the lines and nothing, in the before build either: the live
window between the Local's hold and the host's old count is at most a frame) and case B (a jump or low fall ends before the line fire's question; a fall from 8 m up goes straight to the glide, so no Y reaches
the line fire; the swing state's air start was only run offline). So of the user's note, live shows no case; the rig shows A and B; which he met is not established. What the live runs did show is the target-leaves-the-list ending
(above), which for a ped walking away at the list's edge gives the same picture.

Clip with sound (not copied to the Desktop): data/scratch/claude-yankrange/out/hold_at_27m_swing_and_throw.mp4, sheet.jpg beside it. Sheet (12 frames, 1.4 per second): Trevor standing, the ped 27 m away at the far side of the plaza;
two lines leave his hands (frame 3), he crouches as the ped is pulled in on the web (4); the ped goes round him on the web, Trevor's arm overhead (5); the ped is thrown back out over the plaza, airborne (6, 7); Trevor settles to idle.
The run: web_line_fire 49 frames, web_whip 184, ped dead 2.3 s, thrown to 0.7 .. 4 m of where he stood (the aim point was the ped).

## Tests
Whole `_host` ctest group, 78 targets (-j4, load 13): 66 passed; the 12 not passed are timeouts at 250 s of replay tests that do not use the web strike (air_host, airdive_host, airtrick_host, camera_host, mover_host, overledge_host, scaledledge_host,
wallrun_root_host, attach_host, abilities_tminput_host), map_probe_host (abort, needs the map) and world_queries_host (target not built); not rerun. The 16 tests that use the changed code (webstrike, webthrow, webwhip, webshooter, enemy, ranged_target and the
ped_world.h users) pass.

## Not done / unsure
- Case B's air swing: only offline; the live game gave no moment with the hero in the air at the question. kAirYankHeight 10 m comes from the rig (a swing from 10.5 m up ends on the ground).
- The reach by angle in the live plaza was not separated from walls and trees.
- The kick throw (HostSyncedThrow) is kept as the last fallback; it was never reached live or in the rig after these changes; its use is countable in the csv (a `synced_throw` after `web_line_fire`), no counter was added (main.cpp is the lead's).
- The longer ped list costs one line-of-sight ray a ped from 16 to 32 m (GtaWorld::peds); not timed.

## Lead review (claude, 2026-10-14)

- Stacked on main 3b1c6ddfc (7 commits, no conflict); the tree and the plugin build; [run] webstrike_host, webthrow_host, webwhip_host, webshooter_host,
  enemy_host, ranged_target_host, synced_guest_host, takedown_press_host, finisher_press_host pass. Nothing under port/.
- Read: case A is a defect of the lead's own hold rule of 2026-10-13 (bebddbc67): it counted the hold from the line fire's entry, the Local counts from the press,
  so a press of 0.30 .. 0.33 s fell between the two (the lines and nothing). The new count is the Local's own ButtonHeld. Good.
- The user's "attaching webs to them, not swinging them, then ... claw swipe ... pushes them back": none of A / B reproduced live; the lead's reading (not
  shown): an ARMED ped (a cop: GTA's cops carry pistols) gets MSM2's Web Whip, which takes his weapon, spins it and throws it back at him; the weapon is small
  on screen, so it reads as webs on him, a swipe of the hands and him pushed back. Asked the user.
- Not run live by the lead (the game was held by claude-stairs2): the worker's live numbers stand (reach 14 m before, 31 m after, tap and hold; holds of
  18 .. 24 frames swing). The lead's play-check is the user's session.
