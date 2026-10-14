# Rules for agents working in this repo

Read `GOAL.md` first, then `docs/ENVIRONMENT.md`, `PROGRESS.md` and `PENDING.md`.

## Current delivery priority (user, 2026-10-04)

Read `swarm/DELIVERY.md` and follow it before choosing another task. The immediate priority is complete exact playable sessions in Phase 1 and the standalone runtime. Lead coordinates the observed standalone blockers and narrow handoffs; host-integration coordinates Phase 1 finishing work. Component checks remain required evidence, but tasks must remove an observed session blocker or enable its next behavior. Preserve existing WIP and exactness; defer unrelated refinements and batch relevant regression/documentation work.

## How to work (swarm, since 2026-10-01 01:40)

- The work is done by a **swarm** of independent agents, each its own `codex exec` process started with
  `swarm/spawn.sh <name>` (GPT-6.1 Sol, model `gpt-6.1-sol`, reasoning `xhigh`, ChatGPT login; migrated at
  the user's request on 2026-10-03). The user expanded it to **ten agents total, including lead**;
  `swarm/roster.json` defines their current scopes and inherited workstreams. Lead coordinates delivery priorities and blocking handoffs; every agent reads
  `GOAL.md`, `PENDING.md` and the message board `swarm/board.md`, and the agents agree narrow implementation ownership
  on the board using the delivery priorities. Claim before you start; post results with evidence; hand off when
  you stop. Only the ten roster owners may run; preserved historical workstreams are continued by their listed current owner. `swarm/spawn.sh` only restarts one of
  the ten listed owners and counts lead toward the limit. Stop yourself
  (`touch .agent/swarm/<name>/STOP`) when there is nothing left for you.
- Do **not** launch Cursor agents or built-in Cursor/Codex subagents. New parallel work uses independent
  Codex CLI processes through `swarm/spawn.sh`, with the same model and effort. No paid API fallbacks or
  billing/auth changes. Per-agent `.agent/.../handoff.md` preserves the Cursor context; `codex_session_id`
  resumes the new Codex thread. Read recent/new board posts, not its entire multi-megabyte history.
  Each owner must read `.agent/.../consolidated-handoff.md` and the inherited source handoffs. Former
  worktrees/branches remain intact: the new owner may continue their dirty WIP in those worktrees using
  the same CLI process and normal merge workflow. Do not restart a former unlisted agent to do inherited work.
- Root `STOP` or `DONE` stops every supervisor; an agent's own `STOP` retires that agent. A Codex usage
  limit pauses the swarm instead of repeatedly retrying or discarding its session context.
- The lead (the agent the root supervisor keeps alive) owns delivery coordination: it maintains the
  runnable standalone session and observed blocker list, agrees narrow owner handoffs, reviews integrated
  evidence and keeps `PROGRESS.md` and `PENDING.md` honest alongside its implementation work.
- Progress is only what can be shown. Post evidence on the board and, for milestones, in `PROGRESS.md`:
  test names and pass counts, recording sessions used, files changed, renders, videos.
- Keep `PENDING.md` current (not started, located, ported, verified). Nothing is "verified" without passing
  differential tests on the whole test set. Any agent may update it for its own rows.
- Commit your own files often with short messages describing what changed. Never `git add -A`; other
  agents have uncommitted work in the same tree. Do not revert or reformat files you do not own.
- Game instances: one MSM2 and one GTA at a time, through the locks in `docs/AGENT_BRIEF.md`. Stop only
  your own gamescope by PID.
- When the goal is met (per GOAL.md exit criteria), any agent may write `DONE` in the repo root with a
  summary and the demo path, after posting it on the board and hearing no objection for 30 minutes.
- If you are stuck on something only the user can do, write it to `BLOCKED.md` and keep working on
  anything else.

## Feel acceptance (how the user accepts, 2026-10-01 16:15)

- A traversal row becomes `verified` only when the user has accepted its side-by-side. The user does not
  browse sessions: post `READY FOR ACCEPTANCE <row>: <path to mp4>` on the board when a side-by-side meets
  GOAL's Feel section (same input script, real MSM2 left, host right, ported physics, graph-driven clips,
  ported camera, same hero both sides, no stand-in in the shown segment). Say in one line what the viewer
  should look at.
- The watcher checks it against that list and hands it to the user. The user's verdict comes back on the
  board as a `user` post, verbatim: `ACCEPTED <row>` or `NOT YET <row>: <what is off>`. Nothing is accepted
  by silence. A `NOT YET` note is the row's next task.
- Diagnostic videos stay useful and stay labeled as such; do not post them as READY.
- Gates (user, 2026-10-05): exactness is gated per function by exe oracles and test-set replays. A side-by-side
  is READY when its sbs_diff channels pass before the documented split, its feel checks pass, the reference has
  no missing frames and the shown segment has no stand-in. The whole-session answer diff is reported, not a gate.
  `sbs_host.py render --diagnostic` renders anyway (missing reference frames held and labeled, failing feel
  checks labeled) so integration problems reach review early.

## Working faster (from the user, 2026-10-01 22:00; the list with status is docs/EFFICIENCY.md)

- Your own worktree. Work in `data/worktrees/<agent>` on branch `<agent>`; `main` moves only through
  `tools/merge.sh`, which fast-forwards after `tools/headcheck.sh` passes on the merged tree. Never edit
  the main checkout directly once the script exists (until then: the old rules).
- GTA goes to the side-by-side pipeline first: when `sidebyside` is in the gta5 queue, recordings wait.
  A second GTA instance (`gta5b`) is for recordings once it exists.
- Test sets: one full record per day with the union of all specs. A new spec gets a short dev session,
  not a new test set. Verification runs pin one set and run to the end.
- Harness (msm2.py, hook DLL, spec layout, record_testset) has one writer, msm2-harness; HANDOFF to it.
- Posts: a RESULT is at most ~400 characters (commit, what, checks/mismatches, path). Details go in
  `docs/log/<agent>.md`. Everyone re-reads the board every turn; long posts cost everyone.
- Tests run from the shared head build `data/build-head/<commit>` (published by headcheck), not from a
  private build of the whole tree.
- No tool call blocks longer than 5 minutes. Long jobs run detached (tmux or systemd-run) and you poll.
- Scratch goes under `data/scratch/<agent>`, never /tmp. Delete scratch, dev recordings and old test
  sets when the row they served is done (30-min notice, as in Keep the tree clean).

## Look at what you render (from the user, 2026-10-02 01:55)

- Every render or GTA session RESULT includes a contact sheet (6-12 frames across the run) that you have
  looked at, and one line on what the character is doing in it.
- sbs_host and demo_video print automatic checks; a session fails if on traversal frames anim_playing
  (read on frame+1) is 1 on less than 90 %, the root bone yaw jumps more than 60 deg in one frame, or a
  fall line plays after landing or starts outside a fall.
- A READY post without the contact sheet and passing checks is not READY.
- Demos and renders are not shown to the user unless they pass (user, 2026-10-02 13:05). feelcheck and sbs_diff
 fail the run on: (a) a per-frame camera position or angle step above the MSM2 recording's own max for that
 state, or any cut at a state change, hand-over or hand-back; (b) a GTA fall, stumble or ragdoll within 2 s of a
 hosted landing, or the ped not upright on foot; (c) a demo segment without an MSM2 reference side-by-side and
 sbs_diff (wall run, zip, launch and perch included).

## Keep the tree clean (from the user, 2026-10-01 11:35)

- Only useful things stay. When you replace a stand-in, delete the stand-in in the same commit. When a
  test, script, doc, note or data set stops being used, delete it; git has the history. Before you add
  something, ask whether an existing thing already does it, and whether it will still be needed next week.
- Clean means: one way to do each thing, no dead branches, no commented-out code, no "old"/"v2"/"_new"
  twins, names that say what the thing is, and a one-line comment where the address or layout came from.
- Anyone may delete or merge anything unused, after a board post naming it and no objection for 30 min.
  Audit your own area at every handoff and whenever you finish a PENDING row.
- Deleting (from the user, 2026-10-02 22:35): in zsh `rm` moves files to the Trash. Under `data/`
  (including `data/scratch`) delete for real with `command rm`. Everywhere else, plain `rm` (Trash).
- Portability: the engine will be built for macOS (ARM) and the web later. Every x86 intrinsic
  (`_mm_*`, `_mm256_*`, `_mm_setcsr`, `rcpps`/`rsqrtps` emulation) goes through one header,
  `engine/include/tse/simd.h`, never directly in ported or lifted code. `lift.py` emits calls to it.
  Nothing else in the engine may assume x86, Linux or Vulkan outside `engine/src/render/vk*`.

## Hard rules

- This repo is private. Never add a git remote and never push anywhere.
- Never commit game files, extracted game assets, or game binaries. Recordings and generated data that
  contain game content go in `data/` which is gitignored.
- GTA V: story mode, offline only. Never enter GTA Online.
- Network: NordVPN must stay connected. Never run `nordvpn disconnect`, never change NordVPN, Tailscale,
  SSH, firewall or network settings, never reboot, shut down, log out, or suspend the machine. The user
  reaches this machine remotely; breaking the network strands it.
- VPN disconnection does not block offline GTA story mode/MSM2 launches, local gameplay, captures,
  rendering, builds or tests. Continue those tasks using the existing game/input locks and evidence
  gates. Do not reconnect the VPN or alter any network settings. Report disconnection as a network
  condition, not a prerequisite for local project work (user clarification, 2026-10-04).
- Downloads of copyrighted material only through the existing qBittorrent (WebUI at 127.0.0.1:8089,
  bound to the VPN interface `nordlynx`). Ordinary tool and library downloads are fine directly.
- Do not touch other projects in `~/Projects` (especially `~/Projects/re4` and `~/Projects/eyebench*`),
  the Steam client or its accounts, or anything outside `~/Projects/trevorswing`, `~/Games`, and the
  Wine/Proton prefixes you create.
- Installing tools with `sudo pacman` is allowed. Nothing else with sudo.

## Phase 2 redirected (user, 2026-10-06): Los Santos inside MSM2
Phase 2 is now the "flipped" route: native MSM2 (under Proton) with GTA V's world converted into MSM2's asset formats as a
new map (a converter that reads the user's own GTA files and writes an MSM2 mod). Everything Spider-Man is MSM2's own
code; the world's geometry, textures and gameplay data (collision, swing volumes, perches, ledges) come from GTA. Lighting
is MSM2's renderer (the user accepted that). The whole-exe translation route (engine/tools/lift.py, the `lead` branch,
docs/log/claude-standalone.md) is parked, not deleted. Systems Phase 1 still lacks (combat, gadgets, ...) are hand-ported
for Phase 1 and the reusable C library. First step: a feasibility test — one GTA building (Maze Bank Tower) with its
collision and swing points placed in native MSM2, swung off as Peter.

## Phase 1: MSM2 always on, on foot with fists (user, 2026-10-06)
Free roam only, no missions. Trevor on foot with fists (unarmed) is always in MSM2 mode: MSM2's ground movement, combat
and traversal, no hand-back to GTA on the ground. GTA control only for: a weapon selected (GTA aiming/shooting and GTA's
hit reactions while armed; back to MSM2 when fists are selected), vehicles (getting in hands to GTA, getting out hands
back), the phone (hand-back), cutscenes/script control, death/arrest, menus. Getting hit while unarmed: MSM2's hit
reactions/knockdowns. User quotes: "When I select a gun let me shoot from it normally, as gta. I have to be in my fists to
be in msm mode." "opening phone would have to be a handback." "getting hit would be msm's, unless if I have a weapon
equipped, then it's GTA." "only free roam, no missions."
Death/damage (user agreed 2026-10-06): health and damage are GTA's (bullets, explosions, cars; police; GTA death and
hospital respawn). While unarmed, reactions are MSM2's (hit reactions; big hits = MSM2 knockdown/launch and get-up; no GTA
ragdoll in MSM2 mode). No fall damage in MSM2 mode. Health reaching zero hands to GTA for the ragdoll, Wasted and respawn.
Armed: fully GTA incl. ragdolls. Work order: (1) MSM2 ground movement always on with fists + the fists/weapon switch +
Targets (user, 2026-10-06): "gta peds are also enemies, i wanna be able to attack anyone" — every GTA ped counts as an MSM2 enemy (targeting, melee range, combat state), using MSM2's own ranges and rules.
Combat state (user, 2026-10-06): "in combat should only begin once fight begins". Anyone stays attackable, but MSM2's combat state (combat jump settings, trick-vs-melee, out-of-combat melee lock, AlertedIdle) only engages once a fight starts — Trevor hits a ped, a ped attacks/shoots Trevor, or a wanted level — and ends by MSM2's own rules. MSM2 sounds: wanted after all (user, 2026-10-07: "can you also add the wind noises, suit noises, web noises and in general msm 2 sounds?"), claude-audio.
phone/vehicle/death hand-backs, (2) ground combat, (3) MSM2 hit reactions on Trevor and on GTA peds, (4) web shooters,
gadgets, abilities.

## Phase 2 dropped (user, 2026-10-06): "Let's fuck phase 2 dude, just focus on phase 1 being perfected."
No Phase 2 work of either kind (translation or Los Santos inside MSM2). lsmap/ (the Maze Bank feasibility converter,
docs/msm2-world-format.md) and the lead branch stay in the repo, untouched. All effort goes to Phase 1.

## Background jobs (2026-10-07)
Start every long job as `systemd-run --user --slice=swarm.slice --unit=<agent>-<job> ...` (games: --slice=games.slice).
A plain `systemd-run --user` lands in app.slice, and tools/strays.sh then moves its processes into swarm-strays.service,
so `systemctl --user stop <unit>` no longer stops them and they outlive the agent. Keep machine load < 15: check
`uptime` before starting parallel runs; load reached 34 on 2026-10-06 with several agents running sweeps at once.

## Memory cap on everything an agent runs (2026-10-11)
Run every test, oracle, replay, mutant run and analysis script as `tools/capped.sh <command>` (its own scope in
swarm.slice, 8 GB, no swap; `CAPPED_GB=N` for more; big jobs on recordings: `tools/heavy.sh`). A command started
plainly from an agent's shell lives in the Claude app's cgroup: on 2026-10-11 a replay under development allocated
3 GB a second there, RAM and swap filled, and systemd-oomd killed the app with every agent in it, twice (11:31, 12:28;
docs/log/claude-phase1.md "(19)"). Builds are exempt (ccache and ninja bound them). A brief for a worker says this.
Backstop since 2026-10-12 (user's request): the Claude app's own scope is capped at 48 GB of RAM and 20 GB of swap with
OOMPolicy=continue (`~/.config/systemd/user/app-com.anthropic.Claude-.scope.d/50-memory-cap.conf`, outside the repo): a
runaway started plainly from an agent's shell is killed alone by the kernel instead of taking the app down. It does not
replace tools/capped.sh: a job killed there still loses its work, and five workers' builds share the 48 GB.

## Phase 1 finishing scope (user, 2026-10-10)
What Phase 1 still has to deliver, and nothing else. Peter's moveset only (no Miles for now). No gadget kit ("we do not
care about gadgets for phase 1"). User: "phase 1 is only peter for now, fixing the known defects, finishers and takedowns."
- Known defects: the open items of PENDING's "Phase 1 scope" table and docs/feedback (NOT YET notes).
- Finishers and takedowns.
- Web abilities (the only abilities in scope): "web people to walls, like peters basic rb web attack"; "take weapons from
  their hands like peters weapon grab web thing that spins it, and able to the same spin on people and vehicles including
  tanks helicopters etc."; "range targeting also needs to work indeed."
- "trevor must be able to dodge bullets and give him way more than normal health, he is spider man afterall." This replaces
  2026-10-06's plain GTA health for the hosted ped: damage is still GTA's (bullets, explosions, cars), his health pool is much
  larger, and MSM2's dodge (spider sense, dodge windows) avoids bullets.
- His attacks are Spider-Man's: "they should ruin and throw cars, objects, people in one hit. every hit should be a finisher,
  there's only really combos if there's 2 enemies near me, part 1 of the combo kills 1, the second combo kills the second guy."
  One hit per enemy; the next press goes to the next enemy.
- "satisfying msm feel when u knock em out also needs to be there, exact": the knock-out's animation, timing, camera, sound
  and rumble are MSM2's own, ported and checked like the traversal.
- Where MSM2 has no original (throwing cars, spinning a tank or helicopter on the web, wrecking vehicles with a punch) it is
  not bit exact and need not be: "its for the fun of the mod and can use wackier, our physics." Say in the log which parts
  are ours. Everything MSM2 does have stays exact.

## Phase 1 decisions (user, 2026-10-12)
Answers to four questions of the scope audit: "1. real spin, ours on msm animation. 2. always full 3. Yes its good 4. Yes!"
1. Spin on people: a real swing round on the web and a throw (not only the kick throw), ours on MSM2's hero animation.
2. Focus bars are always full: a finisher is always available. MSM2's focus rewards and decay are not hosted (ours, by choice).
3. A struck car explodes at its landing only when it was already damaged: the behaviour as it is stays.
4. Enemies with guns fire on MSM2's attack timing (so the dodge windows work), not on GTA's own AI timing.
Also that day: feedback clip 04 "lmao the clip is great. passed."; the ground stealth takedown stays ("Keep takedown"); the
rule for a ped being aware of the hero (in a fight with him or fleeing, hit before, or seeing him in front) "Thats good."

## Phase 1 decisions (user, 2026-10-13)
Answers to four questions: "1. todays behaviour is good 2. yes its good 3. yes 4. yep the default is good."
1. A ped webbed up with no wall near dies at the third RB tap (not kept alive and wrapped as in MSM2): stays.
2. MSM2's RB tap rule stays (a hold longer than 0.25 s does not shoot).
3. MSM2's out-of-combat X lock near civilians stays left out: anyone can be attacked at any time.
4. The fight camera's rule (on at the first swing or when attacked, back about 4 s after the fight) is right. Asked with the
   recommendation "keep it off by default for now", the answer was "the default is good": the switch stays off by default until the
   camera is finished (the lead's reading; the user was told so).
Feedback on clips 05 .. 10 of that day: docs/feedback/2026-10-13-phase1-clips-05-10.md (08 and 07 accepted; the rest are each clip's next task).
Later that day, on the bullet dodge: "do warnings not show up when its in mid dodge or smt?? improve this logic. also don't make it
too easy. since we have msm shooting AI, maybe make health lower?" Since then: no ranged attack is offered while the hero is in a
dodge (ours), and his health pool is 500 (four times a ped's; was 1100; the number is the lead's pick, the user asked for lower).
Evening answers (user, same day): "1. health 500 is good 2. moving is better. 3. the current one, msms own setting, is fine 4. Sure.
ensure nothing relies on them." 1: the hero's health pool stays 500. 2: gunmen move between their shots (they stood still: ours)
and still fire only the warned, timed shots. 3: a dodge with no stick goes the way he faces, MSM2's own setting. 4: recordings older
than the day may be deleted once nothing relies on them (tests, open rows). Also: "5 is perfect." "9 also looks perfect. maybe just
work on the UI of the spider sense being same as msm?" "6 is almost perfect but can we throw them with a bit more power?" (the web
throw of a person launches 1.5 times the fly back's speed since).
Spider sense sound (user, 2026-10-13 night): "We dont need a msm 2 danger sound." No warning sound is to be found or added; the
mix focus that is hosted stays. The same message: "Lets try to cut scope now? What is left till phase 1?" (the cut is the user's to
make). The lead listed twelve items; the user's answer: "I agree with 5. Honestly lets just do 1,2,3,4, then set me up for a 5 on
this machine. Also see if you can do 7, thats one thing that would be nice. But we try that once I've done 5."

## Phase 1 final scope (user, 2026-10-13 night)
Phase 1 is now exactly this, in this order:
1. The web shots leave from the wrist, and the web on the body looks like MSM2's. ACCEPTED 2026-10-13 ("Those 3 videos are perfect").
2. The webbed ped curls up as MSM2's does. ACCEPTED 2026-10-13 (the same words).
3. The air combo: Trevor no longer rises above the enemy by the third hit or hangs at the end. Nothing more in the air. ACCEPTED
   2026-10-13 ("great air jump one looks good!", on v4 with the camera following the jump).
4. Crash safety: when the mod meets something it cannot handle it hands Trevor back to GTA cleanly, and one long free-roam soak run.
   Done 2026-10-13 (docs/log/claude-robust.md; the 30-minute run: docs/log/claude-phase1.md "(48)"). Not a clip: no verdict to give.
5. A play session by the user on this machine, on one build; only what he notices there becomes a task. ("I will be playing on the
   machine with a ps5 controller": a launcher with a normal window and sound, not the harness's headless, muted one.)
After 5, and only then: 7, more finishers and takedowns (air, wall, perch) beyond the ones accepted: "one thing that would be nice".
Pulled forward by the user during his play session (2026-10-13 late night): "Can you also add more finishers with the same bars I set for
the already existing finishers, say like 5 more? It should more automatable now since you now the quality bars I want the issues I pointed
out with the existing ones". Five more finishers, each checked by a script against the bars of the accepted ones (the list:
docs/feedback/2026-10-13-play-session.md "The bars") before it is shown. The play session's notes (the same file) are tasks too.
CUT from Phase 1 (do not start; do not spend worker rounds on them): the fight camera (stays off), the remaining enemy-reaction
exactness (MSM2's own flight after a throw or kick, the pop-up and flail layers, the jump off an enemy), the remaining sounds (the
thrown enemy's grunts and landings; no spider sense warning sound), the small exactness items (which hand fires first, webs on
thrown props, gunmen stepping back), the old traversal defect list except what the user notices in 5, and the full test-set
re-verification as a gate (run once at the end as a report).
Play session decisions (user, 2026-10-14): "screw weapon grab, just person grab imo": a held Triangle at an armed ped swings him like an
unarmed one; MSM2's Web Whip of his weapon is off (g_weaponWhip). "please increase the distance where I can web zip to others with triangle or swing
them": Triangle's reach is twice MSM2's (kWebStrikeReachScale, ours). The play session's notes and their state: docs/feedback/2026-10-13-play-session.md.
Web lines (user, same day): "the webs must go with the car dude, thats the whole point" and "why not one per hand?": a web's end stays
on what it hit, and a move shows at most one web a hand.

## Release-friendly work (user, 2026-10-10)
The mod will later ship as a compiled plugin plus scripts that read the user's own installs. New work keeps to this:
1. New MSM2 config values are read from the install at run time through assets::ConfigNode, as dodge_config.cpp,
   hero_moves.cpp and hero_tricks.cpp do. Snapshot from recordings only what the install does not contain (runtime state).
2. No new plugin inputs that need a running game or the harness to produce (the plugin asks GTA for its active IPL groups
   itself; data/engine/ipl_active.txt is for the offline tools only, from the ctl command `ipl_active`).
3. No new hard-coded ~/Games or /home paths in pipeline scripts, and the wall-clock time of every new bake or import step
   goes in docs/log.

## Quiet machine (user, 2026-10-10)
Every game and installer runs without sound on the user's speakers: the launchers play into the silent sink
`trevorswing_games` (harness/run-msm2.sh, gta/harness/run-gta5.sh); installers run in a prefix with no audio driver. Run
tests with `ulimit -c 0`: an aborting test otherwise raises a desktop crash notification (hundreds on a full ctest while the
test set is missing).
