# port-swing log

## Handoff

- Workstream: port `HeroStateSwingLocal::UpdateMotion` 0x133b2b0 and its motion path (Physics 0x1334640 and
  subfunctions, UpdateInputAndConfig 0x1333910, Facing 0x1334140). Owns `port/swing/`,
  `port/include/msm2/swing*.h`, `tests/swing/`, `harness/hook/specs/testset/swing-physics.spec` (+ swing
  fields of `swing.spec`), `docs/re/swing-physics.md`, this log.
- Status: the whole swing tick is port code. `port/swing/motion.cpp` (UpdateMotion 0x133b2b0 with 0x133b020,
  0x133a500, 0x133c7e0, entry blend, action message), `physics.cpp` (Physics 0x1334640), `input.cpp`,
  `facing.cpp`, `arc.cpp`, `contact.cpp`, `steer.cpp`, `floor.cpp`, `common.cpp`. World/engine services are
  behind `SwingWorld`/`SwingMotionWorld` (motion.h); the SwingCollider update runs port-attach's
  `msm2::attach::collider_update` on `d.collider` (+0x140), only the collision results are a service.
  Swarm name: swing-port (board swarm/board.md).
- Test set (`tests/testset.txt`, 18 sessions, recorded 01:36): all seven tests 0 mismatches — swing_physics
  5,153,252 checks, swing_motion 5,221,811, swing_motion_oracle 5,392,673, swing_physics_oracle 5,153,252,
  swing_motion_shadow 10,762,544, swing_motion_variants 83,445,413, swing_shadow 1,495,159,989. Dev sessions
  port-swing-* (miles1, motion-*, hang1-6, dive1-5, walls1-2) also 0 mismatches.
- `swing_motion_variants`: original (oracle) vs port on recorded cases with mutated pre states (facing modes
  1-4, hanging bit, animation stages 0-2, swing modes 1-3, loop-de-loop, stick turn, mover contact against
  the velocity for the impact message, hero at rest under the attach points for the facing-mode-2
  transition); only the collider stuck timer and facing mode 1 on frames without a recorded face request
  remain uncovered.
- Coverage: `swing_motion` prints a branch table. Reached in recordings: swing modes 0-3, loop-de-loop and
  loop completed, facing modes 0/1/4, animation stages 0-2, pull-back, mover contact, entry blend. Pads:
  `harness/pads/swing/make_pads.py` (hang, dive, walls; test set sessions `harness/testset/swing_*.json`).
- Run a test: `build/tests/swing/<test> data/recordings tests/testset.txt [session dir]`.
- Lock: none held by this workstream unless `data/locks/msm2/owner` says `port-swing`. Record only with
  `tests/swing/tools/record_dev.sh` (waits for the lock, backs off if a game it did not start exists,
  stops only a game session created after it took the lock, unlocks only its own lock).
- Next: the test-set swing_hang (01:36) was recorded with the hang4 pad (no stage changes); the next
  spec-triggered re-record uses the current pad (hang6 version). Then rerun the six tests on the test set.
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

## 2026-09-30 21:30 — Physics and UpdateMotion ported end to end

- `port/swing/physics.cpp` (Physics body wired to the subfunction ports) and test `swing_physics`
  (`tests/swing/port_physics.cpp`, port vs recording, no original code): 0 mismatches on dev
  port-swing-miles1 (842 calls, 380584 checks), motion-miles1 (824, 372448), motion-miles2 (783, 353916),
  motion-miles3 (588, 265776), motion-peter1 (974, 440248), motion-peter2 (533, 240916), and on the 9
  current test-set sessions (3115184 checks, e.g. corners_turns 1396 calls 630992 checks).
- `port/swing/motion.cpp` and test `swing_motion` (`tests/swing/port_motion.cpp`; compares driver words,
  actor transform, f110+0xa54, camera hint, trk+0x76c, processor, the 6 action message fields, pitch
  messages, query/call counts): 0 mismatches on motion-miles1 (824 calls, 376586 checks), miles2 (783,
  357832), miles3 (588, 268725), peter1 (974, 445132), peter2 (533, 243589).
- +0x674 renamed to `loop` (loop-de-loop, TransitionData flag 0x200) in gen_layout.py, ports, RE notes.
- `docs/re/swing-physics.md` sections 2-3 rewritten from the verified port (UpdateMotion step order,
  0x133b020, 0x133a500 with state values, 0x133c7e0) plus a corrections list for sections 4-5.

## 2026-09-30 22:05 — Shared math helpers

- Replaced the local inline length/normalize copies with the math workstream's helpers (e90f47c):
  `Norm_MaxYZX` (physics), `Len_MaxYZX`, `LenXZ_MaxZX`, `LenXZ_MaxZ0X`, `LenDiv_MaxYZX`, `NormXZ_MaxZ0X`
  (steer, floor, contact, arc, motion, common). Sites whose multiply operand order or divisions differ from
  every helper stay inline (physics line/pivot lengths, floor.cpp horizontal speed cap and pivot normal).
  `swing_physics` and `swing_motion` unchanged at 0 mismatches on all dev sessions.

## 2026-09-30 22:50 — Coverage sessions, test set sessions, collider in the port

- Coverage recordings (`record_dev.sh`, now merging only `swing*.spec` because launch.spec/anim.spec conflict
  at 0x3535fd0 blocks every union recording): dev/port-swing-hang1 (1303 UpdateMotion calls), dive1 (598),
  dive2 (Peter, 352), walls1 (685). `swing_physics`, `swing_motion`, `swing_motion_shadow`,
  `swing_motion_oracle` 0 mismatches on all four. New branches: loop-de-loop active and completed, swing mode
  2 (1->2, 2->0), facing mode 4 (dive1); animation stage 2, facing mode 1->0, hash 0xa5f21c32 (hang1);
  pull-back, mover contact, entry blend (walls1). Not reached: facing modes 2/3 (the pendulum never comes to
  rest: slow frames only at the turning points), impact message, stick turn, far_below, collider stuck timer.
- `harness/testset/swing_{hang,dive,walls}.json` (Miles, midtown) added for the harness re-record.
- Hang pad rewritten (the first version stayed on the roof for its first two hangs): two 60 s hangs;
  re-recording as dev/port-swing-hang2.
- SwingCollider: layout field `collider` (`attach::SwingCollider`, replaces col_s/col_t) and UpdateMotion
  calls `attach::collider_update`; `swing_motion` replays the collision results from the recorded collider
  and checks they are read exactly. 0 mismatches on all 10 dev sessions (e.g. hang1 596793 checks, peter1
  446106); `swing_physics` unchanged, `swing_shadow` on walls1 89461215 checks 0 mismatches.

## 2026-09-30 23:30 — Variant test for unrecorded UpdateMotion branches

- `tests/swing/port_motion_run.h`: replay world and per-case port comparison shared by `swing_motion` and
  the new `swing_motion_variants` (`motion_variants.cpp`). Variants whose original run needs a service result
  the recording lacks are counted as unusable (facing mode 1 needs a recorded face request: compared on the
  223 frames recorded in facing mode 1).
- Results, all 0 mismatches: motion-miles1 5065886 checks, miles2 4700180, miles3 3331110, peter1 6249109,
  peter2 3421113, hang1 6702570, dive1 3783349, dive2 2139975, walls1 4147651 (39.5M total).
- Hang recordings dev/port-swing-hang2 (two attempts) failed to leave the roof (pads jumped straight ahead;
  Miles stood on the edge or perched on a wall). All swing pads now start like the test set pads (camera
  turn, jump); re-recording hang2, dive3, walls2 (log data/scratch/rec9.log).
- Added a wall-contact variant (mover contact, normal = -Norm(+0x598), impact_sent cleared): the original
  posts an impact on every usable case and the port matches value and +0x138. Totals with it, 0 mismatches:
  miles1 5445276, miles2 5033120, miles3 3603913, peter1 6711289, peter2 3673824, hang1 7316030, dive1
  4059906, dive2 2301383, walls1 4472019 (42.6M).
- World queries in variants are answered from the recorded queue for both the original and the port (the
  port's world calls the same replay functions); the port's replay error count must equal the original's.
  New variant "at rest" (vel, prev vel, tangent vel 0; both attach points 20 m above the hero; facing mode 0
  for 10 s): facing mode -> 2 on 5648 cases. Totals, 0 mismatches: miles1 5937727, miles2 5764442, miles3
  4046481, peter1 7170758, peter2 3924073, hang1 9126193, dive1 4402622, dive2 2591532, walls1 4864085
  (47.8M).

## 2026-09-30 23:55 — Pad starts

- dev/port-swing-dive3 and walls2 (test-set start: camera turn then jump): all swing tests 0 mismatches
  (dive3 424 UpdateMotion calls, variants 3121705 checks; walls2 573, variants 4046464), but dive3 reached no
  loop-de-loop and walls2 no mover contact. dive1/walls1 (straight jump followed by forward input) did, so
  the dive and walls pads are back to the dive1/walls1 versions. hang2 (third attempt) swung into a wall and
  wall-crawled (78 swing frames). The hang pad now starts like swing_jump_chain (camera turn, short swings
  with swing jumps for height) before three 20 s released-stick swings; recording dev/port-swing-hang3
  (data/scratch/rec10.log).

## 2026-10-01 00:05 — New test set (testset.new, union spec), first 9 sessions

- All 0 mismatches. swing_physics / swing_motion: abilities_ground 136052 / 137858 checks (301 calls),
  corners_turns 633704 / 642141 (1402), fall_rt100 9492 / 9618 (21), fall_rt130 18984 / 19236 (42),
  fall_rt170 43844 / 44428 (97), falls_landings 48816 / 49464 (108), high_swings 373804 / 378782 (827),
  hitches 421264 / 426868 (932), low_swings 357080 / 361821 (790).
- swing_motion_oracle, swing_motion_shadow, swing_motion_variants, swing_physics_oracle also 0 mismatches on
  all 9 (e.g. corners_turns 663146, 1323488, 10054670, 633704 checks).

## 2026-10-01 00:50 — testset.new sessions 10-12, dive pad route

- peter_zip_wings, point_launch, swing_dive: all six tests 0 mismatches. swing_physics / swing_motion /
  swing_motion_oracle / swing_physics_oracle / swing_motion_shadow / swing_motion_variants checks:
  peter_zip_wings 296964 / 300917 / 310761 / 296964 / 620208 / 4836890; point_launch 77744 / 78778 / 81356 /
  77744 / 162368 / 1266287; swing_dive 169048 / 171296 / 176902 / 169048 / 353056 / 2753420.
- swing_dive state check failed ("the hero ended up in the water", shot 015_f3326): the straight route east
  from the Midtown roof reaches the East River by the fourth cycle. It still covered loop-de-loop active on
  entry (33 frames, facing mode 4) but not mode 2 / loop completion (dive1 has those). The pad now turns the
  camera ~90 degrees at the end of each cycle (commit 6311653, 3492 frames); dev/port-swing-dive4 queued to
  check it (data/scratch/rec11.log).

## 2026-10-01 01:40 — Test set swapped in, pad fixes

- `tests/testset.txt` (17 sessions): all six swing tests 0 mismatches (totals in the Handoff).
- dive4 (route turns 90 degrees): stayed over the city, loop active 35 frames, no mode 2. dive5 (6 cycles,
  5204 frames): loop active on 2 swings, mode 1->2, 2->0, loop completed; 966 calls; all six tests 0
  mismatches (swing_motion 442,450 checks, variants 7,111,872).
- hang3 (turned start) and hang4 (dive start then short released swings) wall-crawled most of the session:
  6 swings, no stage changes. hang1's stage 1 came 166 frames into a released-stick swing, so long holds
  are not needed; the hang pad now follows the dive route with the swing after each dive released (6104
  frames); hang5 recording.
- `COVER_FRAMES=1` makes swing_motion print each swing start (loop flag, vel.y) and each state transition.

## 2026-10-01 02:45 — 18-session test set, hang6, steer.cpp fix

- Test set recorded 01:36 (18 sessions incl. swing_dive with the 6-cycle pad, state check passed): all seven
  tests 0 mismatches (totals in the Handoff). Coverage there: swing_dive loop active 56 frames, mover
  contact; swing_hang (hang4 pad) no stage changes; swing_walls pull-back 164 frames.
- hang5 (released swing right after the dive) is a loop-de-loop swing (facing mode 4), so 0x133a500 never
  reaches the stage branch. hang6 releases the stick on the swing after a swing jump: animation stage 0->1,
  facing mode 0->1->0, swing mode 1->3 (frames 6198-6252); 1192 calls; swing_physics 538,784, swing_motion
  545,949, oracle 563,816, physics_oracle 538,784, motion_shadow 1,125,248, variants 8,626,578, all 0.
- steer.cpp P0 returned a Vec3 reference into the Vec4 row (aliasing, reported by math); now by value.
- msm2.py info() does not catch ProcessLookupError (first hang6 attempt died at boot); reported on the board.
