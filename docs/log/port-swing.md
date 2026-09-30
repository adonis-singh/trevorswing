# port-swing log

## Handoff

- Workstream: port `HeroStateSwingLocal::UpdateMotion` 0x133b2b0 and its motion path (Physics 0x1334640 and
  subfunctions, UpdateInputAndConfig 0x1333910, Facing 0x1334140). Owns `port/swing/`,
  `port/include/msm2/swing*.h`, `tests/swing/`, `harness/hook/specs/testset/swing-physics.spec` (+ swing
  fields of `swing.spec`), `docs/re/swing-physics.md`, this log.
- Status: oracle (`tests/swing/pe.cpp`, `oracle.cpp`) maps Spider-Man2.exe and Wine's ucrtbase.dll at their
  preferred bases and runs the original Physics on recorded pre states: `swing_physics_oracle` passes on
  `dev/port-swing-miles1` (842 calls, 0 mismatches). Shadow harness (`tests/swing/shadow.*`, test
  `swing_shadow`) diffs each ported Physics subfunction inside the original Physics. Ported and 0 mismatches:
  WorldAttachA/B, LocalAttach, Drag (`port/swing/common.*`). Subagents are porting the other Physics
  subfunctions (`arc`, `contact`, `steer`, `floor`) and the UpdateMotion oracle + UpdateInputAndConfig +
  Facing (`motion_*`, `input`, `facing`). The Physics body draft is `data/scratch/physics.cpp.draft` (moves to
  `port/swing/physics.cpp` once the subfunction headers exist), its test `data/scratch/port_physics.cpp.draft`.
- Lock: none held by this workstream unless `data/locks/msm2/owner` says `port-swing`. Record only with
  `tests/swing/tools/record_dev.sh` (waits for the lock, backs off if a game it did not start exists,
  stops only a game session created after it took the lock, unlocks only its own lock).
- Next: port Physics subfunctions, each diffed against the original through the oracle, then Physics.
- Build in your own dir: `cmake -S . -B data/build-swing -G Ninja -DCMAKE_CXX_COMPILER=clang++`.

## 2026-09-30 19:25 — Lock incident

- My first recording command chained `msm2.py lock port-swing && ...; msm2.py stop; ...; msm2.py unlock`
  with `;`. The lock was held by port-camera, so `lock` failed, and the unconditional `stop` then stopped
  port-camera's gamescope (pid 254285) and `unlock` released port-camera's lock. Reported to the lead.
  Replaced by `tests/swing/tools/record_dev.sh`, which only stops/unlocks when the owner file names
  port-swing.

## 2026-09-30 19:45 — Physics oracle: recorded inputs are complete

- `harness/hook/specs/testset/swing-physics.spec`: Physics pre state now also has the actor (time in state
  reads actor+0x90..+0xa8 through 0x28a5340), actor transform, HeroPointerCache, the whole tracker 0..0x780,
  the camera hint (HeroCameraManager+0x14c, pre and post), trk+0x76c (post; mode 3 clears a bit in
  trk+0x76e); new hooks `swing_platvel` 0x145d7f0 and `swing_platdisp` 0x145e2e0 (platform query results,
  called every frame: the platform manager pointer cache+0x2f8 is never null), `swing_groundheight` pre
  position. The Physics hook and its query hooks moved from `swing.spec` to this file.
- Dev session `dev/port-swing-miles1` (midtown save, Miles, `low_swings.pad`, 842 Physics calls).
- `tests/swing/pe.cpp` maps Spider-Man2.exe at 0x140000000 and Wine's builtin ucrtbase.dll (from the msm2
  prefix) at 0x180000000 in the test process; the exe's api-ms-win-crt-math imports point at the ucrtbase
  exports, every other import traps. `tests/swing/oracle.cpp` builds fake objects (driver, cache, tracker,
  mover, camera with a vtable, player/config table, actor, processor) at fixed addresses, patches the world
  queries (0xf0baa0, 0x145eda0, 0x145d7f0, 0x145e2e0) and side-effect calls (message send 0x2a3eea0,
  0x29ba730, processor lookup 0x119f3f0) to replay stubs, and calls the original Physics 0x1334640.
- `swing_physics_oracle` on `dev/port-swing-miles1`: 842 calls, 380584 checks (driver words except pointers,
  displacement, camera hint, trk+0x76c, world query counts), 0 mismatches. So the recorded pre state plus
  query results fully determine Physics, and the original code can be used to diff the port per function.

## 2026-09-30 20:30 — Shadow harness, first subfunctions, second lock incident

- `tests/swing/shadow.*`: redirects `call` sites inside the original Physics to stubs that run the port on
  copies of driver/tracker/processor/camera hint, rewind the query replay, run the original, and compare
  outputs, all state words, query consumption and impact messages; the original's results are returned so
  the enclosing Physics stays on the recorded path. `swing_shadow` on `dev/port-swing-miles1` (842 Physics
  calls; original-with-shadows still equals the recording on all 842): Drag 3368 calls, 3846256 checks, 0
  mismatches; WorldAttachA 842 calls, 961564 checks, 0 mismatches; WorldAttachB same, 0 mismatches.
- Layout: `port/swing/gen_layout.py` generates `port/include/msm2/swing_layout.h` (packed structs, padding,
  one static_assert per field) for the driver, tracker, swing config, mover, processor, camera hint.
- Test set: `data/recordings/testset.new` was recorded while swing-physics.spec was an early draft and has
  0 Physics cases; it must be re-recorded once the swing specs are final.
- Second lock incident: the Peter dev recording took the lock (free) while an unlocked `msm2` tmux session
  with gamescope 281664 still existed (left by another workstream after it released the lock); the old
  `record_dev.sh` treated it as its own and stopped it. `record_dev.sh` now releases the lock and waits when a
  game session exists at lock time, and only stops sessions created after it took the lock.
