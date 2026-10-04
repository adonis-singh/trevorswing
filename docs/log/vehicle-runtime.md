# Vehicle runtime

Current owner of standalone vehicles and DRIVING1 since the ten-owner migration. Historical
ports/evidence remain in docs/log/engine-vehicle.md; imported engine-vehicle worktree was clean.
No inherited vehicle/handling jobs were alive at resumption. engine-ambient transferred ownership
on the board at 20:03, with no code WIP. Standalone Peter/Miles only; Phase 1 keeps Trevor.

## 2026-10-03 20:08 — native model handling setup

- Shared 5e9368837 Linux/Windows headcheck PASS. model_handling_oracle: 200000 randomized
  cases/1200000 checks/0 differences against original 1337d50 and 134b400, including all
  model/handling/subhandling/list bytes and all 23 class statistic records. Covers empty/null
  subhandling entries, flying types 1/2, boat, car flags, special model match/miss, signed finite
  and special float words. Invalid class IDs retain the native caller precondition.
- Native .data 4713cc0 is cbb2be0e, model trailers. 1337d50 looks up model+4b8 in handling
  list4359470, updates class statistics471da34, calls134b400 to write handling+140, then sets
  matching model handling COMz=-1 and first subtype7 spring=-36/damping=30. Static XML is correct.
- Installed cache827 records: original/port whole-state/statistics1654 checks/0; applying the
  same native setup changes compared live handling826/827 ->827/827. Nonweapon subhandling
 2315/2315 matches;125 weapon bodies remain excluded (previous checker counted these as passes).
  Live comparison still excludes pointer slots and runtime+140 like the existing importer oracle;
  random/native comparison does include+140. The imported-record fixture supplies a synthetic
  model/class and matching trailers hash for TRAILER; it is not full model-streaming verification.
- Oracle executes native subtype getters and the installed Wine sqrtf. First shared attempt faulted
  in Wine's GS:30 access on negative sqrt inputs; initializing the oracle TEB fixed it. Port unchanged.
- API tse/vehicle_handling.h expects boot-owned handling/class globals and caller stack. Not yet
  connected to model streaming/Game; boot has not returned. No drive/render/Feel claim.
- Logs: data/scratch/vehicle-runtime/handling/{shared-check,oracle}.log, native baseline in
  data/scratch/engine-ambient/boot/handling-audit.log. Commit4e8e8236 plus oracle thread fix574d3658.

Next: driving-task AA pre16d7130 needs the pending fresh TLS+5c0/timer/vehicle/xform capture.
AD frame16d5bf0's recorded path skips MoVE1634bd0; do not label that helper implemented.
Retarget is already ported; native task/seat/MoVE/IK timing and Game/world boot remain required.

## 2026-10-03 20:32 — driving replay and native CRT memory

- ProcessControl's retained veh-traffic-1 failures (frames445/484/764, vector fourth lane)
  reproduced on shared5e9368837. Native1093210 copies16 bytes from1050b60's 12-byte local;
  its fourth lane is prior stack contents. GDB watch identified the memory-copy callee's
  saved RSI/RDI as the last writer, not a physics arithmetic difference. Installed
  vcruntime140 forwards memcpy/memmove/memset to UCRT; the replay's host-C++ shim and
  lifted byte-only helper do not preserve the same native register/stack effects.
- Added portable native_memory.h for installed Wine UCRT17160 (memcpy/memmove) and5e520
  (memset), plus independent native trampoline checking all16 GPRs,16 XMMs, complete
  caller stack and data arena. Shared74f15deea Linux/Windows PASS; crt_memory_oracle
  300000 calls/10200000 checks/0, lengths0..4096, alignments/overlaps/stack sources.
  This commit alone does not switch runtime call sites. engine-ambient owns runtime.h/
  lift.py integration; vehicle relift and native oracle import rebinding follow that.
  Logs:data/scratch/vehicle-runtime/memory. Source watch:data/scratch/vehicle-runtime/control.
- Harness driving-task-tls-1003:987 frames/7909 paired callbacks, allocator TLS+5c0,
  timer and vehicle inputs,997 compose jobs. Snapshot114 pages/0 unreadable; second
  native round requires0 missing heap/data pages. Pinned sharedac08efe98, all8 native
  callbacks replayed. AApre990 calls now completes without allocation faults but390
  recorded mismatches remain; AAsignals741/990 recorded failures remain. AAframe985,
  ADpre990, both post990 each, ADsignals989, ADframe985 match native recorded memory
  and captured returns where supported. Old ports' AAframe/ADpre stop at newly reached
  branches; other four existing ports15836 checks/0. All failures remain explicit.
- Complete fresh native traces:AAframe911 instructions,ADpre533,AApre3809/25 indirect
  targets,ADframe9 instructions. Extended frame translation with union of old/new
  traces, including1034630 reset; queued4ae65fd05. Added AApre16d7130 observed tree
  (103 functions) and replay/API entry; queuedf9fa4b482, syntaxPASS. Shared numerical
  replay pending. ADframe still skips real MoVE1634bd0: no dummy callback added.
- No new game/render/Feel claim. Harness owns next capture; entry/exit boundaries
  must be located before requesting a natural Y-entry/exit take. Generic MoVE/compose
  stays anim-blend; driving bridge stays vehicle-runtime.

- Shared e480ecfac follow-up: expanded AAframe/ADpre plus fresh AApre total4954
  calls/19816 port-native checks/0. Both frame callbacks on fresh capture1975
  calls/5925 native-recorded checks/0; old capture's997 known recorded failures
  retained, its port-native7956/0 unchanged. Fresh AApre990/3960 port-native checks0,
  native-recorded390 failures remain. Existing CRT rand input is absent from this
  spec (16d7a61 writes task+2e0); handed to harness for the next natural take, not
  seeded from output. Entry/exit native boundaries located in vehicles.md.

- Extended CRT oracle with destinations overwriting native saved RSI/RDI slots.
  Before fix30000 calls/1655 mismatches; native POP reads now observe copied bytes.
  Shared50f78e074 crt_memory_oracle300000 calls/10200000 checks0, Linux/WindowsPASS.
  Added native_memory.h to plugin snapshot manifest (queuedb4e0115be) after runtime
  integration4a9dc4354 was rejected by Windows snapshot's missing dependency.
- Input audit confirms fresh vehicle+14c0=13f2fc30 while the late memory snapshot's
  [vehicle+50]+50 is null at all sampled frames35..1000. Native dd0700/eb6ea0 loses
  the live velocity source; harness ACK next-natural v50/col100/400 +AApreCRT40.
  This identifies missing inputs, not a retroactive correction of recorded outputs.

## 2026-10-03 21:18 — complete CRT call paths and native entry construction

- Shared31fd487279 full veh-traffic-1 ProcessControl:4179 port/native checks0; the
  former3 vector fourth-lane differences are fixed. Runtime CRT integration, native
  UCRT exports and vehicle/traffic/simulator relifts must all be present; replacing
  only the vehicle units kept the3 differences. Native/recorded10345 checks/383
  failures remain from the existing snapshot and hosted-reference boundaries.
- The pinned eight-hook job also completes ProcessPhysics10599/0, integrator2859/0
  and probe14556/0 port/native checks so far. Recorded failures485/846/167 remain;
  uncovered native paths/pages are still reported. Remaining hooks are running.
  Logs:data/scratch/vehicle-runtime/control/shared; the single pin is in build.txt.
- Explicit2479f10 std::memcpy in the integrator recipe bypassed automatic CRT
  generation. Removed the override; generated native thunk uses liftCrtMemmove at
  the actual entry RSP. Shared556280164 Linux/Windows PASS. Full integrator replay
  of this correction is queued separately with the entry API check below.
- constructEnterTask reuses boot's existing164b4b0/165bf20 translations and native
  reference registration. Caller owns the aligned0x280-byte task, native stack and
  parameters; the wrapper supplies exact argument5..9 slots+28..48 and returns RAX.
  Scheduling/owning-ped assignment remain separate native boundaries. The two float
  slots retain scalar6/scalar7 names until their semantic roles are resolved.
- Development100000 null vehicle/reference constructors:300000 return, guarded
  whole-task and input checks0, using the original unmodified native constructor.
  Queued806658e7a; shared target check is running in vehicle-entry-check. Non-null
  reference registration requires boot-created registry state and is not tested by
  this fixture. Entry/exit lifecycle, native MoVE/IK and Game driving remain open.
- world-population owns the approved narrow vehicle_physics_replay.cpp fixture/scope
  change together with its TrafficServices API. Native driving's own reference and
  critical-section shortcuts also require full-register service bindings; coordination
  is pending. No new game/render/Feel or whole-session verification claim.

## 2026-10-03 21:57 — shared complete vehicle and required-service driving checks

- Pinned31fd487279 all8 veh-traffic-1 hooks complete:control4179,physics10599,
  integrate2859,probe14556,probe-prep18267,contact4854,post5451,post2 8640 port/native
  checks,69405 total/0. Native/recorded100896 checks/3269 failures remain (383,485,
  846,167,0,51,0,1337 respectively); no whole-session verification. Probe-prep6089
  calls needed a longer budget:120s GDB showed2838 completed, stopped in host munmap;
  final native/recorded6089/0 and port/native18267/0. Its GDB wrapper exits1 because
  a post-exit backtrace has no stack; inferior completed normally and both verdicts
  are explicit. Logs:control/shared plus control/probe-prep-complete.log.
- Corrected explicit integrator CRT recipe shared089806956:full integrator2859/0,
  recorded10483/846 failures retained. Same build4 vehicle oraclesPASS.
- Sharedff1203a32 integrates native driving reference/lock/query services via
  CallTrafficService; controlled fixture behavior stays in tests. All7 fresh
  driving-task-tls-1003 callbacks6924 calls/27696 port/native checks0; fresh
  native/recorded20772 checks/1131 failures(AApre390,AAsignals741). Old two frame
  callbacks add7956 port/native checks0 and3978 recorded checks/997 failures.
  Combined35652 port/native0; no missing .data/heap pages on the fresh take.
  Missing live collider and AApre CRT inputs remain next-natural capture requests;
  ADframe's9-instruction captured path does not implement MoVE.
- Same shared build entry oracle100000 constructors/400000 checks0 includes actual
  native33f90/1e700f0 registration, null/present/same entities, existing heads and
  random encoded reference-pool keys. Whole guarded task,input,entities,pool and
  node storage compare; no constructor callees patched. Linux/WindowsPASS and
 4/4 entry/driving/model-handling/CRT oraclesPASS. The actual boot-created registry,
  task scheduler/owning ped and native entry/exit lifecycle remain unhosted.
- Evidence:driving/services-shared/build.txt pins ff1203a32; all9 replay logs and
 4-oracle log there. No vehicle jobs or games remain. Entry cleanup165c0a0/165c1b0
  currently reuses existing traffic162b9d0/cd3dc0 full-CPU exports, without duplicating
  their ports. Development constructor→release comparison exposes native manager
  slot1/2 and deferred release missing paths in existing162ca90; this gap is explicit
  and handed to world-population. No cleanup completion claim yet.

## 2026-10-03 22:42 — native entry callbacks and object lifecycle

- Native enter constructor164b4b0/release165c0a0+165c1b0 and exit constructor1647000/
  release16f7b50(flags0) use caller allocations, the actual native reference registry
  and required runtime services. Native exit config query4c160 is retained, including
  absent/inactive/type-mismatch defaults and bucket chains. Existing traffic clip-manager
  162b9d0/162ca90 uncovered states were extended through approved narrow ownership;
  the two functions and recipes were returned to world-population after publication.
- Shared60d01dc4e:100000 enter/release/exit/release cases,1600000 return,guarded-task,
  unchanged-input,registry and config comparisons0;4/4 entry/driving/model/CRT oraclesPASS,
  Linux/WindowsPASS. Counts>1 retain resource/clip last-owner virtual deletion as an
  untested required service; the fixture does not manufacture a boot-created runtime pool.
  Earlier shared2542b5073 entry/release/exit was1.2M/0, with7TLS callbacks27696/0 and
  vehicle-control4179/0 retaining their recorded-input failures. Logs:entry/cleanup/shared
  and entry/exit-release-shared. No scheduler/native entry-exit gameplay claim.
- Harness exit-history-1003 has4 entry callbacks861calls; offline snapshot195pages0
  unreadable, no missing heap/.data pages. Translated133 observed functions reuse the
  existing exported16156b0/16157e0 MoVE queries, with required allocator/reference/
  lock/CRT services. Shared37e161a20 all4 entry callbacks3444 state+return checks0,
  both translation/native and native/recorded. Native1670b10 does reach1634bd0 MoVE;
  this is captured-branch coverage, not completed native clip composition/IK hosting.
- Five other driving callbacks8416 translation/native checks0 on the new take.
  AApre and AAsignals exposed uncovered4d7665/eb6ee0 branches in the existing recipes;
  native trace421calls each identifies3983/1605 instructions and25/6 indirect targets.
  Original/recorded retains3 AApre failures (frame485 CRT+1c/TLS+634/task fields) and1
  signals failure(frame553task+274); these are explicit unresolved input/history gaps.
  Old traces retained, new trace union regenerated only existing AApre/signals units;
  syntaxPASS, queued5befc483e. One-pin20-callback shared regression pending.
- Harness actual native64-history input/exit investigation is separate; saved Y edges
  in exit-history-1003 never reached any of the3 exit callbacks. No forced TASK_LEAVE,
  standalone scheduler/seat/physics/Game or Feel claim. Evidence:driving/{exit-history,
  history-shared} and entry/recorded/shared; board claims/ownership transfers retained.

## 2026-10-03 23:35 — complete control history and boot callback bindings

- Shared2b7a8a560:20 callbacks (11 exit-history,7 older TLS,2 older clock)
  50880 translation/native comparisons0. Recorded fresh4 and older2128 differences
  remain failures. Shared4c2ed9775 native exit decision164fa10 has421 calls/1684
  state+EAX comparisons0 and842 native/recorded comparisons0; its12 fresh callback
  suite is16912 translation/native comparisons0, with4 recorded differences.
- Native CControl update6d58b0 and held query6d6340 now have one whole translation
  in vehicle/control.cpp; entry/exit reuse its export. Caller supplies the actual
  0x48-byte channel, optional64*0x14 history, sample phase/time and query options.
  Native+portable oracle retains200000 updates/queries and1000000 comparisons0,
  including wrap/null-history/unchanged-phase/positive query edges. No device state
  or clocks are synthesized. The first shared recording replay failed because its
  new live-image pointer arguments and post-output reads were not mapped consistently;
  corrected RCX/R9 pointer ABI and mapped output reads leave recorded bytes unchanged.
- Sharedf996fe951a:14 direct callback routes and14 actual registered boot callback
  routes,24114 translation/native state+return comparisons each (48228 total),0
  differences;5/5 vehicle oraclesPASS. Each route retains16943 native/recorded
  comparisons with4 failures (AApre3,signals1). Control update1278 calls/2556
  recorded comparisons and held842 calls/842 recorded comparisons now all match.
  The225-page input snapshot is frozen and its final SHA check passes. Prior failed
  126ff673d callback-option/output-mapping run remains explicitly incomplete.
- BootVehicleBindings registers17 existing full-CPU vehicle/control/task roots in
  the existing boot dispatcher, retaining supplied native traffic services. It copies
  the actual register context and entry stack; it does not create a pool, ped, vehicle,
  scheduler or controller history. Owned GS trees now use published nativeTeb() so
  worker dispatch can supply the actual native TEB scope. Boot guests remain serialized.
  Provider composition belongs world-population; actual startup/Game driving stays open.
- Harness exit-device-history-1003 has positive native input history and natural
  exit callbacks (141pre/140post/140signals). Offline source readiness requested;
  exit callbacks and positive exit-decision branches are not yet ported. Authored
  taskentervehicle/taskexitvehicle/taskinvehicle MRFs located in installed RPFs;
  existing CodeWalker/MoVE/core compose ports will be reused. Hand/foot IK, actual
  seat/physics/Game integration and matching driving images remain unverified.
- Evidence:data/scratch/vehicle-runtime/driving/{history-shared,boot-bindings/shared},
  entry/exit-decision/shared and driving/control-history/shared (failed first replay).

## 2026-10-04 00:18 — captured device exit branches and AD frame

`exit-device-history-1003` is the harness's physical-device take: 637 frames,
24 actual Y rows, 1,202 paired native enter/exit callback records, no forced tasks.
On shared `da43b58bf8a83cabd2badb94e8038cfdce9a566d`, three exit callbacks have
421 calls / 1,684 port-versus-original and original-versus-recording checks,
zero differences. Four entry callbacks have 3,124 original-versus-recording
checks with zero differences, but the previous port reaches uncovered branches
at `1ec5cc9`, `162d4b3` and `4d7620`; the new original instruction traces extend
the existing translation without removing the older trace union.

Native AD frame `16d5bf0` has 180 recorded calls. Every captured ped is mode2,
so the native branch returns zero without evaluating MoVE. Its public API and
21st `BootVehicleBindings` root preserve that branch and retain explicit stops
for unobserved branches. `1634bd0` remains one exported MoVE body in the task
translation. No driving pose, hand/foot IK or Game driving result is claimed.

Nested exit-decision controller pre-inputs and stable, same-thread bracketing
TLS remove the release-frame disagreement; the press frame582 still differs
(native5 versus recorded1, task+144 changes0→40). Actual timed/edge query returns
match their nested recorded returns. No recorded post-state or return answer is
fed to the port. The missing current child state remains an input-gap diagnosis.
Native trace: 1,542 executed instructions / 18 indirect targets; covered relift
retains the existing negative-path corpus. Evidence:
`data/scratch/vehicle-runtime/entry/native-exit/{nested-shared,device-entry-traces}`.

The replay's portable boot path now unwinds an unobserved branch with an
exception, allowing the retained callback owner to release. The former
`siglongjmp` bypassed that owner's destructor and aborted provider teardown.
An isolated changed-unit check against the pinned shared libraries reports the
same 196 calls / 61 unobserved sites and exits1 instead of aborting134; native
recorded784/0 remains exact. Guard evidence: `native-exit/guard-dev`. Syntax and
recipe shell checks pass. Shared coverage replay is the next check.

## 2026-10-04 00:36 — complete two-corpus task dispatch replay

Sharedf9c13a8854fc3192eb88a0a908bd4ee8d07ce7df finished all64 routes:18 physical
device +14 older boundaries, each direct and registered boot. Port/original
77,248 comparisons have zero differences;5/5 oracles pass. Native snapshots190
and225pages stay SHA-identical after filling10 missing device pages,0 unreadable.
Physical entry781calls/3,124checks and exit421/1,684checks match both original
and recording on each route. AD frame180calls/720port-native+540recorded exact
is still the mode2 branch only. Unobserved-branch guard teardown now returns
normal replay failure and boot/provider teardown completes.

This is NOT full-driving verification. Physical AA pre180+signals181 original
calls fault before comparison at162d445. An unmodified original-call GDB probe
(frame465) finds task7d44d80+1a0→helper7d2e4c8, whose+10 has the noncanonical
reused snapshot word422721da41e4bc23. No task-time helper/network dump exists.
The physical AD pre has360 original/recording state-return differences; exit
decision press582 has2; the older take retains4 per route. Complete verdict
retains all zero-check fault rows as failures. Narrow current helper/network
pre/post capture is harness-owned and queued only for the next natural take.
Evidence: `entry/native-exit/covered-shared/{verdict.json,oracles.log,snapshot-check.log}`
and `entry/native-exit/network-pre.log`.

Lead and ambient acknowledged the next boundary: vehicle owns pure native
XInput ABI/services; ambient retains boot import registration and lead retains
actual SDL device/packet/rumble production. Installed game proxy and Wine
XINPUT1_4 both export ordinal2 GetState, ordinal3 SetState. SDK layout is state16,
gamepad12,vibration4 bytes; native Wine wrapper strips Guide0400, returns160
for invalid GetState arguments,1167 disconnected, and disables motor writes
while input is disabled. No input reader, packet/history synthesis or production
no-op rumble is permitted. Independent installed-DLL CPU contract check follows.

## 2026-10-04 00:42 — installed XInput ABI/service adapter

`NativeXInputServices` borrows the current actual device snapshot (connected,
enabled,16-byte raw state/packet) and requires a real motor-output callback.
The pure adapter does not read SDL, create device history, revise the packet or
edit GTA control/task state. The first wrapper-only check used a controlled read backend; the fuller correction
below covers native cached-state writes and focus suppression. Standard GetState
strips Guide0400, returns160 for null/index arguments and1167 on packet0.
Native SetState returns160 for index>=4,1167 disconnected and does not read its
4-byte vibration input or submit motors while disabled. Enabled+connected uses
the actual two16-bit motor speeds. Runtime owner/lifetime and actual SDL source
stay lead-owned; boot import configuration stays ambient-owned.

Installed GTAV proxy and Wine DLL exports independently confirm ordinal2=GetState,
3=SetState. `native_xinput_oracle` executes original Wine wrappers2080/2210 with
controlled device read/rumble/scan and OS lock/init/enable services; the wrappers
are not replaced. Native state/status/guards/motor effects:100k cases/500k checks0,
60,435 connected,33,334 disabled,19,328 invalid,5,264 null Get,40,302 Guide cases.
Packet repeats/wrap, raw signed axes, full byte triggers and reserved bits are
retained. This proves the ABI/adaptation with controlled services, not actual
hardware, rumble or standalone input consumption. Native DLL and SDK SHA metadata
are in `data/scratch/vehicle-runtime/control/xinput/source.sha256`; all14 independent
MinGW SDK size/member assertions compile. Development log `xinput/dev.log`.
The small `tse_native_xinput` target lets boot link this adapter without a
vehicle→boot→vehicle cycle. Shared build and oracle are the next check.

## 2026-10-04 00:52 — full native XInput cached-read correction

The first100k/500k controlled-wrapper oracle bound Wine5ee0 as a device read
service and did not cover its own cache/enable policy. A full original5ee0 audit
showed that it always copies16 cached bytes, including packet0/disconnected
outputs. For nonzero cached packets, Wine's focus/input-disable event suppresses
ALL16 output bytes while returning success. The adapter now preserves that
behavior; Snapshot.inputAllowed names this event and is separate from the
XInputEnable API's per-device suspend/resume state. The earlier blanket
'failure leaves output unchanged' and process-enable interpretations are retired.

The corrected oracle leaves5ee0 UNPATCHED: only OS synchronization/focus event,
controller scan and physical motor submission are controlled services. Original
2080/2210+5ee0 versus adapter100k/500k whole output/guard/status/motor checks0,
including explicit packet0 with other cached bytes, packet wrap and focus loss.
Native read paths perform22,872 actual scans. `control/xinput/dev-full.log` records
this result; earlierdev.log/shared ef7e957b5 results remain labeled as the narrower
controlled-read boundary. No hardware/rumble/current Game input claim.

Installed XInputEnable is ordinal5/1990; it iterates connected devices, invokes
suspend2d80/resume2e10 and disconnects failed resumes via2c40. Disable cancels
input polling and stops motors. The deeper leaf audit below corrects the initial
assumption that resume restores motor output. This
is not the focus event used by Get/SetState. Its platform/API handoff remains
explicit until that lifecycle has its own native proof; no fabricated global
flag is supplied. Header/source API correction is queued next for the runtime
owners before they wire the provider.

## 2026-10-04 00:58 — native Enable service order

`nativeXInputEnable(services,int32 BOOL)` now follows installed ordinal5/1990:
visit the four live handle slots in order, skip disconnected devices, suspend
for zero, resume for any nonzero, and disconnect on failed resume. Suspend,
resume and disconnect are required platform operations, not a fabricated global
input flag. Snapshot.inputAllowed remains the independent focus event. The
actual SDL owner retains polling lifetime, remembered requested motors, actual
motor output and device release; boot owns ordinal/GetProcAddress routing.

The independent installed-DLL oracle retains the original Enable1990 wrapper,
GetState2080/fullRead5ee0 and SetState2210. Controlled native device operations
mutate connection state between iterations; ordered calls, resume failures,
whole cached states and polling state match100k cases/900k checks0, including
56,333 failed resumes. This proves the ABI/wrapper and required service order,
not the underlying physical suspend/resume implementation. Native DLL service
leaf bindings remain explicit in the test. The corrected full-read-only bundle
has now passed its shared CTest; Enable's shared build follows this commit.
Evidence `control/xinput/{dev-enable.log,shared/oracle.log}`. Earlier wrapper-only
shared output remains `wrapper-shared`; it is not cited as full cached-read proof.

## 2026-10-04 01:10 — raw SDL source conversion and native backend policy

Enable's shared pin12442ab76 passes100k/900k original-wrapper checks0, including
56,333 failed resumes. The platform leaves remain required, with these installed
DLL instructions as the handoff to the actual device owner:

- Suspend2d80 invokes motor1770 with zero speeds while still active, clearing
  the requested motor cache14/16 as well as stopping output, then sets polling230
  false. SetState while suspended can cache subsequent requests without motor IO.
  Resume2e10 invokes motor1770 before setting polling true, so it does not
  immediately submit those cached speeds. It starts the real asynchronous read;
  a failure other than IO_PENDING causes the original wrapper to disconnect.
- Suspend does not change cached input. Native aborted-read path3cb4 returns
  without changing it; successful reads publish only while polling230 is true.
  Native41a9 increments the packet for every completed enabled report, including
  identical state; wrapffffffff becomes1. New open4c54 initializes a neutral
  packet1; disconnect2c97 zeros all16 cached bytes. GetState/snapshot must not
  manufacture another report or packet revision.

The existing native_xinput API now provides two pure conversion helpers for
the raw SDL axes already read by LivePad. The primary Wine SDL gamepad path
uses Y=-raw-1, so raw0 maps to-1 and the signed end points exchange exactly.
The authored HID descriptor uses signed16 full-range sticks and0..32767 triggers.
Native HID scale5560 rejects negative/out-of-range trigger values and calls
MulDiv to round to nearest when producing0..255, rather than truncating a float.
Original installed scale5560 with original installed kernelbase MulDiv, both
unpatched, passes all65,536 raw bit patterns/196,608 comparisons0. The existing
100k/900k wrapper suite still passes. Source conversion is from Wine's primary
[SDL backend](https://github.com/wine-mirror/wine/blob/master/dlls/winebus.sys/bus_sdl.c),
[HID descriptor](https://github.com/wine-mirror/wine/blob/master/dlls/winebus.sys/hid.c)
and [XInput backend](https://github.com/wine-mirror/wine/blob/master/dlls/xinput1_3/main.c);
DLL offsets and scaler/rounding are independently checked against the installed
binary. No actual SDL report/rumble or standalone driving claim follows from
this pure conversion check. Evidence:control/xinput/dev-axes.log, native.asm,
muldiv.asm and source.sha256. Lead owns the actual device producer; ambient owns
boot imports, and this oracle will also exercise that import route when published.

## 2026-10-04 01:18 — rumble capability and actual boot import routes

Full original motor1770 now remains unpatched in the existing oracle. It exits
before reading the vibration input when both authored rumble capability fields
46c/4b4 are zero. The provider snapshot therefore supplies the actual device's
rumbleCapable property; the adapter skips the4-byte read for a device without
rumble. Requested motor cache14/16, inactive polling and unchanged-request gates
are compared against original1770. Only HID report packing/output services are
controlled, including failed output submissions; native SetState still returns0.
No-cap NULL vibration input is now exercised. Underlying real motor IO is not
claimed by this check.

The SAME device fixture additionally traverses published boot imports5121f9c
and5121fa4 via runImportCallback/setXInputServices, against original DLL Get/Set.
Random high32 RCX bits are ignored; RAX is zero-extended; whole output/input
guards, native guest stack and callee-preserved registers remain intact. The
retained provider rejects removal/replacement while active, releases on a query
exception, and explicitly rejects missing-provider Get/Set calls. Development
check100k/1M native state/status/motor/Enable comparisons0,800001 boot route
checks0,5 lifetime checks0, and65536 raw axes/196608 original scaler checks0.
This uses the two changed owned translation units with pin814f1c5bc boot libs;
it is a development check, pending one committed shared build.

An initial development link mistakenly combined the enlarged24-byte Snapshot
with the old20-byte native_xinput library and failed its stack guard in Enable.
Both changed units must be rebuilt together. The correctly paired development
link passes; the failed log is retained as dev-boot-gdb.log and is not reported
as a runtime failure or pass. Evidence:control/xinput/dev-{backend,boot}.log.
Raw-helper prior shared pina0392b829 passes100k/900k plus196608 checks0. Actual
SDL producer/packet completion parity remains lead-owned; boot return, vehicle
task scheduling, composed pose/IK and standalone driving remain open.

Shared8754a40cf now passes the complete XInput CTest:100k/1M original wrapper,
cached-state/motor/Enable checks0,800001 actual boot import route checks0,
5 lifetime checks0 and196608 raw-axis checks0; Linux/Windows headcheck passes.
Shared evidence:control/xinput/boot-shared/{build.txt,ctest.log,oracle.log}.

## 2026-10-04 01:26 — complete AD frame wrapper

Native16d5bf0 has twelve instructions. For ped+1090 low2bits equal2 it returns0;
other modes add158 to the task pointer, load the current float dt atG2e97274,
call the one existing1634bd0 MoVE body, then return0. Its former observed-only
translation covered only mode2. The wrapper is now translated whole in
driving_ad_frame.inc, and its former copy is removed from driving_frames.inc
in the same change. lift_driving_frames.sh regenerates both; their hashes are
unchanged on a second generation. No composition routine is copied or replaced
in runtime code; the existing entry_callbacks1634bd0 export stays canonical.

The existing driving_task_oracle retains its200k/1.2M unchanged AA/AD post checks0
and adds200k complete wrapper cases/1.8M direct+actual boot checks0. Every ped
flag byte and all four modes are covered, with raw dt bits including NaNs. The
callee alone is controlled on the original and test-link sides:150k MoVE calls
receive the actual task158 and current dt;50k mode2 cases skip it. Whole task/
ped bytes, returned value, call sequence and boot entry stack match. This is
wrapper/dispatch proof, not native pose/IK proof. The finished MoVE translation
still executes in production and requires its actual graph/solver inputs.
Development uses only the two changed owned objects with shared09b5a6805 libs;
evidence entry/ad-frame/{dev.log,dev-build.txt,generated.sha256}. Syntax includes
Windows; one committed shared build and the existing physical mode2 replay
follow the queue. No new game or driving verification is claimed.

Shared e682d9754 now passes the complete driving_task_oracle: unchanged post
200k/1.2M and new AD frame200k/1.8M direct+actual boot checks0. The frozen physical
take's180 mode2 calls remain720 port/native and540 native/recorded checks0 on
each route;190-page source SHA stays unchanged. Evidence entry/ad-frame/shared.

## 2026-10-04 01:35 — model-handling callbacks in the canonical boot binding

The existing1337d50 and134b400 translations now export full CPU entry points;
BootVehicleBindings registers both alongside the21 existing task/control roots.
The original handling bodies and mandatory traffic service boundary are reused.
No boot recipe, model streaming caller, model pool or handling input is seeded
or duplicated. The existing model_handling_oracle now invokes the actual boot
dispatcher on the same native fixtures, comparing model/handling/subtype/list/
class-stat writes, entry stack and callee-preserved registers.

Development200k cases/2.8M total checks0 includes1.6M actual boot route checks.
Installed cache3308 direct+boot checks0: raw826/827 becomes827/827 runtime
handling entries;2315/2315 nonweapon subhandling entries remain exact;125 weapon
bodies remain outside this layout comparison. This pairs only three changed
owned units with sharedb0e13bba5 libraries; committed shared verification follows.
Evidence handling/boot/{dev.log,dev-build.txt}. Native world/model startup and
scheduled driving, composed pose/IK and matching gameplay images remain open.

Shared8c9e52f0f passes driving_task,vehicle_entry,model_handling and separate
vehicle_control CTests4/4; model200k/2.8M0 incl1.6M actualboot and installed3308
checks0 as above. Linux/Windows headcheck passes. Evidence handling/boot/shared/
{build.txt,ctest.log,control.log}; native model startup remains pending.

## 2026-10-04 02:01 — required native vehicle physics services

Production physics.cpp no longer has a job-vector global or serialized enqueue,
modulefalse/reference/no-op lock and search/init substitutes. All those native
calls/imports use the existing required fullCPU TrafficServices contract, with
CALL/JMP return slots supplied by the lifter. Recording-specific behavior moves
into one test-onlyVehicleFixture, reused by direct and engine-memory replayers.
The existing db8a00 tree exports seven fullCPU physics/control/probe/contact/post
roots; f27cf0 exports its existing integrator body. The canonical vehicle binding
now registers31roots; solver/collider bodies remain the physics owner's code.
world-population's published445a/d52d VehicleAIStep(LiftCpu&) is reused by the
fixture and BootWorldFrame; no second AI body or dummy input is introduced.

Owned changed objects compile with published flags. Development links those
objects with one shared d52d62254 pin and checks50 calls per hook on all eight
veh-traffic-1 hooks, direct+actualboot:16 routes/2258 port-original comparisons0.
Original-recorded150 failures remain. A newly checked integratorRAX initially
requested nonexistent recorded post registers; now original-vs-port fullRAX is
always checked, and unavailable recorded returns are explicitly counted rather
than fabricated. The aborted pre-fix log remains dev-integrate-missing-registers.
No runtime correction or tolerance change came from that capture gap.

Replay exits1 for existing original/recorded failures; orchestration retains both
verdicts and accepts only nonempty zero-difference port/original checks for this
boundary regression, never a whole-session PASS. Raw logs with invalid import
name bytes remain untouched; summary parsing uses replacement decoding solely
to extract ASCII counters. Full committed shared eight-hook replays on both
routes follow. Evidence control/native-physics/{dev-verdict.json,dev-link-build.txt,
dev-veh*.log}. No world boot/live driving/composed pose/IK/Feel claim.

Shared71383c487 completes all eight veh-traffic-1 hooks on direct+actualboot:
16 routes/46,270 successful calls/140,716 port-original checks0; five selected
CTests and Linux/Windows headcheck pass. The 3008-page source snapshot SHA
stays exact. Original-recorded6206 failures remain, so this is the required
service/dispatch regression, not whole driving or physics verification. Both
verdicts and successful-call counts are recorded in shared/verdict.json.

## 2026-10-04 02:24 — canonical articulated integrator services

The four legacy cars-only stops at1cadef0/1cadf30/1cae5b0/1caebb0 now
forward the actual fullCPU and pushed CALL return slot through mandatory
TrafficServices. The physics owner exposed the latter three existing collider
bodies via runPedPhysics;1cadef0 already exists in the retained boot dispatcher.
No articulated body was copied or recreated. Regeneration changes only those
four call statements and command metadata; all integrator calculations remain
the same. The changed owned unit compiles with published-head flags.

The existing veh-traffic-1 car corpus does not prove articulated vehicle
execution. A committed shared direct+boot integrator regression follows; native
articulated inputs/seat/IK and actual world startup remain explicit gaps.
Evidence control/native-physics/articulated-{compile.log,build.txt,lift.log}.

## 2026-10-04 02:39 — required fragment placement services

Inherited fragment placement now uses the existing mandatory TrafficServices
for native stack probing, lock imports and the two .data placement callbacks.
The callback slots are read as real function pointers, not mistaken for IAT
slots. Serialized profiling/lock behavior remains only in the recording
oracle's BoundsFixture. The borrowed GPU address provider now restores the
previous provider on normal and exceptional exit. Regeneration also adopts
the published lifter's actual NativeTebScope GS access; resource algorithms
and observed trace union remain unchanged.

The two owned units compile/link with one shared797775952 pin. The first
original Sultan placement stops at1e7defa on unrecorded graphics-ring backing
page7f23df1f2000 BEFORE translation, so no resource-placement PASS is claimed
and the second fixture is not retried. The source dump includes MEM_PRIVATE
and game MEM_IMAGE only; the missing page's original mapping type is unknown.
No memory is fabricated to continue. Existing native GPU-address leaf still
uses the installed d3d12core DLL at its recorded base. The preserved native
stop log and disassembly are fragment/{dev-sultan.log,native-stop.asm}; source
fixtures SHA is recorded. Runtime GPU storage/complete boot remains required.

## 2026-10-04 02:52 — directly captured exit PRE TLS reader

The existing nested control-input reader accepts an outer exit-decision PRE
TLS block when the hook explicitly captures its complete0x640 bytes. Missing,
unreadable, null or short declared PRE TLS fails; neither POST nor a later
value may substitute. Older captures retain the same strict whole-call
same-frame/thread byte-identical TLS bracketing. Runtime/task logic is unchanged.

Development one changed owned reader links published libraries;25 retained
physical exit calls give100 port-native and50 native-recorded checks0. The new
vehicle-player-inputs-1004 take still lacks this direct field and stops atframe800
under the unchanged bracket guard. The harness has the next-natural directPRE
request; no new direct-TLS numeric coverage or unchanged retake is claimed.
Evidence driving/player-1004/tls-reader-*; the17 independent fresh boundaries
continue on their original a1e7fcee4 pin, after221 actual pages/0unreadable.

## 2026-10-04 03:20 — fresh player task branch coverage

The complete frozen1374-frame player take's34 baseline routes completed on one
published a1e7fcee4 pin. Fourteen of17 direct/actual-boot boundary pairs matched
the original; entryFrame1670b10, AAPre16d7130 and AASignals16e0140 reached new
native branches. Baseline82,280 port-native checks had6,424 differences;
75,724 original-recorded checks had3,304 differences. ExitDecision remains
separate because its missing stable TLS input fails the existing guard.

Short original traces at the first failing calls extend the existing entry,
driving-pre and driving-signals unions. They cover entry reference lookup,
actual allocator virtual target27d670, variable lookup misses, queue growth,
signal flags and final signal processing. No return/query/pose input substitutes
were added. The reader reports the first failing frame for each uncovered
instruction/target, allowing precise native traces instead of whole-take tracing.

Development links only the three owned changed units with ONE baseline shared
build. The complete187 entry,800 pre and801 signal calls now give7,152 port-native
checks/0 differences. Original-recorded9,552 checks still have54 differences
(pre network50, signals4); entry748/0 is recorded-exact. This is development
boundary evidence, not shared verification or playable DRIVING1. Frozen source
and221-page snapshot remain unchanged. Shared direct/boot full34 routes follow
normal publication. Logs driving/player-1004/entry-branch/{dev-*.log,first/}.

Read-only ADpre input audit finds all800 ped+50 child pointers at+48 sourced
from the late snapshot, where they are NULL. Native16d4449/16d4456 reads that
pointer then child+5c before the early-return path. The current originals differ
from recorded return/task+130; this is missing call-time input evidence, not a
proof of its exact historical value. Next-natural PRE ped50/child capture is
handed to the harness; no fabricated value or unchanged retake. Evidence
driving/player-1004/ad-input-audit.json. Held player compose remains12,342
native/lifted written words0 with0 solver commands, so hand/foot IK is unproven.

## 2026-10-04 03:25 — seated AA/AD construction

Native vtable references locate AA constructor16d6950 and AD constructor16d4100.
AA caller16d5790 allocates0x330; the AD factory16f9080 allocates0x1c0 and inlines
the same constructor. The existing vehicle construction translation now owns
these two full roots and their previously missing common18efde0 body, with
required existing boot15fb1f0 task base,15d55a0 handle defaults and actual native
reference/lock services. No existing helper is copied. BootVehicleBindings
registers33 roots. Typed APIs consume caller-owned aligned allocations, vehicle
and existing MoVE helper; owning ped, scheduling, vehicle/actor creation and
network execution are not supplied by construction.

Development links three owned changed units to ONE published build. The
unpatched original constructors vs direct/actual-boot on each native and portable
SIMD path give100k cases/1.8M return,whole guarded task,reference-registry and
stack checks0; the existing enter/release/exit/release1.6M0 remains. Null/present
vehicle and helper branches retain real reference-list insertion. No placement,
pose, IK, runtime lifecycle or Feel verification is claimed. Publication and the
shared existing entry/control/driving/model checks follow normal merge.
Evidence driving/construction/{vtable-xrefs.json,constructor-callers.json,
dev-build.txt,dev.log,portable/dev.log}. Teardown audit requires reuse of the
existing traffic task base1642ab0 before publishing an end-to-end lifetime.

## 2026-10-04 03:29 — shared fresh-task and constructor proof

Published639c7ca4c completes all34 direct/actualboot routes on the unchanged
1374-frame source and221-page snapshot:23,550 calls/88,704 port-native checks0,
75,724 original-recorded checks/3,304FAIL. Five selected native CTests and
Linux/Windows headcheck pass. Every previously uncovered fresh task branch now
runs. Entry187 and AAframe798 calls are also recorded-exact; AApre50,signals4,
ADpre1598 recorded differences per route remain. Stable exit TLS is unavailable;
next-natural ADpre ped50/child PRE schema17157 is harness-owned and queued.
The ignored report parser initially inherited the baseline directory; repaired
only that writer, then rebuilt shared/verdict.json from all34 saved logs, without
replaying or changing sources. Counts and SHA checks were independently read.

Seated construction published115f4e6cb;shared existing entry/control/driving/model
4/4PASS,100k/1.8M AA/AD direct+boot0 and old1.6M lifecycle0. Both SIMD development
paths remain exact. No live scheduler/vehicle/player/pose/IK/Feel claim. Teardown
base1642ab0 and15d5590 routing is transferred to world-population03:27, reusing
its existing f7a350 bodies. Evidence driving/{player-1004/shared,construction/shared}.

## 2026-10-04 03:34 — seated task release boundaries

Native AA16d6ea0 and AD16d4200 destructors plus their previously absent common
18efed0 body extend the existing cleanup translation. The world owner's
TaskReleaseCall1642ab0/15d5590 routes reuse existing f7a350 bodies. Reference
unregister, actual allocator, collision submit/release and last-owner virtual
destruction remain mandatory services. Caller retains the task allocation and
must remove it from the actual scheduler before teardown. Registered bindings
increase from33 to35 fullCPU roots; no task scheduler or world state is created.

One published e22f373a0 pin with three owned changed units: native and portable
each100k cases/1.4M direct+actualboot whole guarded task/reference-registry/stack
checks0. Construction1.8M0 and old enter/exit lifecycle1.6M0 remain exact. AD
tests acquire four real registered reference slots and retained resource counts.
AA uses freshly constructed state; active clip task+40, allocated AA helper+250,
last-owner deletion and pending collision owners are not covered. In particular
the shared1642ab0 active-clip branch still fails explicitly, as world owner
reported; no end-to-end lifetime/pose/IK/DRIVING1 claim is made. Original code
remains unpatched. Shared existing four native oracles follow publication.
Evidence driving/construction/teardown/{dev-build.txt,dev.log,portable/dev.log}.

## 2026-10-04 03:52 — active seated clip release coverage

Seated teardown published85424c064: existing entry/control/driving/model4/4PASS,
Linux/WindowsPASS,100k cases/1.4M release checks0. Bindings now35 fullCPU roots.
The existing entry oracle additionally covers retained task+40 clips, optional
parent references, five task modes, current/next timer branches and native
manager slots. Unmodified native1642ab0 calls162b9d0 before its residual+40
branch: all100k active clips are released, including50k parent clips. That
residual branch is not reached by these fixtures; the earlier claim that active
clips necessarily fail there was too broad. No shared task-base body changed.

Native and portable development each retain100k cases/4.8M direct+actualboot
whole task/registry/input/stack checks0, with100k native clip-count decreases.
Allocated AA helper+250, last-owner destruction, pending physics owners and
actual scheduler removal remain required. No end-to-end lifetime/IK/driving
claim. Shared fixture publication follows the normal merge path.
Evidence driving/construction/active-clip/{dev-counted.log,portable/dev.log}.

Shared f7113b015 active-clip fixture1/1PASS,100k/4.8M checks0 including100k active
clips/50k parents/100k native decreases. Linux/Windows headcheckPASS. Export of
full held compose output is a separate next step; post.bin remains emission-only.
Evidence driving/construction/active-clip/shared/{build.txt,ctest.log,status}.

## 2026-10-04 04:05 — actual held player pose into the approved driving adapter

The frozen compose_job_vehicle_player_1004 held job2057/frame2089 belongs to the
actual player ped736e18c0 and the independently audited AA/AD task chain. Game
post.bin contains emitted commands only. Existing shared1d470c75f compose_held
executes the whole command block against original handlers and exports its
checked result via --chain-out:12,342 written words/0 differences,0 stack/residue
words. Fourteen game writes outside this execution remain documented separately.
Capture hashes remain unchanged; exported composed.bin SHA256 starts5c86c3e2.

With anim-blend's04:00 acknowledgment, only existing driving_retarget.cpp gains
an actual-composed-source mode. It checks the owning completed22d6c00 command,
native layout signature,546 tag/bone map entries, all282 rotation identities,
296 hierarchy entries and846 bit-identical default translation components
against peds.tsc before consuming the original/lifted object matrices. Native
axis rows and translation row transpose into the existing Mat34 API; unused
fourth vector lanes are not treated as affine matrix elements. Native commands,
frame, matrix buffer and source bone order remain explicit; no clip lookup or
pose is invented. Generic retarget/compose/rig implementations are unchanged.

Development links ONE changed test object to ONE315757b05 shared build. Actual
held Peter and Miles each pass2 identity/controlled-turned-parent poses/86
aim/root checks0, worst0.000926deg. The turned parent checks adapter placement
math, not a recorded seat transform. Seven negatives reject pending work,
wrong handler, bone tag/order, hierarchy, default translation, nonfinite matrix
and emission-only post.bin. Existing90 stock clips each retain1530 poses/65,790
checks0 (Peter worst0.001380deg,Miles0.001417deg). No solver was present in this
hold; hand/foot IK, actual seat attachment, runtime scheduling/Game consumption
and gameplay/Feel remain open. Shared test publication follows normal merge.
Evidence driving/player-1004/composed-retarget/{export.log,source.sha256,
composed.sha256,dev-build.txt,peter.log,miles.log,negative-*.log,legacy-*.log}.
Reproduce with tse_driving_retarget CACHE --composed composed.bin 0x73bf9070
0x673ac20 0x6ffff6ca0000 anim/bonemap.tsv peter (or miles).

Shared2a262d628 held-source mode PASS for both actual native models,172 aim/root
checks0;seven bad-source cases reject. Legacy90-clip/3060-pose/131580 checks0.
Linux/Windows headcheckPASS;source and composed-image hashes unchanged. Actual
Game consumption remains blocked on boot-created GTA task/resource/world state.
Evidence driving/player-1004/composed-retarget/shared/{build.txt,peter.log,
miles.log,negative-*.log,legacy-*.log,source-check.log,composed-check.log,status}.

## 2026-10-04 04:53 — canonical seated task-state callback

World-population transferred existing16d5790's completion04:13 and acknowledged
canonicalization04:18. dd2140 retains the one native body and exports its full
CPU entry. f03890/1b64bf0 import it; their redundant16d5790/16d5b00/168cca0/e90d30
closure is removed. Only16d5790's body changes; every remaining unrelated body
matches after the import-call rename, and the other four traffic trees keep
whole-file hashes. The recipe retains all inherited trace unions and optionally
selects roots with TRAFFIC_LIFT_ROOTS; there is no second regeneration recipe.

The previously185-stopped root now has0 stops. Fifteen previously unexecuted
CALL sites require native allocator/reference/query/constructor/link providers.
AA16d6950 uses the existing vehicle constructor binding. The already traced
16d5a71 call retains the existing16d5b00 body and its explicit unseen stops.
VehicleTaskState(LiftCpu&) and drivingADState(rsp,task,state,stage) preserve the
native numeric states/stages. BootVehicleBindings adds this callback,36 roots;
no pool, scheduler, task, ped or vehicle is fabricated by the runtime.

The existing entry oracle --state mode controls only those15 external CALL
boundaries identically in native and ported runs. ONE46584cb0c published pin
plus four changed objects: native and portable each98,182 native calls/589,092
direct+actualboot return/whole-state/call-order comparisons0;25,572 controlled
calls and1,818 AA-creation caller paths. This is caller proof, not execution of
the controlled allocator/constructors or a live lifecycle. The1,818 state2,
stage1 cases remain excluded from this fixture; the old helper route still needs
the complete45-held traffic regression. Native allocation-null INT3 is untested.
Existing constructor/release/clip suite100k/4.8M0 remains exact.

First fixture mismatch compared undefined R9 at the three-argument1934e10 call:
return and state already agreed; corrected only the argument comparison. Failed
logs retained. Native disassembly shows RCX/RDX/R8 input saves; R9 is not an
argument. The installed protected executable's raw jump table was rejected;
the actual gta-re dump used by the original oracle/lifter provides states0..6.
Portable launch initially used the wrong binary filename; corrected launcher
without runtime changes. Shared36-root+45-held regression follows publication.
Evidence driving/construction/factory/{existing-body-audit.json,body-audit.json,
unchanged-check.log,dev-build.txt,dev-state*.log,portable-state.log,dev-existing.log}.

Shared bb8a6e9106 (source413cedc8e, merged1e2cd173c) passes the actual state mode:
98,182 calls/589,092 direct+boot checks0 and four existing vehicle CTests. All45
held traffic_22/23/24 calls retain45 port-native checks0 and225 checks on engine
memory0; source fingerprints remain exact. This completes the callback's shared
regression, including its existing helper's recorded path. The15 controlled
callee services and1,818 excluded helper cases in the state fixture still apply;
neither allocator-null INT3 nor live task creation is claimed. The vehicle binding
now has36 tested roots. World's transferred recipe/header edits are complete.
Evidence driving/construction/factory/shared/{build.txt,state.log,ctest.log,
traffic_22.log,traffic_23.log,traffic_24.log,verdict.json,source-check-final.log,status}.

## 2026-10-04 05:40 — repaired driving inputs and newly reached task branches

Harness confirmed ordinary vehicle-contact-inputs-1004 complete and frozen;
the serializer failure applies only to its separate incomplete contact hold.
Ordinary source has1,386 frames,413,545,596 recording bytes and4,398,744,072
memory bytes with0 skipped regions. Inspected its nine-frame sheet: Trevor
enters the Sultan, drives into the wall, exits upright and re-enters. All803
AD child pointers/flags and753 outer exit TLS blocks are actual readable PRE
inputs. TLS is0x640/1,600 bytes; an initial scratch audit used decimal640 and
was corrected without changing capture data. Existing fetch_snapshot extracts
297 late-memory pages0 unreadable; two native passes have0 missing pages.

Pinned bb8a6e9106 baseline finishes all36 direct/actualboot routes:25,306 calls,
89,460 port-native checks/6,224 failures, confined to ADpre and ExitDecision;
79,702 original-record checks/122 failures remain. Six actual original calls
extend only the existing frames/exit-decision trace unions. The already complete
133ced0 seat lookup in driving.inc is exported unchanged; both affected trees
import it, retiring their local copies. Its three existing function bodies keep
exact hashes. No controller, task input, return or post-state is substituted.

Development links only the two affected vehicle objects against that one pin.
AD first2+remaining802 calls (one overlap)3216 port-native checks0; ExitDecision
all753 calls3012/0 after tracing both contact paths at1402/1414. The first exit
attempt retained e8ff72 in those two calls (4 failures). Portable affected objects
run both complete boundaries through direct and actualboot:3,112 calls/12,448
port-native checks0. Native original exit is recorded-exact1506/0 per route;
AD802/803 calls are recorded-exact, first664 retains2 record differences.
At that first PRE, task+120 isNULL, ped+1530 is c0ccbf0, and the vehicle dump
based on task+120 is unreadable; initial vehicle state is therefore not recorded
at call time. AApre55 and signals4 MoVE-state differences per route persist.
No recorded whole-set, IK, seat placement, runtime lifecycle or Feel claim.

Portable launcher initially placed its compiler define before an env wrapper,
which rejected it before compilation. Only argument placement was corrected;
failure log retained. A board update initially named1100 instead of1402 and
counted overlapped AD calls as unique; actual logs and correction are preserved.
Shared whole-set replay follows normal publication.
Evidence driving/contact-1004/{pre-input-audit.json,first-vehicle-provenance.json,
source.sha256,snapshot.log,verdict.json,body-audit.json,trace,dev,portable}.

## 2026-10-04 06:17 — repaired task branches, complete available shared regression

Source80f842e09 merged a17f55826; shared77b8ad31aca9 matches all seven owned
source fingerprints before and after. Five vehicle CTests pass. All134 scheduled
routes finish across vehicle-contact-inputs-1004, vehicle-player-inputs-1004,
exit-device-history-1003 and exit-history-1003. Of these130 have positive port-
native comparisons:261,636 checks0,69,444 calls on those routes. The remaining
four older device-history AA vf118/vfa8 routes fault in the original at162d445
on NULL in all181/180 calls; their zero checks are coverage failures, not passes.
Old player ExitDecision has no outer PRE TLS and remains explicitly excluded.
Original-record comparisons retain211,544 checks/4,158 differences. No whole-
recorded-set verification or Feel claim. Frozen source/SHA checks remain exact.

The new contact take alone runs36 direct/actualboot routes/25,306 calls/95,684
port-native checks0;79,702 original-record checks/122 differences remain.
Actual ADchild PRE inputs cover803 calls and outer exit TLS753 full0x640-byte
blocks. ExitDecision is recorded-exact; initial AD vehicle PRE and AA MoVE-state
inputs remain gaps. Previously viewed nine-frame sheet shows Trevor entering
Sultan, driving into the plaza wall, exiting upright and re-entering.
Evidence driving/contact-1004/shared/{verdict.json,aggregate.json,ctest.log,
source-check-final.log,capture-source-check.log,vehicle-contact-inputs-1004}.

## 2026-10-04 06:17 — existing seated helper16d5b00 development extension

After world-population's ownership transfer, complete only existing canonical
16d5b00 in dd2140.inc. All1,287 functions remain; body hashes show only this
helper changed. Nine unseen stops become actual native control flow; its two
new cd4070 calls require existing fullCPU TrafficServices. The existing168cca0
query and generic cd4070 bodies retain their separate, incomplete coverage.
No extra body/root, query answer, allocator or task-base implementation is added.

Existing --state oracle now includes the1,818 previously excluded state2/stage1
cases. Actual ped query-false flag input is explicit; native168cca0 executes.
Height cases include signed zero, finite/subnormal values, infinities and NaNs;
packed flags and pointer aliases exercise both helper states. Native+portable
each100,000 calls/600,000 direct+actualboot return/whole-state/call-order checks0,
27,154 controlled external calls,1,818 AA-create callers; helper state0 reaches
667 calls and state6 reaches919. The17 callee services are controlled equally
in both runs; real scheduler/base-task, allocation-null INT3 and query-true
expansion are not claimed. Existing lifecycle mode retains100k/4.8M checks0
in each build. Development links only two owned objects against shared77b8ad31.
The first scratch validator named nonexistent include paths and failed before
compile; corrected to enumerate actual includes, all unchanged-unit hashes exact.
Shared state+five-CTest+45-held traffic regression follows normal publication.
Evidence driving/construction/helper/{body-audit.json,dev-build*.log,
native-state.log,portable-state.log,native-existing.log,portable-existing.log}.

## 2026-10-04 06:28 — seated auxiliary construction and allocated cleanup branch

Complete native16f2a10 (53 instructions) added to the existing construction
recipe/tree/API and BootVehicleBindings (37 roots). The body audit has5 old
bodies unchanged and exactly one added body; registry/lock/base implementations
remain canonical services. This initializes the0x40-byte reference/control
subobject at auxiliary allocation+0x10. Actual AA state16d9240 (full449-ins
source inspected) separately allocates0x60 bytes and initializes the surrounding
fields; that creator callback is not implemented here. There is no allocation
shortcut, new runtime heap provider, parent-state or live driving claim.

Extend the existing lifecycle oracle with50,000 acquired auxiliary objects on
100,000 retained task cases. Native ctor and reference registration remain
unmodified. Direct and actualboot calls compare whole reference/pool/helper
state, guards and result:450,000 added checks0,2,273 aliased references.
Existing AA destructor now executes its actual nonnull+250 branch, unregisters
both references and calls its required18d0 heap-free service in50,000 cases.
The service is controlled identically at the native CALL and port boundary;
its observed pointer/reference slots/vtable/call count are compared with the
whole state. Both native and portable development keep prior4.8M lifecycle
and600k state-factory comparisons0; total5.25M lifecycle checks each.

Initial fixture used boot's externalCallback for18d0, but existing internal
roots dispatch first and reached an uninitialized TLS heap. The original/native
constructor was not failing. Retained GDB trace locates that fixture-only fault.
EntryServices now observes only required18d0 and forwards every other service
to the real BootTrafficServices; no boot/runtime body changes. Development links
only owned tasks/vehicle-boot/oracle objects against shared98dae3b16 with actual
unchanged dependency hashes exact. Allocator and full owning-state creation,
last-owner/pending physics, seats/IK/Game and Feel remain open. Shared tests
follow publication. Evidence construction/auxiliary/{body-audit.json,
native-initial-gdb.log,dev-build*.log,native-lifecycle.log,portable-lifecycle.log,
native-state.log,portable-state.log,dev.status}.

Shared helper44c6e78de (source957028a82) finishes100k/600k state checks0,
five CTestsPASS and all45 held traffic22/23/24 calls45 port-native checks0
plus225 actual engine-memory checks0. Exact helper/oracle/recipe fingerprints
before/after; no held call omitted. The helper's seventeen controlled callee
boundaries, explicit query-false input and allocator-null INT3 limitation remain.
Evidence construction/helper/shared/{state.log,ctest.log,verdict.json,
source-check-final.log,status}. No live state creation or query expansion claim.

Shared auxiliarycb380ea6f (source5379da3d6) finishes five CTestsPASS and state
100k/600k0, exact six source hashes. Actual default lifecycle includes50k
auxiliary construction/450k added checks0,2273 aliases/50k required heap-free
boundaries,5.25M lifecycle comparisons0 overall. Thirty-seven vehicle fullCPU
roots checked; native+portable development agrees. Existing allocated cleanup
branch is checked with a controlled heap service; full creator and runtime heap
remain open. Evidence construction/auxiliary/shared/{ctest.log,state.log,
verdict.json,source-check-final.log,status}. All owned check jobs have finished.

## 2026-10-04 07:00 — canonical child link and real seated car composition

World-population transferred the narrow cd45e0 body/export/recipe dependency at
06:48. Complete its existing18 native instructions: three unseen stops become
native nonnull-old-child release followed by reference replacement/clear.
InstallTaskChild exports the original fullCPU boundary and BootVehicleBindings
adds its38th route. There is no separate boot body. Audit retains all1,287 dd
bodies; only cd45e0 changes, the other1,286 hashes match. The virtual destructor
at old-child vf+30 remains a required native service with the actual CALL return
slot; registry33f90/33e90 remain canonical. No base-task/scheduler/heap shortcut.

Extend the existing vehicle_entry_oracle with --child and --car. Child mode
covers null/nonnull replacement and clearing with the actual reference pool,
50k controlled old-owner releases and50k clears. Car mode invokes the original
16d5790 state2/stage0 and compares direct/actualboot calls while using actual
16d6950 AA construction, cd45e0 linking and reference registration. Only its
required allocation CALL is controlled;100k allocations retain size/context/
alignment/return-slot observations. Whole guarded task, registry, service state,
child pointer, return and stack checks agree. Native and portable development
each100k cases/600k checks0 per new mode. Existing state100k/600k0 and default
lifecycle5.25M0 remain unchanged. Only three owned units link against one pinned
sharedf951b327d build; unchanged dependency fingerprints match. Runtime allocation,
actual old-owner destruction, task activation/seats/IK/Game and Feel remain open.
Shared five-CTest/new-mode/full45-held traffic regression follows publication.
Evidence construction/child/{body-audit.json,dev-build*.log,dev.status,
native-{child,car,state,default}.log,portable-{child,car,state,default}.log}.

Read-only actual AA MoVE audit identifies native155475 as the count writer:
PRE header has bucketCount11/entryCount1, native replay inserts e4df46d5/c6a9839d
and increments to2 while recorded POST remains1. The88-byte bucket table and
16-byte linked nodes have no declared call-time PRE coverage in all1,605
nonempty AA pre/signal maps. This is an input gap, not attribution of every
remaining55/4 recorded difference. No snapshot substitution or production change.
Next-natural capture schema handed to msm2-harness, with no new take requested.
Evidence contact-1004/aa-inputs/{count-watch.log,bucket-watch.log,
bucket-provenance.json,map-coverage.json,capture-handoff.md}.

## 2026-10-04 07:17 — complete canonical seated AA state callback

World-population transferred16d8e20 AA state/export and its missing startup
creator at07:05. Complete the existing outer callback first:186 unseen stops
become the original nineteen-state switch, signed state bounds, stage0/1/2
behavior, flag writes and return codes. Add fullCPU SeatedTaskState and typed
vehicle drivingAAState. Required state-specific callees remain services; startup
16d9240 is still a separate missing provider. Preserve three already captured
state callees16d9b20/16db300/16db600 as exact canonical dd bodies and expose their
existing fullCPU boot routes so previously translated states retain their code.
Forty-two bound vehicle routes include these three guarded leaves; their newly
exposed routes are not individually claimed verified by the outer fixture.

Canonical dd retains all1,287 bodies, only16d8e20 changes. Other population/ped-AI
closures now use --extern16d8e20:their cd4620 callers change only to this canonical
entry,29/17 duplicate bodies disappear. Every removed leaf was byte-identical to
its canonical dd body; only the updated outer differs. Other retained body hashes
match. The large generated diff is export reordering, not unrelated port edits.
The first audit required unchanged callers and rejected the expected cd4620
external-call rewrite before tests; its corrected assertion names only that caller.

Native+portable development each100k calls/800k direct+actualboot checks0,
all19 states/all35 CALL sites reached,32,186 controlled callee invocations,
870 startup-creator requests. Whole guarded task/return/service order agree.
All state callees are controlled equally in this fixture, including the three
existing leaves; no creator/leaf/allocator/activation result is inferred.
Review corrected the fixture's1615250 stack check from unwritten fifth slot
entryRSP+28 to actual sixth slot+30 (native caller writes RSP+28 before CALL).
Corrected native+portable runs retain800k0 and assert positive coverage of all
35 actual CALL return slots. No production stack semantics changed. Prior child,
car,state and5.25M lifecycle modes remain0. Four owned objects link against one
shareda673f5b71 snapshot. Shared full regression follows normal publication.
Evidence construction/aa/{body-audit.json,relift.status,dev.status,
native-aa-state-corrected.log,portable-aa-state-corrected.log,dev-test.status,
native-{child,car,state,default}.log,portable-{child,car,state,default}.log}.

Shared childbd0451cab (sourcef3e194d38) finishes child/car/state each100k/600k
checks0, five CTests and all45 held traffic22/23/24 port-native45/0+actual
engine225/0. All six source fingerprints remain exact before/after. The actual
AA constructor and registry compose with controlled allocation; old-child
virtual deletion is also controlled. No owning heap, task activation, seats/IK
or Game driving proof. Evidence construction/child/shared/{verdict.json,
ctest.log,child.log,car.log,state.log,source-check-final.log,status}.

## 2026-10-04 07:47 — native seated startup and repaired replay routing

Complete transferred16d9240 (449 instructions/38 CALL sites) as one new body in
canonical dd. It initializes actual AA task/vehicle state, may create its0x60-byte
auxiliary, consumes native seat/driver/timer inputs and selects required task/
world/animation operations. Reuse existing16f2a10 auxiliary constructor and
133ced0 seat lookup through fullCPU boot services; add startup and existing
seat-lookup routes (44 bindings). There is no new constructor/lookup, default
allocator, task activation or animation-role provider. Every unresolved callee
and import remains mandatory. SeatedTaskStartup/initializeDrivingAA expose the
body; state0/stage1 of the actual outer callback reaches it.

Existing startup fixture native+portable each100k calls/900k direct+actualboot+
outer return/whole-state/registry/service-order checks0:21,006 actual auxiliary
constructors,25,000 prior auxiliaries,3,572 early returns,6,915 driver resets,
72,419 rand-driven timers and96,428 base-transition calls. Actual AA/auxiliary
constructors, seat lookup and reference pool are unmodified in the original.
Eleven CALL/IAT boundaries are controlled identically. Query165a480=false and
native transition input47b5970=1 are explicit fixture inputs; animation-role/
resource expansion is outside this proof. Heap/base/world providers are required.
All prior AAstate800k,child/car/state600k each and default5.25M checks remain0
in both builds. Four owned units link against one shared1aceaa3a1 snapshot.

Regeneration adopts the published native LOCKINC/DEC emitter, as world-population
acknowledged07:34:8 existing bodies/9 sites change only from load/store to actual
lockedAdd with identical flags. Every non-LOCK prior body hash remains exact;
1287→1288 bodies, only16d9240 added. No atomic or unrelated body is reverted.

Earlier AAshared95b00726e passes2.6M controlled-mode checks and5CTests, but its
traffic22 ped-AI replay aborts because the common recording fixture rejects
16db600. World transferred that three-case adapter block. SeatedTaskCall now
routes16d9b20/16db300/16db600 to their actual canonical fullCPU bodies; both
vehicle boot and the common fixture reuse it, preserving CALL stack and TEB.
No native callee is patched in the held recording. The first wide vehicle-router
attempt failed linking traffic-only targets; required ctor/seat boot services
and the narrow traffic wrapper keep that library independent, without new link
libraries or duplicate bodies. Focused held traffic22 ped-AI now completes all
3 calls/3 port-native checks0 and6 original-record checks0. This development
result uses two owned objects and the same pin; full shared45 regression follows.
Evidence construction/startup/{body-audit.json,dev.status,dev-build*.log,
native-aa-startup.log,portable-aa-startup.log,traffic22-ped-ai.log,
traffic-dev.status,router-wide-link/traffic-dev-build.log} and
construction/aa/shared/{exit.status,traffic_22.log,traffic/traffic_22/ped_ai.txt}.

## 2026-10-04 08:06 — startup controller-state branch coverage

Extend only the existing --aa-startup oracle: query165a480 now exercises true
and false with actual nonnull controller/model inputs. Distinct model-hash
inputs, vehicle model flag586 bit5 and prior controller actions -1/11/23/16
cover native action selection/reset, activity/profile checks and conditionally
cleared action state. Twenty native CALL/IAT boundaries are controlled equally;
actual constructors/seat lookup/registry remain unpatched. Required controller
services are explicit. Native fifth/sixth bool slots are checked at entryRSP+28/
+30. Native transition input47b5970=1 still excludes animation-role resource
expansion. Production body/API/renderer/runtime behavior is unchanged.

One owned oracle object links against full shared984479667 libraries, exact
production fingerprints; native+portable each100k/900k checks0. Counts retain
21006 actualaux constructors/25000 prior/3572 early/6915 driver resets/96428
base transitions; timers74049 now include1630 earlier controller random calls.
Seven new controller-service counts4363/2263/3778/1885/966/3778/1885 allpositive.
No live driving or controller-provider implementation is inferred from mocks.
Evidence construction/controller/{build.txt,dev.status,dev-build*.log,
native.log,portable.log}. Shared startup/5-CTest check follows publication;
full45-held production regression remains the ongoing984479667 job, not repeated
for this oracle-only extension.

## 2026-10-04 08:17 — shared startup regression and role caller coverage

Shared984479667 (sourcebf0ac496b) completes startup900k,AAstate800k,child/car/state
600k each (3.5M total0),five CTests9.71s and full45held traffic22/23/24:
port-native45checks0+engine225checks0. All11 source fingerprints exact before/
after; earlier95b00726e missing-adapter abort remains retained. ActualAA/aux
constructors,seat lookup and registry compose;heap/base/role/runtime providers
remain required. Evidence construction/startup/shared/{verdict.json,status,
exit.status,source-check-final.log,ctest.log,traffic_22.log,traffic_23.log,
traffic_24.log}. Controller-only oracle source9275f1651 publishede3bdac122:
100k/900k0,5/5CTests6.30s,allseven service counts positive;production fingerprints
unchanged. No repeated45 replay for this oracle-only extension.

Extend the same startup oracle with --aa-roles:explicit resource/graph/descriptor
inputs permit native47b5970=0 expansion,role availability/inactive/start failures,
null nested descriptors/graphs and default/different role tags. All34 replaced
CALL/IAT boundaries controlled equally;actualAA/aux constructors,seat lookup and
registry remain unpatched. Defined resource-query scalar/stack inputs and the
final profile query XMM0/fifth-eighth arguments are checked;stack pointers are
normalized to their defined values. Native helper outputs remain controlled,
not implementations of16e3610/16e36a0. No production body/API/provider change.

One oracle object links against fulle3bdac122 shared libraries with exact source
dependencies. Native+portable each100k/900k0:21006 actualaux constructors,25000
prioraux,9782 early returns,6915 driver resets,74049 timers,90218 transitions.
Twelve role-service counts46221/23154/11578/11578/4818/4818/5368/5368/5368/
2605/1864/5952 are all positive. Prior --aa-startup counts remain exactly900k0.
Evidence construction/roles/{build.txt,dev.status,dev.exit,native.log,portable.log,
native-startup.log,portable-startup.log,dev-build*.log}. Shared pin follows;
actual role providers,seats/hand-foot IK/Game/current-set/Feel remain open.

Shared role-caller142f8f4a4 (source2164cc34d) now completes --aa-roles and retained
--aa-startup each100k/900k0,5/5CTests7.64s,all11 source fingerprints exact before/
after. New twelve role-service counts remain identical to development. No
production change or repeat45 regression. Evidence construction/roles/shared.

## 2026-10-04 08:31 — canonical seated animation helpers

World transferred16e3610/16e36a0 at08:18. Complete39+197 native instructions as
two new canonicalDD bodies;all1288 prior body hashes exact,no prior-body edits.
Existing SeatedTaskCall and vehicle boot bind them (46 roots);no new copy of
MoVE/player/profile/resource operations. Driver/vehicle predicate,task274 bit
write,task276 flags/native role-tag updates and actual type8/0.25 command packet
append follow original operation order. The bool-tag tail162d430 preserves its
caller's existing return slot. All20 call/tail boundaries remain mandatory
fullCPU services,including real player/profile/role/MoVE/growth providers.

Existing startup oracle adds --aa-helpers:the two original helper bodies remain
unpatched,called both through original full startup and directly. Explicit live
fixture player/vehicle/role/graph/segment/block inputs exercise null/mismatched
player,driver/passenger,missing graph,raw0/1/2/3/ffffffff/80000000 control values,
two command segments,current packet indices and growth/no-growth. Only required
callee boundaries controlled equally;actualconstructors/seatlookup/registry
still unmodified. Root native tail returns outside the mapped image normalize
to0;all actual in-image CALL/tail return slots stay exact. Defined XMM2/stack
inputs checked;whole guarded task/ped/player/vehicle/aux/graph/block/reference
state and ordered services compared. Actual helper output mocks are bypassed.

One four-owned-object development build pins142f8f4a4 and asserts every unchanged
source dependency. Native+portable each100k startup900k0+200k original direct
helper callers/1.2M direct+boot checks0;9148 actual command appends,4453 controlled
overflow calls. Nine new service counts117703/51948/47205/23587/23587/14439/
97963/23587/4453 are positive. Earlier role/startup900k each,AAstate800k and
child/car/state600k each remain0;total6.5M checks0 per build. Initial relift
missing ->void declaration failure retained;recipe fixed before compiling,
no generated header hand edit. Shared full45+225 and5CTests follow publication.
Evidence construction/role-helpers/{body-audit.json,relift.status,relift.exit,
relift-signature.log,dev.status,dev.exit,native.log,portable.log,native-*.log,
portable-*.log,dev-build*.log}. Actual MoVE bool producer162d430 retains18 old
unobserved guards;float producer162d380 is already complete but its allocation
service needs explicit composition. Neither body copied or edited in this
change. Actual runtime owningped/scheduler/seats/IK/Game and Feel remain open.

Sharedca3d9c112 (source8994295d2) completes allseven controlled modes6.5M0,
5/5CTests6.69s and full45held traffic22/23/24 port-native45/0+engine225/0;
11 source fingerprints exact before/after. Actual command append9148/growth4453
counts retain equality. construction/role-helpers/shared/verdict.json has final
aggregate. No runtime/role-provider/seat/IK/Game or Feel acceptance.

## 2026-10-04 09:15 — actual MoVE packet producers and explicit routing

World transferred canonical162d430 completion/export and162d380 export/growth
boundary08:32. Complete false bool branch's18 guarded instructions in the
existing67-instruction body;the46-instruction float writer was already complete.
Both use required1fc2c70 at their3 actual CALL sites. After regeneration only
these2 of1290 bodies differ;all1288 others exact,no addition/removal. Preserve
prior allocation tree1fc2c70/1fcfa70 via explicit --root,not another copy or a
claim about allocator behavior. First missing-tree audit retained.

Initial commands dev139 occurred in translated boot1fcfa70,not original code:
runCallback's known boot body bypassed the registered vehicle callback. Ambient
published explicit setCallbackOverride for only162d430/162d380 (1e90ebfdd;
4/4PASS12.90s,18432 CPU-stack-object checks/path). Vehicle binder chooses/removes
that API for exactly these2 roots;remaining46 use ordinary fallback. Internal
calls in generated boot stay intact;no broad priority change or boot-tree edit.
WIP committedf1bde52ee before clean dependency rebase,PROGRESS keptbothappends.
Source/native-fault.log remains evidence of the uncovered integration gap.

The same --aa-commands oracle now runs actual original startup,helpers and
bool/float writers unpatched. It compares100k startup900k0+200k helpers1.2M0+
200k directwriters1.2M0 =3.3M0 in native and portable development builds pinned
e33bbe61d;3 owned objects,all other dependencies exact. Native helpers produce
117672 command appends/80119 controlled growth calls;directwriters171428 appends/
34284 growth calls. Raw bool values0/1/2/100/ffffffff/80000000,tagIDs0/1/31/32/
63/ffffffff,float±0/subnormals/finite/±Inf/qNaN/sNaN cover source bit packing.
Actual graph segment/block bytes,dirty flag/bit masks,guarded state,defined call
arguments,order and RSP are compared;allocation/player/profile/role services
remain mandatory and controlled equally. Earlier6.5M modes remain exact.

--move-tags reuses complete existing boot15c95c0(44 instructions),no new getter
body or copy.100k original calls/300k actualboot whole-state/return/stack checks0:
59225 hits/40775 missing/20004 empty/14714 aliases/7693 duplicates. Includes
capacity0/1/5/11/13,colliding/raw keys and output aliases to query/node/header.
The selected boot getter is pure integer code;the repeat in the portable oracle
uses that same shared boot body,not a separately rebuilt portable boot tree.
No production source changed for this getter. OldrealAA bucketPRE capture gap
remains,so this is not original-record reconciliation or a live source producer.

Development final10.1M checks0 per build;shared snapshot5-CTest/full45-held
regression follows normal publication. Evidence construction/commands/{build.txt,
body-audit.json,body-audit-missing-allocation.json,dev-first.exit,native-fault.log,
dev.status,dev.exit,native.log,portable.log,native-*.log,portable-*.log} and
construction/tags/{native.log,dev.status}.48 vehicle routes require actual
ped/world/scheduler/heap/MoVE and native solver inputs;Game/seats/IK/Feel remain open.

Shared677019b51 packet composition completes nine focused modes10.1M/0,
5/5CTests6.26s and all45held traffic22/23/24 port-native45/0+engine225/0.
13 shared source fingerprints and9owned source fingerprints matchbefore/after.
Actualhelpers117672 appends/directwriters171428 retained. Aggregate asserts
positive coverage and source identity; construction/commands/shared/verdict.json.
This supersedes the pending shared verdict above. No live/seat/IK/Game/Feel claim.

## 2026-10-04 09:45 — native cached-role selection

World transferred existing16e7d50 completion/export09:37. Native69-instruction
body now complete,30 old guards removed; required e8de40/1b38870/15c9630/
4d7570 boundaries preserve all4 CALL slots and defined stack arguments.
Task+248 cached role is written before validation, then retained only if its
validation/current-global/resource checks pass. Otherwise native seat descriptor
+24 or its nested role+10/+8 supplies the value; null vehicle/descriptor falls
back to actual47a0698 default. No new registry/resource/cache provider.

Only this1 of1290 canonical DD bodies changes;all1289 others byte-exact,
no added/removed bodies. Existing SeatedTaskCall+ordinary boot fallback route
the getter on full caller CPU/stack/TLS;49 vehicle roots. Existing2 known-root
command overrides unchanged. Source body-audit.json pins the narrow change.

Existingoracle --aa-selection keeps actualoriginal startup,helpers,packet
writers and getter unpatched. Required validation/resource/player/heap services
controlled identically;ctors/seat lookup/reference registry remainactual.
Directgetter tests null vehicle,missing descriptor,cached default/nondefault,
validator no-result/value-write,globals/resource availability,nested/default
fallbacks and six output aliases (including cache field/pointer and descriptor).
Native+portable development each100k startup900k+200k helpers1.2M+200k writers
1.2M+100k getters800k=4.1M checks0. Directgetter42198 validations/16908 cached/
83092 fallbacks;helper115900 appends,directwriter171428. Prior9modes10.1M0
retained. One shared677019b51 snapshot+3owned changed units,unchanged source
fingerprints asserted;construction/selection/{body-audit.json,dev.status,
dev.exit,native.log,portable.log,native-*.log,portable-*.log}. Shared regression
pending publication. Live native providers/heap/owningped/seats/IK/Game remain
required;oldoriginal-record discrepancies and MoVE PRE gaps unchanged.

Sharedc248ff92a selection49 completes all10focused modes14.2M checks0,
5/5CTests7.98s and FULL45held traffic22/23/24 port-native45/0+engine225/0;
13source SHA exact before/after. construction/selection/shared/verdict.json
asserts positive coverage/counts and identity. Directgetter42198validations/
16908cached/83092fallbacks unchanged. Onlyone canonicalbody changed,49routes.
Livegraph/resource/player/heap/seats/IK/Game remainrequired,no Feel.

## 2026-10-04 10:10 — native seated graph initialization

World transferred16e3310 new canonical body/export09:57. Full182-instruction
source now adds exactlyone body to DD1290→1291;all1290 prior body hashes exact.
Existingactual12280 group query staysinsidecanonical DD;nativebool writers
use checked162d430 via mandatory services. All20 CALLsites preserve source
order/arguments/returnslots,including graph destructor and AA vf118 indirect
calls. SeatedTaskCall/nativebinder50th root consumes actual task/ped/MoVE/
profile state,without creating graph/heap/profile/frame service providers.
Warm reuse emits its scalar/resource commands; cold lookup/release/bind sets
authored bit tags then calls native frame service. Known2 command overrides
unchanged;newroot ordinaryfallback because no known boot body.

Initialdevelopment originalfaultdd0710 was a fixture boundary error. Actual
AA vtable26b05e0+118 is16e0140 (frame),not16d7130(vfa8). GDB saved exact table/
callsite; corrected ONLYrequiredframe service in oracle,production unchanged.
Nativeinit/query/startup/helpers/writers/getter and constructors stayunpatched;
requiredprofile/resource/frame outputs controlled equally. Existing16e0140
production body reused/unmodified,not exercised by this controlled-frame test.
No dummy vehicle vtable or actual frame/graph-resource provider claimed.

Existing --aa-initialize fixture retains full guarded state/order/RSP/return,
raw scalar rates and authored flag combinations,cold→warm callbacks,resource
callback graph-pointer reload and nonlastowner reference2→1. Last-owner graph
virtual destructor remains mandatory/outside this fixture. Native+portable
each100k startup900k+200khelpers1.2M+200kwriters1.2M+100kgetters800k+100k
initializers600k=4.7M checks0. Directinitializers66241 successes/260202 command
appends/28572 controlledframe callbacks;all7 newprofile service countspositive
66241/66241/66241/28572/10806/5449/57144. Prior10modes14.2M0 retained each.
Threeowned units on one sharedc248 snapshot,unchanged dependencies asserted.
Evidence construction/initialize/{body-audit.json,dev.status,dev.exit,
native.log,portable.log,native-*.log,portable-*.log,native-first.log,
dev-first.exit,native-fault.log,native-callback.log}. Sharedregression follows
publication;actualboot-created profiles/owningped/heap/frame/scheduler/seats/
IK/Game remainrequired and original-record/Feel gates unchanged.

Shared4e5103974 initialization50 completes11focused modes18.9M checks0,
5/5CTests6.28s and FULL45held traffic22/23/24 port-native45/0+engine225/0;
13source SHA exact before/after. construction/initialize/shared/verdict.json
asserts allcounts/positive coverage/identity. Actualframe/profile/last-owner/
boot-created ped/world/seats/IK/Game providers remainrequired,no Feel.

2026-10-04 10:30 cleanup: after9:49notice/deadline10:21 and noobjections,
removed83 retired development objectfiles/oracle executables,2467MiB. Exact
manifest construction/retired-dev-artifacts.txt;all source/scripts/logs/
verdicts/captures and currentselection/initialization/gate artifacts retained.

## 2026-10-04 10:40 — native vehicle gate and actual caller TLS

World transferred16e40e0 new canonical151-instruction body/export10:16.
DDadds ONLYthisbody1291→1292,all1291 prior body hashesexact,no otherbody
change/removal. Existingactualcached-role16e7d50 reused via native services;
player/controller/seat/group/CRTguard services remainmandatory. Actualvehicle/
ped flag tests and ordered nativecalls retained,includingcontroller vf28.
PublicSeatedTaskCall/nativebinder expose51st root on completecallerCPU/stack,
existing2 knownboot command overrides unchanged. NativeGS58/TLS634/static
guard and cached group read/write stay source-driven,no initialized bypass.

Existingoracle --aa-gate runs actualoriginalstartup/helpers/packetwriters/
getter/initialization/gate unpatched. Requiredprofile/frame/player/controller/
lookup/guard services controlled identically. Test's controller virtual service
is explicitly fixture-only,not a runtimeclass/provider. Nativecode and lifted
code borrow SAMEownedTEB via actualGS and NativeTebScope;GS restored onexit.
TypedTLSslots vary2..5;coldguard0/epoch−1 andwarmguard2/epoch3 inputs exercise
actualheader/footer/cached-ID path. EntireTLS/slot/guard/group/state/order/RSP
and rawEAX return compared. Sourceboolean isAL;rawEAX pointer-prefixbits
remainexact and are not normalized to1/0. Player/menu/seat/rawflag/duration
inputs include±0/finite/Inf/NaN andcontroller virtual present/missing cases.
Every13th directcase suppliesNULLtaskvehicle;originalreturnsarepreserved.

Native+portable each100k startup900k+helpers1.2M+writers1.2M+getter800k+
initialization600k+gate800k=5.5M checks0. Finaldirectgate100k/800k0,53056
ALpositive,9service counts100000/100000/100000/80870/11824/21089/3244/3244/
9916 allpositive;3244 coldguardheader+footer callbacks. Originalnon-null
edge set retained separately(51947positive). Prior11modes18.9M0 eachretained;
onlyoracleobject rebuilt for additionalnullvehiclecases;the two previously
built owned production objects retained against the same shared70f7b888f pin. construction/gate/{body-audit.json,
dev.status,dev.exit,native.log,portable.log,native-edges.log,portable-edges.log,
edges.status,edges.exit,native-*.log,portable-*.log}. Sharedfullregression
follows publication. Actualboot-created profiles/heap/player/TEB/guard/
controller/frame producers,seats/IK/Game and original-record/Feel remainopen.

## 2026-10-04 10:56 — published vehicle gate shared regression

Shared429c7d4b0bcf3e1d949aec9370ec291150224b3e finished the complete pinned
regression:all12 modes24.4M checks0,5/5 CTests6.22s,and all45 held calls
from traffic22/23/24 plus225 engine-memory checks0. All13 source hashes
match before/after;the9 owned source hashes match the queued gate commit.
The100k directgate calls compare800k return/stack/TLS/global/state/order
values,53056 positive AL results and3244 controlled cold guard cycles.
Native+portable development checks remain5.5M0 each. The one added canonical
151-instruction body leaves all1291 prior DD bodies byte-identical.
Player/controller/guard services remain required controlled terminals;these
results do not establish actual boot-produced vehicle/player objects,seat
placement,IK,Game driving or Feel. Evidence construction/gate/shared/
{verdict.json,aa-gate.log,ctest.log,traffic_22.log,traffic_23.log,traffic_24.log,
source-check-final.log,owned-source-check-final.log};job exit0.

## 2026-10-04 11:06 — native group lookup and existing clip residency chain

World transferred15d1e30:47 instructions/152 bytes,previously absent from both
canonical DD and boot. Added only this body/export and52nd full-register
vehicle binding;all1292 prior DD body hashes unchanged. Its clip selection
CALL requires the actual native dispatcher,which reuses existing complete
boot15c96a0,15d0ae0 andcea490. The gate also uses the existing15ed40 getter.
These four bodies are unchanged from pinned shared3c1b5504867ac7ceadfabb41c0e64778aa5e1b1e;
no new clip/group/pool/residency implementation or forced provider is present.

Existing vehicle_entry_oracle adds --aa-groups. Original startup,helper,gate,
group,clip,pool and residency functions remain unpatched. Typed input registry
and resource pools are fixture-owned,not runtime objects or capture substitutes.
Unsigned sorted lookup,duplicate groups/clip keys,NULL groups,missing keys,
empty filters/buckets,NULL values,zero-length residency table,inactive pool
slots,negative/uncached/warm indices,hash collisions,failed cold resolution and
low-byte parent-fallback flags are compared. Actual resolver cache writes and
all fixture state/returns/RSP/service order match direct and registered boot.

Native+portable development each6.1M checks0:previous5.5M chain plus600k
group comparisons for100k original chains. Final14787 hits/85213 missing/
11695 cache writes/11147 input aliases/5477 positive parent hits;gate42229
positive AL. Controller getter and group lookup controlled service counts
are zero;all remaining7 required gate services have positive coverage. First
edge set retained(12541 cache writes);final test-only recompile changes only
new mode's inputs/counters against the same two owned production objects and
snapshot. All prior12 modes24.4M0 each retained unchanged.

construction/groups/{body-audit.json,boot-body-audit.json,dev.status,dev.exit,
native.log,portable.log,native-edges.log,portable-edges.log,edges.status,edges.exit}.
Shared publication/full45 regression follows;no live vehicle/loaded registry,
profile/frame producer,seat/IK/Game or Feel claim.

## 2026-10-04 11:17 — cinematic director getter in the driver gate

Added the original two-instruction8-byte15f0a0 getter,reading native
global2e97760 without substitutes or an initialized default. This is GTA's
camCinematicDirector (docs/re-gta/camera.md),not an input controller;earlier
board/development labels were wrong and are corrected here,in the header,
fixture names and canonical --aa-director mode. Lead ACKed the narrow getter
transfer11:13;world and ambient also confirmed no overlapping body work.
The driver gate's15ed40 object is now labeled camera,with its virtual IsA
service still required. Startup's separate real controller-query cases remain
unchanged. No camera lifecycle/hosting/input producer is implemented here.

DD adds only15f0a0 (1293→1294),all1293 previous body hashes exact;fullCPU
vehicle binding53 routes. Native global reads on the existing borrowed image
are production inputs. The fixture supplies its explicit opaque pointer and
controls164e20 camera query outputs equally;it does not create a real cinematic
director. Original getter+startup+gate+group+clip+pool+residency calls remain
unpatched. Controlled getter count is zero alongside the prior two removed
lookup/getter service counts. Source8B lacks PE unwind metadata;the recipe
uses only that known explicit bound and keeps other function metadata strict.

Native+portable each6.1M0,newgate42229 positive AL,all remaining6 terminal
service counts positive. Direct group100k/600k0 retains14787 hits/85213missing/
11695 cache writes/11147 input aliases/5477 positive parent hits. All13 prior
modes30.5M0 retained. Final labels were checked by rebuilding only the test
object against the same two previously built production objects and shared
3c1b55048 dependencies,thenrerunning the changed mode on both builds. Four
existing boot bodies remain unchanged;no separate portable boot rebuild claimed.

Evidence construction/cinematic-getter/{body-audit.json,dev.status,dev.exit,
native.log,portable.log,native-corrected.log,portable-corrected.log,
names.status,names.exit};original mislabeled first logs retained explicitly.
Shared14-mode/full45 regression follows publication. Actual camera/player/
resource/profile/frame providers,seats,IK and Game remain required,no Feel.

## 2026-10-04 11:24 — published group composition shared regression

Shared6592555715fcb7f1e80488b336c181c53cea86f3 finished all13 modes30.5M
checks0,5/5 CTests6.32s,and full45 held/225 engine checks0 acrosstraffic22/23/24.
All14 snapshot source hashes match before/after (nowincludesactualboot.inc);
all9 required source hashes match the queued root. AggregationPASS/jobexit0.
Direct100k groupchains600k comparisons0 include14787hits/85213missing/
11695cachewrites/11147aliases/5477positiveparenthits. Four existingboot
bodies remain unchanged;fixture inputs are not a live loaded registry.

The15ed40 virtual camera object/query providers were previously called
controller services in development labels;current corrected source uses
camera names. The separate startup controller providers are unchanged.
No actual cinematic/current-camera lifecycle or instance creation is claimed.
Seated frame/profile/player/resource producers,entry/seats/IK/Game and full
original-record/Feel verification remain open. Evidence construction/groups/
shared/{verdict.json,aa-groups.log,ctest.log,traffic_22.log,traffic_23.log,
traffic_24.log,source-check-final.log,owned-source-check-final.log}.

## 2026-10-04 11:40 — cinematic getter shared; native cinematic query port

Getter53 shared5fdeab80243526d5ba23a7f91cb45cd340a2595c COMPLETE/exit0/
aggregatePASS:all14 modes36.6M checks0,5/5 tests6.31s,full45 held/225 engine
checks0;14 snapshot+9 required source hashes exact. Evidence
construction/cinematic-getter/shared/verdict.json. Runtime director creation
and camera lifecycle remain mandatory;the getter supplies no default instance.

Lead11:17/world11:19 transferred only164e20 cinematic driver-gate query.
Full202-byte source is now canonical DD body54 and normal fullCPU boot route,
with required virtualtype(+8)/activity(+38) calls preserving native CALLslots,
all args and return bits. Only this body added1294→1295;all1294 old bodies
exact. No camera,selection,activity or instance provider is constructed in
production. Existing cinematic getter+group/clip/pool/residency bodies reused.

Existing oracle --aa-camera runs original query,startup,getters,gate and
lookup chain unpatched. Typed test-only camera/list/phase inputs and explicit
virtual outputs include−2/−1/out-of-range/INTMAX selections,zero lists,NULL
current cameras,raw low-byte flags,type mismatches,activity false/true,and
callback-selected-index/current-phase changes. Four native virtual callsites
preserve service order. Raw64-bit RAX compares without boolean normalization;
positive AL retains the real installed class identity prefix. Actual immutable
class records286bc68/286bc78/286bae8 stay unchanged;fixture copies their real
self-identities and does not write replacement class globals.

First fixture had incorrect RIP arithmetic,class targets3d4bc.. and zero
positive/activity coverage despite exact outputs. Corrected fixture-only to
actual286bc.. keys;second set exposedi%3 correlation:newcamera type mismatch
excluded everyexistingi%3 coldguard case. Decoupled onlynewcamera schedule
to(i/29)%3;old coldinputs and strict service coverage retained. Production
body unchanged throughout;both failedlogs and exit1 retained.

Corrected native+portable each6.9M checks0 plusall14 prior modes36.6M0.
Directquery100k/800k0,4903positive/79558typecalls/13366activitycalls/2292
indexchanges;gate35469positive and407 coldheader+footer cycles. Group100k/
600k0 retains14787hits/85213missing/11695cachewrites/11147aliases/5477parenthits.
All five remaining gate terminal services have positive coverage;query/getter/
lookup service counts zero because actual bodies execute. Development builds
replace only3 owned objects against one shared3c1b55048 snapshot;unchanged
dependency assertions hold. No independent portable boot rebuild claimed.

Evidence construction/cinematic-query/{body-audit.json,dev.status,dev.exit,
native-first.log,dev-first.exit,native-identities.log,dev-identities.exit,
native.log,portable.log,native-*.log,portable-*.log}. Shared15-mode43.5M/full45
regression follows publication. Actual camera/player/resource/profile/frame/
vehicle producers,seat/IK/Game and recorded driving/Feel remain open.

2026-10-04 12:01 — native cinematic query54 shared regression complete

Source31b120a7a publishede195f84120979536aa270e1441efb8f68d804362. The single
shared watcher pinned that exact build, all15 modes43.5M controlled comparisons
0, five focused CTests6.19s, all45 held traffic22/23/24 translation/original and
225 engine-memory checks0;14 source SHA256 hashes plus9 owned checks unchanged.
Original query/getter/gate/group/clip/pool bodies compose with explicit terminal
virtual outputs;query100k/800k0,4903positives/79558types/13366activities/2292
callback selection changes.407 cold guard cycles remain covered. Initial wrong
RIP fixture keys and correlated cold-input coverage failures preserved;only test
inputs corrected,installed immutable classes and native/portable code untouched.
Evidence data/scratch/vehicle-runtime/driving/construction/cinematic-query/shared/
{verdict.json,aa-camera.log,ctest.log,traffic_22.log,traffic_23.log,traffic_24.log,
source.sha256,source-check-final.log,owned-source-check-final.log,status,exit.status}.
Actual camera/player/profile/resource/frame producers,seat placement/IK/Game and
original-record failures remain open. No live driving or Feel verification.

2026-10-04 12:07 — canonical seat-role query55 and duplicate retirement

Complete native16e64a0 174 instructions/718 bytes replaces its74 canonical
unreached instructions. Native unsigned500-ms delay/32-bit wrap,signed seat
lookup,count/membership,role descriptor/fallback,current vehicle predicates,
NaN/zero comparison order andGS58/TLS634 guard are preserved. Actualcachedrole
16e7d50 body retained;15d1e30 reuses checked canonical group/clip/pool path.
Nine direct terminals andvf480 remain required fullCPU services;no camera,
player,vehicle,profile or runtime provider manufactured.55 boot routes;
previous two MoVE callback overrides unchanged. WorldACK11:52 covers recipe
and1b64bf0 retirement,12:00 covers nine additional generatedLOCK corrections.

DD1295 bodies:only16e64a0 changed/all1294 others byte-exact;no body add/remove.
Two oldpartial16e64a0 copies removed via normal--extern generation,1b64bf0
1436→1435 anddriving_pre112→111;each16e57c0 calls canonicalexport at unchanged
normalCALL returnslot. Existingcallee trees retained as explicit dispatch roots.
Currentcommitted lifter additionally emits actual lockedAdd in existingbodies:
1b64bf0:116d790,15d5030,15d5480,162b9d0,18a7260,92e4d0,9414a0,bc15c0,fea1d0;
driving_pre:92e4d0,92e590. No other body changes:1b64bf01425/driving_pre108
hashes exact. Full body-only diff and before/after audits ineligibility.
Initial recorded16e666a single-target override conflicted withrequiredvf480;
onlythat DD site filtered from legacy targets,alltrace unions remain. First
pruned regeneration retained inbody-audit-pruned.json;explicitroots corrected
pruning before tests. Failed compiler testsetup misplacedblock correctedonly
infixture;failedlog retained. Generated source never hand-edited.

Native+portable development each7.7M comparisons0 plusprior15modes43.5M0 each,
100k directquery/800k rawreturn/RSP/TLS/whole-state/order0 with actualoriginal
root,startup,helpers,camera,getters,role/group callees unpatched.12038positive,
37500early timer cases,1316cold guards/group writes;five vehicle-terminal calls
22658/11297/15085/3160/1542. Newtypedtest-only currentvehicle0x1c00,vf480
outputs,metadata,guards and ±0/subnormal/Inf/qNaN/sNaN inputs. Oldmainvehicle,
RNGseeds/caseinputs retained. ActualnativeGS and borrowedNativeTebScope share
explicitfixtureTEB;no initializedguard bypass. Separate47b5b8c/47b5b88 state
captures nativef2a994e0 cold group writes. Actualtimer global notrefreshed or
seeded bythis port. Installedcinematic class identities unchanged.

Development snapshot7c867e210a39abd6ca92d6999964297d42e069f6 withonlyfourowned
units replaced;unchangeddependencies asserted. Portable boot remains shared
archive,not an independently compiled portable boot claim. Shared16mode51.2M,
5focusedtests andfull45held/225engine watcher prepared;no shared55 verdict yet.
Logs data/scratch/vehicle-runtime/driving/construction/eligibility/{source.txt,
source.json,before-bodies.json,body-audit.json,body-diff.txt,dev-verdict.json,
native.log,portable.log,old-*.log}. Actualnative providers/registry/TLS/vehicle/
frame,seats/IK/Game andrecord4158 failures remainopen;no live/Feel claim.

2026-10-04 12:18 — existing personality getter composition;query55 held regression failure

Query55 published9bc2522d9f0c24594df6e26e824ef50781f798ea. Shared all16 modes
51.2M/0+5 focused tests6.19s pass, but fullheld traffic22 ped_ai aborts at
unbounde8de40,exit134. Existingcanonical body is available butnewrequiredservice
route did not export/bind it;no fullshared55 claim. Preservefailure/core and
traffic log ineligibility/shared. Requestednarrowfive existing DD helper aliases
(e8de40,e89bb0,16d3980,16d3750,de87f0),allbodies unchanged/guarded edges explicit.
Boot already contains1b60c10/1bb0;absentdf5670 remainsrequired,not synthesized.
AwaitworldACKbefore shared edits;finalfull45 after correctedshared publication.

Fixture-only --aa-personality usesexisting completeboot1b38870(7 instructions/
34 bytes),notnewcode/export/provider. Originalnativegetter unpatched atstartup,
cachedrole/gate anddirect getter;actualboot body reused. Explicit authored-model
index0..7 andtyped8-row personality table strideb8/+7c. Eight rawbyte values
0/1/2/7f/80/fe/ff/42 are allcovered;no boolean normalization. Nativeleaf expects
valid model/table inputs,invalid indices/pointers not fabricated into a runtime.
Onlytestoracle compiledagainst shared9bc libraries,two test build variants;
production6sourceSHA unchanged,not independentportableproduction recompilation.
Eachnewmode8.5M state/return/order0,100k directgetters800k0,zero controlled
personality answers;old16 native modes51.2M0 retained. Mainfixturemodel expanded
toactualindexoffset14a,oldRNGseeds/inputcases retained. Native metadata startup,
CPed/frame/Game producers remain required. Evidence personality/{getter-body.json,
production.sha256,production-check-final.log,native.log,portable.log,dev-verdict.json}.

2026-10-04 12:24 — fix55 canonical helper dispatch,all bodies unchanged

WorldACK12:23 coversfive existingDD helperexports/binding aliases andtwo
existingfixture-onlyexports. Complete all1295 DD bodyhashes identical to55;
no sourceinstructions/guards/defaults/traces changed. Add60 totalvehicleboot
routes (five previouslyunregisteredhelpers) toexistingordinarydispatch. Known
boot1b60c10/1bb0 remain nativeboot-owned,only canonicalexport aliases addedfor
TrafficFixture. Recordingfixture nowroutes those7 andexisting15d1e30 through
SeatedTaskCall with actual callerCPU/stack/TLS;no callee return orstate fabricated.
Absentdf5670 andallunobserved existinghelperedges stillfail explicitly. New
--aa-personality fixture is test-only;actualtable/model metadata producers remain
required. Sharedheadcheck+17modes59.7M+5tests+full45held/225engine nextpin;
failed9bc255held log/core retained,nopositivefull55 claim yet.

Existing helper source hashes and guarded instructioncounts:
- `e8de40`: `b9a6a946fc786b339e1b9a8db3b06b773f5bd099619bc74a1affd8ded4341304`, 43 instruction comments/6 explicit unobserved stops.
- `e89bb0`: `cca4eb19f1cae1644b4c3a68beb50c341d3db80a4db566dcacf310b98006e18a`, 13 instruction comments/3 explicit unobserved stops.
- `16d3980`: `0c68a4d8d09e203820e346dcc9fe91b46f83378168bbdb35824876d1e1d908d0`, 23 instruction comments/7 explicit unobserved stops.
- `16d3750`: `66e55de10cf4550fc92fba63974f1e12b959e34f2c6ef9f541847240ef021daf`, 133 instruction comments/55 explicit unobserved stops.
- `de87f0`: `b4e4c32fedcdc7ef5599c467c7faf241337f9bbcc769e2fa7b1bf29409a9c5cf`, 22 instruction comments/7 explicit unobserved stops.
- `1b60c10`: `84e659ec4ea57285f69e88fe18c89a9eace264b94795729430df0343a38cfc91`, 40 instruction comments/19 explicit unobserved stops.
- `1bb0`: `5cf43855381fcafc35ede81daf6d95e823aebe625c0f8a39f87704502738e63e`, 11 instruction comments/0 explicit unobserved stops.

2026-10-04 15:58 — alias60/personality full shared regression after reboot

Source5db6d3ae7 publishedebe266aab; frozen shared4ee020c3eb4b937019b34f216357f0a75bf7efd9
has exact12 owned and16 whole-path source hashes. All17 modes59.7M/0 and5/5
focused tests6.28s completed before shutdown. Resumed only the interrupted
traffic22 then23/24 replay onthe same published build; full45 held port-native
comparisons and225 engine-memory checks0. Aggregate strictcoverage assertions
PASS. Preserved interrupted22 logs/captures andexit130,prior9bc abort/core.
No unchanged numerical retries or duplicate jobs; no game/capture launched.
This closes the e8de40 routing failure,not the guarded helpers'unobserved
edges. All1295 canonical helper instruction bodies remained byte-identical.
Personality1b38870 executes itsoriginal rawbyte getter usingexplicit valid
modelindex/table inputs; actual metadata/table producer stillrequired.
Evidence construction/personality/shared/{verdict.json,aggregate.log,status,
exit.status,source.sha256,source-check-final.log,owned-source-check-final.log,
traffic_22.log,traffic_23.log,traffic_24.log,traffic_22.interrupted.log,
traffic-interrupted,exit.interrupted.status}. Actual vehicle/player/frame,
seat placement/IK/Peter+Miles Game and original-record gaps remain open;
no live driving,ragdoll or Feel claim.

2026-10-04 16:06 — complete model lookup/predicates; canonical62 queued

Complete sources read13662f0(225ins/933B),de87f0(22ins/83B),df5670(19ins/73B).
13662f0 stays in existing vehicle db8a00 translation;202unobserved stops
replaced by original operations,rawAL plusR9 byte writes,config andsigned-index
metadata selection,8-row integerSIMD/byte wrapping/scalar tails. Global root
is actual471d920;immutablepacked byte seed266fe00 staysoriginal. No inferred
metadata field defaults or loader/model source; nativevalid buffers remain
required. Complete predicates preserve model flag order,nullable lookup-model,
config lookup4/1b and rawhighRAX prefix. Both call original13662f0 identically
on native side; portable uses requiredfullCPU boundary bound to itscanonical
export.62 bootroutes,onlyexisting2 MoVE overrides unchanged.

World15:47/physics15:46 narrow canonicalbody/API/recipe ownership ACK;lead15:53
ACK two recording-executable CMake link hunks. RequiredVehicleCall pointer
exists only in recordingfixtures toinvoke thecanonical archive;unassigned
lookup boundary stops explicitly,otherped/NM/bounds fixtures gain no default
vehicle service. Existing targets retained;no new binary/test target.

Normalrecipes regenerate DD1295→1296 (df5670 added,de87f0 completed;other1294
exact),vehicle db465→464 (de87f0 duplicate retired,13662f0 completed;461 other
bodies exact,onlydd3e30 normalCALL→canonicalexport andddbd17 nativeLOCK update).
Drivingpre111→110 andpedAI1435→1434 eachretire onlyde87f0,all110/1434 other
bodies exact. Source/body audits retained,alltrace unions unchanged;no manually
edited generated code. Additional simulator13662f0 partial found in1080ae0;
retirement requested fromphysicsowner before anysimulator edit.

Native+portable fivechanged-unit development build each100k original roots/
6.8M direct+actualboot comparisons0:all16 GPR+16 XMM lanes,wholeguest stack,
metadata/objects/output bytes. NativeCPU branch evidence4553 generalSIMD,
1851 smallSIMD,3394config;24992 output/input aliases,18236 missing,37107positive.
Validnative authoredindex/256-row metadata inputs,byte0..254/ff,config0..12/
13/127/128/255 fallback,nullable model and descriptor table,scalar/SIMDtails,
hash/type distinctions andrawbyte returns covered. Originalparents/leaves and
immutableconstants unpatched. Test-onlyfirstcoverage counters were derived
frominitial selection;replaced withactual native XMM/DL effects andaddednull
model cases,then reranonly newfixture. InitialPASSlogs retained;production
unchanged. Old17modes59.7M/0 retained without unnecessary repeatedrun.
Developmentpin2112cc1f6afc1ae65276b546d0892597c03fbbb3 replaces onlyphysics,
trafficlifted,driving,vehicleboot andoracle objects;actualboot library remains
sharednative,not independentportableboot claim. Shared18mode66.5M +focused
5tests/full45held/225engine watcher followspublication. Evidence construction/
model-predicates/{native-source.json,before-bodies.json,body-audit.json,
native.log,portable.log,native-initial.log,portable-initial.log,dev-verdict.json}.
Actualmetadata/frame/vehicle/player creators,seats/IK/Game andrecordedlifecycle
gaps remainopen;no fullDRIVING1/runtime/Feel verification.

2026-10-04 16:35 — canonical62 shared COMPLETE

Published fdebee66b, frozen shared37925a9b0062b326253c9b7b16f76d4f29823332.
All18 modes66.5M comparisons0 and5/5 focusedCTests5.85s; fullheld45
port-native comparisons0 plus225 engine checks0,31 source hashes exact.
New model branch/alias/nullable coverage counts equaldevelopment log.
Sourcepredicate/body/API claim is complete for these controlled inputs;
actual metadata/table/residency/frame/vehicle creators remainrequired.

First scratchrunner failed126 after state output because editing the running
Bash script shifted its read offset. Preserved state-runner-failed.log and
runner-failed.exit; production/numerical code unchanged. Resumed onlystate
and the remaining45 replays on the same frozenpin;17 completedmodes/five
CTests not rerun. Sharedverdict.json/aggregate.log/source checks COMPLETE.
Samepin16-route eight-hook direct/actualboot physics replay is stillrunning.
Original-recorded6206 baseline failures remain separate; no fullrecord/live
vehicle/DRIVING1/Feel claim.

2026-10-04 16:43 — canonical seat queries; shared regression pending

Complete original sources read e8de40(16ins/48B)→133ced0→tail135c1a0
(16ins/58B)→e7b0b0(11ins/32B), e89bb0(13ins/43B),16d3980(23ins/101B).
Canonical DD roots preserve signed seat/count handling, table/mapping bounds,
nullable descriptor/query branches, ped/vehicle flags and rawAL/highRAX.
Native e8de40 calls original133ced0 and original model/descriptor tails intact;
port requires fullCPU service to the existing checkedVehicle33/boot133ced0,
with its exact return slot. No new helper body/provider/model defaults.

World16:19/16:22 transferred canonical bodies/recipes+matching copy retirement.
16d3750 remains unchanged with mandatory six-call parent services. Recipes
retire ten partialcopies: e8de40 four(signals/frames/pre/AI), e89bb0 four
(frames/exit/population/AI),16d3980 two(pre/AI). DD1296 retains1289 exact bodies;
only three roots/135c1a0 plus three existingfused-tail callers gain the same
source coverage. AI1434→1431, population2112→2111, pre110→108,signals43→42,
frames54→52,exit48→47; other surviving bodies differ only where normalCALL
or tail invokes the canonical export. No trace/input/default changes, manual
generated edits, or new engine dependency. Existing recording VehicleCall
pointer now also routes133ced0; absent injection remains explicit failure.

Native and portable fourchanged-unit development each100k original roots/
6.8M comparisons0 across all16GPR+16XMM lanes, whole stack/state; positive
roots5478/7070/2427,3922 nullqueries,20000 membership patterns,14286 mapped
inputs. Counts0/1/2/3/7/127/128/254/255,seats−128/−1/0/1/2/127 and raw
flag combinations retained, valid negative-index backing supplied. Original
parents/helper/tails unpatched and actualboot compared; sharedboot archive
is native, not an independentportableboot claim. All18 oldmodes66.5M0.
Frozen development37925a9b replaces onlytrafficlifted/driving/tasks/oracle
objects; unchangedcore/physics/boot dependencies checked.

Shared19mode73.3M+fiveCTests/full45held and34 frozenplayer-task routes planned
on one publishedpin. Known original-recorded3304 task failures stay separate.
Evidence construction/task-queries/{native-source.json,before-bodies.json,
body-audit.json,unchanged-dependencies.json,native.log,portable.log,dev-verdict.json}.
Actual vehicle/model/player/frame/allocator providers, seats/entry/exit runtime
placement, clips/hand-foot IK and Game remain open; no DRIVING1/Feel claim.

2026-10-04 16:51 — canonical62 physics regression complete

Same frozen37925a9b16physics routes(each8direct+actualboot) complete with
46270 calls/140716 nativecomparisons0. Original-recorded6206 mismatches
unchanged from71383c487 baseline; all16routes nonempty, exactsnapshot SHA
before/after,source379pin unchanged. Parent/model lookup canonicalservice
therefore preserves allheld physics callbacks; no whole-session/native driving
acceptance. Evidence model-predicates/physics-shared/{verdict.json,aggregate.log,
snapshot.sha256,snapshot-check.log}. Outer watcherexit0/shared+physics statuses
COMPLETE; safe to retire this finishedjob, not relaunch it.

2026-10-04 16:58 — canonicalseat3 shared COMPLETE

Source23158ccc2 publisheddf873512e; frozen22dcc3ee834d4d57461954f1b69dc0d
43750d4c1. All19modes73.3M0,five focusedCTests5.91s,full45held
port-native0+225 enginechecks0,38 sourceSHAexact. New100k/6.8M0 andexact
positive/null/membership/mapping counts matchdevelopment. No oldnative
branches/services/recordings/defaults changed. Recording34player-task routes
continue on SAMEpin; original-recorded failures separate, no live/DRIVING1/Feel.
Evidence task-queries/shared/{verdict.json,aggregate.log,source-check-final.log}.

2026-10-04 17:20 — seat-query recorded followup stops at remaining mode parent

Shared22dcc3ee nineteen controlled modes/73.3M andfull45held proof remain
positive. Frozen1374-frame34player routes stop after10completed direct routes
onAApre:800calls/3110nativechecks90differences,45uncovered16d391f. Existing
preconsolidation baseline same800calls/3200native0 retained. Failures are the
remaining partial16d3750 branch, not a numerical mismatch after executing it.
Original-recorded4799checks50differences onthis AApre route remain independent.
Watcherexit5,failedlog/firstframe676 preserved; no whole34/full driving claim.

World16:56 transferred canonical16d3750 parent+pure speed helpere2c940;
complete source/normal relift nowcovers16d391f andentire parent, preserving
all1295 otherDD bodies andall1430AI/107pre survivors. Existingbootcd50c0
body16ins unchanged; player/speed/control providers stayrequired. Nativefirst
modeoracle faultedbeforecomparison atoriginal16d3926 (NULL pendingpointer
withpedflag2). GDB provedinvalid fixture combination; onlynewfixture clears
flag2 whenpendingNULL, productionparent unchanged. Allfailedlogs retained.
New parent numerical andrequired-callee recording integration pending.

2026-10-04 17:46 — canonical mode parent and speed query, shared checks pending

World16:56 transferred16d3750/e2c940 source/recipes and two matching partial
copies;17:26 transferred three existing guarded DD aliases baa430/1b806f0/
6d80e0. Completed parent133ins/557B and E2 full54-reachable-instruction/221B
CFG (firstRET is not function end). Native source preserves flags, signed
seat/model selectors, authored areas and float order. Canonical DD1296→1297
changes only16d3750 plus newE2;1295 other bodies exact. AI1431→1430 and
pre108→107 retire only16d3750;all survivors exact. Existing alias body SHA
values in construction/mode-query/callee-alias-audit.json unchanged.

Canonical boot cd50c0 task-list query16ins reused via fullCPU vehicle adapter,
with no body copy or callback override. Existing entrycallbacks already exports
1b806f0; failed duplicate Cwrapper link preserved, recipe now uses existing DD
internal API and leaves entryexport intact. Vehicle66 bindings add E2 and
three guarded aliases; absent actual player/profile services remain errors.

Native and portable changed-unit development each100k original roots/7M
CPU/stack/state/order checks0,16018positive mode queries/50kchanged E2 calls,
82262 recorded orders; four services44024/25738/12500/32104. Original parent,
E2 and cd50c0 intact. Player/profile boundary answers controlled only for this
parent oracle, not actual Game providers. Actualboot archive remains shared
native, not independently portable. All19 old native modes73.3M0 retained.

First invalid NULLpending+pedflag2 native fault and next missing-profile
coverage failure retained; fixture changes only. Unique-alias final watcher
finished exit0 with native/portable exact coverage; no remaining detached job.
Evidence construction/mode-query/{body-audit.json,callee-alias-audit.json,
native.log,portable.log,dev-verdict.json}; frozen development22dcc3ee changes
only trafficlifted/driving/vehicleboot/oracle objects.

Shared20mode80.3M/fiveCTests/full45held then34 frozen player-task routes on
one published pin pending. Earlier seat3 actual AApre uncovered16d391f/90
differences stays a failed baseline until the new recorded path completes.
Original-recorded3304 task gaps remain independently reported. Actual vehicle,
model, metadata, profile, player, heap and frame providers; seat placement,
entry/exit runtime, clips, hand/foot IK and Game remain open. No driving/Feel.

2026-10-04 18:00 — mode66 shared controls and held traffic complete

Source66f9d8e7f merged2eb06bbd0, frozen2eb06bbd08f36f256242c7d7fccd49f3c
30728cf. All20modes80.3M0/fiveCTests5.99s;full45held/225engine0,38sourceSHA
exact. New mode100k/7M and exact branch/service counts unchanged. Actual
34player-task replay continues on SAMEpin; no repeat of completedgroups.
Earlier seat3 AApre16d391f failure retained; no full34/driving claim yet.
Evidence construction/mode-query/shared/verdict.json and source-check-final.

2026-10-04 18:00 — three canonical profile/player callees, shared pending

World17:50 transferred baa430(40ins/168B),1b806f0(8ins/23B),6d80e0
(61ins/206B) complete source/API/recipes and matchedpartial retirement.
Three DD bodies complete with no remaining instruction stops;1294 other
DD bodies exact. Existing e1eae0 fragment/type lookup and4f0c30 player mode
helpers remain unchanged. Full sources, native immutable float constants and
raw AL/high RAX, scalar/vector lanes, CALL/tail return slots preserved.

Thirteen partialcopies retire: AI/population three each, vehiclephysics/pre
two each, entry/frame/signals one each. Existing1b806f0 Cexport moves from
entry toDD once; no duplicateexport. All noncanonical surviving arithmetic
is byte-identical after only canonical CALL/tail name normalization. Auto
pruning also removes helper copies now unreachable from retiredparents;
canonical helpers and required cold world/input boundaries remain. Counts
DD1297 unchanged,AI1430→1427,pop2111→2108,DB464→461,pre107→102,
entry146→145,frames52→49,signals42→38. Bodyaudit records every changed
caller/removal, no new policy/default or trace/input union.

Nativeportable each120k original roots/8.4M CPU/stack/state0; roots40k each,
5208modified speed/10000player hits/40000profile changes/24262finitepositive
scalar outputs. Original parents, e1eae0/4f0c30, installed323d0/33060 type
helpers intact; zero controlled callee answers. The4f warm mode uses explicit
nativefixture manager/ped/pending and mode globals, not Game startup or a
current-player provider. Cold world/input producers and existing4f guarded
null-world edge still required. Full integer/flag and16 float bit patterns
include signedzero/subnormals/Inf/NaN; whole register lanes and stack compared.

Five changed production/test units vsfrozen2eb shared libraries; nativeboot
archive remains shared, not independentportableboot proof. First6d source
coverage omitted the non-unwind leaf; explicit206B fullsource extent fixes
only recipe coverage before numerical run. All relift/dev logs retained.
Evidence construction/profile-queries/{body-audit.json,native.log,portable.log,
dev-verdict.json}. Shared21modes88.7M/five/full45held+34player+16physics on
one pin next;3304/6206 original-recorded gaps remain separate. Actual vehicle,
model,metadata,profile,player,heap,frame andcold-mode producers; seats/clips/
hand-footIK/Game remain open. No full driving/Feel claim.

2026-10-04 18:07 — mode66 full player-task replay complete

Same frozen2eb06bbd08f36f256242c7d7fccd49f3c30728cf all34 direct/actualboot
player task routes complete:23550calls/88704native comparisons0. Actual
AApre800calls/3200native0 repairs seat3 baseline45uncovered16d391f and
90differences. Original-recorded75724checks/3304failures unchanged; controlled
service/captured-state limitations remain, no live driving or whole-recordPASS.
Recording/memory/snapshot hashes exact, outerexit0; mode66 watcher finished
with no need to restart. Evidence construction/mode-query/recorded-shared/
{verdict.json,aggregate.log,recording-check.log}. Profile3 published86e52ae66
newpin watcher275549 continues;21mode88.7M/fiveCTests5.97s alreadypositive,
whole45held then34player/16physics remain; results stayseparate bysourcepin.

2026-10-04 18:18 — complete cold player-mode/table queries, shared pending

World18:11 transferred canonical DD4f0c30(46ins/164B),5b7a60(14ins/50B),
API/recipe and matching entry/AI/pop/DB partial retirement. Full native sources
read; adds one formerly missing NULL-worldXORDI and nine map instructions.
Original9ab20 two-instruction tail to701cb0 stays a mandatory property
service. No clock/query/helper copies, Game identities or table defaults.

DD1297 bodies unchanged in count; only4f/5b changed,1295 others exact.
AI1427→1425 andpop2108→2106 retiretwo each;DB461→458 andentry145→142
retireboth plus nowunreachable9ab copies. All other surviving arithmetic
exact after canonical CALL/tail names only. Existing4f Cexport moves entry→
DD once; new5b export and68vehicle/boot callbacks reuse canonical DD bodies.
This avoids a new traffic→vehicle link dependency. Bodyaudit lists every
changed caller/removal; native alias selectors/table stride1e0 and rawAL/high
RAX preserved, parent NULLworld/ped/pending gates and profile choice unchanged.

Nativeportable each120k original roots/8.4M wholeCPU/stack/state/order0,
roots40k each4f/1b/5b. Default46420/alternate3580,8000NULLmanager/4572NULLped,
4604positive map queries,83412ordered property callbacks. Original parents,
map and9ab intact; only required701cb0 terminalcontrolled, nativeandport
receiveidentical opaque fullCPU output and returnslot. Explicit fixture
metadata/index/count/status inputs—not runtime startup. Reuses existing
fullCPU trampoline/ordered leaf, no new assembly or ABI wrapper frames.

Development five changed units trafficlifted/physics/tasks/vehicleboot/oracle
against frozen86e52 sharedlibraries. Nativeboot archive shared, no independent
portableboot claim. No numeric/setup failures on this new suite. Shared
22modes97.1M/five/full45held/34player/16physics next on one source pin.
Evidence construction/player-mode/{body-audit.json,native.log,portable.log,
dev-verdict.json}. Profile3 older86e52 pin21modes88.7M0/five5.97s/full45held
225engine0/40SHA exact; samepin34player then16physics stillrunning.
Actual world/player/model/metadata/table/property/heap/frame providers,
seat placement/clips/IK/Game remain open; original-record3304/6206 gaps
unchanged. No full driving/Feel.

## 2026-10-04 18:40 — actual delivery boundary, no playable change

The user's delivery direction supersedes further query-family work. Read main
`swarm/DELIVERY.md`; preserve and finish the two current frozen regressions.
The new701cb0/12f3b0 request is deferred with no production edit or test job.

`engine/src/game/game.cpp:77` Boot currently performs only mapGtaImage, timerInit
and optional XInput binding. Impl owns a StandInPed and GraphSwingAnim; no real
CPed, vehicle, seat, driving task, native pool or owning scheduler is created.
Production never invokes boot::boot or constructs BootWorldFrame. The checked
`engine/include/tse/world_boot.h` adapter already retains BootVehicleBindings;
`engine/src/vehicle/boot.cpp` supplies full native CPU dispatch and mandatory
services without constructing player state. A second bridge would duplicate it.

DRIVING1 therefore cannot yet be exercised as a live Game session. Actual
boot/world/player creation and metadata/frame/TLS/heap/property providers are
required for vehicle entry→seated control/physics→native GTA composed pose→
Peter/Miles retarget/current-prior suit draw→upright exit. Seat placement and
hand/foot IK remain unproven; fixtures and captured pointers cannot supply them.

The immediate runnable target belongs to lead: unseeded Peter walk→jump/fall→
upright landing, then Swing/Miles. Its named Actor placement failure is
Place28a6e30→components::Init29bf5a0→LookupType29bfbe0 on installed Peter29/
Miles11 authored rows. Anim owns registry/typefactory startup; lead owns actual
manager/heap/Actor/Game, audio offered authored allocator settings, physics
audited the current landing/collision loop, renderer owns live tse_play.
Vehicle-runtime offered a narrow reached ctor/vf or startup provider transfer;
no shared source is edited without ACK. The full GTA boot probe independently
stops at actual posted-message source boot.cpp335 after native paint (ambient
8bac3bf3e,11.5s,rc134); ambient/world own that integration, not a guessed seed.

No playable-session behavior became possible from this documentation update.
PENDING now summarizes these live blockers and points to preserved detailed
source/oracle evidence rather than listing every completed helper as progress.

## 2026-10-04 19:09 — actual Actor SettingsHeap backend transfer

Lead18:42 assigned the observed Game Actor bootstrap dependency: configured
HeapEnv has no production dispatcher for installed backend vf0/vf48/vf58 and
allocation/free/query callbacks. First reached path is InitializeSystem31543f0
→InitializeHeap312cc30 on native SettingsHeap: actual static c1b3d60/64KiB,
flags0x2040, alignment8, parentNULL, explicitmode1. No dynamic budget or pool
is required by this first path. New msm2_heap.{h,cpp} supplies Msm2Heap over
borrowed Msm2Memory and required platform/pool/diagnostic services. It copies
installed837c688 backend tables, a019448/c1b1290 cold states and failure text;
opaque callback VAs dispatch only to checked C++ TLSF bodies. Unknown backend
modes fail explicitly. Budget binding is mandatory on later configured calls.
Complete312bc80→30830c0 constructor is retained; backend destruction is only
vf1, not a new outer Heap lifecycle implementation. No allocator design,
selected capacity, generic malloc fallback or captured Game state is added.

First test stopped before comparison because InstalledImage did not read PE
.data zero-tail containing c1b1290 and static c1b3d60. Actual installed section
RVA991c000/rawendac3b400/virtualendc3509a8 proves both lie in declared zero-fill.
Anim independently fixed the same ClassInfo failure, e664d1940; its implementation
is reused with no duplicate source edit. First failed log/core retained under
actor-heap/pe-gap-*. Development replaces only our changed units against
published e664 libs, plus published ea8dd4c11 PlatformSync for actual recursive
locks and native32 OS thread identity. Two support pins are explicitly
development, not a whole shared/Game verdict; source/support hashes retained.

Original312bc80/312cc30/312bd60/312c2f0/312c640/312ce60/3131320 roots and TLSF
callees stay intact. Required platform imports now use real PlatformSync; only
allocation-failure diagnostic is controlled. Each original/runtime chain uses
same arena bytes and whole heap/state/order/failure comparison; only owned
metadata table address normalizes after all128 table bytes compare exact.
32native SettingsHeap constructor/init chains +2048 allocation/free operations
pass13126checks0,864 allocations/32 capacity failures, unchanged source/support
hashes. Flags2040 actual tuple plus native ThreadId branch retained. No Game
Actor/runtime creation, configured budget/pool or Feel claim.

Physics19:04 owns newly required312d1a0 ReallocateHeap canonical port for audio
SystemMemory.Limits append30c1450; Msm2Heap will consume its checked fallback
without duplicating the body. Final shared backend regression waits matching
PE/sync/reallocate dependencies; lead consumes production API in actual Game.

## 2026-10-04 19:20 — required Limits reallocation through the runtime heap

Msm2Heap now derives the published HeapReallocationEnv and consumes canonical
ReallocateHeap312d1a0; no reallocation body is copied. Installed mode1 table+28
is NULL, so the actual parent routes allocation/size/copy/free through the
existing checked dispatcher. Unknown native backend-reallocation identities
remain explicit stops. This supplies the missing backend for the observed
SystemMemory.Limits reserve30c1450, not a new allocator or selected budget.

Changed-unit development uses one matched published94363d15e build, retaining
support hashes and every prior32 constructor/init +2048 allocation/free input.
224 original312d1a0 calls append actual reserve alignment0, NULL-old allocation,
growth/shrink, zero-size free and32 capacity failures preserving old payload.
Whole64KiB arena, heap, metadata contents, ordered platform services and failed
byte agree:14503 checks0,864 prior allocations/32 prior failures. Required real
PlatformSync supplies recursive locks and native OS thread identity; failure
diagnostic is controlled. Logs actor-heap/reallocate/dev-{build,test}.log and
dev-support-check.log. Final shared new-target check follows the merge queue;
actual Actor/Game creation and other backend modes remain unproven.

## 2026-10-04 19:32 — preserved driving proofs finished; live gate unchanged

The two preexisting pinned jobs are complete, with no rerun or changed inputs.
Profile3 frozen86e52ae664300ac9395d6526ae28e84f77fb184d retains21 modes88.7M0;
cold-player/table frozen153aa3adb6c22206f5cfad433e427ecb1b580f14 retains22 modes
97.1M0. Each completes five CTests,45 held routes/225 engine checks0, all34
player-task routes88704 native comparisons0 and all16 physics routes46270 calls/
140716 native comparisons0. Final source/recording/snapshot SHA checks and outer
shared/exit.status are positive. Original-recorded3304 task and6206 physics
failures remain unchanged. Both tmux jobs are gone; do not relaunch them.
Verdicts: driving/construction/{profile-queries,player-mode}/{shared,
recorded-shared,physics-shared}/verdict.json. No live vehicle/session behavior
became possible; actual world/player/seat/IK and Game providers remain required.

SettingsHeap runtime dispatcher meanwhile published90f92698a: Linux/Windows
headcheck and msm2_heap_test1/1 PASS0.36s,14503 state/order/payload comparisons0,
source hashes exact. The next observed lead startup dependency is normal
first SettingsHeap teardown312c1b0, assigned19:22; constructor/allocation proof
is retained while its native lifecycle/order check runs.

## 2026-10-04 19:33 — normal first SettingsHeap teardown

Lead19:22 identified the missing normal Settings consumer teardown. Complete
312c1b0/312c230/3083120 sources were read (actor-heap/destroy-source.asm).
Msm2Heap::destroy preserves deferred-list freeing through canonical FreeHeap,
live node-storage owner rereads, recursive child teardown, actual DeleteCS,
the native40B section clear, backend vf1 and final whole0x4e8 header clear.
DeleteCriticalSection is a required Msm2HeapServices provider; unknown backend
destruction still stops. This is not a replacement OS-lock or allocator body.

32 original first-SettingsHeap parent teardowns now run with actual PlatformSync
deletion, retaining every prior constructor/allocation/reallocation input and
backend-only destruction check. Native parent/3083120 remain intact. Provider
observations require deferred/child clear before deletion and actual TLSF arena
fields intact until after deletion. Whole header, arena and ordered calls agree:
14631 checks0, prior864 allocations/32 failures/224 reallocations unchanged.
One matched90f92698a development pin and support hashes retained under
actor-heap/lifecycle. Only the normal first static mode1 lifetime is demonstrated;
nonempty deferred/child states, other backend modes and actual Actor/Game are
not claimed. Changed shared lifecycle check follows the merge queue.

Published f050a7c6557155bc2ad8969fd3982f82de2177dc now passes Linux/Windows
headcheck and the changed msm2_heap_test1/1 in0.36s:14631 comparisons0,
source hashes exact, actor-heap/lifecycle-shared/exit.status0. Both owned heap
jobs are finished. Lead received the runtime destruction API for its actual
settings consumer; no Game Actor/playable behavior is claimed from this check.

## 2026-10-04 21:10 — actual Actor DynamicHeap startup

Lead's observed Actor resource-manager acquisition requires2af3e10 allocations
from DynamicHeap. Msm2ActorHeaps now composes the existing InitAllocator,
configured-heap and canonical small-pool services over Msm2SettingsHost's actual
installed settings and physical backing. Its borrowed pool binding preserves
the existing HeapServices ABI and unbound required-provider stops. It owns heap,
pool and permanent storage in dependency order; later2af3fa0 startup stages are
outside this selected stage. Missing limited-profile default-template context
remains an explicit required service.

Changed-unit development uses one published5f3a1709f archive pin. The actual
profile selects mode1/flags420/budget513802240, producing385351680 TLSF bytes
and128425984 pool bytes. Independent original2af3fa0 prefix and runtime stage,
original2af3e10 allocations/native TLSF/pool parents,16 allocations and frees
match230 whole-state/offset/size checks across16954713600 backing bytes:
10 pool allocations,6 TLSF allocations,131650 payload bytes. Only owned address
ranges and installed metadata/name pointers are normalized. The original stage
changes only its return boundary; page imports use real OS backing/thread IDs.
The first fixture encoded a live array pointer as an offset and faulted in
original30f7d30; the corrected positive absolute pointer leaves production
unchanged. Failed GDB/log evidence remains in dynamic-heap/dev. Shared changed
Actor-heaps check and retained heap regression follow the merge queue. No actual
Actor, Game integration, rendered session or Feel claim from this component proof.

Published ec1b669d29876d573fba8a9dda89116fd12ac465 passes Linux/Windows headcheck
and both relevant shared CTests2/2 in1.09s. msm2_actor_heaps_test retains230
whole-state/offset/size checks and16954713600 bytes0; msm2_heap_test retains all
14631 comparisons0. Source hashes match the pinned build. Watcher finished0,
logs dynamic-heap/shared/{pin,source-hashes.json,ctest.log,exit.status}. Lead
received initialize/allocate/release/permanent API for its actual resource
consumer; the next confirming run is lead's actual Actor acquisition.

## 2026-10-04 21:50 — native Desktop/handle prerequisite for first Expose

Lead21:21 and World21:19 transferred the missing kernel-handle/Desktop producer
for the same firstExpose thread/window startup. New input_desktop.h/.cpp ports
complete installed get_handle31630/get_handle_obj31ec0, alloc_entry31740 /
alloc_handle_entry31870 /alloc_handle31bc0 and Desktop87a30..88c60 roots. Existing
kernel handle-table constructor31aa0 and canonical object references stay with
their owners. The user-window handle bank is not reused. State borrows actual
current/error/global kernel table/server clock; actual WinStation/Desktop ops,
name/security/storage/hook/raw-input/timeout/assertion services remain required.
No captured header, replacement handle or implicit process Desktop assignment.
createInputDesktop returns the native request handle; the actual caller assigns
it through the separate native process/thread default functions.

Sourcebcbbda516 published22c7b062a2894423e0dfc4fab67ef476cf415b3b passes
Linux/Windows headcheck and6/6 relevant shared CTests7.30s. Each native/portable
Desktop check retains20k original roots/160020 whole-arena/global/order/result/
assertion comparisons0,3028 allocations,3738 thread attachments,845 successful
create→process attachment→thread Desktop lookup chains and115 native assertions.
All16 original roots/helpers including canonical grab/release remain unchanged.
Required lower name/security/shared/heap/hook providers are controlled only in
this component comparison. Existing object/session and kernel FD/sync checks
also pass on the same pin. Both portable and normal tests use installed ELF
parents and native access/pseudo-handle/error paths; no GUI run was made.

Initial native run already had0 numerical differences. A new coverage guard
incorrectly expected>1000 successful composed chains despite deliberate callback
access mutation;845 succeed. Only that guard was corrected to>700, with the
same inputs and all numeric comparisons unchanged. First guard failure is saved
in desktop/dev/native-composed.log. CMake rebase preserves peer atom/temp/input
units. Shared watcher completed0; source hashes/pin/ctest/exit in desktop/shared.

Ambient received the concrete InputThreadServices/window API bindings. Its
current real platform/object/sync probe stops at required common release26a10,
owned World; next confirming run is the same actual startup after these providers
are bound. Actual named-object/WinStation/security/default attachment and full
boot return remain open. This component result supplies no live Actor, driving,
render or Feel acceptance. Prior driving/task/seat WIP and all finished proofs
remain preserved; no new query family, game, hook or private wholebuild.

## 2026-10-04 22:25 — authored Engine settings unblock normal Scratch input

Lead21:56 observed2af3fa0 reads Engine.ScratchSize/Persistent fromc142b78/80;
EngineSettings9ffbc70/c142b40 was missing from its four-container settings host.
Lead21:58 transferred only native Engine defaults/owned selectors and proof;
lead keeps the fifth runtime container/parser/Scratch backing, physics its normal
Scratch allocator/selector. New port/settings/engine_settings.cpp ports complete
constructor2fdae50, Clear2fdc620, direct defaults2fdce20, Reset2fdc8e0 and
Initialize2fdaf70, preserving all five string lifetimes, context callback mutation
and native padding writes. Existing SetString/ClearScalarString/parser/registry/
DdlMetadata are reused. Source owns60 Engine fields+five Event9ffbb20 fields,
JobWakeup enum, actual default string operands and Scratch field selectors.
No selected profile/size/capacity or second DDL registry is introduced. Copy's
opaque callback remains a required future dispatch if actually reached.

Source58572efae published8b66dbf85. Relevant tests pinbf8b62fd8f5d3bf1cc7c0fe468bb15a612f5c28d
matches all five owned source/header/test hashes and passes Linux/Windows headcheck
and4/4 CTests5.18s: engine_settings_oracle/portable each30k lifecycle roots/
210222 whole-object/arena/result/order/metadata/body checks0;16 whole91265B
installed-text original/owned parses and6078 notices exact. Each retains45657
context calls,45000 frees,36000 allocations,65 actual fields and11 complete
original parent/string/parser/registry bodies. Required context/heap/diagnostic
leaves are controlled only in this component oracle. The current fixture profiles
produce actual native8MiB/15MiB defaults; the getter reads native fields and does
not select these values for runtime. Retained allocator_settings_source and
portable keep16 whole-text parses/208 state/order/budget checks0,368 rows/6016
notices/96 nonzero budgets. No existing checks or inputs were removed.

Native and portable changed-unit development against one shared archive pin also
passes; final shared oracle adds full parser/registry/string-helper byte guards
from actual PE exception boundaries. The first source scan included a noncanonical
CRT leaf with no descriptor and failed before edits/proof; filtered exact canonical
registry/RegisterStruct leaves as existing DdlSource does. No numeric failures.
CMake rebase preserves physics scratch.cpp. Watcher completed0/tmuxgone, no jobs,
games/locks/private wholebuild. Shared pin/source-hashes/ctest/exit and complete.json
under engine-settings/shared. Runtime API/callback IDs in runtime-handoff.md.
Lead's next confirming run is its actual fifth-container settings→Scratch→Actor
placement. This removes an absent settings input, not a live Actor/boot/Feel gate.
Desktop22c7 proof/docs6c0a remains delivered to Ambient; driving/task/seat WIP and
all finished proofs remain preserved, with no extra query family or capture.

22:31 consumer confirmation (lead6bf557): actual fifth Engine container → module TLS/main → normal Scratch → 29-class registry passes 4 shared checks/new97 comparisons0. Peter/Miles Game each1160 rows rc0/playing1160 and13 motion/state columns unchanged; actual loaded Actor/Place remains open. Returned narrow settings/source hunks to lead; no further driving query expansion or unchanged proof rerun.

## 2026-10-04 23:32 — actual AssetHeap backing for the Actor load consumer

Lead22:33 observed pending→loaded Actor/Place needs nonzero asset allocation/free.
Lead22:48/51 transferred the selected2af4356..441b startup stage and Msm2Heap mode4
CPU adapters; Character owns the physical PlatformHeap backend and its Wine OS
contract. Msm2ActorHeaps::initializeAssets reads the actual AssetHeap selector at
allocator.b+0xc0, native budget and percentages0 then100, borrowing Dynamic tracking.
Authored mode0/flags4660/budget1623195648 resolves through the existing limited
policy to backend4. No selected mode/budget or copied captured heap state. Native
mode4 snapshot/range remains0..0; runtime does not invent an arena range.

Owned typed private-heap services port eight complete mode4 wrappers and retain
raw flags, null/error returns, ignored alignment, actual host page size and
Snapshot+3c untouched padding. Missing providers still stop explicitly. Actual
PlatformHeap supplies opaque handles/backing/lifetime; no physical source copied.
ActorHeaps exposes allocateAsset/releaseAsset/assetAllocationSize and destroys
Small→Large→Dynamic while borrowed tracking/pool remain live. Lead retains manager,
loader, Place and Game ownership; Renderer/Physics supply the GPU allocation pair.

Sourcef057c8957 published17a3890f0; guard-only correction2be41650a published
fba9355ae8caa2224b71cde2e72d9457c848123e. Linux/Windows headcheck and8/8 relevant
shared CTests pass3.25s. msm2_asset_heaps_test retains the original197B selected
stage and17 helper bodies, comparing independent real OS private heaps:288
whole-state/range/size/payload checks/1195555 bytes0,6 direct Small+6 selected Large
allocations and frees,2 OS sections/36 paired locks. Component/DDL/Scratch boundaries
are explicit in this selected-stage oracle and retain separate integrated proofs;
this is not a comparison of the entire2af3fa0 root. msm2_private_heap_test keeps
8 original wrappers/20k inputs/400009 state/order/result/padding checks0, including
5000 null creates/6667 null allocations/2500 raw size errors. Those OS responses
are controlled; the physical contract and real prefix test above are separate.

Retained msm2_heap_test14631 checks0 includes32 original constructor/init/teardown,
2048 allocation/free and224 reallocation operations. msm2_actor_heaps_test preserves
230 checks/16954713600 bytes0,10 pool/6 TLSF allocations. SettingsHost, Resources,
ComponentRegistry and Scratch checks all pass on the same source-matching pin.
First shared17a3890f0 passed7/8: an old negative guard incorrectly expected newly
ported Reserve3131530 to throw. Only that probe changed to actual unported mode2
callback312f0d0; prior inputs/RNG/numerical comparisons unchanged. Failed logs/pin/
hashes retained in asset-heaps/shared/failed-17a3890f0. First dev HeapCreate failure
also retained; corrected TLSF-only fixture assumptions did not change runtime
policy or authored input. No widened tolerance or hidden numeric failure.

Lead931c then consumes actual Asset/private heaps after normal Scratch, owns the
shared GraphicsDevice before Resources and removes its cold heap copies. Peter
and Miles each1160 rows/rc0/playing1160 with13 motion/state columns unchanged.
Lead's eight-PNG sheet actor-asset-device/game/sheet.jpg was viewed by that owner:
stand→charge crouch→high jump→land/stand, draw10/13/source gates and Vulkan clean.
This remains diagnostic: actual loaded Actor/Place, live driving/IK and Feel
acceptance are open. Sole shared watcher finished0, no own jobs/locks/private
wholebuild. Final logs/pin/hashes/complete.json and runtime API handoff are under
data/scratch/vehicle-runtime/asset-heaps. Driving/task/seat WIP remains preserved;
next task requires a concrete observed session failure or narrow lead transfer.

## 2026-10-05 00:18 — required native Model default geometry delivered

Lead23:42 transferred Renderer23:38 five ModelDefault builders required by actual
ModelManager2b20140→2b04250 before first BODY load. Source0ccc4955f is published
0e9469900; Linux/Windows and6/6 shared CTests PASS3.49s. New original/native and
portable checks each compare240 complete builders,3840 whole-state/buffer/order/
result checks0 and14910900 active payload bytes0. Old ModelManager/ModelRegistry
four checks retained. Native Plane/Sphere/Torus/Cube/Decal and nine CPU packing/
subdivision/subset-init helpers have34 complete chunks, all original bytes intact.
Plane signed zero, negative, subnormal, infinity and NaN sizes; previous owned
name release; render branches; mesh allocation failures; mutated upload offsets/
live flags and subset records all compare. Ten positive Sphere collision roots
execute325 required child calls with exact CPU state/order. Raw AL205 success/
35 failure returns preserved. This proof controls external Havok/GPU/heap services;
it does not supply runtime providers, a world or a loaded Actor.

Canonical Name/CopyBounded/SinCos/AxisAngleToMat/BasisFromDirPos/Norm reused.
New msm2/model_defaults.h and port/actor/model_defaults.cpp/.inc own only CPU
builders; regeneration is lift_model_defaults.sh. Renderer retains GPU/context/
buffer/view/cache/lifetime and model_resources files. Borrowed448B records are
actual rayPlane bd55640/plane bd55b80/sphere bd55800/torus bd559c0/cube bd55d40/
decal bd55f00; actual default material/managed managers and installed operand
storage remain caller inputs. The collision getter2bfb6a0 is MOVZX livebe28211/
RET; do not force false. Its23 named Sphere child operations are explicit required
services with only declared arguments, not register snapshots.

First collision fixture fault physics-first-fault.gdb.log is retained: it treated
MassConfig+8 as a string, but original source writes an integer. Only fixture
logging changed; source/input/production remained unchanged. Evidence, immutable
source hashes/pin/exit status/whole logs and runtime/operand contract are in
data/scratch/vehicle-runtime/model-defaults. Sole shared watcher finished0;
no own jobs/game/input/quiet locks/private wholebuild. Renderer/lead next bind
actual Model/queued BODY→Place; no rendered/loadedActor/Feel result from this task.
Driving/task/seat WIP preserved; no additional query coverage was started.
