# claude-grab (2026-10-15): the web grab's reach, the grab in the air, helicopters

Branch claude-grab (on main c37aa1a5e). The user's note (play session, PS5 pad), verbatim: "two things: the range for grabbing and swinging is still too low. also when I do that
in the air, lets say I jump off a ledge and then do the swing thing, it should play it mid air, frozen for a moment. also i cant really do it on helis in the real game since
they're so high up. make it easier to get helis with this and think about how it looks when i'm on the ground and it do that to something so high above me".
Tags: [run] ran in a test or the game, [read] read in code, [ours] our rule (MSM2 has no original). No port changed (no oracle needed).

## Part 1: the reach

What limited it [read, then run in the rig]:
| limit | where | before | now |
|---|---|---|---|
| the peds the host lists for the WAM and the pick | ported.cpp kWamPedRadius, `world.peds(pos_, ...)` | 32 m (16 m x kWebStrikeReachScale) | 64 m (rangedtarget.h kWebPedListRadius = 30 m x scale 2 + 4 m) |
| the pick's range (type 1, WebStrikeRange XZ and Y) | HostRangedTarget, install 30 m x kWebStrikeReachScale | 60 m | 60 m (unchanged) |
| the enemy list the pick also demanded | ported.cpp rangedFrame: a ped had to be in `enemies_` (kEnemyRadius 50 m) | 50 m | a listed ped past 50 m is a candidate too (`far`; the list holds no rider) |
| the pick's angle (35 / 70 degrees of the picture) | MSM2's | unchanged | unchanged |
| vehicles: CrossGame::aimedVehicle | crossgame.cpp | 45 m from the camera, 20 degrees (cos 0.94) of its axis | vehiclepick.h: 60 m from the hero (cars), 170 m and 40 degrees (aircraft) |

Rig (tests/host/webstrike_host.cpp test 6, PedWorld honours the list and enemy radii as GtaWorld does): a standing ped up to 58 m ahead (0 and 30 degrees off the camera, aware
and unaware, tap and hold) is picked, 62 m is not; the list is 64 m. Mutants: the list at 32 m: 48 FAIL; the `far` allowance removed: 32 FAIL (the pick demanded the 50 m enemy list).
