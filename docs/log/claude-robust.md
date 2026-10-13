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
| ctl `inject <throw\|logic\|unknown\|abort\|assert\|segv\|ud2\|divzero\|recover>`: the next tick fails that way | `main.cpp` `injectNow` |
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
| soak7 (after the fix) | see the last section | | | | | |

The 66 ms is the worst frame of every run: a fixed hitch (the first frame of a script), not growth. Memory: every run ends at 8.7 - 9.2 GB whatever it started at (7.3 - 8.3), also the pad-only run that spawns and teleports nothing (+1.7 GB): GTA's own streaming filling to a plateau, not a plugin leak that grows with play time; a longer run (an hour) would settle it and was not done.

Contact sheet of soak4 (screenshots every 40 s, looked at; `data/scratch/claude-robust/keep_sheet.jpg` was removed with the scratch, the frames are described): Trevor running along the beach; swimming off the pier; a black frame (the teleport's fade); swinging under a road bridge with a web line, hosted; the Wasted screen (a `die` event); a sports car at the kerb; Trevor crouched, bloodied, at a wall after fighting; a taxi lying on its roof (GTA's physics). Nothing stuck, nothing floating, no frozen frames.

### The finding: a hand-back loop (soak6)

1,420 consecutive `fatal_handback` "the hand-back's held clip did not start playing" (frame 20516 .. 21935, state gta): after a hand-back for the phone (`last_exit=phone`) GTA never played the held clip (the phone's own task had the ped), `Host::tick` threw after 5 ticks of waiting, `recover()` rebuilt the traversal but did NOT clear `handBackRelease_`, so the wait threw again on the next frame and on every frame after: the pause only gates entries, not this check. Trevor stayed GTA's (controllable) but the mod never took him again, the notice and the log were written 23 times a second, and the `padscript` reply of the harness was lost. In live play this would have been the rest of the session.
Fix (host.cpp): the held clip not playing is no failure (nothing to blend out: `anim_.stop()`, flag cleared), `restart()` clears the flag and the wait, and a loop of any kind ends the mod for the session after six failures within two minutes with a notice (`GiveUp`, tested in handback_host; live: see below).

### What the soak did not find
0 crashes of GTA in 28.6 + 4.5 min of game time (six runs, all places except hills, Alamo shore and Sandy Shores), 0 frames over 100 ms, 0 hand-backs but the loop above.
