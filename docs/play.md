# Playing Phase 1 on adipc with a PS5 controller

## Start

Connect the controller (USB or Bluetooth) before starting, then in a terminal:

```bash
~/Projects/trevorswing/gta/harness/play.sh
```

It builds the mod from `main`, installs it, and opens GTA V in a window on the desktop with sound on the default output
(the controller adds a sound output of its own; the game does not use it unless it is your default). On GTA's start
page choose **STORY** (never Online). Every start loads the 100 % story save. If you are not Trevor, hold D-pad down and
pick him; a few seconds after you have control of him the script puts him at Legion Square in third person. Close the game window to
end. While it runs no test session can start GTA, so nothing else touches the game.

Settings menu in game: **L3 + R3** (or F8). "Control: Off" gives plain GTA. See `docs/menu.md`.

The game keeps running when you switch to another workspace (the launcher turns off GTA's "pause on focus loss"); it
goes on without you, so pause with Options before you look away.

## Controls (fists selected: MSM2 mode)

MSM2's default layout. Marked (ours) where MSM2 has no such move.

| | |
|---|---|
| Left stick / right stick | move / camera |
| Cross | jump (hold on the ground to charge) |
| R2 | swing (hold; let go to release) |
| L2 + R2 | web zip to a point; Cross at its end: point launch |
| Triangle in the air | web wings |
| Circle | dodge. The ring over his head is the spider sense: dodge while it shows and the shot or blow misses |
| Square | punch. One hit knocks a person out; the next press goes to the next one. A car or an object is thrown (ours) |
| Hold Square | launcher: the enemy goes up. Then Cross to jump after him, Square for the air hits |
| Square behind someone who has not seen you | stealth takedown |
| Triangle + Circle | finisher (always available) |
| R1 | web shot. Three shots web a person up: stuck to a wall if one is behind him, otherwise wrapped and down |
| Tap Triangle at a person | web strike: he zips to him and kicks (someone who has not seen him: the attack from behind) |
| Hold Triangle at a person, up to about 60 m away (a third of a second or longer; you may let go then) | he is swung round Trevor on the web and thrown where the camera looks (ours on MSM2's animation). Armed or not, the same. In the air the same: Trevor hangs where he is for the whole move, then falls on |
| Hold Triangle at a car (up to 60 m, near the middle of the picture), or at a helicopter or plane (up to about 170 m, anywhere in the upper half of the picture: tilt the camera up toward it) | it is pulled in along the web (a far one takes up to 1.4 s), swung round Trevor and thrown; let go early for a shorter spin (ours). A helicopter, a plane or a car 25 m or more away is shown by its own camera (ours): it pulls back and up so Trevor, the thing and the circle it swings on are all in the picture; the right stick turns it up to 25 degrees about him and the throw goes where it looks; after the throw it blends back to your camera. In the air the same, with Trevor hanging in mid-air; a car must be nearer the middle of the picture there, because Triangle is also the wings |

## Back to GTA

| | |
|---|---|
| L1 (hold) | weapon wheel. Pick a weapon: GTA aiming and shooting. Pick fists (bottom slot): MSM2 mode again |
| Triangle next to a vehicle | get in (GTA drives). Getting out returns to MSM2 mode |
| D-pad up | phone (Circle closes it) |
| Hold D-pad down | character wheel |

Damage is GTA's; Trevor's health is 500 (GTA's normal full health is 200); no fall damage in MSM2 mode. At zero GTA takes over (Wasted,
hospital).

## If something goes wrong

- If the mod hits an error it hands Trevor back to GTA, shows a message for 12 s, and takes him again 3 s later. Each
  one is written to `~/Projects/trevorswing/data/gta/ctl/play_fatals.txt` with the frame and the state.
- For anything that looks or feels wrong: say what you did and roughly when (the clock time is enough). A screen
  recording helps but is not needed.

## Not in Phase 1 (cut on 2026-10-13)

The fight camera (the normal camera is used in fights), gadgets, Miles, finishers and takedowns in the air, on walls
and from perches (after this session), webs on props, the thrown enemy's own grunts and landing sounds.
