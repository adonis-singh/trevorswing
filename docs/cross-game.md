# Cross-game interactions

One rule (GOAL.md step 6): when MSM2 traversal touches something from GTA, GTA reacts the way GTA natively
would. The traversal never simulates a GTA object itself; it hands the contact to a GTA mechanism (physics,
attachment, AI event) and GTA does the rest.

How the traversal ped looks to GTA: while traversal mode is active the player ped is not ragdoll-capable
(`SET_PED_CAN_RAGDOLL` false) and its velocity is set every frame (`SET_ENTITY_VELOCITY`), so GTA's physics
still resolves its collisions (`gta/NOTES.md` "Driving the ped"). All checks below use that exact state through
the host adapter (`swing_enter` / `swing_drop`), script `gta/harness/demo_crossgame.py`, run with
`gta/harness/session.py --owner gta demo_crossgame.py`. Evidence paths are under `data/` (gitignored).

## Rule table

| Contact | GTA reaction | Mechanism (native) | Status | Evidence |
|---|---|---|---|---|
| Swing into a car | vehicle is pushed like a GTA collision | pending measurement | not verified | |
| Land on a moving truck | ped rides the truck on GTA physics after the grounded handback | pending | not verified | |
| Zip to a helicopter | heli keeps flying on GTA heli physics/AI with the ped attached | `ATTACH_ENTITY_TO_ENTITY` (verified earlier, `gta/NOTES.md`) | not re-verified | |
| Swing into a ped | ped ragdolls (Euphoria) | pending | not verified | |
| Swinging over / near peds | peds watch, film, flee with their own shocking-event behaviour | `ADD_SHOCKING_EVENT_FOR_ENTITY` | not verified | |
| Crimes / police | wanted system untouched: level, dispatch and chases stay GTA's | host calls no wanted natives | not verified | |
