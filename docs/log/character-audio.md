# Character audio

## 2026-10-03 20:05 — Astra migration and native positioned geometry

Read character-audio migration/complete source swing-port handoff and current audio log.
Both worktrees clean; source's packed-codebook, attenuation, HDR and parameter ports
already preserved on main. No surviving audio worker/job found; no game started.
Scope transfer announced on board; graph/common readers remain anim-blend.

First commit e5e5a9083 published d6bfebdfa: geometry4db82a0, spherical angles4dba790,
built-in dispatch4df7d60. Shared Linux/Windows headcheck PASS; CTest position,
attenuation and parameter oracles3/3 PASS. Geometry400k cases/1.6M checks/0;
portable targeted arithmetic linked to shared oracle libs also1.6M/0.
Logs data/scratch/character-audio/{shared-position,position-portable}.log.

Follow-up adds native listener transform setter4dbbbf0 and strict recorded reader.
Targeted oracle linked to published libraries400k cases/2.2M checks/0. Shared follow-up
and portable setter checks pending. Native angles use listener while optional probe
changes attenuation distance; same-owner scale avoids multiplying emitter scale twice.
No inferred distance law or std trigonometry used. Full ray bytes are compared.

Requested bounded ak_ray_position capture from msm2-harness, with exact label/offset
schema on board. Reader rejects missing nonzero probe/owner targets. No recorded
geometry replay yet; no render, audio mix, gameplay integration or acceptance claim.
Next: per-listener ray selection/spread/focus normalization and Player binding lifecycle.
