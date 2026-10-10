# claude-rangedtarget log

Owner: claude-rangedtarget (Claude), worktree data/worktrees/claude-rangedtarget (branch claude-rangedtarget), scratch
data/scratch/claude-rangedtarget. Task: port MSM2's hero ranged targeting (HeroRangedTargetProcessor, Collider, Resolver) with
exe oracles. Recon: docs/re/ranged-target.md. Port: port/rangedtarget/, port/include/msm2/ranged_target.h. Oracles: tests/rangedtarget/
(build: `tools/configure.sh $PWD; cmake --build build --target <name> -- -j 8`; run with `ulimit -c 0; build/tests/rangedtarget/<name> [cases] [seed]`).
The mutants are applied by data/scratch/claude-rangedtarget/mutate.sh (not committed): it edits one line, rebuilds, runs 300,000 cases
and expects a nonzero exit.

## Handoff

Ported with an oracle (original from Spider-Man2.exe next to the port, byte-compared processor image and call logs):

| Function | RVA | Oracle | Cases (x seeds) | Checks | Mismatches | Mutants caught |
|---|---|---|---|---|---|---|
| occlusion pass | 0x10e5eb0 | rangedtarget_occlusion_oracle | 1,000,000 x 2 | 2,000,000 each | 0 | 8 / 8 (+3 added with the axis cases) |
| view projection | 0x10e3380 | rangedtarget_pick_oracle | 1,000,000 x 2 | 4,000,000 each | 0 | 1 / 1 |
| collider slot lookup | 0x10d2f20 | rangedtarget_pick_oracle | 1,000,000 x 2 | 2,000,000 each | 0 | 1 / 1 |
| per-action config entry | 0x10e11a0 | rangedtarget_pick_oracle | 1,000,000 x 2 | 1,000,000 each | 0 | 3 / 3 |
| best entry of the query list | 0x10e1020 | rangedtarget_pick_oracle | 1,000,000 x 2 | 3,000,000 each | 0 | 5 / 5 |

Not ported yet: everything else of the 37 processor functions, the six score callbacks and the collider / resolver (docs/re/ranged-target.md
has the inventory).

Next steps, in order: the main score callback 0x10e0190 and its wrapper 0x10e0c40; the ramp helpers 0x10dd170 / 0x10dd840; the stick turn
0x10d9780; the candidate type mask 0x10dd420; the pick setups 0x10e2110 ... 0x10e2f40; the per-type pick 0x10da470 over 0x10e1020; then
the stages (0x10e38c0 with 0x10d2330, 0x10e3bd0, 0x10e5140, ...), then the collider.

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
