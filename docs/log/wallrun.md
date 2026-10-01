# wallrun log (swing-port)

## Handoff

- Claim (board 10-01 02:30): port HeroStateWallRunMoveLocal per-frame motion (and later wall crawl).
  Files: port/wallrun/, port/include/msm2/wallrun*.h, tests/wallrun/, re/specs/wallrun/,
  harness/hook/specs/testset/wallrun.spec, harness/pads/wallrun/, docs/re/wallrun.md, this log.
- State: Motion 0x1428000 and all 20 local helpers under it are ported (port/wallrun/*.cpp) and match the
  originals from the exe in wallrun_oracle (random worlds, engine callees patched to stubs, every driver byte and
  every call argument compared): 6,866,667 checks, 0 mismatches. Not yet difftested from recordings: the
  wallrun.spec in the 02:52 re-record dumps Motion's inputs and the helpers' before/after state, but not the engine
  answers (clips, events, ranges, facing request, root motion, camera, stick, markup, contacts, assistant,
  0x145eaf0, 0x145f0e0, the side record 0xf65510, mover feet, message parameters, camera manager writes).
- Next: extend wallrun.spec with those answers, record a dev session through the msm2 lock, write the replay
  world (WallRunWorld over a recording) and difftest Motion frame by frame; then the rest of the state
  (CheckTransitions, OnEnter/OnExit) and wall crawl.

## 2026-10-01 02:40 — Start

- Wall run entered 150+ times over the 18 test-set sessions (WallRunMove in every one), so the host needs it.
- Motion 0x1428000 call tree: 20 local functions (24.6 KB) and ~45 engine callees (list in docs/re/wallrun.md).

## 2026-10-01 02:50 — Spec, first helpers

- dev/wallrun-survey1: 373 Motion frames; all local helpers but 0x1427620 run.
- harness/hook/specs/testset/wallrun.spec (9155f63, 4fee844, cbb1222), in the 02:52 re-record.
- dev/wallrun-dev1 (first spec version): 382 Motion frames, 14 entries, 25.1 MB.
- Ported 0x1426cc0 / 0x1426590 / 0x14237c0 / 0x1414020 / 0x1413b90 (port/wallrun/frame.cpp, e4dcddd, 0862c4d).
  - The wall frame is the identity in all 1,929 recorded frame conversions, so the recorded test cannot see their
    arithmetic: wallrun_oracle runs the originals from the exe on random inputs (rigid and arbitrary frames,
    signed zeros, NaN, huge, denormal): 1,000,000 cases per function, 5,000,000 checks, 0 mismatches.
  - First run: 178,987 mismatches in the point conversions (Ghidra flattened `(P + Q) + (z*c + t)`), then 86 NaN
    operand-order mismatches in 0x1426590; both fixed from the asm. Mutation (one dir operand order) -> 73.
  - wallrun_helpers on dev/wallrun-dev1: 3,126 checks (1,174 + 382 conversions, 1,188 lerps, 382 x 0x1414020),
    0 mismatches.

## 2026-10-01 03:45 — Helpers with engine calls

- Ported speed 0x1423940/0x14249a0, exit checks 0x142a110, assistant pull 0x1429e50, side step 0x1427620, anim
  0x1427ce0, facing 0x1424d10, steering 0x14233c0 with lane 0x1423c00 and volume angle 0x1429b30, input 0x1429030,
  wall following 0x1425510, direction blend 0x3113950 (6aa114d, 317ad72, 23d9830).
- wallrun_oracle 4,666,667 checks, 0 mismatches. Mutations caught: facing 11/12, steer 29/30, input 23/23,
  follow+blend 76/78 (the survivors are equivalent).

## 2026-10-01 04:20 — Motion 0x1428000

- port/wallrun/motion.cpp (da91534, 3f4e806). New world calls: GameDt (img+0xc10e6e8), ReadSideRecord
  (0xf65510 on the steering assistant), SideAxis (row 0 of the record entity's matrix), VolumeUpSpeed (0x145f0e0),
  MoverClearFlag, MoverFeet (0x350d190/0x350d2f0/0x350d030), CameraPush, CameraClearE64, SendMotion (the 9
  message parameters, facing only when turned).
- wallrun_oracle Motion loop: all helpers' stubs on one world; the world-space setup goes through the local
  fields because Motion starts with ToWorld. 165,754 of 200,000 frames pass the exit checks, 53,756 side-step.
  Compared: driver, mover, camera manager, feet vectors and calls, message parameters and sends, wall info, facing
  request, clip request. Total 6,866,667 checks, 0 mismatches.
- First run: 8 camera mismatches (the push test is `jae` skip, so NaN vel_dir.y pushes), then a crash in Input
  (it reads the markup record at +0xe without a null check; the setup now always has the record with the cache
  markup).
- Mutations: 53 of 56 caught after adding exact cases (fc = 4, up row below 1e-15, clear_smooth above 1e30,
  f2fc - dt = 1e-4, vel = (NaN, 0, 0), disp = (0, NaN, z)). Survivors are equivalent: n.y is 0 after ToWorld and
  Follow; F(0x3e99999a) is 0.3f; Len vs Len_MaxYZX differ only as 0 vs NaN, which Sat maps to the same 0.

