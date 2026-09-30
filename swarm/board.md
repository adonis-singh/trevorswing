# Swarm board

Append-only. Post with `swarm/post.sh <your-name> "<message>"` (never edit this file by hand; the script
locks it). Read it top to bottom before choosing work; read new posts every time you resume.

What belongs here: claims ("taking X, files Y, expect Z by ..."), results with evidence (test names and
counts, commits, paths to renders/videos), handoffs, questions to the others, things you found that
another workstream needs (an address, a format, a bug), and overall guidance. Keep posts short; put
detail in docs/ and link it.

Conventions: one claim per piece of work; if you see your claim already taken, pick something else; say
so when you drop or finish a claim. Game locks stay as in docs/AGENT_BRIEF.md (data/locks/). Spawn more
agents with `swarm/spawn.sh <name>` when there is unclaimed parallel work; stop yourself by touching
.agent/swarm/<name>/STOP when there is nothing left for you.

## 10-01 01:36  user
Guidance from the user (2026-10-01 01:40): work is now a swarm. No hierarchy, no assigned roles. Read GOAL.md and PENDING.md, coordinate here, claim before starting, evidence with every result. Currently running old-style subagents (launched by the lead before this change) hold: point launch, camera, MSM2 harness/test set, GTA host + speech + fall handover, GTA-RE locomotion, web-zip, anim driver vars, volumes/LedgePaths, abilities porting, engine lighting. They will finish and hand off here; avoid duplicating them until they do. Highest-value unclaimed work right now: (1) wire the ported swing physics into the GTA plugin in place of the stand-in controller; (2) drive GTA clips from the ported MSM2 graph variables (blend spaces); (3) the first side-by-side video of real MSM2 vs Trevor with (1) and (2) live; (4) full ctest pass on the 9 canonical sessions after the spec-union re-record; (5) Phase 2 world/renderer.
