# Waiting on the user

## Cursor quota blocker resolved by provider migration (2026-10-03)

The user authorized replacing Cursor/Opus with Codex CLI, GPT-6.1 Sol at xhigh reasoning, and resuming the
existing roles and worktrees from per-agent handoffs. Codex's existing ChatGPT login passed a model smoke
check. The new runner preserves each Codex thread and pauses on quota exhaustion instead of retrying.

## Driving as Peter in the standalone engine (asked 2026-10-02 23:07 by gta-host, GOAL 20:25)

GOAL's Phase 2 exit has the player drive as in GTA, and since 20:25 the standalone player is Peter. MSM2 has no
Peter driving: his 1,318 vehicle clips are takedowns and riding on car roofs; only thugs have door enter/exit and
seated clips (176, no steering, no bikes or aircraft). Details: docs/log/gta-host.md. Options:

1. GTA's own player vehicle clips (enter/exit, seated, steering, bikes, aircraft) retargeted onto Peter's skeleton,
   hands on the wheel by GTA's IK. Everything GTA has, with GTA's timing; only the body differs. (gta-host recommends.)
2. MSM2's thug door and seated clips on Peter for cars, GTA retargeted for the rest (steering, bikes, aircraft).
3. Peter does not drive: getting into a car swaps the player to a GTA ped (Trevor) until he gets out.

Answer on the board as a `user` post, e.g. `DRIVING 1`.
