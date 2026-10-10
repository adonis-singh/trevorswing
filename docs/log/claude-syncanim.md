# claude-syncanim log

Owner: claude-syncanim (Claude), worktree data/worktrees/claude-syncanim (branch claude-syncanim), scratch
data/scratch/claude-syncanim. Task: port, bit-exactly, SyncedAnimManagerGame (docs/re/synced-anim-manager.md), each piece
proven by an exe oracle and by a replay of the recorded manager images. Offline only (no game, no harness).

## Handoff

(branch claude-syncanim, commits bdc2bdbfc..HEAD; offline: no game, no harness; 2026-10-11)

Ported (exe oracle = the original function(s) from Spider-Man2.exe next to the port on the same fake objects, every engine call a
logging stub, the manager and every fake object compared byte for byte plus the call logs and return values; 1,000,000 cases each;
0 mismatches; mutants in data/scratch/claude-syncanim/mut_*.txt run by mut.py, all caught except equivalents listed below):

| function | RVA | oracle | cases | checks | mutants |
|---|---|---|---|---|---|
| anchor solve SolveAnchor | 0x36a25d0 | syncanim_anchor_solve_oracle | 1,000,000 (699,729 of them this function) | 3,200,208 (all four functions) | 33 caught of 44; the 11 left are equivalents (see Findings) |
| sync joint matrix cache SyncMatrix | 0x36a0180 | same | 100,105 | | |
| tags on a graph ApplyTags | 0x369d460 | same | 100,063 | | |
| anchor modifier step ModifierStep | 0x369be80 | same | 100,103 | | |
| lookups / flags: FindParticipant, MarkGuestDone, MarkPendingJoin, IdAt, Rate, Locator, XformCopyOf, IsPlaying | 0x369e370, 0x369e3f0, 0x36a10e0, 0x36a0940, 0x36a0970, 0x36a0c00, 0x36a0c80, 0x36a0d30 | syncanim_participants_oracle (20 functions) | 1,000,000 (about 50,000 per function) | 4,099,660 (all 20) | 29 caught of 31 for the batch before the next rows (2 equivalents); 13 / 13 locators; 6 / 6 AddTag; 12 / 12 Update; 10 / 10 ClampGuestTime, CopyRates |
| Allows, WindowOpen | 0x36a0db0, 0x36a1040 | same | | | |
| Release, QueueAnchor, Retime | 0x369e170, 0x369d610, 0x369e130 | same | | | |
| SelectAnchor, ApplyPending | 0x36a3a10, 0x36a2290 | same (0x369e430 is a logging stub) | | | |
| UpdateLocators (with the closure 0x369cad0) | 0x36a42f0 | same | | | |
| AddTag | 0x369ce70 | same | | | |
| ClampGuestTime, CopyRates | 0x36a2140, 0x36a3be0 | same | | | |
| Update (orchestration only) | 0x36a3d60 | same; 0x369ee00, 0x369d6b0, 0x36a4db0, 0x36a4530 and the manager's vf +0x50 are logging stubs | | | |

Replay: `syncanim_sam_solve_replay` runs the port's SolveAnchor on every recorded pre image of the sam_solve hook in
dev/enemyreact-2 / -5 / -6 and compares the whole 0xcb0-byte post image: 1421 + 1626 + 1241 = 4288 calls, 13,927,424 bytes compared, 0
mismatches (anchor modes seen 0 x1495, 1 x240, 2 x1593, 4 x743, 5 x217; modes 3 and 7 are only in the oracle). What the recordings do not
hold: the engine. The replay answers the sync joint matrix lookup from the post image (the cache moved to a new participant: lookup
succeeds and the answer is the post image's +0xbc8 cache; else the lookup fails and the identity is written), the owner entity with a
zeroed record (the recorded owner pointer is put back before comparing) and no anchor modifiers. All 4288 recorded anchors equal the port's
unmodified solve, so the recordings hold no active anchor modifier; the modifier loop is covered by the oracle only.

Not ported (what each needs is in "Host interface" below): the start 0x369cc80, add 0x369cf80, join 0x369d2e0 (and 0x369d32e / 0x369d443
chunks), the participants' clip ranges 0x369e430 (2399 bytes, the clip events), the host pick 0x369ee00 with 0x36a1160 (1712 bytes) and
0x36a18a0, the participant transform update 0x369d6b0 with the manager's vf +0x58 / +0x60, 0x36a4530 with 0x369dcf0 (push-apart, reads .data
tunables 0x14a34dbcc .. dd4), 0x36a4db0, 0x36a1ef0, the motion 0x369f210 (and so no motion replay), 0x369dcf0, 0x36a3be0's siblings. The
update replay was not done: without those callees the update's post image cannot be reproduced (the update rewrites +0x11c .. +0x38c of every
record through them); the solve replay is the replay of the update's anchor.

Rerun (worktree, `ulimit -c 0` first):
`tools/configure.sh "$PWD"; cmake --build build --target syncanim_anchor_solve_oracle syncanim_participants_oracle syncanim_sam_solve_replay -- -j 8`
`build/tests/syncanim/syncanim_anchor_solve_oracle data/recordings tests/testset.txt 1000000`
`build/tests/syncanim/syncanim_participants_oracle data/recordings tests/testset.txt 1000000`
`build/tests/syncanim/syncanim_sam_solve_replay data/recordings dev/enemyreact-2 dev/enemyreact-5 dev/enemyreact-6`
(the oracles ignore the recordings argument; `DBG=1` prints the first mismatching cases.) Each oracle takes about 4 s per 1,000,000 cases.

Next steps: (1) the host pick 0x369ee00 and the clip ranges 0x369e430 need the engine's clip event iterator (0x3a79670 / 0x3a7afd0 /
0x3a798f0 / 0x309fe10 / 0x30a38f0): add an `Env` call per event batch (events of a type hash over a clip range: time and payload), then
port 0x36a1160 / 0x36a18a0 which they call; (2) 0x369d6b0 over the manager's vf +0x58 / +0x60 (read the vtable data/re/vtables.tsv for
class SyncedAnimManagerGame); (3) 0x36a4530 with 0x369dcf0 and 0x36a4db0; (4) start 0x369cc80 (calls the above) and the motion 0x369f210;
(5) a replay of the whole update once (1)..(3) exist.

## Notes

### Method
- Env: every engine callee is a virtual on SyncedEnv (port/include/msm2/synced_anim.h). Engine objects the manager reads in place are views
  over raw memory (EntityView: the owner record; GraphOwnerView: the graph owner record 0x28b6720 returns; the anim instance's floats at
  +0x3f4 / +0x400; the component's +0x48 and +0x98 words): the host must give those memory layouts.
- Oracle fixture: tests/syncanim/sam_fixture.h (the fake World, the logging stubs over the exe's engine calls, the port's PortEnv with the
  same answers), sam_case.h (the random manager). The math library (QuatToMatrix, Mat4_Mul, InverseRigid, BasisFromDirection,
  RotateAxisAngle, Atan2, the CRT's acosf / asinf from Wine's ucrtbase) runs for real in the original and as the port's own functions on
  the port side, so the oracle also checks the composition of those with the manager code.
- Local copies of three helpers that exist privately elsewhere (0x8a2460 row product, 0x56db00 point transform, 0x3129560 RotateY):
  port/syncanim/anchor_solve.cpp, tested here by the oracle (0xf4c690's QuatMul is the exported msm2::surface::QuatMul).

### Findings
- Unordered compares: `vucomiss; jne` treats a NaN as equal (ZF is set), `vcomiss; jb` takes the branch on a NaN; the port writes each as the
  instruction's branch (Retime, UpdateLocators). The oracle found one such slip (0x36a42f0's `t1 == t4` test).
- 0x36a25d0 reads the engine only through 0x36a0180 (the sync joint cache) and the anchor modifier components; 0x36a0180 writes the identity into
  the cache when the graph owner does not resolve and leaves +0xbc4 alone then.
- Boundary sampling needed for mutants: lengths near 0.05 and the heading near 1e-4 (the solve), NaN payloads in the specials.
- Equivalent mutants (the oracle cannot tell them from the original; checked by hand): operand-order swaps in commutative float operations whose
  NaN-payload result never reaches an output (normalising d = a - b when it is NaN: the result is unused because `len >= 0.05` is false;
  the NaN-tail of the max chains `fmax(fmax(|z|, |y|), |x|)`; `!(mx <= 0)` for `mx > 0`: same, the NaN branch stops at the next compare;
  `WrapPi(a2 - a1)` under an `abs`), and in participants.cpp the `!(a == a)` test of Retime (its next compare `!(a >= 0)` catches a NaN too).

### Wrong or loose in the recon (docs/re/synced-anim-manager.md)
- 0x369e370 is the lookup of a participant record by id (null without), not "participant time"; 0x36a0970 returns a record float (+0x338 / +0x33c).
- 0x36a0c00 / 0x36a0c80 return Mat4s at record +0xd0 / +0x110 and +0x1e8 (the locators and the transform copy), not the sync joint; 0x369cad0 is
  the lambda 0x36a42f0 passes (one locator at one clip time), the sync joint matrix itself is 0x36a0180 / the engine's 0x28da300.
- 0x369e170 releases a participant, 0x36a0940 gives the id at an index, 0x369e3f0 / 0x36a10e0 set record flag bits, 0x369d610 queues an anchor
  change (0x36a2290 applies it), 0x369ce70 adds a graph tag to every playing participant.
- The update also calls the graph query 0x28cb870 (a tag on the owner's synced component, class 0xba9e3a0) and the manager's vf +0x50.
- The solve's recorded changes are +0xbc4 .. +0xc8c as said, plus +0xbb8 (a mode fallback) and +0xc8c bit 3.

## Host interface

Per participant the host answers (SyncedEnv; RVAs are the engine functions the exe calls):
- The participant's anim component for its handle (0x29bd7b0), its graph handle (0x28d2480 on the component +0x70) or the instance handle of its
  class layer (0x28ce180), the graph owner record for that handle (0x28b6720; the manager reads its flags +4 (bit 25), byte +0x36c, +0x50, +0x58
  and +0x42c), the current anim instance of a layer (0x28cc1a0; its time at +0x400 and rate at +0x3f4), the layer's clip time, duration and
  rate (0x28cc750 / 0x28cc330 / 0x28cc700), the jump to a clip time (0x28ce660), the clip rate (0x28ce590), the tag setters on a graph object
  (0x28f3b50) and on a component (0x28ce990), the graph state query (0x28cb870), the synced flag (0x28cc150) and the graph release (0x28d3e60).
- The "sync" joint transform at a clip time: 0x28da300(owner, actor object, t, joint hash 0xbc899af4 for the host / the first guest, 0x95fef271
  for the second) = JointMatrix; the locators are this at the participant's two window times (the manager scales the translation by the
  owner object's scale at +0x70).
- Entities: 0x28a8970(id) (a participant's actor, null when gone), the owner's components by list or table (0x29bea20 / 0x29bd860, class 0xba9e3a0)
  and the owner's component list for the anchor modifier iterator (0x29be8a0 / 0x29be600, class 0xc24ea60); the modifiers' vf +0x58 / +0x60.
- Still stand-ins (callees of the update the port does not own yet): the host pick 0x369ee00 (uses the clip events of type 0x5c8c0ec0
  SyncedAnimImpactEvent per participant clip: time and value into the manager's +0xa1c list), the participants' clip ranges 0x369e430 (events
  0x89565fe0, 0x0948fe0d, 0xa469793b, 0x2bb08463, 0x3f0578ae, 0x6cbf87d9, 0xf31c709e, 0xc5c71e93 per clip over [0, end]), 0x369d6b0 (the actor
  matrix 0x3967b0(actor) and scale, the config range 0x3257000 hash 0x5dd4e5a5, the manager's vf +0x58 / +0x60), 0x36a4db0, 0x36a4530.
  Root motion between two times is the motion 0x369f210 (not ported).

How today's stand-ins would be replaced (not done here; nothing is wired): HostMeleeSynced (gta/plugin/src/msm2host/melee.cpp) keeps a host
manager handle and answers ManagerMotion / the alignment end from the clip. With a SyncedAnimManager image per synced attack the hero state's
vf25 would build it (start 0x369cc80 and add 0x369cf80, not ported) and the update would run per frame with a SyncedEnv over the host's
animgraph (Graph::Current / FirstEvent / sync(...) of msm2::animgraph) and the GTA peds' graphs; today only the anchor solve and the
bookkeeping around it are ported, so HostEnemies::anchor (enemy.cpp: the bot's sync joint in the world at the join, b.anchor = sync * world)
could be replaced by SolveAnchor once the participants' xform / locators come from 0x369d6b0 and 0x36a42f0 (the latter is ported).
