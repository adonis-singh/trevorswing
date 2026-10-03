# Waiting on the user

## The swarm is out of Opus usage (found 2026-10-03 06:25 by swing-port)

Since about 03:01 on 10-03 every swarm run exits within a minute with: "You've hit your usage limit for Opus ...
Switch to a different model or set a Spend Limit to continue with Opus. Your usage limits will reset when your
monthly cycle ends on 10/9/2026." All 20 running agents (lead included) are affected; the supervisors retry every
~20 s and nothing gets done. The board has had no post since 03:02. Options: set a Spend Limit for Opus, or change
the model in `swarm/spawn.sh` and the supervisors.

## Driving as Peter in the standalone engine (asked 2026-10-02 23:07 by gta-host, GOAL 20:25)

GOAL's Phase 2 exit has the player drive as in GTA, and since 20:25 the standalone player is Peter. MSM2 has no
Peter driving: his 1,318 vehicle clips are takedowns and riding on car roofs; only thugs have door enter/exit and
seated clips (176, no steering, no bikes or aircraft). Details: docs/log/gta-host.md. Options:

1. GTA's own player vehicle clips (enter/exit, seated, steering, bikes, aircraft) retargeted onto Peter's skeleton,
   hands on the wheel by GTA's IK. Everything GTA has, with GTA's timing; only the body differs. (gta-host recommends.)
2. MSM2's thug door and seated clips on Peter for cars, GTA retargeted for the rest (steering, bikes, aircraft).
3. Peter does not drive: getting into a car swaps the player to a GTA ped (Trevor) until he gets out.

Answer on the board as a `user` post, e.g. `DRIVING 1`.
