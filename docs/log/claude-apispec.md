# claude-apispec: spec for the MSM2 traversal as a C library (2026-10-06)

User: "make a repo with the C api to add msm2 swinging, traversal to any game". Design task only: no change to port/ or
the hosts (five agents are editing them). PENDING.md "After Phase 1: the MSM2 traversal port as a reusable library".

## Delivered

- `docs/library/api-spec.md`: lifecycle and data, modes, the per-frame call (inputs, outputs), every world query as a
  host callback with its semantics, entities, level data the library answers itself, threading, determinism and
  compile flags, errors and the play-mode fatal hand-back, memory, versioning, verification calls, C-to-C++ map,
  extensions being ported (combat), open questions.
- `include/msm2trav.h`: the C header (prefix `msm2t_`). Checked: `clang -std=c99` and `-std=c11 -DMSM2T_STATIC`,
  `clang++ -std=c++20`, `gcc -std=c99`, `g++ -std=c++20`, `x86_64-w64-mingw32-gcc -std=c99`, all with
  `-Wall -Wextra -Wpedantic -Werror -fsyntax-only` on a file that includes it and uses `msm2t_frame_out`. It is in no
  build target yet (split-plan step 1).
- `docs/library/host-guide.md`: what a host does, the GTA host as the worked example (freeze, control, tasks, input
  before dead zones, retarget/bake, hand locators, collision mirror, volume and ledge generation, camera, hand-back,
  water, vehicles, voice, errors), the verification kit and how a new host proves it matches MSM2.
- `docs/library/split-plan.md`: library / GTA host / tools with file lists and line counts, coupling found, refactor
  steps with gates, risks, release options.

## Sources read

AGENTS.md (incl. "Phase 2 redirected" and the 2026-10-06 "MSM2 always on with fists" section that landed during the
task), PENDING.md, msm2host: traversal.h, host.h/.cpp, ported.h (+ makePorted, rawPad, verticalFov, groundHandBack,
Event overrides), world.h/.cpp (probes, beginFrame), coll_answer.h, answers.h, input.h/.cpp, attach_world.h,
volume_index.h, surface.h, camera_world.h, anim.h, anim_gta.h, swing_anim_graph.h, webdraw.h, webmesh.h, webropes.h,
wingsdraw.h, perks.h, crossgame.h, voice.h, coords.h, mxcsr.h, frameclock.h and the header comments of kickweb, aim,
aimmanager, dodge, perch, wings, zip, launch, hunter, predict, mover; engine: game.h/.cpp (`Game::step`),
engine_world.h/.cpp (surface table, hostRay ...), tse/physics.h, collision.cpp (one-sided triangle test, Nearest);
docs/re/codegen.md, world-queries.md, input.md; volumes/runtime tsvol.h, tslp.h, ledgeworld.h; the headers of the
tuning, anim, volumes and sbs/feelcheck tools; main.cpp core_tick (fatal hand-back); CMake of port, engine, plugin.

## How the split numbers were made

Link closure, not guesswork: every object of `tse_traversal` except engine_world.cpp, then every msm2port object that
defines a symbol they (transitively) need, by `nm` over the object files of `data/build-head/34caf5c3d` (327 of 491
msm2port objects); headers from `ninja -t deps`. A first attempt through the linker map matched archive members by
basename and was wrong for 23 duplicate names (it pulled wwise/cloth files); not used. Files:
`data/scratch/claude-apispec/{port_objs.txt,lib_files2.txt,port_unused.txt,deps.tsv}`.

Result: library 686 files / 214,667 lines (port .cpp 76,663; lifted pose VM vm.inc 54,491; port headers 36,513; GTA-free
msm2host 38,969; musl libm 3,422; simd 2,905; lifted runtime headers 597; tsvol/tslp 406; plus 701 lines of engine
collision headers that leak in through msm2host/world.h). GTA host: msm2host GTA files 2,440 + 509 to move over
(anim.cpp/h, coords.h, world.h) + plugin glue 2,101; GTA world adapter 2,543; tse_game 1,197. Port code the traversal
does not use: 206 files / 211,755 lines (cloth 148,155, Wwise 26,957, actor 12,417 ...).

## Findings worth acting on later

- The library's internal position convention is GTA's ped origin (`kPedOrigin = 1`, used inside ported.cpp), and its
  FOV output is GTA's vertical degrees: both must move to the GTA host (split-plan step 3).
- `attach_world.h` and `hunter.cpp` include `world.h` (GtaWorld), which drags the engine collision headers into the
  GTA-free set; `volume_index.h` includes `coords.h` and the loader asserts GTA's axis transform.
- The host-mode logic (RT edge, air time, camera idle, ground jump check, dying webs) is implemented twice, in
  `Host::tick` and `Game::step`.
- `world.h`'s comment on `GtaWorld::sweep` says the map part ignores the radius; `GtaWorld::probes` casts a sphere
  (`hostCapsuleCasts(map, a, a, r, b - a)`). Stale comment.
- Rays against the engine collision are one-sided (front face only); casts and overlaps are two-sided. A new host must
  match that (conformance kit, split-plan step 8).
- Multi-hit keep rule: the reference (`CollisionWorld::Nearest`) replaces the farthest on `<=`, MSM2's collector
  (coll_answer.h `Collector`, used for overlaps) only on `<`.
- Rumble exists in the port (traversal shaker: RumbleMessage / "Swing_Rumble") but no host uses it; audio/effect
  `Event(id)` calls are dropped in eight overrides. The API exposes both.
- All tuning except the graph data comes from MSM2 recordings (hook dumps), not the install: the biggest barrier for
  another user.

## Open questions (for the user)

The list is api-spec.md section 14. The ones that decide the next step: (1) tuning from recordings vs extractors
from the install's .config assets; (2) whether combat/gadgets must be in the first library version (AGENTS.md now
keeps Trevor in MSM2 mode with fists, so combat is being ported anyway); (3) one context per process acceptable;
(4) clip-playing hosts and IK; (5) whether a separate repo is wanted now or only after Phase 1 (PENDING says after).
