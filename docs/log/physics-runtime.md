# Physics runtime

## 2026-10-03 — ten-owner migration and simulator frame boundary

Read physics-runtime's migration handoff and the complete preserved Euphoria
handoff/log. Both worktrees were clean; no inherited physics jobs were alive.
engine-ambient acknowledged the physics/Euphoria transfer with no dirty physics
WIP. Reuse the completed evidence: shared08dbd6c2, 19 lives/6,644 calls,
30,920,984 written words, zero compared/carried differences; all five XML body
definitions, 3,260 words and 240 Boolean bytes, zero differences. The old source
consolidated-handoff.md named in migration does not exist; its complete handoff
and source log preserve the context.

`simulatorStep` is the inner 1080ae0 slice. Runtime callers also need the native
1080dd0 boundary: simulator busy flag, level lock flag, inline job selection,
post-slice level flush, worker peak, optional 107d630 pass, and completion callback.
Extracted the already-translated boundary from boot's scope into
`tse/physics_update.h` / `src/physics/simulator/update.*`, with explicit required
services. No solver/body code was replaced. All state remains in caller-owned
GTA-layout objects and globals between calls. `NativeUpdateServices` binds the
existing solver and level-flush bodies; the world must supply the other native
pass and callback dispatch. The timer binding now restores its prior host on
normal and exceptional exits.

Shared105ac59c3 (Linux/Windows headcheck PASS):
`tse_physics_update_oracle data/gta-re/GTA5_Enhanced.dump.exe` passes 50,000
four-frame chains, 200,000 frames, 400,000 whole-state/order checks and 733,332
stack checks, zero mismatches. The native machine-code boundary runs with the
same controlled service bodies as the port. Tests include all inline/count
combinations, empty/negative/odd/even worker lists, null entries, unsigned maxima,
arbitrary float bits, callback-observed busy/level flags, service writes retained
across frames and native return-slot addresses. This is an orchestration oracle,
not a full solver/world integration test. Log:
`data/scratch/physics-runtime/update/oracle.log`.

An early board description called 107d630 a deferred drain. Inspection shows a
level/broadphase iteration pass, so the API uses the neutral `postStepPass` name.
Do not infer deferred insertion semantics from that earlier label.

Remaining runtime dependencies: CPhysics10460e0 after native pools/config,
placed bounds/fragments, native post-step callback dispatch, outer world-frame
ordering and actual peds. Boot is still blocked by its platform graphics stage;
Game currently maps image data and timers only. No snapshot-seeded Game, physics
runtime, player ragdoll choice, render or Feel claim. Requested an outer1080dd0
held capture from harness after SBS priority and boot service exports from
engine-ambient. Peter/Miles ragdoll choice remains open.

Sharedb375197f8 binds the existing solver/level flush through NativeUpdateServices.
The 13 saved simulator slices (rag_step and 1..4; rag_drop_0..7), chained within
each series, and rag_switch pass: 178,764 written words, zero compared or carried
differences. Existing unwritten residue exclusions remain (rag_drop_2:31 words,
rag_switch:12 words); rag_switch retains the known one unrelated game write.
Logs and per-capture status: `data/scratch/physics-runtime/update/ragdoll-b375197f8`.
The outer boundary oracle remains 200,000 frames/400,000 checks/0.

Next dependency traced: CPhysics1049720 selects 1/2 slices before the entity,
simulator1049a80 and write-back1049b30 calls. The selection uses *two* clocks: raw
frame time2e97234 for the threshold, scaled game step2e97274 for dt. A pending
inhibit byte44696b6 preserves two slices for one qualifying frame, then clears;
it is not cleared when the threshold is not met. Coarse44696b7 or setting byte
[4b9000(29c8818)+184] chooses1/30; otherwise1/60. One slice caps dt at1/30.
Ported this policy as physicsSlices with native SIMD ordering and a prefix oracle;
shared7d4e578c1 native and portable oracles each pass 400,000 cases/1,200,000 checks/0.
Both arithmetic paths also repeat the 200,000-frame outer boundary with zero
mismatches. The original-code prefix keeps every slice-selection instruction;
only setting-query/static-init services and the post-selection continuation are
controlled. Modes1f80/9f80, random bits and exact threshold neighbors include NaNs,
infinities, signed zeros and subnormals. Logs: update/slice-native.log and
update/slice-portable.log. The complete entity/write-back frame is still open.
