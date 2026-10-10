# claude-rangedtarget log

Owner: claude-rangedtarget (Claude), worktree data/worktrees/claude-rangedtarget (branch claude-rangedtarget), scratch
data/scratch/claude-rangedtarget. Task: port MSM2's hero ranged targeting (HeroRangedTargetProcessor, Collider, Resolver) with
exe oracles. Recon: docs/re/ranged-target.md. Port: port/rangedtarget/, port/include/msm2/ranged_target.h. Oracles: tests/rangedtarget/
(build: `tools/configure.sh $PWD; cmake --build build --target <name> -- -j 8`; run with `ulimit -c 0; build/tests/rangedtarget/<name> [cases] [seed]`).
The mutants are applied by data/scratch/claude-rangedtarget/mutate.sh (not committed): it edits one line, rebuilds, runs 300,000 cases
and expects a nonzero exit.

## Handoff

State at the last commit (10-11): nine processor functions and two helper tables ported, each with an oracle that runs the original from
Spider-Man2.exe next to the port (mapped at 0x140000000, MSM2 calls stubbed with logging stubs, the port's `rt::Engine` answering from the same
fake objects) and compares the byte image / outputs / call logs. Every oracle: 1,000,000 cases x 2 independent seeds, 0 mismatches
(`ulimit -c 0; build/tests/rangedtarget/<name> 1000000 <seed>`).

| Function | RVA | Port | Oracle | Checks per 1M cases | Mismatches | Mutants caught |
|---|---|---|---|---|---|---|
| occlusion pass | 0x10e5eb0 | occlusion.cpp | rangedtarget_occlusion_oracle | 2,000,000 (image + call log) | 0 | 10 / 10 |
| view projection | 0x10e3380 | pick.cpp | rangedtarget_pick_oracle | 4,000,000 | 0 | 1 / 1 |
| collider slot lookup | 0x10d2f20 | pick.cpp | rangedtarget_pick_oracle | 2,000,000 | 0 | 1 / 1 |
| per-action config entry | 0x10e11a0 | pick.cpp | rangedtarget_pick_oracle | 1,000,000 | 0 | 3 / 3 |
| best entry of the query list | 0x10e1020 | pick.cpp | rangedtarget_pick_oracle | 3,000,000 (image, out, log) | 0 | 5 / 5 |
| general score callback | 0x10e0190 | score.cpp | rangedtarget_score_oracle | 1,400,000 per 700,000 cases | 0 | 18 / 18 real (+2 equivalent) |
| aim-mode score callback | 0x10e0c40 | score.cpp | rangedtarget_score_oracle | 600,000 per 300,000 cases | 0 | covered by the same run |
| candidate pick-type mask | 0x10dd420 | types.cpp | rangedtarget_types_oracle | 2,000,000 (mask + call log) | 0 | 5 / 5 real (+2 equivalent) |
| stick turn | 0x10d9780 | stick.cpp | rangedtarget_stick_oracle | 3,000,000 | 0 | 5 / 6 real (see log) |
| angle confidence | 0x10dd170 | regions.cpp | rangedtarget_regions_oracle | 1,000,000 | 0 | 5 / 5 real (+2 equivalent) |
| angle regions | 0x10dd840 | regions.cpp | rangedtarget_regions_oracle | 2,000,000 | 0 | (same run) |

NOT ported (no code, nothing checked): the rest of docs/re/ranged-target.md's inventory: the nine stages 0x10d99a0 .. 0x10e4e90 and the pipeline
0x10e5a40, the candidate add 0x10d8de0, the pick drivers 0x10da470 / 0x10daec0 / 0x10dba30 / 0x10dc620 / 0x10dc6d0 / 0x10dce10, the pick setups
0x10e1730 .. 0x10e2f40 (0x10e2110 was read, see below), the callbacks 0x10de430 / 0x10def60 / 0x10df5a0 / 0x10dfbc0, and the whole collider /
resolver (17 functions). The host cannot use any of it yet: a stand-alone `rt::Pipeline` needs those stages.

Next steps, in order of dependency: (1) the pick setups: 0x10e2110 (read; it fills the pick record: +0 callback, +0x50 stick direction, +0x5c
facing, +0x38 / +0x44 hero point, +0x30 occlusion thresholds (selection +0x588 / +0x598), +0xa0..+0xa4 range limits from +0xa0f8 / +0xa160,
+0x7c yaw, +0x84 / +0x88 from 0x10dd840, +0xbc from 0x10dd170) and the three siblings 0x10e24e0 / 0x10e28a0 / 0x10e2c10 / 0x10e2f40 (same shape);
(2) 0x10d8bf0 (the type switch over them) and 0x10da470 (the per-type pick: setup, 0x10e11a0, 0x10e1020, result slots); (3) the callbacks
0x10de430 etc.; (4) the candidate add 0x10d8de0 and stage 2 0x10e72b0; (5) stages 5 / 6 / 7 / 8 and 1 / 3 / 4; (6) the collider: ray issue
0x10d3d60 / 0x10d46a0 as engine calls, result harvest 0x10d2f80, resolver 0x10d26e0; (7) the config loader (`port/assets`) once the structs it fills are
fixed by (1)-(3): `configs/hero/hero_rangedtargetuserconfig.config`, type HeroRangedTargetUserConfig (the oracles use the native layout in raw
buffers and `rt::DynArrayData`; the loader will produce the same layout from the ConfigNode tree).

## 10-11 Occlusion, projection, slot lookup, per-action entry, best pick

- Occlusion 0x10e5eb0 (port/rangedtarget/occlusion.cpp): oracle tests/rangedtarget/occlusion_oracle.cpp, random candidate lists (up to 0x80, a few
  beyond), query points (70 % behind a fake actor, 8 % axis-aligned cases so a lateral offset is exactly zero), occlusion configs; fake
  actors / components behind logging stubs of 0x28a8970 / 0x29bd7b0 / 0xf6cb90 / 0x378800. 100 % of cases compare the whole 0x10040-byte image
  and the call logs. About 83 % of the cases build occluders, 21 % end with a nonzero amount.
  Mutants (all caught): 0.5 -> 1 in the cone ramp's equal-span fallback, `types &= 0xfd` -> 0xfb, `side >= 0` -> `> 0` (both sides; found only after
  adding the axis cases: the first oracle missed it), operand order of `radius * dyc + ay`, 1e30 -> 1e29, `perp + R` -> `perp - R`, `&&` -> `||` in the
  two-side test, `!(sum < 1)` -> `sum > 1`.
  Findings: the original keeps the hero position in registers that the compiler also uses as scratch (a spill slot is overwritten by the
  candidate's x/y); the semantic is the plain one. Two NaN-direction branches: `vucomiss ... je` (the slope falls back to 1e30 for NaN and 0), and
  `vcomiss ... jb` (below or unordered skips) on the height.
- 0x10e3380 / 0x10d2f20 / 0x10e11a0 / 0x10e1020 (port/rangedtarget/pick.cpp, tests/rangedtarget/pick_oracle.cpp): the score callback of a pick is the
  record's first word (a function pointer); the port takes it through `Engine::Score` by value so the same record bytes serve both sides. The dynamic
  array layout of the native config (0x3098730: a pointer, or when negative a 32-bit offset from the array) is reproduced by `DynArrayData`; the oracle
  generates both forms. A stack byte after the score (`[rsp+0x84]`) is only cleared at bit 0 by the original, so only bit 0 is meaningful.
  Mutants (all caught): `jb` -> `<`, `>=` -> `>` on ties, flag latch, 16-bit shift mask, operand order in the projection's w, `== -1` -> `< 0` (needed
  negative indices below the array), `<` -> `<=` on the instance type count, wrong byte (0x15 for 0x14), `int16` -> `uint16` sub-location (needed negative
  sub-location values).
