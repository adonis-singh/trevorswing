# TrevorSwing settings menu

Open and close it in game with **L3 + R3** (click both sticks) on the controller, or **F8** on the keyboard.

- D-pad up / down: pick a row
- D-pad left / right or A: change the row's value
- B, or A on "Close": close the menu

GTA ignores the pad while the menu is open. Each change applies at once and is saved.

## Options

| Row | Values | What it does |
|---|---|---|
| Control | MSM2 on foot with fists (default) | Trevor with fists is always in MSM2 mode on foot: MSM2 walking, running, jumping, swinging, wall crawling, gliding. The weapon wheel (LB) opens on the ground and in the air: picking a weapon hands him to GTA with it (in the air when he lands); picking fists keeps him in MSM2, or puts him back in MSM2 at once when he had a weapon. In GTA's skydive (GTA's own wheel does not work there) LB puts him in MSM2's fall with the wheel open. Vehicles, the phone, the character wheel, cutscenes, death and arrest also hand him to GTA. |
| | MSM2 for traversal only | The old way: Trevor walks and runs in GTA. On the ground A (jump) starts MSM2 traversal; in the air RT starts a swing; a fall that would hurt him is caught in MSM2. When he lands and settles into idle or a run, GTA takes him back. Back cancels traversal. |
| | Off (GTA only) | The mod does nothing; plain GTA. |
| Traversal perks | recorded save (default) / all | Which MSM2 suit upgrades the traversal uses: the ones from the recorded Peter save plus fully upgraded web wings, or every perk. |
| Web wings mesh | on (default) / off | Draws MSM2's web wings on Trevor while he glides. Off keeps the gliding, without the mesh. |
| MSM2 audio volume | 100 % (default) .. 0 %, in steps of 10 | The volume of MSM2's own sounds for Trevor (web shots and zips, swing whooshes and wind, web wings, suit cloth, landings, footsteps, efforts), which MSM2's sound engine plays from your MSM2 install. GTA's own sounds (world, traffic, his footsteps outside MSM2 mode) keep GTA's volume. While MSM2 has him, GTA's own footsteps, clothing sounds and pain lines for Trevor are off: MSM2's replace them. |
| Controller rumble | MSM2 (default) / off | While MSM2 has Trevor, the pad rumbles as MSM2's does: MSM2's sound engine plays its haptic effects to its controller output, and the pad gets that output's motor levels (MSM2's own path). GTA's own pad shake stays off while MSM2 has him. Off: the pad stays still while MSM2 has him. |
| Error messages | on (default) / off | When the mod hits an error it hands Trevor back to GTA and swings again 3 s later; this shows or hides the message about it. |
| Close | | Closes the menu. |

## The settings file

`TrevorSwing.ini` in GTA's game folder, next to `PlayGTAV.exe` and `TrevorSwing.asi`
(`~/Games/GTAV/TrevorSwing.ini` on adipc). It is read when GTA starts and rewritten on every change in the menu.
You can edit it by hand while GTA is closed:

```
# control: fists | traversal | off; rumble: msm2 | off; audio_volume: 0 .. 100 (steps of 10); the others: 0 | 1
control=fists
all_perks=0
wings_mesh=1
rumble=msm2
audio_volume=100
notices=1
```

Lines starting with `#` or `;` are comments; no comments after a value.

A wrong key or value stops the plugin at start with the error in its log, so fix or delete the file.

Only `gta/harness/play.sh` games use the file. Harness sessions (boot.py, sbs_host.py) run on the defaults and set
options with the `settings key=value` ctl command.

## Hero (Peter / Miles moveset)

Not in the menu yet: only Peter's moveset is baked. Miles needs his animation classes baked with all variants, the
boot check passing with them, his traversal tuning, and his moves checked against MSM2 Miles recordings.
