# claude-robust: crash safety and the soak (2026-10-13)

Item 4 of the final Phase 1 scope: when the mod meets something it cannot handle it hands Trevor back to GTA cleanly; one long free-roam soak.

## What exists now

| thing | where |
|---|---|
| per-frame textured-poly cap shared by every drawing path | `msm2host/drawbudget.h` (`FrameBudget`, `texturedBudget()` 500, `ThinEvery`), `webmesh.h` `kShellTexturedMax` 420, `CapTextured` (webmesh.cpp), `webdraw.cpp`, `threats.cpp` |
| one DRAW_POLY budget: the web shots take at most `kShotTriMax` 12,000 of `kWebTriBudget` 40,000, the webs the rest | `host.cpp` `webFrame`, `webmesh.h` |
| debug lines (harness only) capped at 2,000 | `main.cpp` `addLine` |
| faults, abort() and assert() in the plugin leave the tick like an exception (live play, `play 1`) | `main.cpp`: `onFault` (vectored handler redirects the script thread to `faultJump`), `onAbort` (SIGABRT), own `_assert`, `guarded()` (`__builtin_setjmp`), `core_tick` |
| a fuller recovery: peds MSM2 drove, bots, gunmen, time scale, rumble | `Host::recover`, `GtaWorld::releaseAll`, `HostEnemies::forget` |
| escalating pause after repeated failures (3, 10, 30, 60 s within two minutes) | `msm2host/handback.h` `RecoverPause` |
| the recovery failing too: `emergencyHandBack` (control, thaw, cameras, time scale 1; the mod stays off until the game restarts) | `main.cpp` |
| ctl `inject <throw\|logic\|unknown\|abort\|assert\|segv\|ud2\|recover>`: the next tick fails that way | `main.cpp` `injectNow` |
| `gta/harness/handback_check.py`, `handback_peds_check.py`, `soak.py` | harness |
| the web log has a `textured` column | `main.cpp`, `WebDrawer::texturedPolys` |

How the user reports a hand-back: the screen shows "TrevorSwing error in <state> ... : <reason>" for 12 s; every one is appended to `data/gta/ctl/play_fatals.txt` (wall clock seconds, frame, hosted state, the reason; a hardware fault or abort carries `stack=` offsets into TrevorSwingCore.dll that `gta/harness/fault_sym.py` names) and written as `evt fatal_handback` to `data/gta/ctl/out.txt` (emptied at each launch).

## 1. The textured-poly guard

Before: `kTexturedMax` 500 was applied in `WebDrawer::draw` only; no test; the lead's mutant (5000) passed every test. The spider sense's drops (`threats.cpp texturedQuad`, DRAW_TEXTURED_POLY, 4 polys a drop, both windings, one chain per warned gunman, up to ~130 drops a chain at 30 m = 500+ polys per gunman) were not counted at all, so shells plus a few gunmen could pass the measured limit.
After: one budget per frame (`texturedBudget()`, keyed by GTA's frame counter, cap 500): the shells take at most 420 of it (`CapTextured`, every n-th triangle), the halo and the drops share the rest (each warning an equal share of what is left, every n-th drop). Nothing else submits textured polys (grep: DRAW_TEXTURED_POLY only in webdraw.cpp and threats.cpp; DRAW_SPRITE one glow; DRAW_RECT the menu). DRAW_POLY: webs 40,000 per frame including the web shots (a ball is up to 3,072 triangles; before they were added on top of the webs' 40,000).
Test: `webdraw_host` builds one, two and three shells at once (one shell 397 textured polys, two 794, three 1,191 facing the eye), runs the drawer's selection (`SelectWebTris` then `CapTextured` with the real room) and checks at most 500 (a literal) submitted, two and three still draw, shells plus the sense's drops (taken from the same `FrameBudget`) at most 500; `FrameBudget` and `ThinEvery` unit checks; texture-not-loaded drops only the shells' triangles. Mutants built, run, read, restored: cap 5000 and shell cap 4200 (fails: 6 checks), `CapTextured` ignoring `room` (fails: 4 checks).
Live: `combat_check.py --button RB --peds 3 --survive --presses 8` twice (rb3s_1, rb3s_2): no crash, game answering after each; the web log shows the shells (kind -2 rows). The `textured` column of later runs shows the per-frame count (see the soak).

## 2. The hand-back path

| failure kind | before | after | tested |
|---|---|---|---|
| `std::exception` out of the tick (the ~480 `logic_error` / ~320 `runtime_error` throws of the host: unhosted cases) | play: hand-back (exit, rebuild, 3 s); peds MSM2 drove kept frozen and in the bot map; gunmen's guns and the dodge time scale left when no traversal was active; a throw on every entry looped every 3 s | the same, plus peds released to GTA's AI, bots forgotten, gunmen back to GTA, time scale 1, rumble off, pause 3 / 10 / 30 / 60 s | live `inject throw`, `logic`: control on, health kept, mod back |
| exception that is not a `std::exception` | escaped `core_tick`: GTA ended | `catch (...)`: hand-back | live `inject unknown` |
| `abort()` (`std::abort` in port/ 43 sites, host 16, engine 22) | the process ended (no handler) | SIGABRT handler: leaves the tick, hand-back, stack offsets in the report | live `inject abort` |
| `assert()` (2,100+ in port/, asserts are on in the plugin) | the CRT's `_assert` ended the process (measured: no reply, game gone) | own `_assert`: hand-back with the expression, file and line | live `inject assert` |
| access violation / illegal instruction in the DLL's code on the script thread | logged `fatal fault`, then GTA ended | redirected to `faultJump`, hand-back (MXCSR restored) | live `inject segv`, `ud2` |
| integer divide by zero | as above | the handler lists it | `inject divzero` did not fault (the compiler removed it): not measured |
| fault on another thread (the Wwise mixer), stack overflow, heap corruption, a fault inside GTA's own code under a native | GTA ends | unchanged (not recoverable by this mechanism) | - |
| an infinite loop in the host | GTA's hang watchdog ends the game (PENDING 69, known) | unchanged | - |
| the recovery itself throws or faults | `fatal` and `std::abort()` | `emergencyHandBack`: control, thaw, cameras, time scale 1, the mod off for the session, a notice | live `inject recover` (see the table of results) |
| GTA states: dead, arrested, vehicle, switch, cutscene, other character, outside the map collision, mod disabled (`immediateTakeBack`); weapon, phone, wheel, pad intents (`groundTakeBack`); ragdoll, swimming, water, scripted task (not ready to enter) | already handled by the predecessors | unchanged | the soak's events: weapon draw and holster, car spawn and enter / leave, death (health 0), teleport, ragdoll, wanted level, while the pad plays |

A fault leaves the tick by `__builtin_longjmp`, so no destructor of the failed frames runs: `guarded()` restores MXCSR, and the host rebuilds everything the failed frame could have left half done (`Host::recover`). What this cannot repair: a mutex held across the fault (the Wwise engine locks), memory leaked by the failed frames (bounded by one frame's allocations).

Offline tests: `handback_host` (the pause escalation: 3, 10, 30, 60 s, back to 3 after two quiet minutes; mutant: window 1000 s fails 2), `enemy_host` Forget (a hit starts a bot, `forget()` drops it, the following frames leave the ped alone, a new hit starts a bot again; mutant: `forget()` empty fails 3). The faults themselves are not offline-testable (they need the plugin in GTA): `handback_check.py` does them live.

## 3. The soak

`gta/harness/soak.py <out> --minutes M --segment S --seed N --places P [--shots] [--no-events]`: random pad script (freeplay_fuzz's moves plus RB web shots, Y+RB throws, R3, the phone, LB with the stick) for a segment, with 3-7 peds around (some armed, some set on Trevor), GTA's own traffic, and a second thread doing what a player does off the pad every 6-20 s: draw a pistol / holster, spawn a car and get in / out, die (health 0, GTA's Wasted and hospital respawn), teleport, ragdoll, wanted level. Logged per segment: every `fatal_handback` with frame and reason, the game process gone, frames over 100 ms (the plugin's per-frame log), the game's resident memory every 20 s, and the end check (alive, control on or MSM2 mode hosting him, upright, on foot; fists re-drawn if GTA kept a weapon in his hand).

| run | place | game time | hand-backs | frames > 100 ms (worst frame) | rss MB start -> end | end |
|---|---|---|---|---|---|---|
| soak1 seed 11000 | plaza | 5.7 min | 0 | 0 (66 ms) | 8301 -> 8780 | controllable, but MSM2 mode did not come back: GTA kept a pistol in his hand (the harness' fists were not re-drawn: soak.py fixed) |
| soak2 12000 | street (traffic) | 5.8 | 0 | 0 (66) | 8780 -> 9191 | alive, hosted (the check counted control=0 as failed: soak.py fixed) |
| soak3 13000 | rooftop | 5.8 | 0 | 0 (66) | 8069 -> 8721 | ok |
| soak4 14000 | Vespucci beach and sea | 5.8 | 0 | 0 (66) | 7941 -> 9058 | ok (contact sheet below) |
| soak5 15000 | plaza, pad only (no events) | 5.5 | 0 | 0 (66) | 7373 -> 9078 | ok |
| soak6 16000 | freeway (traffic) | 4.5 | **1,420** | 0 (66) | 7341 -> 9166 | NOT ok: see below |
| soak7 17000 (after the fix) | freeway (traffic) | 5.8 | 0 | 0 (66) | 8831 -> 10378 | ok |
| soak8 18000 | hills | 5.6 | 0 | 0 (66) | 10378 -> 10748 | ok |

The 66 ms is the worst frame of every run: a fixed hitch (the first frame of a script), not growth. Memory: NOT settled. Runs end between 8.7 and 10.7 GB of resident memory; per run +0.4 to +1.7 GB (the pad-only run, with no spawns or teleports, +1.7 GB right after a boot: GTA fills its streaming pools in the first minutes), and two further runs in the same boot (soak7, soak8) still added +1.5 and +0.4 GB. That is GTA's streaming plus the plugin and the soak's spawned peds and cars together; whether the plugin adds a leak that matters over hours was not measured (it needs an hour-long run and the same run with the mod off). Listed under "Not sure of".

Contact sheet of soak4 (screenshots every 40 s, looked at; `data/scratch/claude-robust/keep_sheet.jpg` was removed with the scratch, the frames are described): Trevor running along the beach; swimming off the pier; a black frame (the teleport's fade); swinging under a road bridge with a web line, hosted; the Wasted screen (a `die` event); a sports car at the kerb; Trevor crouched, bloodied, at a wall after fighting; a taxi lying on its roof (GTA's physics). Nothing stuck, nothing floating, no frozen frames.

### The finding: a hand-back loop (soak6)

1,420 consecutive `fatal_handback` "the hand-back's held clip did not start playing" (frame 20516 .. 21935, state gta): after a hand-back for the phone (`last_exit=phone`) GTA never played the held clip (the phone's own task had the ped), `Host::tick` threw after 5 ticks of waiting, `recover()` rebuilt the traversal but did NOT clear `handBackRelease_`, so the wait threw again on the next frame and on every frame after: the pause only gates entries, not this check. Trevor stayed GTA's (controllable) but the mod never took him again, the notice and the log were written 23 times a second, and the `padscript` reply of the harness was lost. In live play this would have been the rest of the session.
Fix (host.cpp): the held clip not playing is no failure (nothing to blend out: `anim_.stop()`, flag cleared), `restart()` clears the flag and the wait, and a loop of any kind ends the mod for the session after six failures within two minutes with a notice (`GiveUp`, tested in handback_host; live: see below).

### Totals

Eight runs, 44.5 minutes of game time (60 Hz frames: 160,000; soak6 counted 4.5 min of its 5.8 because the loop swallowed its end): plaza x2, street, rooftop, beach and sea, freeway x2, hills (not run: the Alamo shore and Sandy Shores). 1,420 hand-backs, all one loop (fixed; soak7 after the fix: 0), 0 crashes of GTA, 0 frames over 100 ms (the worst is the 66 ms first frame of each script), Trevor controllable at the end of every run but soak1 (a pistol the harness had not holstered, soak.py) and soak6 (the loop).
Events the player-like thread made in the runs: about 40 deaths (Wasted and the hospital respawn), 40 car spawns with getting in and out, 40 draws of a pistol, 20 ragdolls, 15 teleports, 15 wanted levels; the pad script included RB shots, Y+RB throws, the phone's D-pad up, LB wheel with the stick.

## Live results of the injected failures (handback_check.py, handback_peds_check.py)

| inject | result |
|---|---|
| throw, logic, unknown, abort, assert, segv, ud2 | one `fatal_handback` (and a `fault_handback` line for the fault kinds), play_fatals.txt line, Trevor controllable, health unchanged, hosted again after the pause: OK each |
| a failure while three peds react to hits (`handback_peds_check.py throw`) | the plugin drove 1 ped; after it `taken=0` (all given back to GTA), Trevor hosted again |
| recover (the recovery fails too) | mod off for the session, Trevor GTA's with control, `enabled=0` |
| six failures within seconds | the sixth gives up: mod off for the session, notice, Trevor GTA's |
| divzero | the compiler removed the division: not exercised |
| a strlen fault in the C runtime called by our code (found by chance: `status` with a bad format string) | before: GTA hung for good (the vectored handler reported `fault_outside` and let GTA's handler have it); fixed to count as ours (`ucrtbase`, `msvcrt`, `libstdc++`, `libgcc` under a core frame): not re-run live (the format error was fixed) |

## What the user could still hit

- A fault on the Wwise mixer thread, a stack overflow, a fault inside GTA's own code under one of our natives, heap corruption: GTA ends as before.
- An infinite loop in the host: GTA's hang watchdog ends the game (PENDING 69). A recoverable watchdog (suspend the script thread, redirect it to `faultJump` when its Rip is in our code) was not written.
- A fault that leaves the mod's own mutex held (the Wwise engine's) could deadlock the audio.
- After the mod gives up (six failures in two minutes) or its recovery fails, Trevor's health reverts to GTA's normal pool (200 max) as for any "mod disabled".
- The memory question above.

## Not sure of

- `__builtin_longjmp` out of a fault under Wine is proven for the injected null write and `ud2`, not for every fault kind (a fault inside a frame that holds an AVX spill, or inside an SEH-aware CRT call, was not tried).
- The soak's random pad has not met the phone hand-back plus a held clip that fails to start often enough to say the fix removes every cause: it removes the loop, not the reason GTA did not play the clip after the phone.
- The textured-poly limit itself (500) is the measured one from round thirteen; the sum with the sense's drops is capped by the same number but was not measured live with both on screen.

## Lead review (claude, 2026-10-13 night)

- Stacked on main d5722e3a5 in data/worktrees/claude-phase1 (16 commits, no conflict); the tree and the plugin build. [run] webdraw_host, enemy_host,
  handback_host, webshooter_host, hit_audio_host, takedown_press_host, jump_to_air_host, airmelee_host, into_collision_host, combat_camera_host,
  threat tests: all pass.
- Lead mutants [run]: `GiveUp` at seven failures: handback_host FAILS (caught). The drawer's `texturedLeft.take(frame, texturedNow)` removed (the
  shells no longer take from the frame's budget): webdraw_host PASSES. The drops' `break` at an empty budget removed in threats.cpp: webdraw_host
  and the threat tests PASS. So the offline tests cover `CapTextured` and `FrameBudget` as functions, not the two places that draw (both call
  natives): the sharing itself is checked live only, below.
- For that the web log got the frame's total (kind -9 rows, column textured_frame = texturedBudget().used) and threat_check.py `--web N` (RB taps
  that web a gunman up while the others warn). Live [guard1-20261013-193852, 3 gunmen at 8 m, 4 RB taps, 14 s]: 800 frames with textured
  drawing; the frame's total at most 493 (cap 500); the shells at most 397; on 429 frames the shells and the spider sense drew together, the
  sense's part at most 260 there, 136 alone. No crash, no fatal. Order in a frame [read]: host.cpp draws the webs before threats_.apply, so one
  shell (397) keeps every triangle and the sense's drops are the ones thinned.
- The injected failures live [handback1-*, handback_check.py on the stacked build, `play 1`]: throw, logic, unknown, abort, assert, segv, ud2
  each: the event, Trevor with control, the mod off, health unchanged (422), and the mod back after its pause. `recover` (the recovery itself
  fails): the mod off for the session, Trevor with control, health 422 -> 200 (GTA's own pool). The script called that a FAIL and counted
  `divzero` (which never faulted) as one too: `divzero` is removed from the plugin and the script, and `recover` now expects what the design
  says. handback_peds_check.py was not rerun by the lead.
- Read, not tested: the fault path (a vectored handler that moves the thread to a __builtin_longjmp back into `guarded`) runs no destructor of
  the failed frames; a lock held there (the Wwise mixer's) stays held. Only in play mode, and only where the game would otherwise end.
- Open, the worker's own list: memory grew 0.4 to 1.7 GB a run and was not told apart from GTA's streaming; a fault on the mixer thread, a
  stack overflow, heap corruption and a hang still end the game; why GTA does not play the held clip after the phone is unknown (it is no
  longer a failure).
