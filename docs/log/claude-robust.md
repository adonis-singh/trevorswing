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

See "Soak results" below.
