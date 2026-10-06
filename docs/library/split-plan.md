# MSM2 traversal library: split plan

What in today's code goes into the library (`include/msm2trav.h`, `docs/library/api-spec.md`), what stays in the GTA
host, what is tools; the refactor steps from today's code to the library after Phase 1; risks; release options.

Nothing here is to be done before Phase 1 is finished (PENDING.md "After Phase 1"); the code below is being edited by
the swarm now.

## 1. How the numbers were made

- Library set: the link closure of `tse_traversal` (engine/CMakeLists.txt: the msm2host files without GTA natives) minus
  `engine_world.cpp`, over `libmsm2port.a`, resolved symbol by symbol with `nm` on the object files of the head build
  `data/build-head/34caf5c3d`, plus every header those objects include (ninja's dependency log). Line counts on main
  `b2cc285c1`. Scratch: `data/scratch/claude-apispec/` (`port_objs.txt`, `lib_files2.txt`, `port_unused.txt`).
- Lines are `wc -l` of source files, comments included.

## 2. The split

| Part | Files | Lines | Goes to |
|---|---|---|---|
| **Library** | 686 | 214,667 | the library |
| port sources the traversal links | 308 .cpp | 76,663 | |
| port/pose/vm.inc (machine-lifted pose VM) | 1 | 54,491 | |
| port headers | 198 | 36,513 | |
| port/math/wine (musl libm, MIT: Wine's ucrtbase math) | 42 | 3,422 | |
| msm2host files without GTA natives | 58 .cpp + 67 .h | 38,969 | |
| engine/include/tse/simd.h + simd_tables.inc | 2 | 2,905 | |
| engine/src/core/lifted runtime headers (used by the pose VM) | 3 | 597 | |
| volumes/runtime tsvol.h, tslp.h, ledgeworld.h | 3 | 406 | |
| engine collision headers pulled in by msm2host/world.h | 4 | 701 | leak: removed by step 2 |
| Library-bound, outside tse_traversal today | 5 | 476 | frameclock.h, mxcsr.h, webmesh.cpp/h, swing_anim_standin.cpp (host tests) |
| **GTA host** (ScriptHookV, natives) | | | stays |
| msm2host GTA files: host, world (GtaWorld), input, anim_gta, webdraw, wingsdraw, crossgame, voice, gta_camera.h, gta_controls.h, padscript, selftest | 22 | 2,440 | |
| msm2host files in the library set that are GTA's: anim.cpp/h (AnimDriver, GTA's 3 task priorities), coords.h (GTA <-> MSM2), world.h (GtaWorld) | 4 | 509 | move to the GTA host (step 2) |
| plugin top: main.cpp (control channel, play mode), shv, stub, hangwatch, natives generator, CMake | | 2,101 | |
| **GTA world adapter** (no natives; plugin and tse_game) | | 2,543 | stays with the GTA host: collision.cpp, cache.cpp, world.cpp, engine_world.cpp/h (surface table), their headers |
| **Offline GTA host** tse_game (game.cpp, main.cpp, ped) | | 1,197 | stays (the reference offline host; it also renders and runs GTA ambient) |
| **Tools, MSM2 side** (every host needs them) | | | library repo, tools/ |
| tuning extractors from MSM2 recordings (gta/plugin/tools/*.py) | 25 | 3,036 | |
| graph and swing anim list from the install (anim/graph_data.py, swing_anim_list.py) | 2 | 456 | |
| MSM2 recorder: harness/ (msm2.py, hook DLL, 63 specs, test set recording, sidebyside.py) | | 9,272 | |
| port tests: differential tests and exe oracles (tests/, 316 oracle files) | | most of 241,958 | |
| **Tools, host side** (GTA's, the templates for other hosts) | | | GTA host |
| animation retarget / bake / install (anim/retarget.py, bake_classes.py, bake_swing.py, pack.py) | 4 | 1,343 | retarget + bake generalise with a bone map; pack.py is GTA only |
| swing volume and ledge path generators (volumes/*.py) + MSM2 conventions docs | | 3,706 + 405 | extraction is GTA's; the conventions are game-independent |
| side-by-side and feel checks (gta/harness: sbs_host, sbs_diff, feelcheck, msm2limits, sbs_spot) | 5 | 3,851 of 7,752 | the checks are generic; session control is GTA's |
| host tests (tests/host) | 27 | 8,017 | library (they run the traversal over box worlds) |
| **port code the traversal does not use** | 206 | 211,755 | stays with the standalone / native hero: cloth (148,155, mostly the lifted hcl.inc), Wwise audio (26,957), actor resources (12,417), assets, settings, WAM targets; plus port/third_party (opus, stb_vorbis) 33,162 |

In short: about 215,000 lines (160,000 without the lifted pose VM) are game-agnostic and become the library; about
2,950 lines of msm2host plus 2,100 of plugin glue are GTA's; the GTA world adapter (2,543) and tse_game (1,197) are a GTA
host without natives. The code that calls GTA (msm2host GTA files and plugin glue, ~5,050 lines) is about 2 % of the
library's size; with the GTA world adapter and tse_game, everything GTA-specific is ~8,800 lines (4 %).

## 3. Coupling found in the "GTA-free" code

Each of these is a GTA assumption inside the library set; step numbers refer to section 4.

| Where | What | Fix (step) |
|---|---|---|
| `traversal.h` `kPedOrigin = 1`, used in ported.cpp (`pos_ = obs.pos - drawnUp_ * kPedOrigin`), `Seed::pos`, `Output::pos` | the library's position convention is GTA's ped origin, 1 m above the feet | feet everywhere inside; the GTA host adds 1 m (3) |
| `Output::cameraFov`, `Seed::externalFov` | GTA's vertical FOV in degrees (`verticalFov`, 16:9) | MSM2's lens radians at the boundary; the host converts (3) |
| `attach_world.h`, `hunter.cpp` include `world.h` | GtaWorld's declaration and, through it, the engine collision headers | include `traversal.h` only (2) |
| `volume_index.h` includes `coords.h`; `VolumeIndex::load` asserts the .tsvol's gta_to_msm2 equals coords.h's R | GTA's axes inside the volume loader | the transform is generator metadata; the library checks the record layout and MSM2 space only (2) |
| `Pad` floats + `rawPad` (ported.cpp:1151) | GTA's control values converted back to XInput inside the library | XInput at the boundary; the GTA host converts (5) |
| `Host::tick` and `Game::step` | the host-mode logic (RT edge, air time, camera idle, ground jump check, dying webs) is written twice, once per host | one implementation inside `msm2t_step` (5) |
| `GtaWorld::beginFrame`, `segmentBox` / `capsuleBox` / `keep` | vehicle volumes and box hits are GTA host code but follow MSM2 rules | library, fed by `msm2t_entity` (6) |
| `kHandBackGround = 0.3` (ported.cpp:91) | measured on GTA's ped standing on GTA's ground (1.00-1.08 m) | keep, document as the hand-back rule over `host_ground` (3) |
| `RayHit` default flags 0x6bf | the test worlds' surface | callbacks always give flags (7) |
| `perks.cpp` `g_perks`; `answers.cpp` log; thread_local pose scratch | process state | one context per process in v1; per context later (9) |
| every throw is `std::runtime_error` / `logic_error` | no way to tell an unhosted path from a bug at the boundary | `Unhosted`, `DataError`, `HostError` types (4) |
| `world.h` comment on `sweep` | says the map part ignores the radius; `GtaWorld::probes` casts a sphere (`hostCapsuleCasts(a, a, r, b - a)`) | stale comment, fix in passing |
| `webwings.py` / `WingsDrawer` | the wings mesh is written onto GTA bones | extract MSM2's skinned mesh from the install (8) |

## 4. Refactor steps (after Phase 1)

Every step keeps behaviour bit-identical; its gate is listed. Gates: the test-set difftests and oracles (testset-verify,
unchanged counts), the host tests (`tests/host`), a tse_game frame-identical replay (the frames.csv / graph.csv of
the 32 sbs pad scripts before and after the step, byte equal), and for steps that touch the GTA host three side-by-sides
(high_swings, corners_turns_perch, peter_charge_jump) whose sbs_diff and feelcheck results do not change.

1. **Header in the build.** `include/msm2trav.h` compiled as C99 and C++20 in a header test (tests/CMakeLists.txt).
   Gate: builds with gcc, clang, mingw-gcc.
2. **Library target and decoupling.** One CMake target `msm2trav` = the msm2port objects of section 2 + the GTA-free
   msm2host files (one list, used by both hosts instead of the plugin's GLOB and engine's explicit list); `msm2port`
   keeps everything for the difftests. Move anim.cpp/h, coords.h, world.h to the GTA host; attach_world.h and hunter.cpp
   include traversal.h; the .tsvol transform check leaves the library. msm2host moves out of `gta/plugin/src`
   (e.g. `lib/src`). Gate: all; no source line in the moved files changes except includes.
3. **Boundary conventions inside.** Feet origin and MSM2 FOV units in `Seed` / `Output`; the GTA host and tse_game add
   `kPedOrigin` and convert the FOV. Gate: tse_game replay identical; three side-by-sides unchanged.
4. **Error types.** `msm2::Unhosted` (the 218 `unhosted()` sites and the STAND-IN throws), `DataError` (loaders),
   `HostError` (World answers out of contract). Gate: all.
5. **Host-mode logic and pad into the library.** The RT edge, air time, camera idle, `ground()` call, dying webs and
   the FrameClock move from `Host::tick` / `Game::step` into one `Traversal`-level frame call; the pad becomes XInput at
   the boundary (`rawPad` moves to the GTA host). Gate: tse_game replay identical; side-by-sides unchanged.
6. **Entities.** Vehicle volumes, moving surfaces' inputs and box hits from `msm2t_entity`; GtaWorld lists vehicles
   and answers only its collision. Gate: world_queries_host_test, surface_host, a traffic side-by-side.
7. **C API.** `src/capi.cpp` implements `msm2trav.h` over the C++ (exception mapping, FP environment guard = today's
   GameMxcsr / HostMxcsr, size checks, output buffers). The GTA host and tse_game switch to the C API: two real hosts on
   the API are the proof that it is enough. Gate: everything, plus feelcheck on all 32 sbs configs.
8. **Kit.** The world conformance test (host-guide.md 8.3) as a library tool; the wings extractor (MSM2 skinning from
   the install); the tuning pack manifest with its build and version (`msm2t_build`); `msm2t_web_mesh` from WebMesh
   (SelectWebTris stays GTA's).
9. **Per-context state** (perks, answers log, pose scratch) if more than one context is wanted.
10. **Repository layout** if the user wants a separate repo:

```
msm2trav/
  include/msm2trav.h
  src/            port subset + host-independent msm2host + capi.cpp + musl libm + simd.h
  tools/          tuning extractors, graph extractor, wings extractor, MSM2 recorder (hook), conformance kit
  tests/          difftests, exe oracles, host tests over box worlds
  docs/           api-spec, host-guide, re/ (only what the library needs)
hosts/gta/        plugin, GtaWorld, world adapter + importer, volumes generators, anim retarget/bake/pack, sbs + feel checks
hosts/offline/    tse_game's traversal loop on the GTA world adapter (no renderer)
```

## 5. Risks

- **Exactness regressions while moving code.** Mitigation: the steps above are mechanical first, each gated on the
  test set and a frame-identical offline replay; behaviour changes (none planned) would be separate commits.
- **Concurrent edits.** Steps 2-6 touch the includes of nearly every msm2host file while five agents edit them now.
  Do them in one window after Phase 1, with the files frozen on the board for its duration.
- **Tuning comes from recordings.** A user of the library needs the MSM2 recorder (hook DLL under Proton, the game
  running) to make the tuning pack, unless the extractors are rewritten to read the install's `.config` assets. This
  is the largest practical barrier to "any game", and a legal exposure if recordings or packs were ever shared.
- **Hidden Los Santos assumptions.** The port answers "none" for MSM2 level data LS does not have (markup, setup and
  camera volumes, wall lanes, nav, targets). A game with interiors, slopes, moving platforms that are not vehicles, or
  combatants reaches code paths no one has run: `MSM2T_E_UNHOSTED` in play. The unhosted inventory (218 sites, ~276
  STAND-IN markers) is the list to close.
- **Host collision semantics.** One-sided rays, start-inside rules, multi-hit order and the surface flags decide
  wall runs and crawls; a host that gets them subtly wrong produces plausible but wrong motion. The conformance kit
  (step 8) is the mitigation.
- **Portability.** GCC/Clang only; Windows through mingw-gcc (as the plugin builds today). The portable SIMD path is
  verified on aarch64 under qemu for the tests that are cross-built; the lifted pose VM and its runtime headers are not
  yet checked off x86-64.
- **Cost per frame in other engines.** Not measured: how many callbacks a frame makes (dozens to hundreds of queries)
  and their cost in an engine's query layer.

## 6. Release options (facts and options, not legal advice)

The user has not decided to publish. AGENTS.md today: the repo is private, no remote, no push.

What the code is:

- The port is a translation of `Spider-Man2.exe`'s machine code into C++: functions identified by address, float
  operation order copied from the disassembly, constants, tables and data layouts copied; `port/pose/vm.inc` and
  `port/cloth/hcl.inc` are machine-lifted. Copyright law in the US and the EU generally treats a translation of a
  program as a reproduction / derivative of it. A clean-room argument is not available: the same people read the
  disassembly and wrote the code, and the code carries the addresses.
- The EU Software Directive (2009/24/EC, art. 6) allows decompilation only to make an independently created program
  interoperate, and forbids using the information for a program substantially similar in its expression. US cases that
  allowed reverse engineering (Sega v. Accolade, 1992; Sony v. Connectix, 2000) concerned intermediate copying to build
  compatible products, not distributing the translated code.
- The tuning pack, graph data, clips, models and recordings are Insomniac/Sony's data; the GTA side's world and clips
  are Rockstar/Take-Two's. Neither may be distributed; the tools extract them from the user's own copies.
- Third-party code inside: musl libm (MIT; keep its notice), opus and stb_vorbis (with Wwise only, not in the library).
- Separate from copyright: anti-circumvention law (DMCA 1201, EU InfoSoc art. 6). Tools must read the user's installed
  files without bypassing the game's licence or anti-tamper code; the library must not contain or need any of that
  code (as the project's own rule already keeps licence startup out).
- Provenance: Insomniac's internal data leaked in December 2023. Any release should document that every address and
  value comes from the retail executable 1.131.0.0 and recordings of the retail game.

What could be public, from least to most exposure:

| Option | Public | Private | Precedent / note |
|---|---|---|---|
| A. Nothing | | everything | the current rule |
| B. Interface and tools only | the C header and API docs, the host guide, the GTA host's native glue, volume / ledge generators (they implement conventions measured from MSM2 data: facts, not code), the side-by-side and feel checks | the library (port + msm2host), tuning tools that embed MSM2 layouts, RE docs, all data | useful only to people who also have the library, so in practice it publishes documentation |
| C. Generator public, code made on the user's machine | a translator that produces the library from the user's own `Spider-Man2.exe`, plus B | nothing derived ships | N64Recomp: the recompiler is public and game projects ask the user for their own ROM. Fits the machine-lifted parts (engine/tools/lift.py, parked); the hand port is written source and is not generated |
| D. Code public, data from the user's copy | the library source and B; tools extract tuning, graph and clips from the user's install and recordings | data | Ship of Harkinian: built on a public matching decompilation of Ocarina of Time, assets extracted from the user's ROM at first run; not taken down by Nintendo so far, never tested in court. re3 / reVC (GTA III / Vice City decompilations): taken down by Take-Two's DMCA notices in 2021, and Take-Two sued the developers |
| E. Binaries only | a built library or mod, no source | source | still distributes the derivative code; no precedent that makes it safer than D |

For the GTA side: Take-Two said in 2017 that it generally does not take legal action against single-player PC mods.
That statement covers GTA mods; it says nothing about distributing another publisher's code inside one. Names: "Marvel"
and "Spider-Man" are trademarks; a public project would use a descriptive name. A decision to publish should go
through a lawyer.
