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

Sharedc74fd318e adds simulator-slice1049a80 (`simulationSlice`): native final-slice
flags, update vtable dispatch, after-update104acd0, fragment1003f60, simulator
finish1079b90 and optional13bf4f0 tail. External bodies are required services.
Native and portable oracles each pass200,000 cases/600,000 state/order checks,
850,000 return-slot checks and50,000 optional tails, zero differences. Earlier
outer200,000 and policy400,000 cases still pass. Optional gates are changed by a
controlled earlier callback to check the actual native reread. Logs:
`update/slice-boundary-{native,portable}.log`.

Saved rag_step, rag_drop_0 and rag_switch simulator+898/+8b0 fields all identify
callback33e80 dispatching1828060 after rebasing the actual live image. That
completion is absent from boot and the simulator; calling boot::runCallback is
not sufficient. Evidence: `update/callbacks.json`. Ported1828060 and its native
sort helpers as `collisionCompletion`. It prunes stale level generation handles,
sorts16-byte collision records, groups equal object pointers, passes the native
stack batch through reaction1828490 and gates submission1053e30/releasee8710.
The three deeper bodies remain explicit required services, not empty callbacks.
Shared e480ecfac, Linux/Windows PASS: native and portable each50,000 retained
calls/100,000 whole-state/order checks/2,224,868 return-slot checks/0. These cover
2,208,742 groups,3,771 submissions and12,355 releases; empty/negative/full lists,
handle generations/flags, duplicate/high-bit/sorted/reversed keys, native insertion
and partition sorting, retained empty next calls. Logs:
`update/completion-{native,portable}.log`. All prior boundary tests still0.

Harness agreed sim_complete1828060 (event count47cb660>0) and nested
sim_response1828490 (r8d>0), including TLS and held full page fetch. Added
`tse_physics_completion_replay` using the existing held_step runner; until the
actual reaction is ported it intentionally supports original-code page discovery
and tracing only, with no translation verdict. No new game run from this owner.
CPhysics1049720 complete frame orchestration is the next independent work item;
world-population retains WorldControl and its exact1049720 call boundary.

Shared50f78e074 completes the CPhysics1049720 orchestration API
`physicsFrame(rsp,teb,FrameServices&)`: native TLS epoch/config initialization,
slice policy, entity1047ef0 -> simulator1049a80 -> write-back1049b30 order, level
flags, iteration count and post-frame services/tail. All external bodies remain
mandatory; the supplied teb is caller-owned native-layout thread state. No
captured objects or simplified state loop were introduced.
`tse_physics_frame_{native,portable}_oracle` each pass90,000 retained frames,
180,000 whole-state/order checks,1,611,144 native return-slot checks,2,502 config
initializations,126,304 simulator slices and36,021 tails, zero differences. The
original frame's TLS branch and every frame instruction execute; controlled
services deliberately change slice counts, frame dt and later gates. Cases
include no/one/two/three slices, repeat calls, raw float bits and both MXCSR modes.
First fixture failed in original104998f because its first camera buffer slot
overlapped index2e9829c; corrected the fixture to use non-header slots2..4 before
comparison. Runtime port unchanged by that correction. Logs:
`update/frame-native.log`, `update/frame-portable.log`. Linux/Windows headcheck
PASS. world-population received the explicit API; full standalone initialization,
service binding and collision response remain open.


## 2026-10-03 21:24 — CRT regeneration and completion trigger correction

Owned simulator609/NM694/collider80/narrow53 trees regenerated with published
8a0ea8cab native memory helpers; native ped replay uses the same UCRT export
addresses. Original narrow recipe folded14 chunk wrappers without discarding
trace inputs. Shared86ba02584650e08cde335674bb79a33ab95318bd pinned regression:
frame/update native+portable PASS, retained13 solver calls+rag_switch PASS,
collider6073 checks0. All five narrow recordings completed:13394 calls,
3253 original snapshot faults,169 translation stops,9972 equal/0 differing.
Turns stops41; terrain128. Known branches:105e84d,106ce68,1074d3e,10a5e40,
1c50898,1c56e0a,1cba0ef. The old generated tree already had106ce68/10a5e40
unreached; old1cba054 did not dispatch case4/1cba0ef. Full narrow verification
is therefore open; do not treat0 differences among returned calls as coverage.
Logs: `data/scratch/physics-runtime/crt-regression`. Initial NM launch exited126
before any call (Python script not executable); a separate Python invocation on
that exact pin is running in physics-runtime-nm. No unchanged retry of replay
or game captures. Remaining checks are recorded separately from that failed launch.

The bounded idle/car-drop completion capture had no events. Static counter
writer audit now identifies1828060 as post-simulation explosion-wave reactions,
not ordinary contacts. 47cb668 metadata initialization1895ae8 names
EXP_TAG_GRENADE. Writer1827650 is callback+60 of vtable26d0140, instantiated
by1830d40; it requires wave+24>1, valid level index, matching collision masks,
instance+1b bit1 and eligible entity. Thus idle/car drop was the wrong trigger.
Harness received the audit and a bounded actual-explosion request. Source
assembly: `update/collision-trigger.asm`, `update/trigger-*.asm`; published
collisionCompletion API remains the same entry, with corrected documentation.

NativePhysicsServices draft routes1049720/1049a80/1080dd0/33e80/1828060 into the
existing boundaries. A mandatory PhysicsServices boundary carries four integer
arguments and raw XMM0..2; response1828490 receives its native R9 stack-batch
pointer. Remaining solver, allocator/job/lock, entity, fragment, explosion and
boot services must run or reject explicitly. No captured state is loaded. Native
and portable syntax checks pass; shared oracle verdict pending publication.


## 2026-10-03 21:47 — Pinned results and actual explosion evidence

The corrected Python NM job completed all19 lives6644/6644 on the unchanged
86ba02584650e08cde335674bb79a33ab95318bd pin:30,920,984 written words,
0 translation/game/carried differences. Manifest confirms all recordings unchanged.
`crt-regression/lives/summary.json` is complete; no NM job remains running.
NativePhysicsServices published29138f14e/merged245b640c1: both native/portable
oracles pass200k retained update frames/400k state-order checks,200k slices/600k,
50k completions/100k and3,808,200 return-slot checks each. Half the cases run
through the new router; completion includes real33e80 tail shape and R9 batch
payload. Logs `runtime-router`. Controlled external services remain explicit.

Harness actual explosion-completion-1003 now supplies a nonempty successful
completion:54 captured pages,count1→0,pre/post returned. Separate response has
377 pre pages and no post, stopped at unsupported captured WaitForSingleObject.
Offline GDB proves this wait is138250(handle13f0,INFINITE) through the vehicle
path (stackec3828/ec61f5/deb1d4), not a solver queue counter; do not return success
for that captured OS handle. Evidence `explosion/wait.log`. The successful
completion trace DOES execute1828490 and reports4371 instructions/13 indirect
targets (`explosion/complete.trace{,.icalls}`), including narrow1cba0ef. This
allows reaction-path and missing narrow-branch work without another game.

Native lock/job recipe drafts now require shared CallTrafficService with native
entryRSP and fullCPU writes. Simulator waits/queues/locks and NM141f70 inline
replacement move to explicit services; wake241a703 forwards IAT5081008 at its
actual tail stack. World owns the shared service/fixture/header and ambient owns
boot import/worker dispatch; publication is a dependency. Existing timer/random/
strcmp adapters are unchanged. No regeneration/runtime verdict on these drafts.


## 2026-10-03 22:00 — Required simulator/NM services draft

World142c0ba38 published the shared fullCPU TrafficServiceScope/CallTrafficService;
ambient9e5e1681b supplies exact CALL/tail entry_rsp expansion. Owned609-function
simulator and694-function NM regenerated without the former lock/job noops/inline
runtime substitution. Required locks/waits/queues and static-init wake imports now
forward actual CPU/entry stack. Timer/random/strcmp adapters remain as before.
NM public header moved to `tse/euphoria.h` (old private header removed), with
runTask(existing141e20) and runWorker(existing21b5660/21b8bd0/21b9770) preserving
native registers. Actual queue lifetime/scheduling stays in the external service.
Recorded NM replay alone composes PhysicsFixture→TrafficFixture; its inline job
matches the existing native replay patch. World explicitly transferred six common
serial physics cases in tests/traffic_fixture.h, used by vehicle oracle bindings
also. No replay fixture or default callback enters runtime.

The successful real explosion trace extends narrow phase without replacing prior
trace inputs:55 functions, actual1cba0ef now translated (plus visited supporting
branches). Native_services_relift.json pins all generated source SHA256 and trace
SHA256. Native sources and all three replay frontends syntax PASS (frontends require
the existing CMake TSE_GTA_DUMP definition; initial manual syntax command omitted it).
Shared publish/full19/ragdoll/five-narrow checks remain pending. World owner ACKed
its own BootPhysicsServices adapter to existing solver/flush and full boot scalar
callback; no physics file ownership transferred to world.


## 2026-10-03 22:44 — Mandatory services published and full NM pin

Published f56a0c793 native+portable update oracles PASS;14 ragdoll chained calls:
178764 written words0 compared/carried, known residue exclusions retained. Whole19
NM lives6644/6644 and30,920,984 written words0 translation/recorded/carried; captures
unchanged. Five narrow calls13394:3253 original snapshot faults,162 uncovered,
9979 equal0 differ. Turns34 uncovered (old41),terrain128; no narrow verification.
Logs `data/scratch/physics-runtime/native-services` and update/native-services-check.log.
Native successful bounded narrow traces turns1850/2857/2873 plus terrain1432/1631/
2442/4466 extend coverage without a new game. Snapshot post mismatches stay recorded.

Published2b7a8a560 entity pre1047ef0/write-back1049b30 are fullCPU service-backed
loops; existing downstream bodies remain required. Both scalar NativePhysicsServices
and entityPhysics/entityWriteback(LiftCpu&,teb) APIs retain persistent caller state.
Simulator/NM timeGetTime5121f0c now goes through actual boot import service rather
than a program-owned replay symbol; PhysicsFixture alone supplies replay clock.
No boot/world/Feel claim. Shared update/frame4/4 pass. Entity test pre20k cases full
register/heap/global/stack comparisons pass;write-back verification still pending.
Initial oracle failures are fixture errors: overlapping8-byte vtable patches (14-byte
instructions), unsupported immutable.rdata flag mutation, then absent vehicle model
pointer at native1049f01. Corrections preserve all comparisons and runtime bodies.
Logs entity-passes/check.log and update/entity-{first,next}-gdb.log retained.

Ped runtime draft exports existing seven roots through runPedPhysics with fullCPU,
required caller TEB and scoped thread state. Recipes retain prior traces and require
native lock/import/camera/animation services, replacing replay-only cuts; fixture
answers remain in tests/ped_fixture.h. Syntax PASS; shared replay remains pending.
Peter/Miles ragdoll body choice remains open; this work selects no player body.


## 2026-10-03 23:07 — Entity passes shared native/portable proof

Shared790a41d9b Linux/WindowsPASS,physics CTest6/6PASS. Native and portable each
40000 entity calls/1865569 service calls/1440000 complete register/guest-stack/
heap/global/order checks0. Write-back valid vehicle models now supplied; runtime
body unchanged through fixture corrections. Original pre/write-back bodies are
unpatched except their explicit callee boundaries; no call/order tolerance.
Evidence entity-passes/build.json/check.log plus shared LastTest.log. This compares
orchestration with controlled callees,not a booted world/recorded full frame.
Ped fullCPU/actual-Teb API and all seven relifts are published on the same build;
full five-session six-hook replay is running,under ped-runtime. No status promotion
before whole-set completion. Current functions:188/20/2/72/58/7/80 for process,
post,ground,impacts,narrow,mover,collider. Player ragdoll choice remains open.


## 2026-10-03 23:42 — Native Euphoria aliases and actual guest TEB

Sharedfe94513b6 physics CTest6/6PASS;entity+NM alias original and portable each
80000 calls. New2116df0/2116fc0 entry APIs execute the original global load and
tail their mandatory body service without an extra return slot. Native alias
instructions are unpatched;selected agent bodies remain controlled. Caller CPU,
heap/globals,entire guest stack and service order comparisons remain exact.
Evidence entity-passes/check.log;shared LastTest.log was overwritten by another
owner's later CTest,so that path is not retained as the alias count evidence.

Required clock-service pin790a41d9b full19 lives6644/6644PASS,30920984 written
words0 translation/recorded/carried,recordings unchanged. Clock-service/lives/
summary.json is the pinned evidence. Whole five-session six-hook ped replay is
still running:all returning pairs match;explicit untranslated branches in process,
post,impacts,mover and two terrain narrow calls remain. Native-only saved snapshot
traces cover the first gaps without a new game:process-walk118/post-walk1/impacts-
walk903 plus turns post0/mover14,mover15/impacts1751/process1008. Both mover native
replays differ from the recorded post on missing animation fixture effects;those
are preserved,not acceptance evidence.

New scoped guest-Teb WIP regenerates simulator609/NM694 through nativeTeb() and
borrows caller's actual TEB across public physics/ped downstream services. Required
external job/lock/import services and serialized-guest policy remain. No new body
initialization,snapshot seeding or player ragdoll choice. Shared check pending.


## 2026-10-03 23:57 — Complete ped baseline and bounded coverage extension

Pinned790a41d9b finished every five-session six-hook call:46448 calls/5160 original
snapshot faults/10406 untranslated/30882 equal/0 differ. Machine-generated
ped-runtime/totals.json is authoritative;two initial hand-typed board totals were
wrong and explicitly corrected. Per-hook calls/faults/uncovered/equal: narrow
13394/3253/2/10139;process7841/1886/1018/4937;post6881/0/3937/2944;ground
6881/0/0/6881;impacts7422/21/4101/3300;mover4029/0/1348/2681. Tests ran to end.
No newly verified row. Existing original snapshot faults remain unreplaced.

Successful saved native traces now extend all remaining first-gap variants in the
owned recipes,without a new game or replacement state:process190/post20/ground2/
impacts77/narrow58/mover11/collider80 functions. New observed in-image indirect
targets are unioned into old site lists;native helper/import and explicit failure
boundaries remain. ped-runtime/relift.json pins generated source and bounded trace
hashes. Whole shared replay pending after publication.

Shared98af25a85 physics6/6PASS:each native+portable80k entity/NM aliases,1905569
services,2880000 register-stack-state checks0. Update/slice/completion controlled
body oracles additionally check actual callback TEB and nested restoration. Full19
NM on this GS-regenerated pin is running (native-teb/lives),not yet reported done.

Three audited absent leaf bodies ported without following/duplicating callees:
10485c0 actual classifier globals/model/component flags;1079b40 callbacks reread
live count/pointer after each call;1034b90 clears retained impact rows only on a new
epoch and preserves native hit flags. Required downstream services retain fullCPU
and exact CALL return slots. Public runEntityPhysics covers these and original
pre/write-back passes on actual caller TEB. Existing native oracle expanded to
seven roots/140k cases,restoring actual leaf bytes for native calls and comparing
all GPR/XMM/heap/globals/order/entire stack. Positive classification coverage is
mandatory. SyntaxPASS;shared native+portable result pending. No boot-state or
player-body substitute.


## 2026-10-04 00:22 — Full scoped-Teb NM and collider composition

Shared98af25a85 requiredservices+nativeTeb GS full19 NM lives6644/6644PASS,
30920984 written words0 translation/recorded/carried,recordings unchanged.
Sharedda43b58bf entity+alias+three leaves native/portable each140000 calls/2422462
services/5040000 register-stack-state checks0;740 positive classifications.
Physics6/6PASS. Complete verbose evidence entity-leaves/check.log retained.

World composition correctly exposed duplicate strong lift_1077ec0 from simulator
and ped runtime. Shared72bab3123 keeps simulator's historical shared export;
ped colliderCall now invokes its identical private root. Generated header/export
diff only,all80 functions unchanged. Shared nm strong symbol count1;five-session
collider replay13052 runs/6073 checks0,existing no-matrix/reorthogonalization/
concurrent-write exclusions retained. Link/collider evidence update/collider-link-
replay.log. Initial launcher used a wrong full build hash and executed no test;
its failed log retained before resolving the actual directory and running once.

New unverified slice family:104acd0 after-pass,1079b90 finish callbacks,1003f60
fragment-frame,13bf4f0 optional pass;all absent from boot and existing simulator.
Small1074260 owner-cache writer and1ef7b50 fragment-global writer are included
without duplicated helpers. Public runSlicePhysics fullCPU+actualTeb draft.
Remaining104af80 and13bd360 reaction bodies are required services;the optional
pass's role is not yet fully identified,so no metrics semantics are claimed.
Existing native oracle expanded to thirteen roots/260k cases;all GPR/XMM/heap/
globals/guest-stack/order retained,actual small helpers execute on both sides.
Parents include callback-mutated contact counts,pointers,generations and owner
cache,fragment counter/global writes and dt exceptional values. SyntaxPASS;
shared native+portable result pending. Fullped coverage pin da43b58bf continues
to end despite a new turns impact stop;no prematurely passing whole-set claim.


## 2026-10-04 00:52 — Checked slice inputs and remaining contact boundary

Shared7bb36bbfe entity/slice/NM alias native+portable each260000 calls/2972652
services/9360000 whole-register-stack-state checks0;740 positive classifiers.
Shared85750c66d adds explicit fragment dt/config zero,negative zero,infinity,
quiet/signalling NaNs,denormal/minnormal and signed finite edges;physics6/6PASS
and each260k/9.36M0 retained. Evidence slice-leaves/check.log and fragment-edges/
check.log. Six fullCPU runSlicePhysics roots handed to world-population. Required
104af80 contact response and13bd360 optional slot body remain honest boundaries.

Read-only actual exit-device-history snapshot contains11 manifolds;only one has a
point and its FF bit8 skips104acd0 reaction. All24 optional13bd slots are inactive
and their owner pointers null. No unchanged capture requested or inferred trigger.
Audit update/{contact,optional}-input-audit.json. Contact104af80 own fullCPU body
is now translated without following/duplicating downstream geometry,virtual owner
reactions or event queue bodies. Native original oracle adds20k contact cases with
zero/multiple points,both bound forms,owners/types and required queue services;
allCPU/whole-stack/state compare plus mandatory positive reaction/queue coverage.
SyntaxPASS;shared result pending. Existing1071e10 solver body is retained as the
required service and remains partial,not silently duplicated or promoted.


## 2026-10-04 00:55 — Contact response proof and complete ped coverage replay

Shared56e9af3cd Linux/Windows headchecksPASS,physics6/6PASS. Original+native SIMD
and original+portable SIMD each280000 entity/slice/alias/contact calls,3075049
services,10080000 whole-register/guest-stack/state checks0;740 classifiers.
Contact response positive coverage11888 active/4626 queued cases,remaining
geometry/virtual owner/event services controlled in this oracle and required at
runtime. Native root104af80 is unpatched;every call return slot and every temporary
output remains compared. Seven runSlicePhysics roots handed to world owner.
Evidence contact-reaction/{build.json,check.log};no actual frame or Feel claim.

Pinned da43b58bf complete5sessions/30hooks:46448 calls/5161 original snapshot
faults/576 uncovered/40711 equal/0 differ;27/30 hook runsPASS. Perhook calls/
faults/uncovered/equal:narrow13394/3254/0/10140,process7841/1886/0/5955,
post6881/0/0/6881,ground6881/0/0/6881,impacts7422/21/360/7041,
mover4029/0/216/3813. Original narrow snapshot faults observed3254 vs previous
3253;no recording or fault replacement. Authoritative machine-generated
ped-coverage/totals.json. Process/post/narrow are nowcovered on returning calls;
remaining turn impacts19,terrain impacts341 and terrain mover216 were not hidden.

Seven original bounded traces completed with0 missing snapshot pages and0 recorded
ped post differences:turns impacts1488/1752,terrain impacts175/235/278/301 and
terrain mover4. Existing trace unions retained. Only impact77/mover14 trees
regenerated via lift_ped.sh selected-root support;other5 source hashes unchanged.
Full shared impact+mover replay across allfive sessions follows publication;
unchanged passing hooks need no duplicate replay. No verified row/runtime claim.


## 2026-10-04 01:02 — One contact geometry/velocity body

Contact1071d60 is45 native instructions/no callees:actual local points through
both actual instance matrices,w lanes preserved;FA0 distance+temporary reset
retained. Previously partial solver1071e10 is133 native instructions withsix
required articulated/instance velocity queries. Its existing body is moved to
one complete export in contact_velocity.inc;solver imports that export,with
all original trace/site unions and the other608 private bodies unchanged. No
duplicate full-helper copy. Public runSlicePhysics nine roots draft;native
parent nowexecutes actual1071d60/1071e10,both standalone geometry roots tested
with randomSIMD bits,actual body/instance slots,flags/nulls. Remaining velocity
queries and owner/event reactions staycontrolled in oracle/required at runtime.
First generator signature->ptr unsupported;fixed->rax without lifter edit,failed
geometry-relift.log preserved. SyntaxPASS;shared16root320k/native+portable and
full19 NM regression pending since a solver called body changed.


## 2026-10-04 01:10 — Complete recorded ped branches and contact packet

Sharedefc4cd6618 allfive sessions/affected10hooksPASS:11451calls/21 original
snapshot faults/0uncovered/11430 equal/0differ. Impact7422/21/0/7401;
mover4029/0/0/4029. Seven saved original bounded traces removed all576 previous
coverage stops. Other20 unchanged hooks retain the full da43 replay evidence;
no replacement state or new tolerance. ped-final/{build.json,totals.json} retained.
Native snapshot gaps and actual world/Game integration stillgate verification.

Sharedc3979be8b geometry proof failedbothSIMD builds root14case13 heaponly,
beforefull19NM launch. Newrandomfloat matrix fixture used defaultfloat equality
insideHeap;NaNs compareunequal and signedzero would compareequal. Replace with
wholeHeap bytecomparison and first-byte diagnostic,no runtime/tolerance edit.
Failedcontact-geometry/physics.log preserved;corrected proofpending.

Nextpacket104bc10/eligibility104c0b0/materialthreshold104bf30 bodies nowported
without following/duplicating existingmaterial/FX callers. Caller actualmaterial
manager/table,ownerlinks/bodymass/contact temporary packet are retained. Parent
contact uses actualgeometry+packet/eligibility bothsides;native19root380k cases
add actualslot/type/null/attachment/material-ID gates,thresholdservices and owner
callbacks withnativepacket mutation/order. Nativehelper rootsunpatched;positive
owner callbacks required. Remainingc45f10 (existingped/vehicle),b5ba80 and threshold
lookups/owner vf270 remainrequiredservices. SyntaxPASS;sharedproof+full19NM
aftercorrected6/6 pending. No actual collision capture or physics runtime claim.


## 2026-10-04 01:23 — Contact material-manager fixture correction

Original packet oracle crashed104c1b1 on G4ef0ab8, while fixture only populated
G4ef0ac0. Initialize both actual material-manager globals; runtime bodies unchanged.
Single owned test-unit development check against814 sharedlibs now380000 calls/
3169842 services/13680000 wholeCPU-stack-state checks0,5192 ownercallbacks,
11119 active/4610 queued contacts. Diagnostic only; original GDB inferior exits0
(the trailing bt/register query returns1 after normal exit). Preserved
contact-packet/{native-crash.log,dev.log,physics.log}. Sharednative+portable6/6
and changed-solver full19NM next; no runtime/Feel claim.


## 2026-10-04 01:33 — Shared contact geometry/packet proof and bounds API

Published3b18f3ecd7090658f20d3938e989f90c2424a994 sharedphysics6/6PASS.
Eachnative+portable380000 calls/3169842 services/13680000 wholeCPU-stack-state
checks0,740 classifiers,5192 eligibleownercallbacks,11119 active/4610 queued
contacts. WholeHeap bytecomparison confirms the randomNaN fixture equality
correction;material-manager initialization fixes originalfault104c1b1. Runtime
helpers unchanged by fixturefix. runSlicePhysics12 roots nowchecked. Remaining
geometryqueries/FX/materialthresholdlookup/owner virtual callbacksrequired.
Full19NM solver-call regression ACTIVE contact-packet-fixed/lives;notclaimed.

Bounds9513d0/93a450 transferred by ambient01:16+anim01:18. Publicphysics_bounds.h
runBounds fullCPU+actualTeb exposes existing61-function tree (same61bodies,
not the stale historical51 count). Native TLS+locks+placementcallbacks+platform
imports become mandatory fullCPUservices;recorded serial assumptions areonly
in bounds_fixture.h. Privateheader/typedplace-set runtimewrappers removed;
existingrawplacement+heldinstancing tests nowcallpublicAPI withactualtestTEB
andfullrecorded registers. Vehicle-owner ACK01:27 narrowfragmenttestinclude
move only;vehicle/fragmentbodies untouched. SyntaxPASS. Full159resources+four
held calls fromexistingcorpus plannedaftersharedpublication;no worldliveclaim.


## 2026-10-04 01:49 — Bounds checked and canonical simulator public API

Shared8c9e52f0f5b75dea484b929162b3d3a739fd1154 bounds5/5PASS: all83spb
resources2784256 words0, actual recorded-name hash identity, fourheldsb_set
863 native writtenwords0 translation/game. Sourceew_memory imagebase differs
from76sp references; historical76 proof retained, no newfull159 claim.
Evidence bounds/{build.json,results.json,raw83.log,held-0..3.log,identity-audit.json}.

Publicphysics_simulator.h runSimulatorPhysics(cpu,target,actualTeb,TimerHost*)
nowuses sameexisting solver tree for1080ae0/1ec8f30/1b44430 and alreadycanonical
1077ec0/10768f0/10767e0 exports. No body/recipe/SIMD changes. Step requires
actual TimerHost; counter-free roots acceptnullptr,any unexpectedcounterread
fails. Timer/TEB nested scopes restore prior owners; no heap/TLS/job/body state
seed. The NPCswitch requiresactual GTA CPed/authored body; Peter/Miles body
choice remains OPEN. Privateheader removed;world-owner ACK01:44 one-line
include transferonly,otherworld code untouched. Existing simulator/ragswitch
heldreplays nowpassfullrecordedCPU+actualrecordedTEB topublicAPI;removed dead
RecordedServices fixture. SyntaxPASS;shared14 chained steps+switch proofnext.


## 2026-10-04 02:06 — Simulator checked; retained native contact history

Shared1064f4be62137b7c057dcdffcce96dd723e9c9c3 simulator API14/14
(13chained steps+NPCswitch),178764 native writtenwords0 differences/carried.
One recorded outsidewrite retained;no whole-memory claim. Exact fullCPU/actual
TEB consumed by held wrappers. Newfull19NM API-consumer replay ACTIVE;
prior3b18f3ecd complete19/6644/30920984words0 unchangedcaptures retained.
World-owner nowbinds6 canonicalentries,1077 replacespedroutealias.

New1dbeee0 native52-ins contacthistory routine preserves32 slots, occupancy
bitmap, free-list/head and actualtimestamp3fa02a0. Required33e90 reference
tail keeps the same caller return slot. runSlicePhysics13roots draft;native
parent nowexecutesactualhistory bothsides. WholeCPU-stack-state oracle400k
cases/420k entries includes20k retained two-frame histories (sameowner,next
native timestamp),existing-owner/free/full-list branches. Reference service
controlledidentically,not runtime. Manager fixture expanded toactual d720
fields; no captured runtime memory. SyntaxPASS;sharednative+portable6/6 next.
Vehicle-owner request1cadf30/1cae5b0/1caebb0 existingbody exports next;1cadef0
lookup requiredboundary,do not recreatefinishedped/solver bodies.

## 2026-10-04 02:18 — Actual embedded history state and articulated API

Firstshared contacthistory d07644d16159ca8c9dbb7f9ebf17b0c9ab71f047:
fourupdate/frame checksPASS,twoentitychecksFAIL parent104af80 case1 R10 only,
heap equal. Diagnostic showed the parent passes G499e3e0 by LEA104b866,
not G3d73d58's pointer. Native allocatedslot0,then portable accidentally read
native's un-restored embedded globalhistory and updated that slot. The fixture
nowinitializes/saves/restores actual499e3e0 object's0xf000 bytes too. Runtime
history body unchanged;failedoriginal+diagnostic retained contact-history.
Scratchrunner mistakenly reused priorcontact-packet-fixed directory;newfailure
was copied tocontact-history/first-*. Prior3b18 LastTest.log recovered original
physics log; originalfull19summary remained intact. Fixedrunner usesnewout.

Exposeexistingped collider articulated entries1cadf30/1cae5b0/1caebb0 through
runPedPhysics fullCPU+actualTeb. Exactly13/166/137 existinginstructions,
no unreached statements inthese three bodies; required virtualcalls/callee
coverage remain the existing80-function tree. No relift/newbody/Cexportcopy.
1cadef0 is already inboot.inc and remains a required caller service;vehicle
owner removes legacyintegrator unreached overrides separately. SyntaxPASS;
newarticulated entrycorpus still needed, ordinarycollider regression next.

## 2026-10-04 02:29 — Contact history proof and ordinary reaction boundary

Sharedb43370702eed1557e734ca33e309705ac93fbfa4 history6/6PASS:eachnative/
portable420000 entries/3206414services/14400000 wholeCPU-stack-state0;
36572 referencewrites in20000 retainedtwo-frameowner histories. Nativeembedded
499e3e0 fixture restoration was causal; firstFAIL remainscontact-history/first-*.
Articulated APIthreeexistingbodies published; no newarticulated capture claim.

New1dc1f50 ordinary contactresponse835instructions retainedwithoutfollow;
all53 nativecalls/specialtails required fullCPU services. PacketRDX/manifoldR8,
R9B andstack+28flags preserve owner/type/control filters, body/velocity energy,
materialconfig lookup, retained record selection andnative clocks. Native53-site
oracle usesordered controlled allocation/owner/reaction leaves; normalrootand
104af80parent invokeactualbody. Two native tail spies identifyactual2d40/2ff0
without register/stack mutation. GeneratedAPIrunSlice14roots nowdraft,fullCPU/
actualTEB;syntaxPASS, sharedcomparison next. No runtime initializedstate or
replacement reactions, no helper/boot duplicate. RE nativeasm/services in
scratch/physics-runtime/contact-response. Peter/Miles body choice stillOPEN.

Response oracle also retains two real calls oneach of20000 owners/manifolds,
with32-bit clock progression including0/ffff/10000/fffffffe/ffffffff edges.
Only definedRCX/RDX/R8/R9 request arguments restoredbefore secondcall; native
written heap/record/manifold/CPU andgueststack carrythrough unchanged.

## 2026-10-04 02:45 — Contact response proof and actual record allocation

Shareda1e7fcee46b08b333b75520a40bcb1f21f264e5f sixphysicschecksPASS:
eachnative+portable460000 entries/3603804 services/15120000 wholeCPU-stack-
statechecks0;21174 controlledreaction updates/8834 specialtails. Original835-
instructionresponse runsinside104af80anddirectly,20000retained two-callrecords
with32-bitclock wraps. No fullruntime reaction claim:remaininglookup/alloc/
owner/damage/event services mandatory. FullsimulatorAPI19NM completed1064:
6644/6644,30920984writtenwords0 translation/game/carried,recordingsunchanged.

New native1dbecb0 lookup38instructions and1dbefc0 allocation24instructions
operateactual300-record B0 pool,bitmap+50/freeheadCEC0/nextCEC2,zero-based
indices with300sentinel. They were absentfromboot/solver/ped; no duplicates.
runSlicePhysics16draftroots. Oracle removesboth controlledallocator answers,
invokesactualhelpers fromparentresponse, andusesnativefreechains/occupied
recordstates. Twenty-thousand directlookup+retainedtwo-allocation cases include
empty/full/random300-bit occupancy,duplicate/null/swapped owner filters and
nulloutput index pointer. Helpers don'tinitialize orreplacepersistent runtime
state. Constructor1db8850 ALREADYcompleteboot359instructions, handedambient;
configproducer1db9580 is335instructions stillabsent. It touches109xx object
words andrequiresactualmaterialresource tables;not declaredinitialized.
Native1dbfa30 is710instructions ofreactions, not a simpledeallocator. Reuseboot
complete33e90/1dbcf10/a4b5b0; corresponding solver/ped bodies aretrace-limited.
Body/constructor audit contact-response/{existing-callees,constructor-writers}.

### 2026-10-04 03:00 — native contact pool and configuration boundary

Published shared `9e267b8532390913e58e9da0cf40b8e9a606501b`: all six physics
oracles PASS. Native and portable entity suites each execute520,000 entries,
3,603,770 required-service calls and16,560,000 wholeCPU/stack/heap/global/order
checks, zero differences. Actual1dbecb0/1dbefc0 bodies replace controlled lookup
and allocation answers:12,625 selected pairs and18,181 retained second allocations.
The parent retains21,591 controlled reaction updates; actual pool state persists
between entries. Other reaction/material/event services remain mandatory and are
controlled only in the oracle. Evidence: `data/scratch/physics-runtime/contact-pool-shared/physics.log`;
matching source fingerprints and shared build in `build.json`.

Next boundary `configureContactManager(LiftCpu&, actualTeb)`, original1db9580,
is translated335 instructions without following/copying its helpers. RCX must
point at the actual1db8850-constructed manager with fields through109e0.
This resets the300-record pool and resolves real material/event resources,
including retained499df10/18/1a binding table and native cached material index.
All eight direct helpers already exist in boot; the ambient owner ACKed reuse
through fullCPU/currentTEB/native entry-stack services. Boot recipe/caller and
asset/material provider remain ambient-owned. New oracle cases compare two
retained configurations, empty/populated material tables, allocation/reuse,
missing-resource fallback and native index-cache edges. Required helper answers
are controlled in that test; constructor/assets/world state are not substituted
in runtime. Native+portable syntax PASS; shared differential result pending.
Peter/Miles ragdoll choice remains open. No initialized world/frame or Feel claim.

Configuration first shared9a63e5d130063bb50dfd72f026ddd34718c85eeb retained
in `contact-configure-shared/physics.log`: both entity oracles fail case1 only at
helper fullCPU string-pointer identities (27dd767/27fdfcf became local literal
arrays). The same original/port heap, globals and stack match through that case.
Owned recipe now uses existing `--rdata-global` for this boundary, preserving
actual installed-image pointers and removing copied literals. Shared lifter and
boot helper bodies unchanged; matching rerun pending.

### 2026-10-04 03:13 — model-contact state and corrected configuration fixture

The first `--rdata-global` rerun321e47f0bb36c7f635c54b265b201c444c0c80bd
finished every native/portable case without a state/CPU/order mismatch but failed
the new coverage guard. The fixture had swapped capacity499df1a (read1db9847,
write1db9854) and length499df18 (write1db9887); capacity was random/nonzero,
so allocation coverage was zero and length checks read the wrong field.
Corrected config-only diagnostic, same unmodified published runtime body,
compares20k retained cases without differences:20k tables/4444 allocations/
19797 missing-resource fallbacks. Its unrelated full-suite guard is deliberately
retained and returns1; this is a diagnostic, not a shared CTest pass. Both source
versions and logs retained under contact-configure-fixed/coverage-diagnostic.
The corrected fixture enters the next full shared suite.

New owned boundaries1dbed40(36 instructions)/1dbedb0(79) retain a separate
32-slot model-contact history:bitmapD764,30-byte recordsD768 with reference+8,
timestamp+10,index+18,smoothing+1c;freeheadDD68/linksDD6a,sentinel32.
The history caller checks real model properties before allocating/reusing a
record and passes its same native return slot to33e90 reference handling.
1dc1eb0(20 instructions) returns AL from actual owner types/resources and sets
record A5 bit10 when required. All three are absent from existing domain trees;
model properties132ff90/resource release1fabcc0/smoothinga9cc10/reference33e90
already have complete boot bodies and remain required services, with no copies.
Public runSlicePhysics now exposes19 roots pending shared comparison. Tests
remove the three former controlled parent answers, exercise direct fullCPU roots
and retained model history, and preserve native reference-tail identity through
an asm spy that changes no registers/stack. Syntax PASS; full shared result pending.
No constructed runtime world or player ragdoll choice claimed.

### 2026-10-04 03:20 — configuration and model-contact shared proof

Publishedcdd31ecaab2fa2f1ac1e7172f7678b5ddaf7d169 passes6/6 physics tests.
Native and portable entity oracles each640,000 entries/17,728,275 required-service
calls/19,440,000 wholeCPU/heap/stack/global/order checks, zero differences.
Configuration covers20k retained tables and4444 allocations; model history39884
reference writes/18286 selected slots; record flags13654 cases. Controlled
missing-resource answers differ between separate process address spaces (20581
native/20193 portable), and each is compared exactly against its own original
execution. New lookup/history/flag bodies execute inside the parent too; all
other native resource/event/reaction services remain required. First literal
identity failure and capacity/length coverage failure retained. Corrected full
suite supersedes the earlier diagnostic, with no tolerance/masking change.
Evidence contact-model-shared/physics.log+build.json+expected.json.

Adjacent record eligibility1dc1de0(57instructions) and owner removal1dc3c60(19)
now translated through public runSlicePhysics,21 roots pending shared proof.
They replace the remaining controlled eligibility/release answers in the parent;
new direct cases include owner type/code edges and20k two-call release lifetimes.
Metadata98c610 is still a required native service (absent boot body),33580 existing
boot reference-removal body is reused. No metadata/helper copies or live world
initialization; syntax native+portable PASS, exact shared rerun pending.

### 2026-10-04 03:25 — contact eligibility/release proof and actual metadata getter

Shared206bc513d94b49e4eae51a8f52e5cf2127abd919 six physics tests PASS:
native+portable each700,000 entries/17,737,982 required-service calls/20,880,000
wholeCPU-stack-heap-global-order checks0. Required owner removals35708 and
eligibility flags12532, including20k retained two-call release lifetimes; prior
config/pool/model history proof retained. runSlice21 roots checked, helpers
controlled only in the oracle. Evidence contact-release-shared/physics.log and
source/build fingerprints. No runtime-created world/Game physics claim.

Native98c610 is8 instructions and absent every prior engine tree. Ambient ACKed
canonical owner/API03:23, retaining boot caller/model factory ownership. It reads
the actual object's+6d8 child (nullable), child's+20 model and model's+18 hash.
Public runSlicePhysics now exposes this getter as22nd root. Oracle removes its
controlled eligibility answer and uses real chained native-layout objects in
both the parent and direct cases (null child, aliased child, all32-bit hash bits).
No model loading/init fallback, helper copy or runtime snapshot. Native+portable
syntax PASS; matching shared comparison pending.

### 2026-10-04 03:32 — native owner-hash proof and classifier boundary

Shared115f4e6cbf85ecd04b125206ba1b9ed7007e0922 passes6/6 physics tests.
Native+portable entity suites each720,000 entries/17,733,313 required-service
calls/21,600,000 wholeCPU-stack-heap-global-order checks0. Getter98c610 executes
17,142 actual model-hash reads and2858 null-child paths; parent contact
eligibility also runs it. Previously checked pool/configuration/model-history/
reference-release state retained. Evidence contact-owner-hash-shared/physics.log
and matching source/build fingerprints. runSlice22 checked; actual world object,
model and reference producers still mandatory, no snapshot runtime initializer.

Next1dbddb0 contact owner classification is85 native instructions, previously
absent. Public runSlice23rd root retains actual type3/4/5 branches, model-property
fallbacks, fragment-child scans/maxcategories and fullCPU/stack. Existing complete
boot132ff90/10079e0 helpers remain required; owner virtual78,ff1b00 and1dbce10
also required, not substituted in runtime. Oracle removes the controlled parent
classifier answer and supplies valid100-byte physics-model objects (old40-byte
material rows remain material rows), fragment/resource headers and child results.
Direct cases include null owner/model, category/count/instance mismatch, signed
count edges and skipped/missing child resources. Native+portable syntax PASS;
matching shared differential test pending. No boot-created world/Game/Feel claim.

2026-10-04 03:39 classifier first sharedad31f563d1904a57b1457ecf2a93a8e02293549a
native+portable finish with no state/CPU/order difference, then fail fragment-scan
coverage. Direct vehicle fixtures use scenario%6==3 while the header mismatch
selector was scenario%3==0: every direct vehicle got a mismatched child count.
Both model-property variants also shared one resource header. Fixed fixture uses
a separate fragment/header for each model and independent scenario%11 mismatch
selection. Runtime85-instruction body unchanged. Narrow20k original/published
body diagnostic now3612 fragment-child queries/19963 positive classifications/
zero differences; unrelated full-suite guard remains -> rc1, not a CTest pass.
First logs/source and corrected diagnostic retained in contact-owner-class-shared/
coverage-diagnostic. Full matching native+portable suite rerun pending.

### 2026-10-04 03:52 — owner classification shared proof and child lookup

Published023c678ca60ebbeb062eb927d93c6a11b8e4295a passes6/6 physics tests.
Native+portable entity suites each740,000 entries/17,745,711 required-service
calls/22,320,000 wholeCPU-stack-heap-global-order checks0. Classifier covers3612
fragment-child queries and19963 positive categories. The fixture-only model/
fragment-header correction closes the prior coverage failure; runtime85 native
instructions unchanged. All reaction/resource services remain mandatory. Evidence
contact-owner-class-fixed/{physics.log,build.json,expected.json}. PublicrunSlice
23 checked; no boot-created state/Game/Feel claim.

New1dbce10 child-property lookup34 instructions uses actual selected model array,
unsigned child bounds, native hash validation and existinga977d0 registry helper
(required, already complete boot body). Low R8B controls original-model/null
fallback. Parent oracle now executes actual body; direct cases include null
model, unsigned index edges,0/ffffffff/fffffffe hashes, registry misses and low-
byte flags with independent upper bits. Selected inline child IDs overlap the
inactive model variants, so the fixture initializes only the active array. Native
+portable syntax PASS;24th publicroot pending matching shared proof.

Audit correction:ff1b00 is not absent: traffic/f03890.inc and ped/1b67620.inc each
contain a31-instruction partial body with6unreached sites. Removed newly generated
third copy before commit. Canonical traffic reuse/exposure requested from world
owner; existing ped partial is ours. No other owner's files edited.

### 2026-10-04 03:55 — bounded ordinary-contact capture contract

Existingtse_physics_completion_replay discovery consumer now also accepts
contact_response at1dc1f50; it keeps --missing/--fetch/--trace/--serial through
existingheld_step.h and its400-byte recorded context. Native heldEnter already
loads every recorded GPR/XMM on the original guest stack. No new replay binary
or recorder/spec edit. It explicitly has no full reaction translation yet;
ordinary live state/callee coverage must come from the next natural held take.

Bounded initial dumps: RCX manager[0,10a10),RDXpacketD0,R8manifold100,
entryRSP+28 byte flag,actualTEB60,actual selected TLS slot8 +TLS block4000,
clockG3fa02a0 DWORD. Manager bound follows19 last resource descriptors of stride
30 through109e0 in constructor1db8850 (359instructions); a84e90 writes actual
last descriptor+2a. Heap oracle11000 is allocation capacity, not a runtime dump
contract;10a10 ends49aedf0 before independentbyte49aedf1. Never seed/zero/copy
this data into runtime. Additional indirect owner/body/resource/material pages
come only from native bounded --missing/--fetch, retaining unreadable/timeout
results. Initial explicit globals and provenance are in ignored
contact-response/capture-layout.json; harness owns the recording spec.

### 2026-10-04 04:01 — checked child property and direct record update

Sharedf7113b015c6ffd035369f3947bec6866257a98e7 sixphysicsPASS:
eachnative+portable760,000 entries/17,748,108 required-service calls/23,040,000
wholeCPU-stack-heap-global-order checks0. Child-property selection8406 registry
lookups,8768 null results,9090 original-model fallbacks,2142 distinct properties.
Actual child selection runs inside classifier too;24publicrunSlice roots checked.
Evidencecontact-child-shared/{physics.log,expected.json,build.json}. Registry/
fragment/reaction providers and constructed runtime world remain mandatory.

New1dc33a0 complete426-instruction record updater retains owner-category scaling,
A6 flags, ped/vehicle-specific material/resource selection and repeated record
state. Public25throot ported, direct20k retained two-call owner fixtures prepared.
Existing native1dbddb0 classification executes inside it; remaining20call sites
(including virtuals) keep fullCPU required services. Native literal identities
retained through existing--rdata-global. Both owner references are required by
original1dc3840 before its late null check. Broad835caller fixture still controls
its update answer until a legal recorded call is available; no runtime null guard
or fake owner was introduced. Native+portable syntaxPASS, shared proof pending.

2026-10-04 04:08 record updater first sharede83df7d586d3b7cb61908dd8ca21176109d309ad
passes existing4 update/frame tests, then native+portable entitySEGV before
comparison. Focused original-case0 GDB stops1dc3ab2: the randomized fixture's
previous other-side material pointer at record+88 is not a pointer. Native
compares both retained material references before refreshing the second side.
Initialized those two fixture refs to actual nullable model objects, retaining
random numeric fields. Runtime426body unchanged. Narrow20k two-call diagnostic
linked to the identical published body now40,000 entries/720,000 checks0,59008
material queries/7168 flags. Unrelated full-suite guard stays -> rc1, not a CTest
pass. First failed full logs, original/corrected source and GDB retained under
contact-record-update-shared/diagnostic. Matching complete native+portable rerun
pending. No runtime guard, input-output mask or tolerance change.

### 2026-10-04 04:13 — persistent record update shared proof

Shared10b6e8eecd0e02bd05950b1fc9934b6f7e8db2c1 passes6/6 physics tests.
Native+portable entity suites each800,000 entries/17,997,344 required-service
calls/23,760,000 wholeCPU-stack-heap-global-order checks0. Record updater covers
59008 material queries/7168 owner flags across20k retained two-call records.
Corrected only fixture's previous material refs80/88;426body unchanged and first
SEGV/GDB evidence retained. PublicrunSlice25 checked. Broad835parent still
controls this answer until a legal recorded ordinary contact is available.
Remaining actual asset/material/virtual and world producers are mandatory.
Evidencecontact-record-update-fixed/{physics.log,expected.json,build.json}.

Next1dbe8f0(110native instructions) derives actual contact intensity from resource
54/4c/50 and record50 scalar fields, calls existing boot curve helpers, writes
DWORD throughR9 and float throughentryRSP28 pointer, and applies exact native
log polynomial/float-bit extraction. EntryRSP30 byte chooses authored curve,
R8D selects side; complete fullCPU/gueststack retained. Requireda84e90/a84ed0/
a85280 already have completeboot bodies4/136/413ins,not copied. Oracle supplies
controlled curve samples covering raw NaN/Inf/subnormal/signedzero bits, missing
resources and output aliasing. 97f9f0 native8ins reads object558 nullable child/
child188bit0, with direct aliased/null child cases. Both truly absent roots are
ported as26/27; native+portable syntaxPASS, shared comparison pending. Full710
reaction still required, no runtime/Game/Feel promotion.


### 2026-10-04 04:28 — severity outputs and reaction source ordering

Published148d4d12600a16fc02693a3ffe6756b83f0ee506 passes all6 physics tests.
Native and portable each840000 entries/18020966 service calls/25200000 whole
CPU-stack-heap-global-order checks0;30724 controlled curve samples and8503
actual owner-component flags. Public27slice roots checked; actual curve/material/
world providers remain mandatory. Evidence contact-severity-shared/{physics.log,
build.json,expected.json}. Runtime world/Game integration remains pending.

Reaction selector1dbe4f0 has66 original instructions and uses actual recordA5bit40,
nullable20/28 owners, first-owner type4/1090lowbits, actual434a958 registry/context,
selected and alternate component queries, then the original positioned source
query. Nested966a80 has15 original instructions: null owner returns0; otherwise
it forwards full arguments and caller28/30 lowbytes to1b5f3d0 and optionally
performs15efa0 at the original caller stack when3e31f28bit0 is set. Providers
c1ea30(existing world partial),1dbc870,1b5f3d0 and15efa0 remain mandatory; no
replacement component or player ragdoll choice. Oracle invokes actual966a80
inside selector, spies the tail without changing registers, and compares full
CPU/stack/retained state/service order across20k direct cases per root. Native
and portable syntaxPASS; shared comparison pending. Two new canonical roots
only, no existing-body copy. PublicrunSlice now29ported/27checked.


### 2026-10-04 04:35 — selector proof and actual contact inputs

Publishedb90fe18c3f4e7837c652d716d46c919a6c1d1d17 passes all6 physics tests.
Native and portable each880000 entries/18111909 required-service calls/26640000
wholeCPU-stack-heap-global-order checks0;39426 source queries and27254 original
predicate tails. Actual966a80 body executes inside selector. Public29 slice
roots checked; source/component/entity/camera providers remain required. Logs
contact-source-shared/{physics.log,build.json,expected.json}. No liveworld/Feel.

Fresh frozen vehicle-contact-inputs-1004 supplies135 ordinary contact pairs.
Actual manager changes655 DWORDs across53 calls:41 create one record each,
12 retain an occupied record;all12 PRE records have two actual nonnull owners.
This supports the updater's legal two-owner input contract; it does not resolve
missing reaction/world services or provide a held serial numerical comparison.
Held discovery never fetched pages/POST; retained incomplete, no retry requested.
Audit contact-response/actual-pairs/audit.json; original recording unchanged.

Canonicalff1b00 missing null+68/header1/2 paths handed back to world owner.
Narrow native original-machine-code diagnosis100k cases/300k fullCPU-heap-stack
checks0 covers25k eachnull/default/header1/header2,5883 negative signed slots,
75000 retained upperEAX cases. Distinct arrays perheader prevent false coverage.
Four saved inputs independently emulate the original105 bytes:12 wholeCPU/heap/
stack checks0,all31 instructions executed including six current stops. This is
controlled branch evidence, NOT a passing current partial translation test.
No new translated body. Existing canonical world fixture/recipe completion and
public import into the current ped tree remain owner-coordinated next steps.
Evidence fragment-child/{native.cpp,native.log,trace.py,trace.log,proof.json,
all-branches.trace}; sharedcd31aa135 unchangedPE-loader object linked only for
this narrow native diagnosis.


### 2026-10-04 04:42 — native source allocation and retained material binding

Reaction source1dbc870159 original instructions now retains type3/4 virtualC8
tails, type5 andtype8 allocation/constructor writes, null/unavailable returns,
actual input position, handle translation and material assignment. Jump table
3..8 decoded from original1dbcbbc, preserved as original target addresses.
Native1da2f30(72),a917e0(39),c1eab0(19),93f540(2) are completeboot services,
not copied. Missing c6fd40/c67000 are mandatory entity/handle providers.

1dc1d10 has40 original instructions: source118bit80/4Dbit4/F4 handle andactual
3f4afe0 table lookup; positive paired results copy B4/B8/BC rawfloats andF8/100
references, absent table/result keeps original no-write fields. 93f560 and1e1e800
remain required. Native40body executes inside159 during the oracle; fixture
providers allocate only controlled storage. Direct20k two-call lifetimes per
newroot compare wholeCPU/gueststack/heap/globals and orderedfullCPU services,
with all12 owner types, nullowners, child0..31, dirty source state, independent
upperR9/RDX bits, rawposition/resourcefloatbits and missing allocation/lookup.
Virtualtail spy retains native callerRSP/arguments. Native+portable syntaxPASS;
shared comparison pending,31publicslice rootsported/29checked. No liveworld/
reaction/FX claim and no player ragdoll choice. Generator+canonicalAPI owned;
shared SIMD/lifter unchanged. Source audit contact-response/source-services.json.


### 2026-10-04 04:52 — source lifetime proof and full reaction caller

Published57189171e4b438e8d1c9543ec5339bbe5a5b9730 passes all6 physics tests.
Native and portable each960000 entries/18217453 required-service calls/28080000
wholeCPU-stack-heap-global-order checks0;11540 controlled pool allocations,
64924 binding queries and12312 actual virtual tails across retained cases.
Actual40 material-binding body runs inside159. Public31 slice roots checked.
Evidence contact-lifetime-shared/{physics.log,build.json,expected.json}.
Actual pool/entity/handle/registry producers remain mandatory;no liveFX/Feel.

Full contact reactions1dbfa30 native710 instructions/24 call sites now exposed
as32nd slice root. Original two-owner selection/material intensity and limits,
owner history timestamps/positions, source fields, reaction packet construction,
optional event list insertion and materialF8 counters retained. Required FX/audio/
heap/virtual calls keep fullCPU/nativecallerRSP. Oracle20k retained two-call records
runs checked original selector/severity/component/classifier bodies, controls the
remaining providers identically, and stores wholeC0 reaction payloads with each
783ef0 event before temporary caller memory is reused. Actual31c state remains
caller-owned; no source/world initialization or user ragdoll-policy choice.
Fixtures retain nullable owners/resources with original legality: material implies
its owner, and the unguarded first-material flag2/4 overrides require material0
(native1dbffd8 and1dc01b9/e2). Dirty numeric fields, thresholds, cooldowns and
history state remain inputs; no runtime guard. Syntax passes; shared comparison
pending. Native710 complete source and existing-service audit retained under
contact-response/{1dbfa30.asm,reaction-services.json}.


### 2026-10-04 05:04 — reaction caller fixture boundary failure

First sharedbb8a6e9106ef2a53820567c0afac5824c54e2fd0 passes existing4update/
frame tests, then native+portable entity fail710case1 on source-query service
registers and deep gueststack. Native fixture restored1dbc870 for its prior
159 direct-root check and left that body enabled when entering710, while the
port-side caller oracle controlled that external source allocation. Its native
virtual tail consequently supplied a different receiver and stack than the
controlled port boundary. Both routes must use the same declared provider.
Patch only fixture's native159 entry for710, retaining direct159 proof and
runtime710 body unchanged. First failed full logs/source retained. Narrow20k
retained710 diagnosis links unchanged published710 object; compile waits current
capture quiet. Unrelated full-suite guard remains, so it will not be reported as
a CTest PASS. Matching full shared rerun follows. No masks/tolerance changes.

### 2026-10-04 05:12 — canonical fragment query in ped ProcessPhysics

World owner completed ff1b00 and its actual boot dispatch on b8a295c8a: the
whole-CPU 31-instruction query covers null, default and both authored table
branches. ProcessPhysics now imports that canonical FragmentChildEnabled
through CallTrafficService with the original pushed return slot, removing its
partial duplicate. PedFixture dispatches the required provider to the same
canonical body. Regeneration retains all original trace unions and changes
only 1b67620; six other ped .inc SHA values are exact. Runtime services still
require an actual fragment/model registry. Native and portable syntax PASS; required provider header syntax PASS. Five affected
recording-session ProcessPhysics comparisons await publication.

Reaction710 diagnostic linked the corrected oracle unit against unchanged
published bb8 bodies: 40000 calls/720000 checks/0 differences, 7444 events and
1508 controlled list allocations. The binary retains the unrelated full-suite
guard and exits1, so this is diagnostic evidence only. Full corrected6 tests
are pinned to 9a1b4ee69098d36f428265a51255718bb0074dd7. A runner output-path
error was corrected while its log was open: active outputs moved to
contact-reactions-fixed; first failure log/fingerprints restored from frozen
bb8 CTest LastTest.log/source. Both failures and correction remain documented.

### 2026-10-04 05:16 — complete reaction caller comparison

Published9a1b4ee69098d36f428265a51255718bb0074dd7 passes all6 physics tests
in228.06s. Native and portable each1000000 entries/18393093 required-service
calls/28800000 wholeCPU-stack-heap-global-order comparisons/0 differences.
Native payloads include7444 emitted reaction events and1508 controlled list
allocations over20000 retained two-call records;32 public slice roots checked.
FX/audio/heap/virtual/math providers remain required and are controlled only
in this differential caller oracle. Firstbb8 mismatch and its native source
provider fixture correction remain retained; runtime710 is unchanged.
Evidence contact-reactions-fixed/{physics.log,build.json,expected.json}.
World may now compose1dbfa30 through runSlicePhysics with actual CPU/TEB.
This does not initialize live owners, pools, registries or Game physics.

### 2026-10-04 05:20 — real manager snapshot leaf consumer

The existing entity oracle now accepts --contact-manager SESSION via the
canonical TSREC reader. It requires complete paired contact_response manager,
packet, actual TEB and input-register records; manager address must match the
recording image's499e3e0 and actual input RCX. Both10a10 PRE/POST objects are
used verbatim. Lookup tests use every occupied actual owner pair in both
orders plus that snapshot's actual packet pair. Two subsequent allocations
retain the previous operation's returned CPU and manager writes. Original
and port compare allCPU lanes, whole object, index output, whole guest stack
and globals. Opaque owner keys are preserved; no owner is dereferenced or
fabricated. No reaction-call replay or game POST-state verdict is claimed.
The own CMake oracle target only adds existing tsrec; native syntax PASS and
shared actual-data comparison pending. Default controlled caller test remains
unchanged. Actual frozen session vehicle-contact-inputs-1004; harness's held
seq344 still lacks serialized pages/POST and is not consumed.

### 2026-10-04 05:24 — real manager leaves pass

Published ec56c2758871126f903273ee3df22beef5e3fac3, native and portable
each135 actual paired calls/270 verbatim PRE+POST manager snapshots,400
lookups/195 hits/540 retained allocations/540 selected/33840 wholeCPU-stack-
object-index-global comparisons0. No required-service substitutions: both
leaves are complete original bodies, input owner keys remain opaque. Actual
rec.bin SHA e54d47b919b5fe89c298d9142c3400fc0ee6a4684b0d8aa9169ad022c5e59172
was checked before and after both runs. This verifies operations on actual
manager state, not captured1dc1f50 reaction POST results or boot initialization.
Evidence contact-manager-snapshots-shared/{native.log,portable.log,build.json,
recording.json,expected.json,summary.json}. Default6-test reaction proof is
retained separately on9a1b4ee690; no further default replay was requested.

### 2026-10-04 05:28 — retained contact-manager maintenance

Full native1dbbff0 has327 original instructions and17 required call sites;
it was absent from all retained trees. The existing slice API now exposes
its300-slot reclamation loop,32 model histories,32 owner histories and source
parameter updates. Original stack, raw log/sqrt/math operations and native
source/FX interfaces remain intact. Complete boot a4b5b0/132ff90/a9cc10/
1fabcc0 helpers remain required, no copies. The original field graph includes
4f1c920 source banks,4f1c8fc stride, native source62 bank/80 child index and
83d0 bank size; world factories must supply actual initialized state.

Oracle adds20k two-frame managers with retained slot/history bitmaps, null
resources/owners, four live-reference fields that inhibit recycling, dirty
manager bytes, clock wrap/age, native velocity NaN/Inf/subnormal/zero bits and
three source banks/four child rows. Required heap/FX/math/virtual providers
are controlled only for caller comparison. Positive reclamation/model-clear/
source-create/release/update/owner-expiry coverage is required. Native and
portable syntax PASS; full shared comparison pending,33 slice roots ported/
32 checked. Narrow selected-root regeneration preserves existing bodies.
Service audit contact-response/maintenance-services.json. No runtime seeds
or player ragdoll choice.

### 2026-10-04 05:33 — ped canonical-query regression

Publishedde6c90249318e2dea7767c863adb05ab83c80142 completes all5 affected
ProcessPhysics sessions (walk_stop/turns/run_stop/sprint_stop/terrain):7841
calls,1886 original native faults,0 uncovered translation paths,5955 complete
equal comparisons and0 differences,5/5 replay exits0. Original-fault exclusions
remain explicit; this is not verification of those failed native paths or a
new whole-ped/live-world verdict. All seven ped generated-body fingerprints
are pinned; only1b67620 changed from the previous source, canonical full
ff1b00 imported via fullCPU/caller stack and required PedFixture provider.
Six other bodies retained exact SHA. Evidence ped-canonical-child-shared/
{build.json,expected.json,summary.json,totals.json,five pp_process logs}.

### 2026-10-04 05:37 — contact-maintenance caller proof

Published2b3d39be96be9d3f325340d874e1f3f11313b476 passes6/6 physics tests
in233.82s. Native and portable each1040000 entries/19921357 required-service
calls/29520000 wholeCPU-stack-heap-global-order checks0. Across20k two-frame
manager lifetimes:64000 reclaimed pool slots/55999 cleared model histories/
20001 required source creations/36000 releases/128002 parameter updates/
110624 expired owner histories. Mandatory source/FX/math/reference services
remain controlled in the caller oracle. Public33 slice roots checked.
Evidence contact-maintenance-shared/{physics.log,build.json,expected.json}.

Callee audit finds complete canonical boot a4b5b0(57),132ff90(55),a9cc10(8),
a9cc30(2),a9c320(13),a9c290(14),1fab960(72),1fabcc0(54),55e0a0(55), plus
world c1ea30 and ambient a859e0(32)/a9ccc0(43). Ambient fullCPU export request
posted; no copied helper bodies. Only source creation20e8370 is absent, along
with actual virtual/registry/audio ownership. Runtime construction/Game
physics remains pending. Maintenance-services.json stores the exact audit.
The scratch audit's output-variable shadow briefly overwrote a31ea0.inc in
this worktree; recovered intended JSON and restored source byte-exactly to
the prior clean HEAD (SHA c09a91c1f58c4e3d26db104dac323b09e51120b64b67d809950082ea8c390cc6).
No such edit was committed, published or tested.

### 2026-10-04 05:43 — actual contact source clocks

Native source timestamp a31cf0 has3 instructions: reads actual G2e97268
DWORD and writes caller+4c, preserving the native raw EAX result. Cooldown
97e250 has5 instructions: unsigned G3fa02a0 comparison against caller4e8
plus1000, SETB changes onlyAL and retains the rest of nativeEAX. Both bodies
were absent from all retained trees and now use the existing slice API.
Both execute within native+ported710 instead of controlled fixture answers;
the obsolete setter/query stand-ins were removed in this change.

Direct20k cases per newroot include raw clocks0/1/999/1000/1001/signed-boundary/
fffffffe/ffffffff and caller ages0/999/1000/1001/ffffffff. WholeCPU/heap/globals/
gueststack comparison retains high EAX bytes. Native and portable syntax
PASS; full shared comparison pending,35 slice roots ported/33 checked.
No time normalization, synthetic global progression or runtime actor creation.
Remaining FX/audio/material/virtual services mandatory.

### 2026-10-04 05:52 — native contact clock composition proof

Published77b8ad31aca9768f1fb0d20b904d92964357e94d passes6/6 physics checks
in240.82s. Native and portable each1080000 entries/19912869 required-service
calls/30960000 wholeCPU-stack-heap-global-order comparisons0. Direct actual
clock helpers:20000 timestamp writes/10771 positive+9229 negative cooldowns/
18153 native upper-EAX returns. Both complete helpers also execute inside
710; actual original semantics change its diagnostic event count7444→7094
and controlled list allocations1508→1418, with native/port payloads exact.
The remaining providers are unchanged. Public35 slice roots checked.
Evidence contact-source-clocks-shared/{physics.log,build.json,expected.json}.
Actual clock production, source/FX factories, boot NPC/level creation and
Game physics integration remain pending. No new Feel or player ragdoll choice.

Source-creator audit confirms20e8370(50ins) required a84dd0/20e7ef0 and
20e84a0(18ins) required a80f50/20e84f0; actual GTA ambient ownership redirected
by character-audio to engine-ambient. Existing boot20e7ef0/a80f50 must be
audited/reused rather than copied. 783ef0 has82ins and four effect/event
constructor/queue dependencies; original asm/audits retained for owner
coordination. Native20e8370 early paths write its output slot even when
rejecting hash/owner state; legal callers must retain that slot. No null
output substitute or guard was added.

### 2026-10-04 05:57 — native material-limit predicates

Complete1dc3bc0 and1dc3c10 each have26 original instructions and no callees.
They admit native vehicle-type4 owners or compare caller XMM2 against the
nonnull material60/6c threshold, retaining UCOMISS NaN behavior and partial
AL/raw upper-RAX output. Both were absent from retained trees, now exported
by the existing slice API and generated from unchanged original source.
Direct20k cases each use legal nullable owner/material records, all12 owner
types, both sides, exact equality and raw NaN/Inf/subnormal/signedzero bits,
with independent SIMD upper lanes. FullCPU/heap/globals/stack comparison and
positive/negative/upper-RAX coverage required. Parent835 still controls these
providers until its full legal input closure is available; no fake resources
or native-null workaround. Native/portable syntax PASS after fixture RNG
result was explicitly typed uint32_t for its raw float-bit conversion.
Shared comparison pending,37 slice roots ported/35 checked.

### 2026-10-04 06:06 — native material-limit proof

Published63d2f1f3ebb67e7e4b45cbb699b00cee1acf140b passes6/6 physics tests
in242.09s. Native and portable each1120000 entries/19912869 required-service
calls/32400000 wholeCPU-stack-heap-global-order checks0. The two26-ins
material predicates produce17604 positive/22396 negative/34884 native
upper-RAX results across40000 direct calls. Raw NaN/Inf/subnormal/signedzero,
nullable materials, all12 owner types and exact equality are retained.
Public37 slice roots checked. Parent835 still controls these predicates
until its full legal input closure is available; no runtime guard or fake
resource was added. Evidence contact-material-limits-shared/{physics.log,
build.json,expected.json}. Actual source/factory/world/Game integration and
player ragdoll policy remain pending; no live/Feel claim.

### 2026-10-04 06:12 — canonical maintenance curve/ramp composition

The existing327-ins maintenance oracle now invokes canonical ambient
interpolateCurve(a859e0) and updateLinearRamp(a9ccc0). The two controlled
curve/ramp answers are deleted. Caller-owned107d0 curve storage retains
valid authored-style knots/fields and16 evaluator types;32B model histories
retain native ramp flags/rate/value/time. No extra math body or executable
runtime dependency was introduced. Remaining source/reference/virtual/heap
services stay mandatory and controlled in this caller test.

Native innera85280 was previously patched for the separate severity caller
oracle. Its original bytes are restored only for327, matching the actual
composed port; the earlier severity boundary is unchanged. Actual installed
CRT sinf/powf is a required oracle-only fullCPU service using the existing
site runner, including volatile registers and guest-stack writes. Both
sides use this service at actual native CALL sites; production cannot invoke
that DLL through this test adapter. Portable target compiles the same
canonical ambient source under TSE_SIMD_PORTABLE. Native/portable syntax
PASS; full shared wholeCPU/state/order/stack comparison pending.

### 2026-10-04 06:21 — canonical maintenance math proof

Publishedcd06552911ef19e49c4818a88e06e834983b70fe passes6/6 physics checks
in244.77s. Native and portable each1120000 entries/19237459 required-service
calls/32400000 wholeCPU-stack-heap-global-order comparisons0. Both execute
112714 canonical curves/112714 canonical ramps/98302 fullCPU originalCRT
import services. Native maintenance now reclaims64000 pool slots, clears
103286 model histories, requests5551 source creations, releases68837 sources,
updates33428 parameters and expires110624 owner histories. Changes from the
prior controlled-answer counts are native behavior, not tolerated differences.
The previous controlled fixture proof remains separately recorded above.
Actual curve/ramp code and complete CPU/guest-stack import effects compose;
remaining services/source factory/boot world/Game remain pending. No new
runtime/Feel/player ragdoll claim. Evidence contact-maintenance-math-shared/
{physics.log,expected.json,build.json}.

### 2026-10-04 06:22 — complete per-side material response

Native1dbdec0 is373 instructions,18 CALL sites and one nativea12ae0 ped tail.
The full source was read and absent across retained trees; now the existing
slice API exports it. It retains per-side material58/5c scaling, owner188/
vehicle1090 modes, recordA6 side selection, metadata fallback, quantization
and native scalar/log outputs through R9 and entryRSP+28/+30. The opposite
owner is immediately dereferenced in the original; the public caller
contract preserves this prerequisite instead of adding a guard.

Direct20k legal two-owner records cover both sides, all12 owner types,
nullable selected owner/material references, vehicle modes, property flags,
raw NaN/Inf/subnormal/signedzero and valid three output slots. Curve/metadata/
quantization/ped-tail services remain mandatory controlled dependencies for
this caller proof. The nativea85280 boundary is restored to the controlled
provider for this root only; prior327 actualmath proof remains unchanged.
Native/portable syntax PASS. Shared comparison pending,38 slice roots
ported/37 checked; parent835 remains controlled until its legal closure is
available. No runtime-created resource or player ragdoll choice.

### 2026-10-04 06:40 — material response proof and receiver history port

Published faefadff8378885aa4ee04c8e4ab09e2fc5c27dd passes six physics checks
in 253.12 seconds. Native and portable each match 1,140,000 entries,
19,287,690 required-service calls and 33,120,000 whole CPU, stack, heap,
global and order comparisons. Material response exercises 37,324 curve
calls, 380 metadata lookups, 3,336 ped tails and 9,823 positive versus
10,177 zero output classes. Required curve, metadata, quantization and
ped services are controlled for this caller proof; no live runtime claim.
The public API has 38 checked slices.

The original waiting runner incorrectly fingerprinted the whole CMake file;
two unrelated population test lines changed while the owned physics target
was identical. Stopped only its owned waiting PID before any numeric test
started. Retained waiting-whole-cmake-runner.py and expected.json, then
pinned all actual source hashes plus the exact owned entity-oracle target
block. Evidence contact-material-response-shared/{physics.log,build.json,
expected.json,cmake-target.json}; no failed numerical result was discarded.

Complete 1dc2d40 is 166 original instructions with three call sites. The
existing slice API now exposes its ten 24-byte receiver slots. It uses the
actual instance index and initialized level generation table to form the
handle, preserves the native empty-slot selection and count saturation,
and updates registered references, scalar values and actual timestamps.
This is collision receiver history, not a player ragdoll policy. Required
spatial query a8cbf0 and reference registration 33e90 remain external.

The direct oracle retains 20,000 two-frame receivers, all ten matching slots,
no-match/free/full cases, count edges, nullable owner references, raw scalar
specials and independent SIMD lanes. Actual initialized generation storage
and the same clock increment are supplied to both native and port. Native
and portable syntax pass; shared comparisons pending. The API has 39 ported
slices and 38 checked. Parent 835 still controls this tail until its complete
legal caller closure is available; no fixture initializer enters runtime.
Peter/Miles ragdoll choice remains open.

### 2026-10-04 06:48 — receiver proof and complete motion-event branch

Published 74c44834d36b2e5a39d9a19a59cb2525279284f0 passes six physics
checks in 254.40 seconds. Native and portable each match 1,180,000 calls,
19,334,344 required-service calls and 33,840,000 whole CPU, stack, heap,
global and order comparisons. The two-frame receivers exercise 40,012
spatial queries, 53,296 registered writes, 780 count advances and 19,220
unchanged counts. All 39 slices are checked; query/reference services are
controlled, actual runtime state remains required. Evidence
contact-receiver-history-shared/{physics.log,expected.json,build.json}.
The first publication watcher encountered an old CMake file with no entity
target, before running any numerical tests. Its exception log is retained;
the replacement skips only builds lacking the required target.

Complete 1dc2ff0 has 182 original instructions and seven CALL sites. The
same slice API now retains its actual unsigned cooldown, vertical/horizontal
speed gates, scalar/log settings, source-variable lookup and deferred event
queue. Queue capacity is 192 records of 0xd0 bytes at native G4992ac0,
with count G499c6c0, held references at record+c0 and a 155-byte config copy.
The copy directly reuses the checked canonical Wine UCRT helper; original
memcpy executes natively on the oracle side. No extra memory implementation.
The source query a9b510 and event784030 are mandatory services. Ambient
owns the existing29-ins query body and has claimed its fullCPU schema test;
this caller remains controlled until that canonical interface is checked.

Direct20k two-frame source records cover native clock wrap/cooldown, both
speed modes, raw NaN/Inf/subnormal/zero, invalid source IDs, skip/full queue
edges and dirty surrounding records/config bytes. Whole callback position,
stack arguments and CPU are retained. Square-root fallbacks execute the
actual installed CRT through the existing fullCPU oracle-only service.
No production DLL dependency or guessed volatile register outputs.
Fixture initially named a nonexistent position field; compiler failure is
retained and the existing aligned contactVelocity storage is used. Native
and portable syntax pass. Shared comparison pending:40 ported/39 checked
slices. Parent835 still controls special tails until its legal full closure
is supplied; boot-created state/Game/Feel and player ragdoll choice remain
open.

### 2026-10-04 06:55 — complete motion-event proof

Published 895fb8d070fee9bb4807353c925334af6148c55e passes six physics
checks in 273.74 seconds. Native and portable each match 1,220,000 calls,
19,374,948 services and 34,560,000 whole CPU, stack, heap, global and order
comparisons. Motion records exercise 31,218 source queries, 16,916 held
references, 22,298 deferred events and 10,776 actual installed CRT square
roots. Of 20,000 two-frame sources, 7,053 queue and 12,947 leave the count
unchanged. The 155-byte copy uses the canonical checked memory helper,
including actual volatile register and stack effects. Forty public slices
are checked; source/reference/event providers remain controlled for this
caller test. Evidence contact-motion-event-shared/{physics.log,expected.json,
build.json}. No runtime fixture initialization, live Game or Feel claim.

Ambient transferred source creators 20e8370/20e84a0 and protected physics
phase callback10478d0; its existing CPhysics10460e0 init remains canonical
boot-owned. Static source of10478d0 is four prologue instructions followed
by a VM trampoline fb0846->1fdb5d8. Generic CFG expands7,212 VM instructions
and573 call sites; it is not an ordinary init leaf and is not ported from
that unobserved VM graph. Existing ordered physics-init notes and preserved
traces must be used before implementation. Source/audit retained under
initialization/. No shared boot or lifter edit was made.

### 2026-10-04 07:02 — transferred contact source creation

Ambient authorized20e8370/20e84a0 and their20e84f0 queue. Complete50/18/78
original instructions were read before editing; no complete native bodies
existed. Three new bodies export through the existing slice API. Existing
20e7ef0 property and a80f50 metadata bodies stay canonical external services,
not duplicated. The native creator output slot must exist even on rejection;
a null slot would fault in the original, so no guard or fake slot was added.

The 18-ins deferred caller invokes the actual78-ins queue on both sides.
The queue retains256 native0xc0 records atG4f33f20, countG4f3ff20, owner+b0,
metadata+b8, exact default fields and155-byte config. Canonical UCRT copy
retains native stack and registers. Config+50 holds a resource whose u16
reference at+8 wraps natively; config+68 requiresa91950 retained reference.
Ambient owns its existing2-ins body and atomic fullCPU export; that provider
is controlled here until its owner proof publishes. Native raw EAX is kept,
including partialDIL behavior at the last slot; no bool normalization.

Each new root has20k two-call records. Creator cases include native hash/
owner rejects, required output slots and caller-stack aliases, optional
config, exact default bytes and fullCPU provider effects. Direct/deferred
queue cases include invalid metadata IDs, skip/full/last slot, dirty record
surroundings, nullable config/resources and16/32-bit reference wrap. Callback
config payloads and whole CPU/stack/heap/global/order are compared. Native
and portable syntax pass; shared check pending:43 ported/40 checked slices.
Actual source registry, property service, boot-created queues and consumer
remain required. No Game/Feel/player ragdoll choice.

### 2026-10-04 07:10 — source creation and queue proof

Published4405cad9d9eae0f1ad06e56467b4fd6ef1ec6a26 passes six physics
checks in305.22 seconds. Native and portable oracle executables each match
1,340,000 entries,19,489,810 services and36,720,000 wholeCPU-stack-state-order
comparisons. Each oracle counts80,000 controlled metadata lookups,54,856
creation/property calls and40,012 controlled reference retains across its
native/ported comparisons. Queue cases produce22,856 advances/17,144
unchanged,17,142 positive/22,858 rejected raw returns. Direct78 and composed18
execute the actual native queue; default config/output slot aliases/last
capacity/ref wraps retain exact surrounding bytes. Canonical memory helper
reused; no creator/property/atomic implementation substitute in runtime.
43 public slices checked. Registry/property/atomic services remain required.
Evidence contact-source-creators-shared/{physics.log,build.json,expected.json}.
No runtime/Feel or player policy claim.

Startup guard audit used the existing guard emulator with zero registers at
1c90d16. It finds nine other return targets, not10478e3; this is insufficient
caller context and cannot justify a phase bypass. The first heredoc launch
through systemd scope consumed no stdin and emitted no evidence; the actual
file-based bounded run is retained ininitialization/10478d0-guard-return-file.log.
No unchanged native run or startup implementation was attempted.

### 2026-10-04 07:17 — actual motion-event packed-key composition

The controlled a9b510 answer was deleted from the182-ins motion caller
oracle. Its ported boundary now reuses boot::runCallback with the existing
29-ins canonical body and all registers; the native caller executes its
unpatched original. No boot body or dispatcher copy was added. Borrowed
packed storage uses native signed count+5 and unsigned sorted key/value
pairs at+9/+d, stride8. Cases retain null/empty/negative-count/missing-key
and seven raw IDs, including ffffffff, with whole surrounding storage.
The source registry and deferred event backend remain required services.
The entity test links the existing boot library; the integer-only query
contains no SIMD operation. Native/portable syntax checks pass. Shared
whole-call proof pending;43 slices stay checked independently. No runtime
fixture or Game/Feel promotion. First edit follow-up used an incorrect
print-label marker and stopped before writing; corrected marker only.
Evidence contact-motion-query/{syntax-native.log,syntax-portable.log,edit-note.txt}.

### 2026-10-04 07:20 — actual retained reference composition

Ambient's published e2da58a93 fullCPU retainSound API passed its native and
portable300k retained-state plus8-worker reference proof. The direct78-ins
source queue and its18-ins deferred caller now use that canonical a91950
body. The controlled increment was removed and the original native retain
is unpatched. Fixture references cover all four byte alignments and raw
32-bit wrap within retained surrounding objects. Native/portable syntax
passes. No shared lifter/SIMD/body edit or copied implementation. Shared
six-check caller proof follows publication; source registry and property
services stay required. Evidence contact-motion-query/syntax-atomic-*.log.

### 2026-10-04 07:27 — actual receiver-history tail within collision response

The835-ins collision response now invokes its existing166-ins receiver
history tail on both sides of the oracle. The original tail is restored
before the parent test; the translated parent routes through runSlicePhysics
with the same native entry stack and all registers. The actual global
49aef30 history is included in save/restore and whole-state comparison.
Its fixture retains native generation-table+instance indices, ten existing
key/reference rows, raw timestamps and0/8/9/10/ffffffff count cases. Spatial
lookup and reference service sites remain explicitly controlled; no body
was duplicated or regenerated. Both syntax checks pass; shared proof pending.

The dependency watchers originally fingerprinted allboot.inc, but ambient's
new unrelated stream insertion entered the same merge batch. Before either
numeric run, those waiting expectations were preserved as expected-whole-boot
and scripts as*-whole-boot.py. The replacement checks pin the entire boot
API/header files plus the exact canonicala9b510 body and dispatch case,
with every previous physics/runtime/ambient/SIMD source unchanged. Query
95b00726e and retain d451b1a03 pinned successfully; native oracles pass,
portable checks running. No numerical job was stopped or failure omitted.

Read-only init_5 audit used the existing recording.py reader: no10478d0,
10478e3,10460e0,1c90d16 or156e00 hook/PRE exists. Its other31 paired init
calls and page changes cannot prove the protected physics callback's path.
Evidence initialization/init5-hook-audit.json. No runtime snapshot seed.

### 2026-10-04 07:28 — actual query and atomic caller proofs

Published95b00726e01677d1d8a050ca682cf37bf3c0fac6 packed-query caller
passes6/6 in321.63 seconds. Each native and portable oracle matches1.34M
entries,19,458,569 services and36.72M wholeCPU-stack-state-order checks.
The translated caller executes15,609 actual queries:2720 returned nonmissing
IDs/12,889 missing IDs. Native calls its unpatched original. Query-dependent
branches now produce3420 reference writes/4530 events/1472 queued+18,528
unchanged; the earlier controlled-answer counts remain separate evidence.

Publishedd451b1a03b7ca1b7c4c88b8244973da1ed446f91 composes the actual
canonical atomic retain as well. SixPASS299.31 seconds; each oracle retains
1.34M entries/19,438,563 services/36.72M wholeCPU-stack-state-order0,including
20,006 actual translated retains. The original retain now executes directly,
so its calls are no longer counted as controlled-provider events. All four
byte alignments,32-bit wrap and surrounding objects match. Registry/property
lookups still controlled; deferred reference/event services still required.
The43 root count is unchanged; this closes tested caller dependencies only.
Evidence contact-{motion-query,source-retain}-shared/{physics.log,build.json,
expected.json,boot-query.json,cmake-target.json}. No runtime/Feel promotion.

### 2026-10-04 07:35 — receiver caller coverage gate repair

The first1aceaa3a1 six-check run completed4PASS/2FAIL. Both entity tests
returned1 without a register/state mismatch report. Its original aggregate
coverage gate still required a controlled special-tail counter although
that tail is now executed by the actual receiver body. Coverage now accepts
an actual or required special-tail call, then separately requires actual
receiver-call coverage. Every other coverage condition is unchanged, now
reported by name on failure. Full numerical comparisons and inputs unchanged.
Native and portable syntax passes; corrected shared run next. Initial suite
and LastTest evidence retained, not a caller proof. The attempted GDB source
breakpoint found no oracle source/debug symbols; its diagnostic completed
with the same rc1 before the explicit termination attempt (PID already absent).
No current test was interrupted. No production code was changed.

### 2026-10-04 07:38 — actual source metadata lookup caller

The deferred18-ins source queue's controlleda80f50 answer was removed.
It now calls boot's canonical21-ins wrapper,95-insa96e60 lookup and native
optional-lock guards through the fullCPU API. Native functions are unpatched.
Complete original sources were read; no implementation copies or relifts.
The fixture uses actual embedded metadata3fa3180 (not a pointer slot), up to
three78-byte chunks, sorted unsigned indexes and per-low-byte bucket spans,
last-enabled-chunk precedence, missing/zero hashes, signed counts and packed
24-bit offset outputs. Surrounding chunk/index/bucket/manager storage retained.
All current cases use native debug-info+40=0, which returns through the actual
optional-lock guards. Initialized locks and their host service are still
required; no lock behavior was replaced or claimed. Native/portable syntax
passes; shared proof pending. No runtime data initialized by this oracle.
Source inspection script initially omitted Capstone detail and unpacked three
instead of four function_insns results; both stopped before writing source.
Corrected scratch assembler audits only. Evidence contact-source-metadata/.

World owner published074fa5c51 all43 checked slice callbacks through its
existing fullCPU/TEB world router,6checksPASS, without duplicate body ports.

### 2026-10-04 07:42 — actual receiver tail caller proof

Published9e598a24e82ef8a6cd6c37622e62342773c8e7ab corrected caller
suite passes6/6 in303.96 seconds. Native and portable each match1.34M
entries,19,440,619 services and36.72M wholeCPU-stack-state-order checks.
The835 caller executes8834 actual166-ins receiver-history tails. Including
those calls, controlled spatial/reference service counts are48,844/66,244.
Actual embedded49aef30 history, slot generations, native tail entry stack,
all registers and timestamp/count writes compare exactly. No numerical
mismatch occurred in the original suite: its stale controlled-tail gate
was repaired to require actual or external tails, with actual receiver
coverage still mandatory. First4PASS/2FAIL, unusable GDB source breakpoint
and corrected run remain recorded separately.43 checked slices unchanged;
other835 subtrees/source/event/metadata/heap/virtual services remain required.
Evidence contact-response-receiver-{shared,checked}/{physics.log,build.json}.
No full response replay/runtime/Feel promotion.

### 2026-10-04 07:46 — metadata native-entry staging repair

Firstddb09b403 metadata suite completed4PASS/2SEGFAULT, before an actual
metadata verdict. Unpatchinga80f50 globally also exposed earlier controlled
configuration callers, whose legal external-provider fixture is not an actual
metadata-manager fixture. The native21-ins entry is now restored only when
the direct deferred18 test starts, after the earlier controlled stages. The
ported fullCPU API and actual deferred fixture are unchanged. Both syntax
checks pass. A single pinned originalGDB fault audit is running; no native
body, guard, count, threshold or numerical tolerance was altered. Initial
failedsuite retained separately; corrected shared check follows publication.

PinnedGDB confirms the initial fault at nativea96ee0, reading chunk+1c from
R10=de91f50. RCXoffset960 and RSI3f3de80/count21 identify the earlier
GameObjects caller, not the new deferred3fa3180 fixture. This stale original
metadata pointer was never a legal input for actual lookup in that controlled
stage. Evidence contact-source-metadata/fault.log. Restoration is scoped to
its actual deferred test; production native body and tolerance unchanged.


### 2026-10-04 07:56 — metadata manager address correction

Corrected staging suite b0220855ad0457010c3ddaaecef2d10635e33339 completed
4PASS/2SEGFAULT299.32s; all logs remain in contact-source-metadata-checked.
Static original20e84af LEA is RIP20e84b6+1eb7f4a =3fa0400, also exactly
preserved by the existing lifted caller. The new lookup fixture had instead
initialized3fa3180. It now builds its78-byte embedded manager at3fa0400,
saves/restores that full span, and restores the unrelated3fa3180 save span
to its prior8 bytes. No production body, native branch, count, or tolerance
changed. This corrects the address stated in the07:38 note above; neither
failed suite establishes metadata proof. Native and portable syntax pass.
A single originalGDB diagnostic stays pinned to the failedb022 build.


Pinned stagedGDB confirms the second native fault reads actual3fa0400:
RSI143fa0400, R10de91040 stale dump chunks, index22/count23 at nativea96ee0.
This is the untouched manager the wrong-address fixture left behind, not an
index/bucket defect in the initialized input. stage-fault.log is retained.
Corrected6-test address watcher is pinned to publishedd893708a9fdc71a0def58275e236e4f2e06611a3.

### 2026-10-04 08:00 — actual special-motion tail caller

The835-ins caller fixture correlated owner2f8 bit2 with1109390 returning
null, which prevented all special-motion tails. Original22f0/23ac gates
read that bit after type5; they do not read body+3c or owner+280 there.
The flag now varies independently of the required source getter, preserving
both absent/present branches. Both source objects carry valid packed tables,
raw clock histories and both motion-speed modes; the native192xD0 queue's
whole storage, fullness/skip IDs and thresholds are retained inputs.
Native1dc2ff0 is restored only before the835 test. Ported calls reuse the
existing182-ins slice and canonical boot packed lookup, with originalCRT
sqrtf at the three actual leaf return sites. Parent import sites remain on
their prior required provider. Leaf reference/event calls are distinguished
by original return RVA, not a changed parent root or register patch.
A mandatory counter rejects zero actual182 tail coverage. Existing direct
motion inputs share the fixture helper without changing their random draw
order. Native and portable syntax pass; published numerical check follows.
Production slice/boot bodies, runtime services and all API ownership remain
unchanged. Actual source/registry/event and boot-created persistent state
remain required; no Game/Feel/player-ragdoll policy claim.


### 2026-10-04 08:03 — actual deferred metadata caller proof

Corrected publishedd893708a9fdc71a0def58275e236e4f2e06611a3 suite passes6/6
in321.01s. Each native/portable build matches1.34M entries,19,400,619 service
calls and36.72M wholeCPU-stack-state-order comparisons. The actual21→95
lookup executes40,000 times:18,566 hits/21,434 missing, with original wrapper,
chunk search and optional-lock no-op guards untouched. Actual embedded manager
is3fa0400, as corrected above. Bucket spans/unsigned sort/reverse chunk priority/
zero keys/packed offsets and full surrounding storage remain compared.
Queue branch changes now give17,632 actual retains,18,044 advances+21,956
unchanged and13,431 positive+26,569 rejected rawEAX results. Sourcecreation/
property services stay controlled (54,856 calls each); initialized critical
sections still require their actual host. Both failed4PASS/2SEGV suites and
GDB traces are preserved under source-metadata-shared/-checked and source-
metadata/fault*.log; only fixture staging/address changed. No runtime/Feel
promotion, and43 slice APIs remain unchanged. Evidence source-metadata-address/
physics.log,build.json,expected.json,boot-query.json,cmake-target.json.


### 2026-10-04 08:07 — actual835→182 bounded caller proof

Published3d5af4f6c2becb4e9b385bd7c633311a52a073d1 passes6/6 in302.79s.
Each native/portable build matches1.34M entries/19,374,315 services/36.72M
wholeCPU-stack-state-order comparisons. Parent835 executes1,718 actual182-ins
motion tails and8,834 actual166-ins receiver tails; 16,484 canonical packed
queries and11,448 actualCRT sqrt calls total. Parent added875 queries, all
missing: its source-type/flag selection correlated with short/empty tables.
Direct-root positive queue/reference/event coverage remains exact, but this
first parent proof does not establish a successful parent event. Source table
counts now vary independently by legal source index/scenario; separate parent
hits/misses/queue-advance counters are mandatory in the next numerical suite.
No original registers/branches or runtime sources are patched or faked.
Evidence contact-response-motion-shared/{physics.log,build.json,expected.json}.

### 2026-10-04 08:07 — actual835 material-limit predicates

Original1dc3bc0/1dc3c10 complete26-ins sources reread. Within the835 oracle,
required predicate answers are replaced by existing Slice bodies; original
entries are restored at that stage. Actual record80/88 material pointers,
nullable materials and raw60/6c thresholds retain all surrounding state.
Native AL/upperRAX/wholeCPU and caller follow-up branches remain compared.
Earlier separate packet-fixture provider stays explicit until its caller
closure has legal inputs; the new835 path always selects actual predicates.
Each predicate's actual calls/positive/negative counts are printed, with
positive invocation coverage mandatory. Together with the independent parent
source table counts above, both syntax checks pass. Published numerical proof
pending; no production bodies/API or world producer changes.


### 2026-10-04 08:15 — positive parent motion and material-limit proof

Published25ba90eb65dbb6824234db7a8bee5a101c75595d passes6/6 in303.24s.
Each native/portable build matches1.34M entries/19,365,477 services/36.72M
wholeCPU-stack-state-order comparisons. Parent835 retains1,718 actual182
motion tails, now217 hits/658 missing and178 native queue advances.
Canonical26-ins60 predicate runs11,690 times (8,975 positive/2,715 negative);
6c runs292 times (232 positive/60 negative). Original bodies are unpatched
at their parent stage. Direct-root motion branch counts remain1,472 queued/
18,528 unchanged. Including actual parent calls, packed lookup16,484 with
2,937 hits/13,547 missing; reference3,776/event4,886,actualCRT11,448.
Positive parent source/queue evidence replaces the prior all-missing-only
caller coverage; references/event/source factories still required providers.
Evidence contact-response-limits-shared/{physics.log,build.json,expected.json}.
No production body changes, full captured response replay or live/Feel claim.

### 2026-10-04 08:15 — actual persistent record updater caller

Original426-ins1dc33a0 and its full both-owner contract reread. The835
ported oracle now reuses that canonical Slice body, and restores its untouched
original entry only at the corresponding parent stage. Required material/
virtual/resource services reuse the direct updater provider by exact return
RVA range; nested canonical owner/child/class bodies remain unchanged.
Actual owner body vtables/model metadata/controller records and retained
material-property fields form legal inputs; no null-owner native guard or
register patch. Deterministic model fixture setup is shared with the earlier
direct oracle without changing its inputs or RNG order. Whole426 writes and
parent follow-up state remain compared; mandatory actual-call and changed
classification-flag counters reject an unexecuted body. Both syntax checks
pass, published6-test check pending. Earlier packet fixtures continue their
explicit required update provider; production/World/Game files unchanged.


### 2026-10-04 08:26 — temporary-record material contract correction

First parent-updater suite144866cd2fd49664e90dfeba9747c18caf84d5ae passes
four update/frame checks but both entity builds SIGSEGV (119.03s total).
Pinned native GDB faults at1dc3ab2: record is the parent's temporary stack
record, and its opposite material+88 contains random11b2e9604704a54a.
The explicit controlled a4b5b0 provider previously cleared only owner refs,
leaving retained material slots uninitialized. Canonical boot a4b609/a4b673
explicitly clear both slots. Corrected only those required-provider outputs;
body/branches/null tests and direct-root inputs are unchanged. This remains
a controlled initializer boundary, not proof of actual a4b5b0 composition.
Failed suite/contact-response-record-shared and fault.gdb/fault.log retained.
Changed-source published check follows, no 426 parent proof yet.


### 2026-10-04 08:31 — actual material-response caller composition

Reread the complete373-ins1dbdec0 original and both parent callsites.
Parent835 now invokes the already-ported Slice body with its actual record,
side and three output pointers. Original native entry is restored only at
that parent stage. Curve/metadata/resource providers follow the direct373
contract, selected by original return RVAs; the a12ae0 ped tail preserves
the parent's existing return slot1dc2bfd/1dc2c90. Both owner references and
material fields remain caller-owned, with no added native null guard.
Legal per-owner1090/188/c0 flags, native D24 age and49aedf1 mode input vary
to exercise actual parent eligibility and output paths. Direct373 inputs
and random draws are unchanged. Mandatory counts require actual parent
calls, positive/zero outputs and curve/ped-tail branches. FullCPU, output
slots, surrounding records, stack and service order stay compared.
Native and portable syntax pass. Shared six-test proof pending; production
bodies, public APIs and World/Game files are unchanged. Curve/material/ped
providers and boot-created persistent objects remain required, no live/Feel.


### 2026-10-04 08:33 — persistent record-updater caller proof

Corrected published eb9c0aa91f095fe311f0d47bc27e2b086b973c7e passes6/6
in307.14s. Each native/portable build matches1.34M entries,19,473,486
services and36.72M wholeCPU-stack-state-order comparisons. Parent835
executes17,302 actual426-ins updater calls with3,763 classification-flag
changes. Receiver8,834 tails and motion1,718 tails/217 hits/658 missing/178
queue advances remain exact. Actual material60 predicate11,690 now gives
10,510 positive/1,180 negative;6c292 gives224/68 after the real updater
refreshes material refs. Direct373 response and existing math/maintenance
regressions remain exact. Required initializer/resource/body/metadata and
reference/event services are still controlled; actual boot-created state is
not established by this fixture. First failed144 suite and native GDB are
retained, fixed required material outputs only. Public43 slices and original
production bodies remain unchanged. Evidence contact-response-record-fixed/
{physics.log,build.json,expected.json,boot-query.json,cmake-target.json}.
Next actual373 parent composition is queued/checking separately, not proved.


### 2026-10-04 08:39 — material-response coverage diagnosis

First e1114390fbe7849ac4b99076928c8b0588e74e8f native entity run
finishes without numerical differences, then fails the new required parent
material-response coverage guard. Its full log is retained; no success
claimed. Read-only attach to the owned portable process was rejected by
ptrace policy, so no attach retry. Complete original caller audit shows
1dc2b9f/1dc2c32 use49aedf1, not49aedf0. Corrected that legal fixture input
to vary the actual mode gate independently; D24 age remains actual input.
Coverage failure now prints every required count without weakening guards.
Changed-source check follows; native bodies/thresholds remain untouched.


The bounded pinned native hardware-watch diagnostic now completes: parent
actual373 calls882, positive63/zero819, ped tails132, curves0. It stops as
currentRoot becomes1dbecb0; full GDB transcript retained coverage.log.
Both adjacent type3/4/5 owners had complementary188 bit0 fixture inputs,
so native1dbdfb0/1dbdfc5 always rejected the full curve branch; the ped tail
occurs earlier and remains positive. Changed only legal owner flags so both
can clear bit0, retaining set-bit cases. Strict coverage guards unchanged.
Mode49aedf1 address correction remains; no numerical body/input-register
patch or further unchanged diagnostic retry. Changed-source suite next.


### 2026-10-04 08:53 — actual material-response parent proof

Published fbef5ef671b63443aed686cc5fb586eec272d56d passes all six checks
in299.68s. Each native/portable build matches1.34M entries,19,475,446
services and36.72M wholeCPU-stack-state-order comparisons. Parent835
executes1,346 actual373-ins calls:507 positive/839 zero output classes,
1,536 required curve calls and264 ped tails. Native original373 and its
parent return slots remain unpatched. The first failed322.26s suite and
bounded hardware-watch transcript remain; only legal owner exclusion flags
and the correct mode input changed. Every numerical/coverage guard remains.
Both retained426/182/166/predicate and direct373/maintenance regressions pass.
Evidence contact-response-material-fixed/{physics.log,build.json,expected.json}.
Curve/metadata/ped services remain controlled; actual boot state/Game/Feel open.

### 2026-10-04 08:53 — actual embedded contact-source query composition

World owner a03f94537 query proof (47 shared checks plus45 held/225 engine
comparisons) received; complete1109390 source reread. Parent835 fixture now
reuses WorldEntityHelper fullCPU API and stages the unpatched native getter
only at that parent phase. It initializes the actual returned owner+450
motion source, preserving direct source cases/RNG. Native574 status gate,
nullable560/busyB0 and model68/data160/count8/dword list guards get legal
inputs including absent levels, zero counts and active first/later entries.
The remaining model-vf78 service is explicit and selected by11093c4/11093d2
return slots; it does not share the parent's separate virtual-body response.
Native/portable tests must show positive and missing query results, successful
parent motion IDs/queue advances and all earlier caller proofs. The owned
portable entity target compiles the existing world_entity.cpp with portable
SIMD; no world body, boot, publicAPI or sharedSIMD change. All three syntax
checks pass. A fingerprint-pinned shared check follows, no queryparent proof.


### 2026-10-04 09:03 — actual embedded-source parent proof

Published 51fc876cc94badcdb7fd09f2999072d2413c1df6 passes all six checks
in 301.30s. Each native/portable build matches 1.34M entries, 19,501,097
services and 36.72M whole CPU/stack/state/order comparisons. Parent835
executes 2,528 actual1109390 queries: 1,620 embedded-source hits and 908
missing results. Actual182 motion remains positive: 810 calls, 106 valid
IDs/313 missing and 91 queue advances. Both material limits, actual426
updater (18,126 calls/3,931 changed flags), actual373 (1,788 calls/2,216
curves/264 ped tails) and all earlier direct/caller proofs still pass.
Portable world helper is compiled with portable SIMD; no synthetic getter
answer remains. Model-vf78 is still a controlled required provider, and
actual boot-created state is still open. Evidence contact-response-source-
shared/{physics.log,build.json,expected.json}; no live/Feel claim.

### 2026-10-04 09:03 — actual710 reaction inside contact response

Complete710 native source read. Parent835 now routes1dbfa30 through the
existing public slice body and restores its original entry only for that
parent stage. Required FX/audio/allocator services are selected by actual
return RVAs inside710; existing source-selection, severity, predicate and
clock bodies remain reused. Legal inputs cover mover components, embedded
owner DD8 flags, material thresholds/counts, independent mode flags and
32-slot native D120 histories. Native710 retains owner references; the
previous controlled callback cleared them. Both test frames now preserve
that actual lifetime and compare the full state and emitted payload order.
Mandatory coverage includes positive/negative returns, payload events,
list allocations and retained owner pairs, plus every prior guard. Direct
reaction fixture/RNG remain unchanged. Source creation/curve/backend
providers are explicit; no new runtime factory/FX/PCM or Game claim.
Shared numerical parent check follows; no710-parent verdict yet.


### 2026-10-04 09:15 — actual reaction parent proof

Published1d609179497c4bf65b5f42ceb438c58ab17a637a passes all six checks
in315.89s. Each native/portable matches1.34M entries,19,527,130 services
and36.72M whole CPU/stack/state/order comparisons. Parent835 makes8,439
actual710 reaction calls:98 positive/8,341 negative returns,98 native
payload events and87 list allocations. Every8,439 input owner pair stays
retained exactly as the original reaction body specifies. Required source
creation, curve, FX/audio and heap answers remain controlled; no engine
producer or PCM claim. Direct710 fixtures/RNG and all earlier835 subtrees
remain checked. Evidence contact-response-reaction-parent-shared/{physics.log,
build.json,expected.json}; no boot-created world/Game/Feel claim.

### 2026-10-04 09:15 — canonical contact-manager initialization API

Complete1db8850 native constructor and all called20e7a10/a4b5b0/a9cbf0/
a9cc10/a84e90/33e90 sources read. The existing boot translation owns
the sole constructor body. initializeContactManager accepts the actual full
CPU/TEB and reuses boot::runCallback; caller owns16-byte-aligned storage
through10a10 and its lifetime. Native TLS638 guard and7c0 cold/warm branch
remain intact. No pool metadata, material resource, clock or body is fabricated
in the runtime wrapper. tse_simulator and the standalone portable update
fixture now declare their existing boot dependency. No boot/TEB/lifter edit.

The existing physics oracle gains --contact-construction:400 retained
cold→warm→cold lifetimes,random fullCPU/stack/padding,actual initialized
TLS and warm header inputs. Original constructor/helpers execute untouched;
all registers,whole heap/globals/TLS/stack and cold/warm branches are compared.
Both physics wrappers call the same canonical boot-library SIMD body; this
is explicitly not a separate portable-constructor proof. Five syntax checks
pass; two new construction CTests plus six retained physics regressions are
queued next. No numerical construction verdict yet. Configuration/resource
services and protectedCPhysics10478d0 startup remain prerequisites.


### 2026-10-04 09:32 — canonical construction proof

Published677019b51693e9018d6dcc83ac8bce93da42807b passes both
construction CTests in0.72s and all six physics regressions in306.64s.
Each wrapper matches1,200 actual boot constructor roots,800 cold clears
and400 warm preservations across46,800 whole CPU/stack/TLS/state checks.
The boot library owns the single constructor SIMD body; no separate
portable constructor-body proof is claimed. Existing native/portable
entity checks retain1.34M entries/19,527,130 services/36.72M checks0.
All original constructor/helpers remain unpatched. initializeContactManager
is published; actual initialized TLS/profile/resource producers remain
required. Evidence contact-construction-shared/{construction.log,physics.log,
build.json,expected.json}. Initial watcher never pinned: ambient added
only the12f8e0 debug-startup fallback. Old dependency manifests retained,
diff reviewed, own unpinned watcher stopped and clean tree rebased once
before pinning the exact published dependency. No numerical retry.

### 2026-10-04 09:32 — constructed configuration and native pool state

Extended the same existing construction test to include the actual CRT
owner499e3e0 as well as caller-owned storage. Whole10a10 owner bytes are
compared separately from global/heap/TLS/stack state. Following the actual
cold constructor,335-ins configure runs on that retained allocation. Its
300 record initializers reuse the actual boot a4b5b0 body; native initializer
and NULL-reference guards stay unpatched. Authored material/event registry
and backend services remain controlled by actual configuration return RVAs.
Native helpers are restored before the next constructor lifetime.

The native allocation body then consumes the constructor/configuration's
actual free list without fabricated bitmaps/indices:two successive contacts
per lifetime,plus all300 slots and exhaustion on13 lifetimes. Actual RAX
owner pointers and successive native free-head changes must match, along
with full state/registers/service order. Both wrappers use the same boot
constructor body; configuration/allocation are separately native/portable
physics translations. Five syntax checks pass. Shared numerical chain
checks are next; no constructed configuration/pool verdict yet. Runtime
asset/registry/TLS producers and boot return remain open.


### 2026-10-04 09:38 — constructed-chain service-stack fixture repair

First published45eca1d6eb9f601cc9e85311d2c72db084f2aaba constructed-
chain suite fails both construction CTests withSIGSEGV in1.00s; the six
regressions were not started. The earlier677 constructor/API proof remains
valid; no constructed configure/pool proof is claimed. One bounded pinned
native GDB run locates the fault at host entityNativeCall+255: its RSP is
zero before CALL entityServiceBody. The new construction option had no
service calls before configuration, so it omitted entityServiceRsp setup.
The existing main physics oracle already provides an aligned dedicated
hostStack. Added that same hostStack/entry slot only to the new option.
Original/lifted bodies, input data, control branches, thresholds and coverage
guards remain unchanged. Five syntax checks pass. Failed shared logs and
contact-manager-construction/pool-fault.{gdb,sh,log} retained; changed-source
check follows, no unchanged retry.


### 2026-10-04 09:47 — constructed manager configuration and pool proof

Published3f0df34623ad247c8c7e1cbfa2ab08a1bed05185 passes two
construction checks in1.35s and all six retained physics checks in312.20s.
Each construction variant runs1,200 canonical boot roots (800 cold clears,
400 warm preserves),400 configurations,4,674 actual free-list allocations
and13 exhausted pools, comparing245,993 wholeCPU/stack/TLS/state values
with zero differences. Half use the native CRT global499e3e0 and half caller
storage; each10a10-byte manager remains retained through configuration and
allocation. Constructor helpers and the configuration record initializer
are actual, including NULL-reference guards. Other resource/metadata/backend
services remain explicit controlled inputs. Both constructor wrappers reuse
boot's canonical SIMD body; no separate portable constructor claim.

Each retained native/portable physics run matches1.34M entries,19,527,130
services and36.72M wholeCPU/stack/state comparisons. All prior positive
reaction, source, material, receiver and motion coverage guards pass.
The earlier45eca fixture fault is retained and repaired solely by providing
the new option's missing host callback stack. No body, threshold, branch or
coverage check changed. Evidence contact-constructed-pool-fixed/{construction.log,
physics.log,build.json,expected.json}. Actual initialized TLS, resource
producers, boot return and Game integration remain open; no live/Feel claim.


### 2026-10-04 09:59 — native contact teardown and base-object closure

Read the complete123-instruction1db9290 manager destructor and2-instruction
CRT1db94b0 wrapper. Public destroyContactManager/destroyGlobalContactManager
retain caller storage/CPU/TEB and require registry/source/base services.
Seven reference tables are cleared in native reverse order; optional+20
source is released before the base destructor. No replacement allocation
or inferred Peter/Miles ragdoll policy.

World transferred the narrow20e7a30 canonical export/WorldEntityHelper
hunk and recipes on09:50; vehicle confirmed no DD overlap09:55. Complete
78-instruction reachable source includes the existing protected1f90 tail.
The three old traffic copies have20 explicit unvisited capacity/handle
stops; they remain untouched until native proof, then will route to this
sole canonical complete body. The nine prior world helper bodies remain
byte-identical. World retains world_boot/schedule edits. Required a84250/
a9c120 registry/audio boundaries remain explicit native services.

Ambient handed off an opt-in --guard-stack lifter hunk09:55. Recognized
push/lea/xchg/return guards now preserve both ordered writes, the original
register, flags and entry stack. The default output remains unchanged;
three actual physics units regenerated byte-identically without the option.
Unsupported register/width forms stop explicitly. Boot does not opt in.

The existing construction oracle now follows actual constructed/configured/
allocated managers through teardown. It compares complete CPU, whole caller
storage, stack, TLS, globals and service order, populating824 reference
slots with nullable/aliased legal owners and requiring every removal. Native
manager/base/protected bodies stay unpatched; only required registry/source
terminal services are controlled. Deferred queue counts0/1/127/128 and
source counts0/1/255/256 cover append, exhausted scan and matching source
cleanup; both native handles and final protected stack word are mandatory
checks. Five syntax checks PASS. Shared numeric proof follows; no teardown
verdict or boot/live/Game/Feel claim yet.


### 2026-10-04 10:05 — teardown observer catches native vtable address loss

Published6751343484d4a8294ef3fe687637219333dfa3cf teardown checks
fail2/2 in1.74s. Each completes400 native lifetimes,263,680 reference
releases,266 optional sources,266 registry and300 handle removals,200
deferred appends and66 capacity scans clearing2,805 source aliases. Final
wholeCPU, storage, stack, TLS and globals match, including the actual
protected stack word. All400 failures are required service-input/order
comparisons, so no teardown numerical proof is claimed and the six
regressions were not started. Generated123 body emitted both native vtable
LEAs as addresses of local constant arrays. Native helper inputs therefore
carry a different RAX, although the final base vtable overwrites that value.

Corrected only the destructor recipe's --rdata-global flag; both vtables
now use mapped G(27153e0)/G(2618280). The emitted array copies are removed.
This is an observable production pointer fix, not an oracle mask or fixture
answer. Five syntax checks pass; changed-source shared check follows. A
single bounded pinned GDB attempt could not set its source breakpoint
(shared executable has no usable source listing); no event/register trace
from it is claimed. Failed suite and teardown-events.{gdb,sh,log} retained.


### 2026-10-04 10:13 — actual teardown/guard proof and traffic consolidation

Published2a573069f781a376edbdd47885d3e3168e818c0d passes all eight
checks: construction/teardown2/2 in1.70s, six physics regressions in301.81s.
Each constructor/lifecycle wrapper compares602,707 wholeCPU/stack/TLS/
storage/global/service-order values with zero differences. The400 retained
manager lifetimes release263,680 nullable/aliased references,266 optional
sources,266 registry handles and300 second handles;200 deferred appends
and66 capacity scans clear2,805 source aliases. The actual protected
1f90 chain preserves all registers and its final below-stack write. Six
regressions retain1.34M entries/19,527,130 services/36.72M state checks0
per native/portable path. Native manager/base/guard bodies are unpatched;
terminal registry/source/allocator/resource answers remain controlled.
Both construction wrappers still share boot's constructor SIMD body.
Evidence contact-teardown-address-fixed/{construction.log,physics.log,
build.json,expected.json}; failed675 observer logs retained.

After the native proof, regenerated only f7a350/d6a9d0/f03890 with
--extern20e7a30 using their normal recipe, retiring the three guarded
base copies and the now-dead d6a9d0-local a84250. Counts1228→1227,
1951→1949 and2115→2114. The current already-published lifter e2da58a93
also emits actual LOCK operations at166 old sites in125 copied functions;
a full native-instruction block audit proves every other instruction and
guard unchanged. No DD/task-tree edits. Preparation first hit transient
/dev/fd coverage from recipe headers; rebuilding those exact instruction
sets retained all trace inputs. Actual generated body audit is retained
in contact-manager-construction/traffic-base-relift-audit.json.

The five preliminary syntax commands earlier resolved compile_commands'
stable headcheck source path rather than this worktree. Fixed the local
syntax runner to remap its actual source/include root and save each exact
command, then reran all five against this worktree with zero errors, plus
the complete traffic translation syntax check. Published Linux/Windows
builds and numeric evidence above had always compiled the queued sources;
no numeric result changes. Shared traffic/held replay follows. Actual boot,
installed-data registry producers and Game integration remain open; player
Peter/Miles ragdoll policy remains undecided.


### 2026-10-04 10:28 — held traffic regression and actual registry closure

Published7a94d4d5938975a5d5254e549d729a92870a0bda passes all22 targeted
world/vehicle-entry/lifecycle CTests in14.61s. All45 immutable held snapshots
were processed;43 engine cases pass, but traffic22 ped_population aborts
in both native-vs-port held and engine-memory replay at required a84250.
No full45 passing verdict is claimed. Existing two traffic copies have
unreached source-chain/head branches; boot has no body. The canonical base
now calls the explicit service boundary, exposing the missing fixture route.
Evidence traffic-base-shared/{suite.log,jobs.json,verdict.json} and frozen
before/after45 source hashes; no capture rerun.

World transferred narrow WorldEntityHelper/recipe and TrafficFixture
include/two-case hunks at10:21/10:23. Added one complete canonical a84250
source/slot removal and a9c120 atomic handle release; all ten prior helper
bodies remain byte-identical. Base required-service boundary stays intact.
Recording fixtures route those services to actual fullCPU implementations,
without substitute answers. Locks remain explicit services. Old helper
copies retire after native state proof; other AA fixture cases untouched.

New --contact-registry runs original unpatched helpers and base on the
same retained legal registry, pooled source nodes, nullable/aliased source
references, neighbour links, free-list headers, live handle counters and
queue counts. Only identical serialized lock leaves are controlled.
Whole CPU/stack/TLS/storage/padding/globals/order are compared, including
positive source chains, null owners, both neighbours, list heads, zero/full
free counts, signed handle bounds and native protected base stack writes.
Five actual-source syntax checks plus traffic syntax pass; shared numerical
proof follows. Actual registry producers/startup/Game remain required.


### 2026-10-04 10:33 — registry fixture source-stride correction

First published4174ba43fa89c70dda25f8f4aec2a736f6c630b3 registry2/2
SIGSEGV in1.17s, before comparison; old22/held suite was not started.
One pinned native GDB run proves a8433d attempts record+1aa through
RCX17600: fixture set record stride4f1c8fc but omitted the separate
source-node stride4f1c8f8 consumed by a842f2. Dump value190 instead of
fixture200 selected a random node header. Corrected only that native
input/global save span. Source audit also bounds native occupied count
to800 and retains zero-count's a843b3 jump over head/neighbour removal;
extra fixture assertions now require nonzero count for those writes.
Whole-state/CPU/stack/order comparison and all branch guards unchanged.
Production helper bodies unchanged; failed registry.log and sole
registry-fault.{gdb,sh,log} retained. Changed-source proof follows.


### 2026-10-04 10:38 — actual registry proof and old-copy retirement

Published8a5c6b765cefac55f5722a8092785d9595f86951 passes registry2/2
in14.86s. Each native/portable path:15,000 original roots,7,878 slot
removals,31,483 source links,455 null owners,7,083 atomic handle releases,
5,909 free returns,5,064 heads,4,773 next and4,727 prior rewrites;2,500
queue appends and833 capacity scans.630,812 wholeCPU/stack/TLS/state/order
checks have zero differences. Serialized lock leaves are controlled; actual
a84250/a9c120/base bodies stay unpatched. All22 previous CTests pass14.39s
(correction to short board post's13.81s). Full immutable traffic22/23/24
held45/0 and engine225/0 complete, all45 source SHA256 values unchanged.
Previous traffic22 missing-service aborts are resolved by actual helper
routing. Evidence registry-closure-address-fixed/{registry.log,suite.log,
jobs.json,verdict.json,sources-before.json,sources-after.json}.

After proof, normal f7a350/f03890 recipes now extern a84250/a9c120 to
the sole World exports. Removed both local copies per tree:1227→1225 and
2114→2112. Every surviving body/instruction/guard is identical except
those two call names. Existing canonical LOCK operations retained. Traffic
syntax passes. No DD/task tree or other World helpers changed. Shared
post-consolidation24/45 checks follow; native registry producers and actual
Game/boot integration remain required.


### 2026-10-04 10:49 — canonical closure and registry activation

Post-retirement published7955fb5adef2514481fb720754d245ba2c03556c
passes24 checks:registry2/2 and old22 in14.33s; full45 held/225 engine0,
all45 immutable source hashes unchanged. Four old helper copies are gone;
every surviving native instruction/guard remains identical. Evidence
registry-canonical-shared. World owns boot callback routing.

Native a87520 is the missing retained registry activation stage: initial
head/count at a87597, free-ID vector writes at a875f9, source free chain
ending a8779d, cleared reference slots at a877b5, manager publication
3fa3278 at a877c1. It was absent from every engine tree. Constructor
a834c0 and registration a84190 already exist in canonical boot; no
duplicate body or direct-entry bootstrap bypass. World10:41 transferred
only a87520/body/recipe/public WorldEntityHelper route. The complete134
instruction source and both update callees have been read. Required
a87810 metadata and a839b0/a83ae0 updates stay explicit services; this
port does not claim their production providers or successful startup.

Added exactly the complete activation body and its actual2479f30 UCRT
thunk; all12 previous World helper bodies are byte-identical. Native
memset retains full registers/stack effects through the existing portable
CRT helper, not std::memset. Public API requires constructed d080 storage
and actual20B stack descriptor at RSP+28. New --contact-activation compares
10k original roots per native/portable path, with cold/warm/rejection,
callback-written initialized byte, actual clock reread after first update,
20B descriptor/order, raw status and every free ID/reference slot, whole
CPU/stack/TLS/storage/padding/globals. Only required metadata/update
terminal services controlled; original activation/UCRT unpatched. Five
actual-source syntax checks pass; shared26checks+45held+6physics follows.
Peter/Miles ragdoll policy still open; no Game/live/Feel claim.


### 2026-10-04 10:58 — activation proof and produced object lifetimes

Published6230aab84b1afe346a96cdcf79a3fbe871196cf1 passes32 checks:activation2/2 in3.68s, registry2/2 and
old22 retained, six physics regressions in306.99s. Activation paths each
10,000 original roots/4,922 cold/3,078 warm/2,000 rejected/616 callback-
initialized/8,000 clock rereads/23,111,342 wholeCPU-stack-TLS-state-order
checks0. Full45 held/225 engine0, exact45 capture hashes. Actual134ins
and UCRT unpatched; required metadata/update answers remain controlled.
Correction: previous narrative source count153 was a transcription error.
Evidence registry-activation-shared/{activation.log,registry.log,suite.log,
physics.log,jobs.json,verdict.json,build.json}. Native state creation and
publication proven with services, not successful startup/Game hosting.

Extended the same activation fixture: cold a87520-produced IDs now feed
existing canonical boot base constructor20e7a10 and registration20e7b00/
a84190, then the sole actual20e7a30/a84250 teardown. No helper body copied;
no used bitmap/index seeded. Native original constructor/register/destructor
remain unpatched. NULL lock field is an explicit serialized fixture input:
both original and actual boot1388f0/138920 retain their native NULL guard,
without mocked return. External deferred queue headers remain controlled.
Every manager/object/padding/global/guest-stack/TLS byte and fullCPU output
is compared after each call; normal8-object plus full2048-slot lifetimes
exercise native capacity rejection and real reverse-order removal. Both
wrappers share canonical boot constructor/register SIMD, explicitly. Five
actual-source syntax checks pass; composed numerical proof pending.
Actual metadata/update/initialized-lock producers, boot return and Game
integration remain required; player ragdoll policy remains undecided.


### 2026-10-04 11:10 — produced registry requires its constructor

Shared303ff466d905fd832f9e642797f2121ef6818b3e composed activation
checks fail2/2 in12.75s: each29,264,198 checks/4,922 differences, all
from the extra final empty-head assertion. Every original/translated
CPU, storage, object, stack, TLS and event comparison matches. Each path
constructs51,622 objects, registers/removes51,616, fills2048 slots six
times and rejects six overflow objects. Failed activation.log retained in
registry-produced-lifetime-shared; downstream24 checks did not run.

Cause is an invalid fixture prerequisite: a87520 initializes IDs/head,
but intentionally does not initialize entity-row links. First registration
a841f7 skips next/prior writes when the list is empty; it relies on
existing a834c0 constructor writes a834f7/a8350c/... offfffffff. The
fixture supplied random rows without constructing the manager. No port
body changed and no native list convention was relaxed.

The corrected composition retains the original random activation generator,
then prepares a manager using canonical boot a834c0 (including its actual
hosted critical-section initialization) before a second original-vs-port
activation and the object lifetime calls. Manager construction is fixture
preparation using the shared boot body, not an independent native ctor
proof. Actual source IDs and slot links come from those existing producers;
no used bitmap or handle seeded. Object padding uses a separate PRNG so
it cannot alter the original activation generator. Lifetime still explicitly
selects the native nullable-lock branch and external empty queue inputs.
Boot constructor/register SIMD is shared between wrappers. Actual-source
oracle syntax passes; one new shared26-check publication follows. Prior
6230 full32/45held/225engine proof is unchanged and retained separately.
Metadata/update/initialized lock providers and boot return/Game remain open.


### 2026-10-04 11:14 — actual produced registry lifetime proof

Published01f849e4fc4d6bba076a11ab6ecf2c82fd3493de passes26 checks:
activation2/2 in13.42s, registry2/2 in14.98s, old22 in14.72s.
Native/portable each10,000 original activation roots retain cold/warm/
rejection counts, plus4,922 boot-prepared managers and second activations,
51,622 native base constructors,51,616 actual registrations and removals,
six full2048-slot lifetimes and six capacity rejections.39,536,412 whole
CPU/stack/TLS/manager/object/padding/globals/order checks have no differences.
Existing boot manager preparation and constructor/register SIMD is shared
between wrappers; lifetime uses original nullable-lock guards and controlled
external queue headers. Original activation/registration/destruction bodies
unpatched; source links and used IDs are generated by existing native-stage
producers. Actual metadata/update/initialized locks, boot return/Game open.
Prior6230 full32/45held/225engine proof retained; no unchanged production
regressions repeated. Evidence registry-produced-constructor-shared/
{activation.log,registry.log,suite.log,build.json,boot-query.json,verdict.json}.

The new watcher initially reused the preceding failed output directory;
its completed01f result was moved to the intended distinct directory.
Failed303ff activation.log and build.json were restored exactly from the
recorded CLI command output item_1789, not regenerated by another test.
Recovery provenance is registry-produced-lifetime-shared/failure.json.
No result or tolerance changed. World11:13 transferred only complete
registry update a839b0/a83ae0 body/recipe/API; final boot routes remain its
scope. Actual metadata/resource callbacks stay mandatory.


### 2026-10-04 11:26 — native retained registry frame updates

World11:13 transferred only complete a839b0/a83ae0 World helper body,
recipe and API hunks. Added their75/128 original instructions to canonical
WorldEntityHelper; all14 previous helper bodies byte-identical. Existing
a87520 still calls required update services, permitting the runtime router
to bind these complete implementations without changing activation logic.
Locks and actual source-list a83720/a83d40 and object/backend virtual calls
remain mandatory. Both source-list bodies are absent from canonical boot;
no copied guarded implementation or terminal no-op has been introduced.

New --contact-registry-update reuses boot manager/object constructors and
registration plus the checked activation as fixture preparation. Four
original update calls retain the same manager, objects, references and
backend queue per case. Cases cover initialized/active gates, real byte
switch transitions and atomic enable counter, filtering, signed/raw refcounts
and retained references,511/512 queue edges, null backend, both owner lists,
callback-mutated clock inputs and the16B source descriptor, four rounding
and FTZ modes. Only terminal source/virtual services are controlled and
mutating; original parents and actual native NULL-lock guards are unpatched.
Original installed vtable targets identify the virtual boundaries. Whole
CPU, guest stack, actual TLS, globals and all storage/padding/order compared
after each root; no state snapshot used by production. Canonical boot
preparation SIMD is shared, explicitly. Four actual-source native/portable
syntax checks pass. New two numeric checks and prior26+six physics+full45
held regression are queued on one shared build, not claimed yet. Metadata,
resource/source processors, initialized locks, boot return and Game open.


### 2026-10-04 11:33 — update native proof and portable fixture profile

First watcher refused publication before numeric tests: World added only
PopulationZonePhase's include/function and header declaration. Reviewed
exact additions, every registry route/body and other frozen source matched.
A second watcher pinned the same published9baed1a83561c8847bc019fef485c20c0350d2ec,
validating those exact peer additions; no moving-head retarget. Review is
registry-update-published-shared/reviewed-peer-additions.json. Original
publication-audit.json records zero started numerical checks.

Native update oracle passes40,000 retained roots/1,480,000 comparisons0:
6,000 enable+6,000 disable transitions,32,000 filters+53,334 owner updates,
54,000 source drains+72,000 updates,22,856 reference releases,14,284 queue
appends,10,286 full-queue releases,4,571 backend updates. Portable aborts
case1 before its comparison, so combined2/2 proof is not achieved and
old26/full45/six physics were not started. Full failed update.log retained.
One bounded pinned GDB, followed by offline ELF branch inspection, locates
abort at portable simd::setcsr's documented non-nearest rejection
(simd.h:129), inlined into fixture. Registers/source branches confirm this
is the test's CSR request, not a native update mismatch. Logs registry-
update-portable-fault.{gdb,sh,log}; no other runtime diagnostic launched.

Fixture now selects nearest with/without FTZ+DAZ, both supported profiles.
These routines contain only integer SIMD; no floating arithmetic or native
rounding behavior removed from the production code. All10,000 cases,
retained CPU/storage/clock/queue inputs and counters remain unchanged.
Initial native four-rounding result is retained separately; correction to
previous pending narrative: the portable header supports only nearest.
No shared SIMD change, relaxed comparison or tolerance. Changed shared
34-check/full45 pin follows; source/virtual/resource/metadata/initialized
locks and boot return/Game remain required.


### 2026-10-04 11:51 — registry update closure and source-list ports

Published0c9149bbd5c529b6e83d50feb124b1910441d1eb passes all34 checks:
updates2/2 in6.41s, activation2/2 15.01s, registry2/2 16.72s, old22
14.48s, sixphysics360.21s. Each native/portable update path40,000 retained
roots/1,480,000 comparisons0; all transition/filter/reference/queue counters
match the prior native result. Full45 held/225 engine checks0; exact45
capture hashes. Metadata/source/virtual terminals still controlled; actual
NULL lock guards and update parents unpatched. Actual source/resource/lock
providers, boot return and Game remain open. Final complete.json, not an
earlier intermediate held verdict, supports the34-check claim. Evidence
registry-update-fixed-shared; callback/constructor query plus owned helper
route/API frozen, whole shared boundary files recorded without blocking on
unrelated peer additions. Failed9ba unsupported-CSR evidence retained.

World11:36 and character-audio11:35 transferred only a83720/a83d40
source-list body/recipe/API. Corrected source counts134/193 (earlier board
135/231 labels were wrong). Added only those two complete bodies; all16
previous helpers byte-identical. Existing owner updates keep mandatory
service calls, ready to route through these sole implementations. API
requires RCX manager/RDX owner row, plus R8d tick/R9 16B descriptor for
a83d40, actual native banks/source and record strides/owners/locks.
Lower1fabd50/1fac130/1f9ce90/1fabc80 remain explicit fullCPU services;
no automatic follow, duplicate or terminal default. Source audit saved all
complete bodies and lower boundaries. Lower source8/27/89ins plus31-ins
flag tail include additional resource/virtual dependencies; no lower port
or source-owner initialization claim made here.

New --contact-registry-sources uses borrowed native bank/chain/reference
inputs, compares both complete original parents twice on retained state,
and controls only mutating lower terminals. Native NULL-lock guards remain
unpatched and use canonical boot on the port side. Empty/mixed/free/keep
chains, nullable/aliased reference links, source flags/parent outputs,
atomic ref decrements, slot clears, actual node free head and16B descriptor
compare with every CPU/stack/TLS/global/storage/padding byte and event.
This is a pool-input oracle, not actual source allocation/startup. Lower
mock writes do not reimplement their bodies. Supported nearest+FTZ/DAZ
profiles retained. Four actual-source syntaxchecksPASS; new two numerical
checks plus previous28/full45 held on one shared pin follow. No unchanged
sixphysics repeat: their completed0c914 proof retained separately; own18
helper audit ensures all prior16 instruction bodies unchanged.


### 2026-10-04 11:57 — retained source-list proof

Publishedbeb5b8ef9e191f24cef61703277ca22ace492ea2 passes all30 targeted
checks and full45 held/225 engine checks0;45 capture hashes unchanged.
Source2/2 in9.75s, each native/portable20,000 retained original roots/
39,980 initial nodes/18,314 frees/43,332 retained/1,112 empty chains,
13,738 release calls/31,653 updates/4,997 parents/2,096 flag calls;
13,346 actual atomic reference decrements and cleared records.760,000
wholeCPU/stack/TLS/bank/pool/padding/globals/order checks0. Borrowed native
pool/owner/reference inputs; lower terminals controlled and mutating,
original parents and native NULL-lock guards unpatched. Public source-list
routes ready for World; actual metadata/source creation/owner/initialized
lock/resource and boot return/Game still required. Prior0c914 sixphysics
360.21s proof retained separately; all16 prior helpers exact, no repeat.
Evidence registry-sources-shared/{sources.log,update.log,activation.log,
registry.log,suite.log,jobs.json,verdict.json,complete.json,build.json,
sources-before.json,sources-after.json,boot-query.json}.

World11:55 and character-audio11:55 transferred only four lower source
bodies/API/normal helper recipe:1fabd50/1fac130/1f9ce90/1fabc80. Existing
canonical boot a9c290 has14 complete instructions; three ambient copies
also exist, not a new port to recreate. Additional a9c140/a9be90/flag-tail
a9c550 providers need actual source audit before implementation. No lower
edits yet; next retain source/owner/resource terminals and reuse setter.


### 2026-10-04 12:09 — lower source bodies and actual small-leaf composition

Transferred four complete lower sources total155 instructions:1fabd50(8),
1f9ce90(27),1fabc80 with flag tail(31),1fac130(89). Canonical World
helpers add exactly four bodies, all18 previous instruction bodies exact.
Normal recipe explicitly keeps a9c290/a9c140/a9be90 and owner/resource
virtuals as required services; no ancestor auto-follow or setter duplication.
a9c290 existing boot body14 instructions is the reuse boundary. a9c140
is12 pose-copy instructions, a9be90 is112 packet/wait/velocity instructions;
complete sources read, neither ported by this transfer. New larger1fac130
body is ported but its independent native numerical proof is still pending.

Native a83c90 descriptor uses constant lanes1/3 at261ba30 and mask3 at
25ea6f0:3fa37c0 is the four-slot ring index, not an OS clock. a9c550
indexes record+BE with ring*34. Existing caller-only tests' raw descriptors
remain valid; their narrative clock label meant callback-fed numeric inputs,
not actual wall-clock providers. New actual leaf fixture selects ring0..3
and explicitly NULL optional289dc90 source manager. No runtime time/pool
state injected; real initialized producer remains required.

Added --contact-registry-leaves beside the unchanged lower-controlled
source-list mode. Same5000 cases/two roots/two retained calls, now original
1fabd50/1f9ce90/1fabc80 stay unpatched and port services dispatch their
sole translated bodies. Only complex1fac130 stays controlled. Counts track
actual lower calls, preserving fullCPU/stack/TLS/pools/reference flags/
ring-slot writes/order. Optional source-manager virtual tail not claimed by
this NULL-branch fixture. Four actual-source native/portable syntaxchecks
PASS. Newtwo numeric+old30/full45 held shared pin next; no full4-lower or
startup/Game/Feel verification claimed. Actual owner/resource/metadata/lock
producers and complex pose oracle remain open.


### 2026-10-04 12:22 — small-leaf fixture address correction

Shared e1819c4e0 native/portable both faulted before comparison(0.89s),
so none of the older30 or held45 replay jobs ran. One bounded pinned GDB
identified original78f862 hash lookup through the real source-manager
virtual tail. The fixture incorrectly null-initialized28fdc90; the actual
a9c579 RIP-relative read is289dc90(a9c580+1e01710), also used at1fac224.
Corrected only that fixture global and its whole-state snapshot address,
not any production body/input generator or virtual-tail guard. Failed
registry-leaves-shared/leaves.log and registry-leaves-fault.{gdb,sh,log}
retained. Optional manager still explicit NULL; nonnull virtual tail and
complex1fac130 independent numerical proof stay open. New shared pin next.


### 2026-10-04 12:30 — small-leaf shared proof and complex source fixture

Fixed pin3db1c33b78cc9569bf9f47cf1e3d9c3fa2dcaefb all32 targeted
CTests PASS. New leaves2/2 7.55s; eachnative+portable20k retained roots,
760k wholeCPU/stack/TLS/state/order comparisons0;12350 actual reference
releases/6385 original parent traversals/2096 ring flag updates. Existing
source/update/activation/registry and22 earlier checks retained. Full45
held jobs finish with3 failed traffic22 ped_ai processes(two engine cases
and their held oracle), exact newly-required e8de40 from vehiclequery55.
Other43 engine cases pass; all45 captured files retain exact SHA. This is
not a positive full-set result. Vehicle alias repair acknowledged World
12:23 and queued12:26; no route/default edits made by physics. Proof
registry-leaves-fixed-shared/{leaves,sources,update,activation,registry,
suite}.log +jobs/verdict/build/shared-boundary-sources/sources-before/
sources-after/boot-query JSON. Prior0c914 sixphysics proof remains separate.

New --contact-registry-pose keeps original1fac130 and1fabc80+a9c550 flag
tail intact, and reuses canonical boot a9c290 rather than another setter
body. Required referencea9c140/packeta9be90 and declared owner/target/
manager virtual services supply independent inputs with full CPU callback
events and mutations. Position notification uses existing boot external
callback registration, so the canonical setter's nonnull-manager tail
runs unchanged. No boot source edits or callbacks override actual bodies.
Borrowed native banks/source/records and aligned Vec4/U64 output buffers;
5000 cases/two roots/two retained calls, ring0..3, NULL/nonnull manager,
invalid recordff, signed8a modes0/7f/80/ff, nullable owners/targets and
record flags0/4/10/14/32/40/72/ff. Compare complete state/padding, stack,
TLS, globals,16GPR+16XMM and callback order/output payloads. Parent/setter
originals intact; source-manager metadata/actual virtual/resource provider
creation NOT claimed, boot setter SIMD shared. Native+portable actual-
source syntax2PASS; new numeric verdict pending.


### 2026-10-04 15:41 — resume and completed source pose proof

The pre-shutdown solejob completed before reboot. Frozen5b5bef7456d001e
009a0eb0ab364bd78dc0fc085 all34 targeted CTests PASS, full45 held/225
engine checks0, all45 captured source SHA exact. Pose2/2 6.03s; each
native+portable20k retained roots/295 invalid-record inputs/3334 NULL
manager inputs/740k wholeCPU-stack-TLS-state-order comparisons0. Original
1fac130 and1fabc80/flag-tail plus canonical boot setter remain intact;
ownerVec/identity3288each,targetVec/identity1414each,notify4234,
reaction946,flags4170+2496,position4234,ref+packet9410each. Original
reference/packet/virtual services controlled, no actual metadata/provider
creation claim; sharedboot setter SIMD documented. Complete source proof
registry-pose-shared/complete.json plus pose/leaves/sources/update/activation/
registry/suite logs, jobs/verdict/hashproof/build/boot-query. The watcher
first stopped after two positive tests only because success format was
'100% tests passed out of 2'; rest runner resumed old32+full45 on SAMEpin,
never repeated numeric pose tests. Vehicle nativealias repair on5b5bef
resolved prior3db ped_ai e8de40 failures, preserving failed logs.

RTX3060 removed by user;5090 only. RootSTOP/DONE absent, worktreeclean
1bcd1462b, no surviving own detachedjob/game/GDB. No new tests launched
for already-complete proof. Existing lower4 APIs now source-tested; final
boot routes World-owned. Next124ins a9c140/a9be90 fullsources saved/read,
absent existingboot/ambient/world. Character12:30 narrowtransfer ACK;
World ACK awaited. Reuse existingclock/wait providers; no clock/body
duplication. Actual owned source/metadata/owner/resource/initializedlock/
startup/Game/Euphoria live state remains open. Peter/Miles ragdoll remains
undecided; no player choice reached or silently selected.


### 2026-10-04 15:54 — complete record providers and retained composition

World15:40/character12:30 ACK only124 source instructions:a9c140(12)
reference posecopy and a9be90(112) packet/ring/velocity/backpressure. Normal
Worldhelper recipe adds exactly2 bodies, all22 previous bodies identical;
registry-record-body-audit.json. Fullsource/provider audit saved before
edits. PublicAPI preserves RCXrecord/EDXtick/R8four-u32 descriptor0..3
with actual3fa37bc/3fa37b9/controller3f89650 and3fa02a4 timestep. Clock
12c880 and wait12c870 already canonicalboot bodies, remain required
fullCPU services; no duplicate/default clock or source provider added.
Final runtime routes stay World-owned. Four actual-source native/portable
syntaxchecks PASS(oracle+helper).

New direct records oracle retains20k roots across2 calls for each native
parent:whole record/reference/controller/clockfixture/descriptor/padding,
stack/TLS/globals/GPR/XMM/order. Nullable/aligned reference poses, all4
ring slots, unsignedtickedges0/1/7fffffff/80000000/fffffffe/ffffffff,
packet previous tickzero/equal/wrap, timestep1/1000/-1/0/minnormal/+inf/
qNaN/subnormal, nearest rounding with FTZ/DAZ off/on. Required clock/wait
inputs supplied as independent bounded sequences, including deadline wrap,
exactdeadline and scheduler ring change; not runtimeclock implementation.
Second newmode composes original1fac130→canonicalsetter→actualref+packet
with original flagtail and declared virtuals intact, retaining20k roots.
Earlier pose/source generators unchanged; extra recordfixture applies only
to newmode. Whole clock-provider fixture state compared, no discarded
callee writes or timing tolerance. Numeric4new+old34/full45 next sharedpin.
Actual pool/metadata/owner/resource/initializedlock/startup/Game providers
still required; no Euphoria/player/Game/Feel promotion.


### 2026-10-04 15:58 — record shared proof and next persistent producer

Completeddd49ae9806940bf9b8512b349acee36b61e38855 all38 CTests and
full45 held/225 engine checks0,all45 capture SHA exact. Directrecord2/2
2.96s eachnativeportable20k/740kwholeCPUstackTLSstateorder0;6666
nonnull+3334NULLrefinputs/7093clock queries+1169waits/1714globalchanges.
Original pose→canonicalsetter→actualref+packet composition2/2 6.06s each
20k/760k0;9410actualref+9410actualpacket calls. Required virtual/clock/
wait boundaries controlled, actualparentsunpatched,wholeproviderfixture
state retained and compared. Prior34 modes unchanged/pass. Logs
registry-records-shared/{records,records-parent,pose,leaves,sources,update,
activation,registry,suite}.log pluscomplete/verdict/jobs/hashproof/build/
boot-query. Syntax4 and bodyaudit22previousexact retained. World APIs
a9c140/a9be90 now source-tested; finalruntime binding peer-owned.

Next actualpersistent bank producer audit: a87810 initialmanager fields/
path setup→a87c40(166ins) resource stages→1fab540(15ins) bank wrapper→
a9a910 (not yet audited). Complete sources saved/read for initial and
resource stages; no edits/ownership transfer for these yet. Existing UCRT
strcpy247a300/strlen247a310 wrappers are present and must be reused, not
recreated. a76ed0(24ins)/20e7970(23ins) are singleton heap/zero producers,
not found in currentboot/ambient/world. Broad a87c40 owns resource lookup/
allocation/clock stages; cannot report actual bank state until those inputs
and allocators are real. Existing source fixture pools remain declared
inputs. No startup/Game/Euphoria/Feel proof from the CPU record milestone.


### 2026-10-04 16:21 — native bank producer and original creation oracle

World16:04/character16:02 transfer consumed:1fab540(15ins)→a9a910(158)
actual bank/header/free-list producer. Header is4f1c8e8, not guessed8f0:
+10/+14 native aligned source/record strides,+38 bank pointer=4f1c920,
+0 lock array,+48 combined backing. Actual raw input sizes/counts/reserved
count supplied through native registers/stack, integer rounding/division
retained. Normal helperrecipe adds exactly2 bodies, all24 prior bodies
identical. Existing internal2479f30 wrapper reused. An initial explicit
--call2479f30 override removed that wrapper/changed a prior caller; body
audit rejected it before tests, override removed and all24 now exact.
No CRT/lifter/SIMD implementation edits.

Native bank fixture leaves original wrapper/generic parents and UCRT
memset intact. Declared allocator vf40 and18a0 provide real-sized fixture
backing/banks/lock storage, retaining requests/order/state; canonical
boot12c140 initialized-lock constructor/provider reused by both wrappers
(shared boot CPU/helper proof, not independent native lock constructor).
500 cases/two roots/two retained calls=2000; bank counts0..3, source/
record counts1..128, source sizes90/91/18f/190/191 andrecord1ab/1ac/1af/
1b0/1b1, valid reserved counts. No seeded IDs/strides/used bitmaps: native
producer constructs them in128-aligned backing and bank83d0 rows. Compare
complete buffers/header/locks/padding, allocation state, callback fullCPU
order, native globals, stack/TLS/GPR/XMM. Boundschecked controlled backing
are fixture service inputs, not runtime heap implementation. Four actual
source syntaxchecks PASS; bodyaudit registry-bank-body-audit.json positive.
New2+old38/full45 sharedpin next. Actual allocator/resource/owner/startup/
Game remain required; final World binding peer-owned after proof.

Parallel scope acknowledged Vehicle16:06: retire partial13662f0 from
simulator1080ae0 only after complete vehicle62 published. Existing
Simulator TrafficServiceScope supplies fullCPU boundary; native held/NM
fixtures lack a vehicle provider. Asked Vehicle for exact callable/pointer
contract; do not introduce broad strongvehicle link across all simulator
consumers. No simulator changes yet; bank work remains separate.


### 2026-10-04 16:30 — bank construction shared proof and lock-order coverage

Completed26d694ea137a44291188caad4e1ecc1d857b8be9 all40 CTests,
full45 held/225 engine checks0, all45 sourceSHA exact. Bank2/2 2.15s;
eachnativeportable2000 retained roots/3000 initialized banks/500zero-bank
inputs/6000 allocations/76000wholeCPU-stack-TLS-state-order comparisons0.
All38 earlier checks retained/pass. Original wrapper/generic producer and
UCRT intact; explicit bounded allocator backing, canonical boot lock stage
shared. Cold globalheader random bytes and nonzero wrapperflag included
before first tests; generic privateheader randomized. No seeded freeIDs,
strides or actual game heap claim. Evidence registry-banks-shared complete/
verdict/build/hashproof/jobs/boot-query and banks+earlier8groups logs.

Test audit found the lock-stage fullCPU callbacks were not in the event
log (their complete memory/stack/register results were compared). Added
recording before canonical12c140 and native one-lock-per-bank count,
keeping all2000 inputs/body/allocator logic unchanged. New78000 check
variant will verify3000 required lock-call order/inputs. Two changedbank
tests only; prior40/full45 proof remains separately preserved. No repeated
production or held sweep required for this fixture-only order addition.
Actual allocator/backing/resource/owner/startup/Game remain mandatory.


### 2026-10-04 16:38 — bank lock callback order checked

Shared dcc2bef9dfedf6dff4eeff076c5d33e15dabae57 Linux/Windows build
passed; two changed bank checks PASS2.21s. Each native/portable wrapper
retains all2000 roots and records3000 canonical lock-init callbacks, with
78000 whole CPU/stack/TLS/state/order comparisons0. Production bank
producer173 instructions and all24 previous helper bodies unchanged.
Earlier26d694ea1 all40 CTests/full45 held225 engine checks0/source45SHA
exact proof preserved separately; no unchanged full sweep on this pin.
Evidence registry-bank-lock-order-shared/{complete,build,boot-query}.json
and banks.log; earlier full proof registry-banks-shared/complete.json.
World bank APIs ready with actual backing/allocator/resource/startup/Game
providers still required; no runtime or Feel claim.


### 2026-10-04 16:46 — simulator canonical model-query boundary

Vehicle62 sourcefdebee66b/shared37925a9b0 complete13662f0 published;
normal simulator recipe now calls that required full-CPU TrafficService
boundary rather than retaining a partial body. All prior trace unions,
virtual targets and static-init wake override preserved. Of608 prior
bodies, remove only13662f0;607 remain,602 byte-identical. dd2960 only
changes its native CALL to the canonical service. Published lifter
e2da58a93 also corrects six LOCK INC sites across116d790/11747e0/
1c57530/1d3d390 to portable simd::lockedAdd; numeric/flag order retained,
shared lifter and SIMD untouched, coordination posted to Ambient. Exact
body hashes/diffs in simulator-canonical-vehicle/body-audit.json.

PhysicsFixture accepts existing VehicleCall provider; only three held
simulator/ragdoll/NM replay callers bind existing runVehicleTask and link
tse_vehicle. Simulator library still requires the supplied service and
does not depend on vehicle library or construct player state. Existing
recorded scheduler/clock/wait answers unchanged, native original query
left intact. Four changed translation/replay source syntax checksPASS.
Shared full19-life and14 ragdoll call chains follow publication; current
change has no numeric or runtime/Feel verdict yet. Prior recorded game
outside writes/residue exclusions retained; no tolerance changes.


### 2026-10-04 17:06 — canonical simulator query full recorded proof

Sharedfc97bf4afbf5ac64009422a5bec903805906a262 Linux/Windows build
passed. All14 chained ragdoll calls retained their original exact counts;
all19 Euphoria lives6644/6644PASS with zero translation/game/carried
differences,recordings unchanged. Existing residue/other-thread write
policies unchanged (rag_switch outsidewrite1 remains observed). Sources
and sole canonical13662f0 body/dispatch frozen; unrelated peer vehicle
and traffic bodies fingerprinted. Six native LOCK INC corrections came
from published e2da58a93 normal lifter, shared implementation unchanged.
602 earlier bodies exact; no simulator-library vehicle dependency.
Evidence simulator-canonical-vehicle/{complete,build,body-audit,vehicle-
query,shared-boundaries,ragdoll-results}.json,14 ragdoll logs and
lives/{manifest,summary}.json+every call log. Required actual services,
heap/model/world/NPC state and Game integration remain open,no Feel.

### 2026-10-04 17:06 — native singleton startup source/test bundle

Ambient16:56 and World17:02 transferred a76ed0/20e7970 full sources/
helper/recipe/API. Normal helper adds2 bodies/47 measured instructions
(includes existing CRT tail);all26 previous bodies byte-identical.
Required18a0 supplies60/600 stable backing; existing2479f30 native
CRT thunk reused, no custom allocation/zero implementation. Native
parents publish3f9e9c0/4f33f10 and clear exact tables/counts, no runtime
metadata/default pool seed. Final boot routes remain World-owned.

Independent --contact-registry-startup fixture:2000 cases/two roots/two
retained calls=8000. Original parents/UCRT intact,only18a0 required
allocation boundary controlled. Compare whole guarded backing/allocator
counter/C++padding,source tables/counts/pointers/adjacent guards,native
globals,stack/TLS/all GPR/XMM and allocation fullCPU call order. Old
fixtures/RNG/snapshots unchanged; extra table snapshots local to newmode.
Four source syntax checks/bodyaudit positive; newtwo sharedchecks next.
Earlier40/full45 and full19 simulator proof retained separately. Actual
allocator/resource/backing/startup/Game still required,no runtime/Feel.
Evidence registry-startup-singletons/{plan,body-audit,syntax}.json/txt.


### 2026-10-04 17:20 — singleton native initialization proof

Shared9a74fd4cf1ba6767cdccd2b59a96a3563e1d6909 Linux/Windows build
positive; two new native/portable startup checksPASS1.49s. Each8000
retained roots/8000 allocator callbacks/320000 whole CPU-stack-TLS-state-
order comparisons0. Original a76ed0/20e7970 and native UCRT untouched;
declared guarded backing only controlled provider. All26 prior helper
bodies exact,existing snapshots/RNG/fixtures unchanged. Prior bank40/
full45held225engine0 plus lock-order2 and19lives6644/6644+14ragdoll
proof preserved separately; no unrelated sweep repeated on this pin.
APIs publish actual initialized tables/counts/backing references to World,
whose final routes/resource parent remain owned there. Actual heap/backing/
resource/startup/Game still required,no live or Feel claim. Evidence
registry-startup-singletons/{complete,build,route-query,shared-boundaries,
body-audit}.json and startup.log.

Followup audit avoids existing boot duplicates:1fab840 is already the
complete72-instruction pose updater; a9e060 and five similar240-instruction
parents are conditional source destructors/free-list returns, not allocators.
Their1faf9c0 child releases two source references before the base teardown.
Complete source saved/read,existing boot bodies0unreached. No body/API
implementation edits for this inventory; actual allocation/lifetime
producer lineage needs explicit source audit before a standalone claim.

### 2026-10-04 17:55 — native explosion-wave queue producer

Complete source1827650 (285 instructions) and1827580 (37) now share one
normal generated translation. The callback consumes RCX wave and entryRSP+28
hit instance, reads the actual level masks, packed owner pointer and installed
explosion metadata, then enqueues eligible wave/instance pairs into47ca660/
47cb660. It also preserves the native preliminary damage, reference, event
and vehicle reaction calls as required full-CPU services. Ordinary impacts
do not write this queue; this is the source behind completion1828060.
The original checks capacity once before its optional extra enqueue; no
new capacity clamp or queue initialization is added.

runSlicePhysics exposes both native entries; final boot routing remains
world-owned. Existing322 instruction bodies are new, all prior physics
units unchanged. Independent oracle mode --explosion-wave retains original
producer/enqueue and canonical source-kind/type queries, with only explicit
damage/reference/event boundaries controlled. Whole caller state/padding,
queue+metadata+adjacent guards, stack, TLS, CPU outputs and service payload/
order compare across 48,000 retained calls; numerical verdict pending.
Four source syntax checks pass. No captured state, runtime metadata source,
player ragdoll body choice or Game/Feel acceptance claim.

The first source family is now positive on shared678e45b54: new2 tests
PASS2.23s, each48,000 retained roots/1,824,000 wholeCPU-stack-TLS-state-order
comparisons0;16,380 queue appends,276 damage events,380 reference/release
pairs and all8 required service branches positive. Existing entity+update
regressions4/4PASS: each entity wrapper1.34M calls/36.72M comparisons0,
completion50k retains source sort/prune/group behavior. Full19-lives/14-rag
fc97 proof retained separately; no repeated captures or held replays.

First native failure310204313 was the fixture's omitted service host stack
(RSP0), before comparison. Corrected9706d940f passed all numerical checks
but rejected its own coverage guard because the type5/override selectors
were correlated. Only those fixture inputs changed; the322 source
instructions remained exact. All failed logs/GDB retained beside the final
explosion-wave-coverage/{build,complete}.json and producer/regression.log.

Next adjacent queue writers1827ad0(114 instructions)/1827c80(93) are now
ported in the same normal translation, preserving all prior322 instructions
except required internal-call routing. Their passenger arrays, actual CPed
ragdoll-instance queries and queue-capacity checks run unchanged. Existing
complete simulator1b849c0 getter is reused via one API switch case; no new
getter body. Original12cd100 passenger query stays canonical boot.
Expanded96,000 retained-root oracle prepared; numerical verdict pending.
Only damage/reference/event/vehicle-policy providers are controlled; actual
passenger/instance producer queries are not mocked. No Game body selection.

Shared67df6712a native/portable family2PASS4.05s: each96,000 retained
roots/3,648,000 wholeCPU-stack-TLS-state-order comparisons0;75,122 queue
appends/20,894 retained appends/487 damage events/701 reference-release
pairs. Original4 producers,12cd100 and CPed vf78 reader run unchanged;
117,560 actual passenger queries/147,056 actual instance reads, including
null instances. All8 remaining services positive, including4,116 vehicle
policy/2,062 role checks. Existing completion/update2PASS; previous678
entity2/full19lives/14rag proofs retained separately.

The first passenger fixture faultb4a0ec3bf was native1827c37 dereferencing
a missing vehicle model: an illegal direct-helper input. Corrected fixture
supplies an actual vehicle/model for those two entries and mandatory model
for type3 parent cases. Production529 instructions unchanged. Failed
logs/GDB retained in explosion-wave-passengers; complete proof now in
explosion-wave-vehicle/{build,complete}.json and producer/regression.log.

World final routing handoff: runSlicePhysics fullCPU entries1827650,
1827580,1827ad0,1827c80; runSimulatorPhysics fullCPU1b849c0 reuses the
already-existing scalar getter. Actual level/mask/metadata, e90c30/e7f760
vehicle policy, damage/event/reference and initialization providers remain
required. No body choice, heap allocation, recorded reaction or Game claim.

### 2026-10-04 18:34 — queue composition retained; redirect to playable landing

Shared d87d856fa two wave checks pass. The unchanged96k producer generator
retains3,648,000 whole CPU-stack-TLS-state-order comparisons0 per wrapper.
It now feeds its retained queue (initial opaque fixture entries plus actual
native appends) through original1828060 and the unchanged completion port,
then calls both again on the emptied state. Each24k completion calls compare
144k state/payload/order fields0;916081 groups/979271 retained records/306
submits/5616 releases. Reaction1828490/event batch services remain controlled.
This is component composition proof, with no playable-session change.

The watcher stopped on a missing producer PASS suffix after CTest2/2 passed;
the formatter's equality condition was inverted. Saved outputs were checked
without a numerical rerun, and only that suffix/retained-record label corrected.
Evidence explosion-wave-completion/{build,complete}.json and producer.log.
Existing source529 instructions and67df completion/regressions unchanged.

Read swarm/DELIVERY.md: defer further explosion/passenger/ragdoll refinements.
Next target is the lead's unseeded walk/jump/upright landing session, auditing
EngineWorld static ray/capsule/overlap, native mover contact and landing state.
Game currently uses cache collision; GTA physicsFrame/BootWorldFrame are not
connected. Actual Actor creation stays lead/anim-owned. No new player ragdoll
choice, capture or runtime initialization is supplied by this fixture.

### 2026-10-04 18:40 — unseeded landing delivery audit

Ran the lead's existing unseeded Peter command on shared d87d856fa, with own
playable-landing output and no render/GTA/capture. Game returns0/1160 frames;
logged motion/state/contact cells equal the previous1160-row source. Actual
mover contact begins754, JumpLandIdle755 becomesIdle788 and remains grounded
throughRun920. All667 targeted cache ground rays hit; landing origin offset
0.577→1.0004m settles by770. Decimal CSV/ray geometry is a diagnostic, not
bit-exact original proof, a live render or Feel acceptance. Native Actor
creation remains absent, the current first standalone gate owned bylead/anim.

No observed collision abort requires a new physics helper. Offered a narrow
reached PhysicsComponent/Actor/input provider transfer; authored Physics rows
Peter28/Miles10 reuse already-checked ConstructPhysics/static266820. Further
explosion/passenger/ragdoll work deferred under DELIVERY. No own jobs remain.
Evidence playable-landing/{invocation,check,ground-ray-invocation}.json,
frames.csv/native_pose.csv and ground-ray input/hits/log; no contact sheet
because this command renders nothing. Player ragdoll choice remains open.


### 2026-10-04 19:01 — permanent backing for actual Actor startup

Lead's concrete delivery transfer was the permanent allocator required by
ActorPool/ActorAsset manager creation. Added `msm2_permanent.{h,cpp}` and
`tse_msm2_permanent`, binding the exact first2af3fa0 InitAllocator tuple to
canonical InitializeLinearHeap/AllocateLinearHeap/DestroyLinearHeap and real
Msm2Memory OS backing. The binding borrows the actual constructed header and
live page globals; it never supplies a captured manager, selected capacity or
replacement heap algorithm. Installed837c948/837c938 both contain4096;
9f162e0 has only+20=8 initially. Names are read from installed52f5450 and
5d29e38. Later multiheap startup is outside this first-stage binding.

Shared23bf19d27 Linux/Windows headcheck and msm2_memory_test1/1PASS0.43s.
Two new original2af4460 global-header→canonical allocator→actual OS chains
match114056 whole-header/offset/payload checks,113856 physical payload bytes;
explicit and scope-exit destruction and native capacity failure covered.
Original64 linear chains retain7039447 checks/7008256 bytes, and64 TLSF
chains retain10560 checks/1560064 bytes/704 reuse frees. Only owned reservation
pointers are normalized; original permanent parent/linear routines remain
unpatched. OS imports use actual Msm2Memory, not controlled pointer answers.
The first watcher source-path typo stopped before tests, and is preserved;
no numerical rerun was needed. Source hashes match the frozen shared build.

API handed tolead: construct with actual header/live LinearHeapState/backing,
Initialize(installed name), Allocate(bytes,align,label), destroy borrowing
managers before Destroy/destructor; names/page storage/backing outlive binding.
Lead owns manager/Game integration and linking its target. This removes the
missing permanent-runtime service, but does not create an Actor or claim live
session/Feel acceptance. Player ragdoll remains open. Evidence
permanent-runtime/{installed-source,build,complete}.json and memory.log.


### 2026-10-04 19:15 — required settings-array heap reallocation

Actual Actor bootstrap's SystemMemory.Limits reserve30c1450 required absent
312d1a0 ReallocateHeap. Lead/vehicle/audio transferred the narrow canonical
heap body/API/oracle. Added only this parent and HeapReallocationEnv's mandatory
backend-reallocation callback; Allocate/Free/Size/Contains remain canonical.
The entire prior heap.cpp is byte-identical after removing the added function.
Native cached backend/child pointers, child/pool routing, live lock flags,
signed64 low32/MOVSXD copy length and unsigned tail-growth condition preserved.
NULL old allocation delegates AllocateHeap; zero bytes delegates FreeHeap.
No std::realloc, invented provider answer or runtime metadata default.

Sharedc757bfe22 Linux/Windows and native+portable settings2/2PASS48.91s.
Each wrapper runs23072 new roots/115744 whole-state/payload/order checks0,
5277 backend calls,9099 native failure cases,1689 NULL-old and1437 zero-byte
calls,10000 callback-mutated states.128 retained TLSF chains cover actual
canonical allocator/copy/free state. All prior settings inputs and RNG remain
unchanged because new cases follow every retained loop; their checks pass in
the same batch. Original parent and Allocate/Free/Size/Contains stay intact;
required backend/pool/lock/pattern services remain controlled in this oracle.

Vehicle owns actual Msm2Heap consumption and audio owns ReserveStructArray/
AppendStructArray; both received the checked API. This removes a missing
parser-heap parent, but SettingsHeap→settings parse→Actor/Game still requires
those actual providers and integration. No live/Feel claim. No detached own
jobs remain. Evidence heap-reallocate/parent.asm, source-audit.json, syntax.json, build.json,
complete.json and settings.log; player ragdoll open.


### 2026-10-04 20:08 — actual Actor settings startup owner

Lead's reached Actor-startup dependency was missing runtime Settings/Heap
services for the new four-container consumer. Added Msm2SettingsHost to own
the installed image, actual native page globals, Msm2Memory, PlatformSync,
Msm2Heap and Msm2Settings in lifetime order. Reads installed cold DDL context
entries/IDs/count/fallback; their actual zero/NULL state is valid. Non-cold
unbound contexts stop explicitly. Uses the installed data executable's module
identity and initial C-locale lowercase. Parsed native Limits provide budgets;
there is no selected budget, pool, context or thread identity. Alias/copy/pool/
unknown callbacks remain mandatory if reached. Settings destruction runs before
its borrowed heap, synchronization and physical backing are released.

Published01da8b383→b62f12556 actual production startup first1/1PASS0.01s;
that first run was explicitly not an original comparison. Follow-up79f988c97
merged486b4a353, Linux/Windows headcheck and shared original1/1PASS0.36s.
Original322e066 installed decoder→30f7ef0 Bootstrap→31543f0 InitSystem→
3154060 parser, constructors/defaults/CRC/array and native TLSF roots intact.
Only caller return boundary, parser diagnostics, actual OS imports and initial
CRT locale SDK boundary are bound. Original native SettingsHeap uses its real
PE65536-byte arena; production owns a separate real65536-byte arena. Original
native heap roots stay intact; production uses checked canonical translations.
Both use actual OS recursive locks/thread IDs.

Whole Scene/AssetManager/EngineAllocator/SystemMemory objects, all24 Limits
rows,33 strings,7 budget queries and warning count compare exactly after only
verified owned string/array/context pointer normalization. Original decoded
91265 bytes equal installed SettingsSource.201 comparisons/93671 bytes0,
capacities112640/3072,24 Limits rows,6 nonzero budgets,404 notices. Original
normal heap teardown and runtime scope teardown complete. This removes the
runtime settings owner gap; actual Actor creation/Game integration remains
lead-owned. No live Actor/session/Feel claim or player ragdoll decision.
Evidence settings-host/{startup.log,startup-result.json} and
settings-host/original/{startup.log,startup-build.json,startup-result.json}.
No detached own jobs or locks remain; no unchanged rerun is needed.


### 2026-10-04 21:00 — reached Actor DynamicHeap small pool

InitializeActorAssetManager/AllocReplacement2af3e10 reached normal2af3fa0
DynamicHeap bd523b0 startup and required pool31323b0. Lead/vehicle transferred
only the absent small-pool family to this owner. Added canonical msm2/pool.h
and settings/pool.cpp:3132740 reset,31323b0 initializer,3132850 allocation,
31329a0 free,31322f0 size,31322b0 owned/borrowed teardown;312bb00/312b920/
312b9c0/312b9a0 free-list init/allocate/free/reset,31326a0/3132b30 slab list
insert/unlink. Reuses checked PageMemoryEnv and AllocateMemoryPages/Release;
old heap.cpp/bitmap.cpp bodies unchanged. No shared SIMD/lifter/host edits.

Header118 bytes has32 size/head slots and embedded28-byte intrusive free lists.
Actual initializer consumes quantum837c930 (installed4096), caller-authored
bytes/sizes/count/exponent/flags/name. Native32-bit products,64-bit pointer
arithmetic, signed category/max comparisons and counter wrapping retained.
Free-list thread owner is reread after actual ThreadId. Native invalid release
decrements before its range check; empty/full slab paths retain native behavior.
Destructor31322b0 releases only owned nonnull backing, then resets header.
3132570 is a borrowed initializer and31326f0 an offset query, so neither was
ported from the initially guessed destructor identities.

96bec7616 merged5f3a1709f; Linux/Windows headcheck and native/portable new2/2
PASS2.25s. Each378611 tracked original calls/663383 whole-state/payload/order/
return checks0,25,607,905,568 compared bytes.64 retained pool lifecycles and256
free-list chains cover22375 releases,19774 exhausted/oversize branches,20397
reuse allocations and22375 interior size queries, owned/borrowed teardown and
actual/mismatched optional thread owners. Whole118/28-byte headers and all
262144 backing bytes compared, including untouched bytes. Native pool/slab/
free-list/page parents remain intact; onlyVirtualAlloc/Free storage responses
are controlled real buffers, GetCurrentThreadId uses actual PlatformSync ID.
This is component proof, not actual runtime backing or Actor integration.

Vehicle owns normal DynamicHeap/startup+Msm2Heap pool/SettingsHost binding.
Published API Initialize/Allocate/Free/Size/Destroy and mandatory Env page/
ThreadId/DIV boundary handed back immediately. Lead actual Actor resource/
Create/Place consumer remains next. No player ragdoll decision/live/Feel claim.
Evidence data/scratch/physics-runtime/pool/{source.json,build.json,complete.json,
pool.log}; sole checker finished, no own games/input/GPU locks.


## 2026-10-04 21:19 — actual Actor manager lifecycle prerequisite

Lead transferred only the independent original proof needed by its real Actor
resource consumer; ports/header/consumer stayed lead-owned. New
`tests/actor/actor_manager_lifecycle_oracle.cpp` compares all five complete
roots295f230/28a7360/2961cc0/2961ef0/3093aa0. Original UID clear3096d90,
bitmap reset312b810/empty-clear312b440 and no-op3093330 also remain intact;
installed UCRT memset supplies the original import. Native base vtable5d21080
is passed through unchanged. Only mandatory Cancel29619e0, Remove295fc40 and
FreeUid312c2f0 responses are controlled; no lifecycle/helper is replaced.

373c69eb4 mergeda0660589f, Linux/Windows headcheck positive. Pinned new
native+portable2/2PASS1.19s, each30000 original roots/180009 reported state,
payload and callback-order checks0,1,484,160,000 full-storage bytes compared.
Each covers50136 cancellations,50136 removals,9000 heap-release boundaries
and14882 paths without callbacks. Independent saved/restored whole140-byte
manager,4000-byte records and8000-byte backing preserve every untouched byte.
Callbacks republish base/highest/stride and UID/bitmap counts, including a
first-call shrink from signedINT_MAX, negative/zero highest, wrapping strides,
manager/backing alias fills, null owned allocations and invalid retained
identities on native zero-count no-read branches. Ordered callbacks retain
whole manager snapshots and record payloads; free-provider mutations precede
the original clear. All nine original bodies are checked unchanged at exit.

This removes the lifecycle proof prerequisite for lead's manager acquisition
and teardown. Cancellation/removal/heap runtime services and actual resource
creation remain lead-owned; no realActor/live/physics/Feel promotion. Existing
pool/SettingsHost/Euphoria evidence stays unchanged, player ragdoll OPEN.
Evidence data/scratch/physics-runtime/actor-manager-lifecycle/{source.json,
build.json,complete.json,lifecycle.log}. No duplicate suite/game/capture run.


## 2026-10-04 21:42 — active Actor resource lifetime dependency

Lead21:22 transferred the reached Create/Place lifetime dependency. Canonical
`port/actor/resource_lifecycle.cpp` and additive actor.h/CMake expose complete
CancelAssetRecord29619e0, RemoveAssetRecord295fc40, FreeAssetBase295fea0 and
EraseUidMap3095dd0 plus full owned-name detach295be70. Existing resources.cpp,
UID slot/insert, bitmap and name heap implementations remain unchanged.
Cancel's incoming force is unused; Remove emits vf24 force0, Cancel vf25 has
no force input. Parents retain the first32 record bytes through virtual/base
cleanup, release the detached name then restore byte2. UID erase retains
native wrapped offsets, collision-cluster rehash and copied row tails; base
release preserves list/active counts, side arrays/flags, profile save/restore,
live post-virtual reads and native DIV partial-write order.

638f23eaf merged98fd9cf61; Linux/Windows headcheck and newnative/portable2/2
PASS1.29s. Each30000 intact original roots/300010 state-payload-order-result-
fault checks0,762240000 compared bytes;265 original DIV faults with exact
partial state,3389 positive/1505 negative direct erases,152316 virtual calls,
157157 profile changes and73549 name release edges. Ten roots/normal helper
bodies checked unchanged; original UID setup/insert, bitmap setup/clear,
name detach/release wrapper and whole2961cc0 manager→actualCancel/Remove
composition retained. Installed UCRT memset/memcpy/memmove imports unchanged.
Independent saved/restored full140-byte manager,1200-byte records,4000-byte
backing and1000-byte name storage compare all bytes; ordered callbacks also
retain whole manager/record snapshots. Virtual mutations, clustered wrap,
zero/null/missing keys, state0/state4/deferred-release, list membership,
owned/borrowed names and fault-after-cleanup branches are included.

AssetRecordLifecycleServices requires actual vf25/vf24/vf6 identities and
callbacks, state4 FinishRelease295f610, real name release and actual profile
TLS3134290/31342b0/31342d0. These services are controlled ONLY in the original
proof; no default profile or runtime lifetime provider is inserted. Original
firstcall profile-purpose string compared by authored content, retaining all
other identities/state. Lead owns Msm2ActorResources/Game binding and actual
Create/Place; anim owns reached component registry. No realActor/live/Feel
promotion and no deferred Euphoria/ragdoll expansion. Evidence
`data/scratch/physics-runtime/resource-lifecycle/{source.json,build.json,
complete.json,record.log}`; sole checker finished, no own game/input locks.

## 2026-10-04 22:11 — reached normal Scratch and main-thread selector

Lead21:47 actual ComponentRegistry BuildTypes dependency: new
`msm2/scratch.h` and `port/settings/scratch.cpp` preserve borrowed Header38,
Scope10, Construct3132eb0, Initialize3132ed0, Allocate3132ba0, BeginScope2af35f0,
EndScope2af3660 and AllocateCurrent2af4490. Native alignment uses signed64
comparison with minimum u32; front/back/capacity arithmetic retains wrapped
u64/u32 stores and no-write/rejection flags. Debug allocation reuses canonical
DecommitMemoryPages3134020/CommitMemoryPages3133f50, retains held page/mask/base,
reloads actual837c948 after provider, ignores native page-call results and
preserves header/diagnostic mutations. Scope stores and rereads preserve
header aliasing and debug restore rounding. Initializer owns no pages;
31330d0 lifetime is an empty native leaf, so caller owns backing release.
No new linear/pool/page implementation or guessed destructor.

Lead22:01 main-thread registration/query dependency: MainThreadState borrows
actual a018c94 counter/a018c98 mainIndex/TLS+b0 currentIndex. RegisterMainThread
3083b80 reads TLS first; zero takes prior sequential atomic XADD counter,
stores TLS then mainIndex. Nonzero registration preserves counter. Query
30838d0 compares actual TLS/mainIndex only. No OS-ID substitution, chosen
identity, implicit registration or worker table/default fallback. Lead owns
actual host-thread TLS and installed cold counter1/mainIndexFFFFFFFF/TLS0,
configured2af3fa0 Scratch budget/debug/backing and runtime selection services.

Core1170/fix6beb published26f619f2a: Linux/Windows +native/portable2/2PASS13.05s,
each120256 roots/839919 whole-header/payload/order/result/fault checks0,
7900339102 bytes;11837 page calls/61920 selector boundaries/292 native DIV.
Initial diagnostic fixture keyword was wrong; corrected to exact installed
837c9d8 format identity, no production/source changes. Failed13b log retained.
Main-thread addendum b068c2f68 published78aaa6795: Linux/Windows+4/4PASS13.98s,
new native/portable each61024 roots/610247 checks0/298286099 bytes, cold
installed1/FFFFFFFF/0 exact. OriginalGS/TLS→registration/query→main/worker
scope→allocation composition intact; zero/repeated/wrapped/aliased identity
inputs, wholeTLS/TEB/globals/header/scope/backing compared. Seven composed
original bodies checked intact; union with core has10 unique bodies. Core
old120256 roots/839919 checks0/292DIV retained on same pin. Initial addendum
headcheck rejected ambiguous test callback after new query overload; explicit
MSABI callback type fixed fixture only, all inputs/RNG unchanged.

`tests/actor/scratch_oracle.cpp` and `scratch_thread_oracle.cpp` execute original
parents rather than mirrored expected calculations. Thread selector/OS page
responses controlled ONLY in core proof; original main registration/query
is unpatched in second proof, worker boundary explicit. Actual runtime backing,
thread ownership and required page failure diagnostics remain lead-bound.
Anim owns installed ComponentRegistry/Place consumer, now already positive
with native scratch selector controlled only in its proof. Lead next confirming
run is real configuredScratch→ComponentRegistry→Place; no Actor/live/Feel
claim from these allocator checks. No later Euphoria/ragdoll expansion.
Evidence `data/scratch/physics-runtime/{scratch,scratch-thread}`: source manifests,
shared-build fingerprints, exact original/portable logs, complete.json and
runtime-contract.json. Sole watchers finished, no own games/input/GPU locks.

## 2026-10-04 22:59 — reached loaded-buffer validation, queue and failure gates

Lead22:33 actual pending→Place dependency delivered in new
`port/actor/resource_loading.cpp` with additive `msm2/actor.h` APIs:
PrepareAssetData3099e70, LoadAssetRecord295f9e0, QueueAssetRecord295f4f0,
FailAssetRecord2960500 and complete ParentAssetRecord295bb30 /
AssetOriginDescription295bb70 helpers. Existing resource, UID, bitmap, name,
loader and Game consumers stay with their owners.

DAT1 preparation preserves native magic/endian mutation order, live u16
section/relocation reads, full owned-buffer writes and self-modifying
relocation entries. It adds no selected version/type/bounds/loader answer.
Load uses context+28→buffer, invokes actual vf22 identity, retains its raw
u8 result (including 2/80/ff), packs buffer<<16 with post-callback low16,
reloads live vf23 and forwards the full result byte, then returns4/5.
Queue preserves held state/capacity, signed wrapped bounds, full64 stride,
u16 sentinel and counter-alias reload after the queue write. Failure holds
the name before vf17, forwards incoming R8 index, saves48 bytes after that
virtual, uses live force/held warning flags and exact reason1/2/3 gates,
reloads virtuals/parent/origin and restores only those48 bytes at the end.

Actual Actor vtable is5d20f70 from constructor24ecdf, vf21=295f9e0,
vf22=28a73a0→PlaceActorAsset28a6e30 flags0 and vf23=29616e0 RET0. Initial
source audit mistakenly treated interior5d20fc0 as the table base; corrected
on board before edits and retained an independent whole actual-table guard.
R8 in failure2960500 is forwarded implicitly to vf17=2960290, not unused.
Failure constants borrow installed5d29e38/ec0/e48/e80/f20/f48 strings; real
vf17/28/29, Report2961da0 and logger307e3b0 providers remain mandatory.

Initial c684 implementation published e2bb6eeb8; all480k comparisons reached
the final coverage guard, which failed because state/capacity sampling was
correlated and admitted no secondary queue. Preserved all48k inputs/RNG and
appended256 explicit secondary cases plus two actual installed BODY inputs;
no production/source changes. Failed log/build/source retained under
`resource-loading/coverage-e2bb6eeb8`. Final1960d4f2c published
e27bffe14d75dd8f92e024d41caf3aa180aca6cb: Linux/Windows headcheck and
native/portable2/2PASS1.14s. Each48258 original calls/482576 whole-state,
payload, result and ordered-callback checks0,1131154672 compared bytes;
4267 loaded/3733 rejected,33544 callbacks,2000 original vf17 queue/status
compositions,1790 primary/256 secondary writes and1084 alias fixture cases.
Two installed Peter/Miles BODY buffers total34032 bytes compare exactly;
they have0 authored relocations, so positive endian/header/next-entry
relocation coverage is controlled. Nine original bodies plus actual Actor
vtable guarded unchanged. No copied expected algorithm or patched parent.

NEW `tests/actor/asset_load_oracle.cpp` compares saved/restored full manager,
records, payload, queue, context, names and flags plus ordered whole-state
callback snapshots. Placement/failure virtual and diagnostic responses are
controlled ONLY in proof; original2960290 is executed intact as an explicit
vf17 provider in2000 chains. Lead owns actual resource completion/loader,
Place and Game; vehicle owns actual AssetHeap backing. No loadedActor,
live physics or Feel claim and player ragdoll remains OPEN. Evidence:
`data/scratch/physics-runtime/resource-loading/{source.json,build.json,
complete.json,loading.log,runtime-contract.json}`; no own jobs/game/input
locks. Offer only next concrete reached initializer/physics/provider gap.

## 2026-10-04 23:19 — actual completion parent and persistent loaded-state producer

Lead22:59 observed next dependency after the loaded-buffer proof: successful
vf21 returns4 but real persistent status4 is written by29606f0 HandleLoad
through2960330, not LoadAssetRecord. New `port/actor/resource_completion.cpp`
plus additive `msm2/actor.h` APIs HandleAssetLoad, CompleteAssetRecord and
CopyAssetLoadJob295f260 preserve the complete native parent. Original source
295f260 is a field-by-field0xb0 copy, with untouched byte23 and four ordered
16+8-byte chunks; caller can alias source/destination, so no whole memcpy.

HandleAssetLoad computes record from actual signed job+1c/manager stride,
holds/reloads names/profile state, checks job+22 special handling and actual
asset IDs, preserves already-loaded reloading return0, and saturates active
u16 count. Stale/disabled-reload paths retain actual job-release virtuals and
priority/flags order. Reload saves48 bytes, clears owned-name bit before
vf24(force1), tests actual vf32 to restore the record conditionally, releases
current packed backing via vf6, then resets the native fields. Successful
load holds job+21 flags before vf21, updates only packed low6 bits, routes
result4 to actual completion, result3 to pending queue or failure when full,
and other result bytes to vf17+job release. Pending copy preserves queue
metadata, borrowed stream rows/live count and source/destination aliasing.
Unsuccessful load invokes the checked FailAssetRecord with original index
and reason, then releases the job. Final flag/profile restoration retains
callback mutation and no-write edges.

CompleteAssetRecord is the actual2960330 producer: increments generation
byte, writes state4, appends finished u16 index when admitted, invokes actual
manager+b0 callback only when requested, then rereads priority pointer and
updates native flags. It does not supply a loader/job answer. New services
require actual vf5/8/19/21/24/32/6 and notify identities, actual profile TLS,
existing failure diagnostics, live c142f49/c142f4a/c1431c1 and six installed
profile purposes5d29cb0/cd0/d10/d60/d98/dc8. Lead retains normal Acquire,
archive/backing/Place/runtime orchestration; all providers remain explicit.

c5f5067d8 published17a3890f0eb4d19208ca06bbe58125926d50e388. Linux/Windows
headcheck +new native/portable2 and retained load2 shared4/4PASS2.81s. Each
new variant36000 intact original calls/360012 whole-header, records, jobs,
backing, payload, names, flags, profile and ordered-callback checks0,
1376064000 bytes;11737 consumed/263 deferred,3107 loaded/972 pending/6213
failed,10034 notifications,1509 original loaded-buffer chains and140272
profile/virtual events. Eleven original source bodies plus actual Actor
vtable guarded unchanged. Original29606f0→2960330/295f260 and
vf21→295f9e0→3099e70 plus2960500→2960290 are retained; only declared virtual,
profile and diagnostic providers controlled. Direct copy overlap and
completion counter aliases also compare; native pending third row mutates
its own count, conditional reload restoration and callback-switched pointers
are included. Old loading482576 checks0 per variant and actual twoBODY
34032-byte checks retained unchanged. CMake peer model targets preserved.

No actual loadedActor/live physics/Feel claim. The source/API is ready for
lead's real completion→Place consumer; actual jobs, vf callbacks and backing
must be bound. Evidence `data/scratch/physics-runtime/resource-completion/
{source.json,build.json,complete.json,completion.log,runtime-contract.json}`.
No own jobs/game/input/GPU locks. Euphoria/explosion WIP preserved and
player ragdoll OPEN; next work only a concretely reached provider failure.


## 2026-10-04 23:42 — reached Model GPU allocation/cache parent

Lead23:24/renderer23:22 transferred the CPU parent31d26a0 reached by native
buffer realization2cd0b70 during actual BODY Model startup. New canonical
`msm2/gpu_allocation.h` and `port/actor/gpu_allocation.cpp` expose
AllocateGpuResource and its complete31d34e0 SelectPoolClass. Renderer retains
native buffer/view lifecycle, descriptors, physical Vulkan resources and
Msm2GraphicsResources; no direct storage allocation replaces pool policy.

Entry order is owner, optional20B heap properties, heapFlags inR8,
56B resource descriptor inR9, initialState in stack argument5, clear in6,
explicit class in7 and options in8. The parent captures descriptor with
clone Alignment0, preserves default/actual heap properties, invokes actual
device vf25 allocationInfo for textures and consumes its returned pointer.
Buffers use original width and64KiB alignment. Native unsigned rounding/DIV
fault and wrapping budget arithmetic remain in order. The19 native class
counts and pointer rows stay live in the actual owner; no fixture seed,
empty-cache initialization or default provider is part of the API.

Pool scan skips null/unsupported mode/class, compares actual live20B heap
properties, and for mode1 tests clear/state/heap flags and original relevant
descriptor fields. Capacity/alignment and allocator vf2(rawAL) follow native
order; rejected callbacks can change descriptors and loop counts. A matched
pool uses TryEnter or Enter according to options.bit0; failed try returnsNULL.
31cf450 failure unlocks then returnsNULL without retrying or falling back.
Cached success marks allocation+6a using pool loop index, not resource state.
If no pool is admitted, native budget gates may change heap type1 to custom4
with CPUPageProperty/MemoryPoolPreference1, then31d1c90 followed by31d17a0 only
onNULL. Second child sees mutations to the local descriptor/heap from first.

All lower children31cf450/31d1c90/31d17a0, device allocation-info/allocator
queries, real locks and actual owner/cache initialization remain mandatory
services. Proof controls these boundaries only; no actual Vulkan/loadedActor/
playable/Feel claim. Source/signatures and persistent layouts are recorded in
`data/scratch/physics-runtime/gpu-allocation/runtime-contract.json`.

First published262cd2fa6 trial2 matched callback order/return but differed
allocation marker. Original31d2aae shifts by loop R14d; corrected actual port,
kept all fixture inputs/RNG and failed log/source pin. Updated288b72c45
native/portable2PASS, then semantic ABI labels corrected without argument or
behavior change. Final18e21500cb681aa45480ce009c5277432007081f Linux/Windows
headcheck +shared2/2PASS0.84s. Each variant40000 original roots (16000 selector,
24000 fullparent),208000 whole-state/payload/order/result/fault checks0,
225792000 state bytes,21739 successful returns and141 native DIV faults. Two
full original bodies guarded unchanged; paired boundary call counts include
36000 info/49162 allocator queries/29568 pooled attempts/18150 placed and
13698 committed fallback calls. Live count growth, original descriptor changes,
nonzero rawAL/lock returns, inherited allocation marker bits and budget wrap
cases compare. Full final source hashes/pin in build.json, results allocation.log;
failed-cache-bit-262cd.{log,json} retained. No own jobs/game/input/GPU locks.

The API removes this parent translation gap for Renderer binding. Normal lower
allocation/resource services remain next required calls; defer any descendant
until the integrated owner names it. Euphoria/explosion WIP preserved, player
ragdoll OPEN.


## 2026-10-05 00:06 — reached pending Actor file-request producer

Lead23:51 transferred FileSystem2a42210 after the normal Actor manager submit
reached this request boundary. Target is actual pending queue→loaded bytes→
Place/completion→real Actor in the standalone session. New canonical
`msm2/asset_load_request.h` and `port/actor/resource_request.cpp` own this
complete1209B CPU parent only; Lead retains manager/worker/runtime consumers.
Existing ArchiveLanguageState primary/secondary references are borrowed,
with separate actual request localization identity bb8ef60 (not BD0EF80).
Scratch scopes/allocator, commit buffer, cached clock and live workers remain
mandatory services, without loaded-state/result/admission defaults.

The56B caller request carries five pointers, three u16 counts, priority and
flags. Parent counts/groups then allocates and packs transient IDs/8B requests/
consumer indices/consumers; live counts and pointers are reread after external
allocation calls. Original initializes exactly one bucket and submits exactly
one bucket; nonzero worker selector accesses uninitialized native local storage,
so the port reports an explicit stop when it reaches that access. It does not
choose worker0. Source2a42499 tests bucket+3, the high byte of initialized type2,
not primary-language byte+1. Therefore its optional metadata pointer staysNULL
and its copy length stays0 even when actual language is odd. All six Copy calls,
including NULL/0, retain original order.

Reservation takes saved payload/extra byte sizes, Copy precedes sequence and
priority reads, signed QPC conversion precedes cached frequency lookup, and
header extra count/flags are reread after clock callbacks. Commit uses held
reservation size; worker pointer/vf19 callback are read after Commit. Actual
callback identities, source zero-copy behavior, wrapping sequence and raw
seconds are preserved. Native return1 means submitted, not loaded/completed;
real worker/backing/Place providers are still required.

Published55bed2d782b6685c5aab0fdb5fb205767e7afc2a Linux/Windows headcheck and new
asset_load_request_oracle/asset_load_request_portable2/2PASS1.45s. Each variant
24000 intact calls/216000 state-payload-order-result checks0/498048000 compared
state bytes;728 empty requests and11944 odd primary-language inputs. Paired
calls46544 submissions/notifications,62362 zero-length copies,21568 actual
cached-frequency queries,5309 alias cases and47074 callback mutations. Five
full original body guards (request/two language leaves/frequency/CRT jump)
stay intact. Wine memcpy and original cached frequency execute independently;
only declared Scratch/OS counter-frequency/commit/worker boundaries are controlled.
Negative nonzero-bucket stop also passes. Actual provider binding and loaded
Actor/Feel remain unproven; player ragdoll OPEN and Euphoria/explosion WIP preserved.

Evidence `data/scratch/physics-runtime/asset-load-request/{source.json,build.json,
request.log,complete.json,runtime-contract.json}`. New checker initially retained
the previous output directory string: new result metadata were moved to the
correct directory, prior GPU log stayed intact and its original18e215 source/pin
metadata were restored. Corrected checker recorded; no numerical rerun.
API/mandatory-boundary handoff posted to Lead00:05. No own jobs/game/input/GPU locks.
