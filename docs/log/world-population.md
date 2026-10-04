# World population

## 2026-10-03: ten-owner migration and frame scheduler

- Read full world-population migration/source handoffs and preserved engine-traffic log. Both worktrees clean;
  no inherited traffic/init/re-lift process alive. Latest traffic_22/23/24 checks already passed on shared
  a3f6bb6e (45 held calls, 225 engine-memory output checks); retained, not repeated or recreated.
- Native frame scheduler `156fe0`, group `15c260`, element `15c200` now in `tse/frame.h` and
  `engine/src/traffic/frame.cpp`. Live boot-created pointers in, explicit translated callback dispatch out.
  Next links are read after callbacks; first exact mode wins; native child stack slots/return addresses retained.
- Commit b54d71712 published as bc88c8605, Linux/Windows headcheck PASS. Pinned shared command:
  `data/build-head/bc88c8605e64857f20ccff593a2f7a481f5989e4/build/engine/tse_frame_oracle data/gta-re/GTA5_Enhanced.dump.exe`
  gives 100000 trees / 1329388 callbacks / 200000 checks / 0 mismatches; 34596 absent modes,16918 empty modes.
  Callback order/RCX/depth/return slot and all mutated node bytes compared to original scheduler instructions.
  Evidence `data/scratch/world-population/frame-oracle.log`. No game or rendering job; no visual claim.
- Dependency correction: `434d128` is the eight-byte ped-intelligence factory (`3030 -> d69050`), not the
  CPed pool. Its constructor makes a separate stride-db0 pool via `d4e8d0` (encoded at434a940). Existing
  boot d4ef80 makes CPed's stride1980 pool at434a928. Boot currently omits intelligence constructors and
  population session initialization. Coverage table and native sites in `docs/re-gta/skeleton.md`.
- engine-ambient ACKs ownership and startup dependency: no persisted boot state yet. Existing pool ports are
  reused; do not copy held snapshots into runtime. Physics owner supplies simulatorUpdate1080dd0 separately.
- Extended existing init writer report with `--boot`: matches exact generated instruction sites, distinguishes
  an absent function from a present function whose store is missing, and labels coverage separately from execution.
  Current lift names1777 samples (28 added since preserved report); all1749 common sample lines are unchanged.
  init_5 still62 snapshots,937 changed samples. Of3917 distinct static candidate stores,869 instruction sites
  appear in boot.inc and3048 are absent (zero function-only). This includes shutdown/other-phase candidates;
  it is not a count of required missing startup writes. Report `data/scratch/world-population/boot-writers.txt`.

## World-process and entity-control boundaries

- Shared bd8d6409d `WorldProcess` ports c4fde0 around mandatory world callbacks. Native outer-function oracle:
  100000 cases/1562822 callbacks/600000 checks/0, including mutated gates, encoded-pool argument, virtual
  inputs, native stack slots and tail call. Log `data/scratch/world-population/world-process-oracle.log`.
  Callees are controlled; this does not claim their implementations or a complete live world frame.
- `WorldControl` ports c50bf0: update masks4/8000/40/4000/8, the two stack-backed registered-reference lists,
  DeferredDrain f7a350, CPhysics1049720 boundary, vehicle-region hash lookup, player bookkeeping and reverse
  reference cleanup. Full source disassembly saved `data/scratch/world-population/world-control.asm`.
  The last +20 reference slot is not cleared by native cleanup itself; the port preserves this detail.
- Initial shared3ee51f380 test gave exact ordered callbacks/global state on20000 cases, but2000 special-path
  comparisons checked dead locals after the native frame had been released for its1178bc0 tail call. Fixed
  the oracle to compare only initialized/live locals; runtime implementation unchanged. Portable arithmetic
  target added. Final results follow below; no native control verification claim from the initial run.
- Boot owner published frameStack() (rejects before successful boot) and runCallback(rsp,VA,rcx). Control
  callbacks also need RDX/R8/R9, scalar XMM0 and RAX, so that simple callback API alone is insufficient.
  `WorldServices`/`ControlServices` remain mandatory abstract boundaries, not no-op replacements. Physics
  owner retains1049720/1049a80/simulator; whole-frame startup/state is still unavailable.
- Final sharedc50240edf native+portable WorldControl tests each pass20000 cases/929696 callbacks/476000
  checks/0 differences (2000 spatial queries,1168 actual selected-vehicle callbacks,2000 special-path tails).
  Callback order/defined inputs/return slots, live local reference buffers and all mutated global/heap
  inputs match. Both MXCSR modes cover signed zero/subnormal/NaN gate cases. Frame/outer/control/portable
  CTest4/4 PASS; Linux/Windows headcheck PASS. Pinned command:
  `ctest --test-dir data/build-head/c50240edfe10b38824e23808af054e357a816a88/build -R '^(frame_oracle|world_process_oracle|world_control_oracle|world_control_portable_oracle)$' --output-on-failure`
  Logs `data/scratch/world-population/frame-suite.log` and `frame-suite-detail.log`. Services remain controlled
  in this oracle; no recorded whole-frame or runtime integration claim.
- Next dependency located: entity registry dispatchfed690 ->fed6e0, callback table4454470 indexed by
  popcount(mask-1), inline24-byte registry entries at444b230/count4454468. Count re-read after actual callbacks,
  TLS590 bit0 enables deferred-removal buffer4454570; TLS638 guards on-demand initialization241a7bc.
  It is not a fixed snapshot loop. All operations belong to this scope; native control oracle is ready for
  its future binding.
- Shared901b73db9 entity dispatch native100000 cases/763818 updates/94446 TLS initializations/74875 removals/
  300000 checks/0. All33 callback table indices are distinguishable, live count/mask mutations and deferred
  removal writes agree. Scheduler/control/entity CTest5/5PASS; logs `entity-suite{,-detail}.log` in own scratch.
- `NativeWorldServices` connects the scheduler, outer/control passes, entity registry and existing population/
  AI drain entries without loading captures or owning/resetting their state. Every unresolved callback passes
  to a mandatory service; boot/physics/other systems are not skipped. Population held engine-memory tests now
  enter through this dispatcher; captures remain test-only. Shared6f9fcf8df entity oracle100k/300k checks0
  through the new router. Scheduler/control/entity/post suite6/6PASS; Linux/Windows headcheckPASS.

- PopulationPost f03510 waits through mandatory1387e0 until the live job counter clears, calls result
  applicationf03640, preserves unsigned timer wrap/reset and 3c-byte cache flags, then tail-enqueues141f70.
  Shared6f9fcf8df original50000 cases/130000 waits/49230 launches/200000 checks0. Pending result/worker
  services remain explicit; this does not skip those bodies. Logs `dispatch-suite{,-detail}.log`.
- Regenerated all seven preserved traffic trees with published CRT memory register/stack semantics and
  unchanged trace unions (a458aca8d lifter exact-byte match). Dispatcher generation is also current; no
  additional native instruction paths. Paired corrected gta_dump.h oracle bindings are on shared main.
  Validation of all45 held calls waits for publication; no mixed-build verdict. First tmux launch attempts
  parsed bash `$?` under the server default fish and never started; direct /bin/bash argv launch succeeded.

## 2026-10-03 21:20: CRT baseline and real runtime service binding

- Shared31fd4872798a83a9c9d99b3a5d9503e6076aaf2c all traffic_22/23/24 held calls completed:45
  port/native calls0; engine-memory225 checks0 via native world dispatcher. Original-recording gates retained
  and pass. `verify-pinned.log`, `traffic-crt-baseline.json`, per-session logs in own scratch; pinned to end rc0.
- Production traffic still had replay-only service replacements, despite no capture loader in the dispatcher:
  allocator1392b0 discarded pool input, free/reference operations skipped, locks skipped and jobs serialized.
  TrafficServices/TrafficServiceScope replaces these with mandatory fullCpu/stack service dispatch. Fixtures
  move to tests/traffic_fixture.h; population worker entries retain fullCpu exports. No runtime snapshot/arena
  or inline enqueue substitute. WIP pending regenerated code +shared oracle validation.
- engine-ambient owns new boot fullCpu CallbackRegisters export and {entry_rsp} lifter placeholder; imports
  remain explicit required services. vehicle-runtime approved only fixture include/assignment transfer in
  vehicle_physics_replay.cpp; native CRT exports, input gates and driving replay logic remain unchanged.

- Regenerated seven trees with published9e5e1681b {entry_rsp} CALL/tail expansion; syntaxPASS (vehicle
  replay needed its usual port/include search path). Exported population workers keep the supplied fullCpu.
  BootTrafficServices uses published CallbackRegisters direct/import APIs; binding is process-wide atomic
  and must outlive native jobs/worker threads. No fixture fallback in production. Shared publication and
  regression pending. Worker callbacks f02a30/94ec30 remain absent from boot dispatcher; handed off.
- PopulationResults f03640 ports the live manager/bitmap scan, callback-mutated counts, eligibility flags,
  48-byte rows and SIMD-refined mean. Native intelligencef69bd0 and velocity vf388 remain required; pure
  atan2 reuses exact CRT. Native oracle pending shared build. f03510 oracle controls result service directly
  now that the production router dispatches actual f03640. Wrong test IAT slot corrected5122640→5122644
  from f036a2 RIP+disp before any native test run; no runtime fix/tolerance change.
- Notice21:00 scratch pending_lift.py+relift.sh removed21:34 after30min/no objection,unused jobs finished.

## 2026-10-03 21:52: required native services and population result checks

- Published142c0ba38 moves allocator/reference/lock/job substitutions into test-only TrafficFixture and
  regenerates all seven traffic trees with native CALL/tail entry slots. BootTrafficServices retains every
  GPR/XMM through boot direct/IAT exports; process-wide scope spans host workers. No capture loader or
  fixture fallback in production. Boot still has not returned; full frame dispatch remains open.
- Published142c0ba38 shared world/population7/7PASS. f03640 original10k live-pool fixtures:15,044 velocity
  callbacks,57,344 intelligence callbacks,40k state/order checks0. Callback-mutated manager/bitmap/count,
  missing entries, eligibility flags and zero/subnormal/infinite/NaN speeds retained. No recorded full-frame claim.
  Evidence native-world-suite{,-detail}.log; portable result variant queued for the same fixtures.
- Publishedff1203a32 actual required-service path CallTrafficService -> BootTrafficServices -> boot
  dispatch vs installed UCRT:300k calls/10.2M complete register/stack/overlap checks0, alternating direct
  thunk and IAT entry, CALL and tail stack slots. Ordinary vehicle-owned CRT target is unchanged. Native
  trampoline was reused after owner ACK21:41; traffic-boot-oracle{,-detail}.log. Linux/Windows headcheckPASS.
- Native UCRT rand/srand use thread data+1c; shared crtRandSeed was process-global. Proof ucrt-{rand,srand}.asm
  handed to engine-ambient, which ACK21:51 owns per-thread seed and guest-transition reset. No shared CRT edit here.
- Exported existing162b9d0/cd3dc0 task base destructors unchanged as TaskReleaseCall at vehicle owner's
  request; reference/resource services remain required. Common serialphysics test-fixture extension
  handed to physics-runtime21:51; production lock/wake behavior is not replaced.
- Pinned45-held native-services regression runs separately from baseline; native-services-verify.log/rc
  and native-services/ contain evidence. Wait for completion before declaring that regression passed.

## 2026-10-03 22:50: boot composition, constructors and population configuration

- Required-service traffic regression finished on142c0ba3817602788351d45fab454090f0352cdf:
  traffic_22/23/24 all45 held calls/engine-memory225 checks0, original-recording gates retained.
  `native-services-verify.log/rc`, `native-services-summary.json` and `native-services/`; rc0.
- Portable f03640 result oracle on69a09144c matches the native result test:10k live-pool cases/40k
  state/order checks0. Existing task base destructors162b9d0/cd3dc0 exported unchanged for vehicle owner.
  Vehicle owns the narrow162ca90/162b9d0 recorded coverage extension and vehicle_physics_replay again.
- BootPopulationBindings registers existingf02a30/94ec30 workers and constructor/config callbacks through
  ambient's full-register external dispatcher. The process-wide native service scope must span all workers;
  callers join them before destruction. Shared2542b5073 held18/18 callsPASS through actual boot worker
  dispatch, vehicle jobs9 and ped jobs0 explicitly reported. First per-run ped coverage assertion failure
  is retained in boot-workers-verify.log; corrected coverage in boot-workers-verify2.log/rc and boot-workers2/.
- Shared2542b5073 independent positive94ec30 original-worker test:20k cases/20k actual QPC callbacks/
  680k full-register/stack/heap checks0. Native job completion walk remains real; unrecorded wake path is
  excluded. Direct/IAT memory adapter300k calls/10.2M checks0 retained. Initial fixture padding mismatch
  was fixed with complete byte snapshots, without changing production or comparison scope. Evidence
  `boot-worker-oracle2{,-detail}.log`; failed first oracle log retained.
- BootWorldFrame composes mandatory traffic/boot/physics services and registers existing NM worker exports
  21b5660/21b8bd0/21b9770. Uses live skeleton, supplied actual TEB and timer, and boot::frameStack() only
  after successful startup. Existing simulator step/flush and physicsFrame are reused; no replay state
  or fixture initializer. Publishedf4b71e213 registrations; shared997376b6f constructor/link+boot-bound
  ped factory/pool20k cases/180k checks0. This does not execute a complete live world frame.
- Native d69050/d4e8d0 ped-intelligence factory/pool now translated with required allocator/config/TLS/
  pool services. Encoded pool434a940/key434a948/valid434a938, factory vtable2633288 and count434ab4c
  retained. Original20k cases/73,333 callbacks/6,667 TLS inits/180k checks0, both direct and actual boot
  external dispatch. Underlying15a490 pool allocation is controlled by this oracle.
- Native d6a5a0 population limits and13b9040 quality interpolation translated after ambient's narrow
  helper transfer. Live config pointer rereads,32-bit subtraction, native float rounding/CVTT and unsigned
  minimum clamps preserved. Shared3aaa0c8b4 direct/boot pool+config CTest4/4PASS; each config20k cases/
  83,334 callbacks/13,335 TLS inits/200k whole-heap/global/TLS/order/return checks0. Includes callback-mutated
  config endpoints/pointers,zero/subnormal/negative/infinite/NaN quality. Pools remain20k/180k0 each.
  Evidence `population-config-suite{,-detail}.log`; Linux/Windows shared headcheckPASS.
- d6a6d0 session-array initializer remains open: its scattered native prefix calls startup tracker9511f6/
  142c40 through1d84ae3/GetSystemInfo. Audit handed to ambient; no prefix skipped, no broad boot helper
  duplicate. Only d6a5a0/13b9040 completed. Actual startup, model/path/pop-cycle residency and Game
  population frames remain pending. No live-frame, render or Feel claim.

## 2026-10-03 23:00: vehicle-intelligence factory and encoded pools

- Full native f781a0/f66600/f781e0 translated, existing ebb710/TLS/allocator/config/pool services
  required. Factory constructs stridea80 intelligence pool and stride8 optional-entry pool in order.
  Both advance live28d2dd4; encoded pools4437460/key4437468/valid4437458 and444a2b0/key444a2b8/
  valid444a2a8 remain native. New VehicleIntelligenceInit exports and actual boot registrations reuse
  BootPopulationBindings; no vehicle task/input/control edits. Startup443beb0 factory store30f4
  remains boot integration pending; constructors alone do not create Game vehicle handles.
- Shared6cbce8b05e717f4d41f067a9313f34a7bef7eefc direct+actualboot pool/config6/6PASS. Each vehicle
  oracle20k cases/110,002 callbacks/10,001 TLS inits/200k heap/global/TLS/order/return checks0.
  Original functions unmodified; required allocators/config/pool/TLS controlled. Existing ped pool
  remains20k/180k0 and config20k/200k0 on both paths. Syntax +Linux/Windows headcheckPASS.
  Evidence `vehicle-pool-suite{,-detail}.log`, `vehicle-intel-{factory,pool}.asm`, recipe lift_pools.sh.
- Protected d6a6d0 prefix audit corrected:6a1d56 calls9511f6->70cb09 then reaches389ab2, relying
  on protection return rewrites before d6a6dd. This is not a normal leaf callback to omit. Full array
  initializer remains open, guard/source audit handed to ambient22:58. No live-world/runtime claim.

## 2026-10-03 23:09: native AI-LOD registry resize

- Full d93a80/f64d50 callees ported: ped24-byte and vehicle16-byte registries retain allocation growth,
  capacity on shrink, requested used count, odd/even entry copies and native18d0 free order. Allocation
  18b0/free18d0 remain required. Exports registered through the same BootPopulationBindings callback
  list; protected init rootsd939c0/f64ce0 remain open. No old body existed in boot/traffic audit.
- Shared3677ae182a62da037bcb34495e4a338f00c29149 direct+actualboot pool/config/LOD8/8PASS; each
  LOD20k cases/18,789 allocator/free callbacks/80k heap/TLS/order/return checks0. Whole old/new storage
  compared with original roots unmodified, controlled allocator/free; old storage poisoned by free so
  copying before free is checked. Existing pool/config oracles retain their native counts/zero differences.
  Evidence `lod-suite{,-detail}.log`, `ped-lod-resize.asm`, `vehicle-lod-resize.asm`; syntax and shared
  Linux/Windows headcheckPASS. No live population/frame claim.
- Current guest boot is serialized and handOff restores global TEB/TLS each guest turn. Concurrent guest
  execution remains unsafe with that header. Ambient claimed thread-local TLS+actual-TEB accessor23:07;
  regenerate only owned traffic/pool trees after published dependency, preserving vehicle-owned
  162ca90/162b9d0 coverage. Physics owns its explicit ped TLS exports; vehicle owns BootVehicleBindings.

## 2026-10-03 23:58: actual thread state and world provider composition

- Ambient nativeTeb()/NativeTebScope dependency consumed. Eight owned generated traffic/init trees now
  use the actual scoped guest TEB at708 GS reads. Normalizing only that accessor leaves instruction
  bodies identical; the sole other difference is an ephemeral /dev/fd recipe-comment number. Current
  seven inherited trace unions and vehicle-owned162ca90/162b9d0 additions retained. No guest parallelism
  claim: boot still serializes guest turns. UpdateEntities uses actualTEB; BootWorldFrame scopes caller's
  retainedTEB across every frame call. Workers use the current guest-turn accessor.
- Published7804caa1746a7b53180908a72927675ca377112f shared entity/pool/config/LOD12/12PASS,
  Linux/WindowsPASS. Entity direct/default and direct/borrowed each100k cases/763818 updates/94446
  TLS inits/74875 removals/300kchecks0. Actual boot/default and boot/borrowed each100k cases/763818
  updates/300kchecks0 on initializedTLS/deferred0 subset. Borrowed defaultTLS is deliberately poisoned;
  full direct oracle retains initializer/deferred-removal edges. Controlled callback page3200000 verified
  whole4096 byteszero; earlier hostVA rejection and nonempty3000000 fixture failures retained.
- Exact7804 pin full traffic_22/23/24 all45 held calls PASS (5hooks9each), engine225checks0 and native
  recorded/self/translation gates retained. No recordings or production services changed. Capture heaps
  remain test-only. Evidence teb-suite{,-detail}.log,teb-held-summary.json/log,teb-relift-proof.json.
  First launcher used incorrect recording spelling and did no work; teb-held-first.log/rc retained.
- Queued BootWorldFrame canonical vehicle provider member, seven actualTEB ped roots and six Euphoria
  fullCPU roots beside existing three NM workers. No copied/recreated bodies. Existing translated boot
  definitions remain dispatcher priority; required unknown services remain explicit. Provider composition
  initially failed shared link before the updated physics dependency, and later candidate had only new
  path-reader/oracle runtime-symbol failures. Corrected path frame operation resides in world_frame.cpp
  so cache-only paths_live retains its existing dependencies; oracle supplies explicit image bindings.
- Queued missing nativef4ff60 junction expiration (phase8/16,32 live entries,strict unsigned wrapped
  timestamp+60000 comparison,timer reread after each expiry). Router+actualboot registrations and
  original whole-object/global100k-case tests added. Also queued d8cc60 CPopCycle outer frame, native
  signed half-budget/live counters,cached/playerposition,query-mutated change gates,force clear and six
  required callee boundaries. Original mutable-callee/global/position/order tests added for direct and
  boot dispatch. These new ports currently syntax PASS only; shared numerical checks remain pending.
- Full boot has not returned. Factory stores30d8/30f4, guardedLOD/session initialization, model/path/
  popcycle residency and complete live world frame remain open. No player/vehicle-handle or Feel claim.

## 2026-10-04 00:12: canonical collider export collision

- Remaining shared world-provider link failure isolated by linking owned world_boot.cpp against published
  1aabd5a79 libraries only (link diagnostic; ABI-mixed executable was not run). libtse_simulator.a's
  simulator.cpp.o and libtse_ped_runtime.a's collider_job.cpp.o both strongly export lift_1077ec0.
  Physics-runtime owns both recipes/bodies and was handed the exact error; do not recreate or edit them.
  Evidence world-boot-link.log. This explains actual-boot target failures; new direct targets linked.
- c7fa50 paused-world boundary port prepared while that dependency is pending. Native entitymask10 pass,
  phase2 query/fragment/release, zero-dt104abc0, actual player query787720 and104ac00 tail use mandatory
  services. Existing world_control_oracle extended with paused mode; native+portable CTests reuse its
  same stack/heap/event fixture. SyntaxPASS; no shared numerical verdict yet.

## 2026-10-04 00:24: composed world boundary checks

- Physics-owned duplicate collider C export removed in72bab3123; bodies unchanged. Provider composition
  and new world ports now published35970b8444500ccff34b4291cdc8992ebc6985a0, Linux/WindowsPASS.
  Shared25/25 scheduler/outer/control/paused/entity/post/results/pool/config/LOD/path/cycle CTestsPASS.
  Actual-boot tests construct the canonical vehicle/ped/Euphoria provider bridge and remove bindings;
  native boot has not returned and no complete live world/physics frame is asserted.
- Junction direct+actualboot each100k cases/50k active phases/750008 expiries/200k whole-object/global
  checks0. CPopCycle direct+actualboot each100k/544286 mandatory callbacks/97143 notifications/50k cached
  positions/700k global/position/order checks0. Native roots left byte-identical; cycle callees controlled
  at explicit boundaries and can mutate counters/type/force/settings. Signed extrema/odd half-budgets,
  unsigned clock wraps and exact deadline equality covered.
- Paused control native+portable each20k cases/44992 callbacks/460k checks0, including5000 original-stack
  physics tail calls. Regular control retains20k/929696 callbacks/476kchecks0. Existing original whole
  scheduler/entity/population and pool/config/LOD counts unchanged. Evidence world-composed-suite{,-detail}.log
  and world-composed-pin.txt. Initial test command mistyped full SHA and ran no tests; first log retained.
- Five checked entity-physics roots1047ef0/1049b30/10485c0/1079b40/1034b90 additionally queued in
  BootWorldFrame fullCPU registry, currentactualTEB perguest turn. Canonical owner API only. Initial merge
  conflict was on the same already-merged world_boot.cpp history; clean rebase requeueda66f2c529.
- Caller handoff: retain BootWorldFrame before translated boot starts workers, then advance actual timer
  and update boot-created skeletonG(29c7b10),mode2 only after successfulboot::frameStack(). Current Game
  Boot maps image/timer only; no tracked runtime calls fullboot/world frame. Lead/ambient own caller and
  startup completion. Do not patch their files or substitute initialized pools/handles/snapshots.


## 2026-10-04 00:51: live callback registration and periodic population count

- Five canonical entity-physics fullCPU bindings published by85750c66d; actual boot constructor/router
  subset8/8PASS. Entity default/borrowed TEB, path/cycle and pool/config/LOD routes retained their native
  checks. Evidence entity-bindings-suite{,-detail}.log and pin file. Initial launcher used nonexistent
  linux/ directory and ran no tests; entity-bindings-suite-first.log retained, corrected build/engine run.
- Published ef7e957b52dcd3894ae2fb19ab740c656a54bf85 Linux/WindowsPASS; shared15/15 entity/registration/
  ped-count/cycle and boot composition tests PASS. Native fed200 clears exactly32 callbacks with XMM0=0,
  leaving deferred pointer4454570 untouched. fed280 preserves native uint32 decrement/popcount, including
  irregular masks and slot32 on zero. FullCPU direct100k/400k checks0, registered boot100k/300k0; each
  includes20k clears and816 zero-mask writes. Original leaf bytes remain unchanged.
- Native d8d160 counter uses unsigned2000ms elapsed, live encoded CPed pool434a928, bitmap validity and
  actual1091/14b9 flags; no captured pool or factory is installed. Direct20k/160k checks0, boot20k/140k0:
  each13,332 scans,13,203 counted,10k reverse-stride cases and1,177 empty pools. Signed/zero strides,
  uint32 clock wrap and exact period equality are checked across all CPU lanes, heap, globals and stack.
- CPopCycle parent now executes the actual counter on both sides, retaining five controlled boundaries.
  Direct/boot each100k/444,286 callbacks/97,143 notifications/50k scans/24,797 counted/1M checks0.
  The earlier six-boundary544,286/700k oracle remains historical evidence, not this new composed result.
  Six physics-owned checked slice roots additionally registered via canonical runSlicePhysics/current
  nativeTeb:104acd0/1079b90/1003f60/13bf4f0/1074260/1ef7b50. Owner native+portable9.36M0 proof reused;
  actual boot constructor/link tested here, no duplicate body. Required reactions104af80/13bd360 remain.
- Logs population-counter-suite{,-detail}.log and population-counter-pin.txt retain all15 native results.
  Native CGameWorld init c4f210 registration LEAs inventoried in world-init-registrations.json; twelve
  unique nonnull callback roots are absent from all existing generated trees. Startup root transfer
  requested from ambient before editing; no captured table pointers are used as a runtime substitute.
- Full native startup, actual world/frame handles, guarded initializers and model/path residency remain
  pending. No live population frame, complete physics frame, gameplay/Feel or row verification claim.


## 2026-10-04 01:25: native registered entity callback composition

- Published9b269ba00 seven previously absent c7f proxies:560/580/5a0/780/7a0/940/950. Direct and actual
  boot each140k cases/60,047 virtual tails/700k completeCPU/heap/guest-stack/callee/global checks0;
  legacy entity default+borrowed routes retained,6/6PASS. Callee return/argument effects are controlled,
  not downstream entity-body verification. RIP-indirect native fixture jumps preserve all registers.
  Evidence world-callback-suite{,-detail}.log and world-callback-pin.txt; original root bytes unchanged.
- Published7f4b18ca75978a9d85325d484e44f5ae224664f8 extends the same recipe/API with c7f6b0 component
  history selection and c7f350 manager routing. Nine roots direct+actualboot each180k cases/85,338
  required tails/900k fullCPU/heap/stack/callee/global checks0;10/10 shared entity/registration/count/
  callbacks testsPASS, Linux/WindowsPASS. The component selector preserves all four history slots,
  sentinel12, null instance/slot gates and mandatory15dd0f0 tail. The manager wrapper reuses original
  and canonical boot1afe900 cached-getter bodies, including their guest stack writes, then requires
  1afe150. Cache-positive getter branch only; allocator branch remains existing boot owner evidence.
- Actual canonical service scope and BootWorldFrame registered dispatch are exercised with complete
  GPR/XMM inputs/outputs; no copied manager/helper implementation. Original proxy bodies untouched.
  Five virtual plus two fixed tail targets are controlled in this boundary oracle, not runtime.
  Current BootWorldFrame has11 void world roots and39 fullCPU roots, including these nine callbacks;
  canonical vehicle provider and actual TEB lifetime remain unchanged. Recipe lift_world.sh has one
  generated world_entity.inc and public WorldEntityCallback in existing traffic service translation.
- Exact published pin is in world-manager-callback-pin.txt; logs world-manager-callback-suite{,-detail}.log.
  Native c4f210 ownership transfer requested00:50/01:20, awaiting ambient ACK before startup body edits.
  Three remaining registered roots c7f370/c7f5d0/c7f7e0 are absent; their required child bodies must be
  reused. Full startup, actual caller/handles/world state/residency and live population frame remain open.

## 2026-10-04 02:05 — Complete registered callback boundaries and vehicle AI CPU entry

- Published 71383c487679f8574b2f66b32acf58e0653b404d Linux/WindowsPASS,12/12 shared entity/borrowed-TEB/
  registration/counter/callback/vehicle-AI CTestsPASS. Exact pin/logs world-complete-pin.txt and
  world-complete-suite.log. All12 registered callbacks direct+actualboot each240k cases/180699
  controlled calls/1.2M wholeCPU,heap,stack,ordered-callee and global checks0;7186 held-reference
  appends,3962 classifications,235 sentinel-owner clears,15773 registry-flag updates and1073
  native deferred removals. Remaining downstream entity behavior is controlled/mandatory, not hosted.
- Existing recipe lift_world.sh now exports c7f370/c7f5d0/c7f7e0 too. Native signed512/16/50 limits,
  status/type/component/history/epoch gates, exact dt lanes and retained-reference reactions match.
  Original roots are byte-unchanged. Ordered fullCPU event capture uses distinct checked private
  leaf tags; it replaces the one-call fixture record, not runtime services. Original and canonical
  boot1afe900/33e90/7142e0/fed330/fed410 reused. Reference fixture covers already-held references
  and sentinel-owner clearing; registry fixture retains an existing entry+deferred descriptor,
  with a controlled index query. Allocator/full reference-pool behavior is not a new proof here.
- Earlier11-root publishedd52d62254 direct+boot220k/1.1M0 retained. First12-root1c6029399 boot
 240k/1.2M0 passed, but direct stoppedfed469 because its canonical boot helper had no fixture
  index-query binding. Fixture correction binds the same leaves on both routes; failed original
  log world-all-callbacks-suite.log retained, no native root/runtime change or tolerance relaxation.
  Intermediate summary format corrected before11-root proof; numerical checks unchanged.
- dd2140 fullCPU VehicleAIStep(LiftCpu&) and BootWorldFrame route reuse the complete inherited trace
  union. Generated bodies SHA2566db42ca362b0ea1f86b2d66af697176fe943f69fbaf12080a77e2bf9b120f929
  identical after excluding command provenance+one export line. Published445a40006 two native ABI
  early gates direct+boot each100k/300k CPU-stack-state0;50k globalmode2+50k vehicleflag gates each.
  Traced active-body ProcessControl4179/0 is retained vehicle-owner proof, not this gate test.
  ai-export-{pin.txt,suite.log,body-check.txt}; vehicle-runtime consumes the canonical CPU API.
- Published2f42a7633 composes six newlychecked slice roots104af80/1071d60/1071e10/104bc10/104c0b0/
  104bf30 plus bounds9513d0/93a450 through owner public fullCPU/currentTEB APIs. BootWorldFrame now
  11void+51fullCPU roots, with12slice roots and canonical vehicle binding31roots. Constructor/lifetime
  composition is covered by shared12-test suite; physics owner19-root13.68M0/full19NM30.9M0 and
  bounds83raw/fourheld component evidence remains separate. No copied body or initialized store.
- CGameWorld c4f210 transfer still awaits ambient ACK; fullboot never returned and actual Game world
  caller/handles/residency remain gated. Next owned missing population budget stepd8cd20 is located
  (241instructions/1085B; actual13b9040/13d37b0 existing helpers must be reused). No live world/Feel claim.

## 2026-10-04 02:30 — Live population budgets and canonical simulator composition

- Published4ffb632b0e6020b238ef9632a46416661d7638ca Linux/WindowsPASS;14/14 shared entity,
  registration,counter,C7 callback,AI-ABI and population-tuning testsPASS. Newd8cd20 direct+actualboot
  each50000 cases/322376 controlled calls/250000 wholeCPU,heap,stack,globals,order checks0;
  7143 nullzones,9520 sqrt imports,20713 positive budgets. Original1085B root remains unchanged.
  The actual13b9040 quality interpolation and13d37b0 getter are reused on both routes. Settings,
  model/player queries and sqrt import51226fc are controlled in the oracle and mandatory at runtime.
  No pool,zone,model or residency state is initialized or supplied by a recording in the runtime.
- Native zone/density/scale/type/count gates, integer wrap/rounding and quality caps match. Float
  fixtures include signed zero,denormals,infinities and NaNs; nullzone still requires live quality
  configuration. Native authored constants remain unchanged. Recipe lift_pools.sh exports this
  budget step; publicPopulationTuning/fullCPU and BootWorldFrame dispatch share the one translation.
  Existing parentCPopCycle proof still controlsd8cd20; it is not yet a complete live cycle proof.
- Guest-stack comparisons now restore the identical pre-call stack before each translated run,
  retaining only the original caller return slot. All12 C7 callbacks still match each240k/1.2M0.
  Population-tuning-{pin.txt,suite.log,syntax.log,regenerate.log} retains numerical evidence.
- Published6266036acd2a1c4340ef055bbfaf94145331f3b9 routes existing simulator1080ae0/1ec8f30/
  1b44430/1077ec0/10768f0/10767e0 through the owner's canonical fullCPU API with actual nativeTeb
  and retained TimerHost. Matching actualboot constructor/entity/borrowed/C7 subset3/3PASS;
  simulator-bindings-{pin.txt,suite.log}. Native19-life/14-chain component evidence stays owner-held;
  1b44430 remains actualGTA CPed/NPC only, with no Peter/Miles ragdoll choice or invocation.
- Current publishedBootWorldFrame11void+57fullCPU roots. Queued38cb85f41 composes three published
  articulated roots plus checked13th slice1dbeee0 via existing owner APIs, no body copies. Domain
  history native+portable14.4M0 is separate from pending matching constructor/dispatch validation.
- Engine-ambient explicitly ACKED c4f210 wrapper/oracle transfer02:29 (prior01:16/02:06 ACKs were
  missed); no approval remains pending. Ambient retains the startup recipe/caller. Full startup
  still has never returned, so actual Game world frame/handles/residency and Feel remain open.

## 2026-10-04 02:40 — Native CGameWorld initialization

- Published50cb86761b9eb7b972fc933c50e936f2018a071c Linux/WindowsPASS;16/16 shared testsPASS.
  Newc4f210 direct+actualboot each100000 cases/500000 wholeCPU,heap,guest-stack,globals,ordered-call
  checks0;20000 mode1 initializations,13336 mode2 resets,13332 mode8 resets,60000 controlled calls.
  Native569B root unchanged. Existing original+translatedfed200/fed280 execute all15 registrations,
  including null slot and repeated callbacks. Allocation18a0,list constructor9412e0 and attachment
  tail940940 remain controlled in this boundary oracle and mandatory runtime services.
- Native mode1 writes the installed world callback and object mask1fe00001fff; modes2/8 retain exact
  reset widths/addresses and unrelated bytes. All16GPR/XMM,random pre-call stack and surrounding
  global/heap guards compare. PublicInitializeWorld and owned lift_world.sh recipe share one body;
  BootWorldFrame fullCPU route now62 roots. The boot owner retains startup recipe/caller integration.
  No replacement allocator/list lifetime or runtime initialization snapshot was introduced.
- Earlier992ba28d94f0432d179e25f99f066bc7da62b7a9 canonical three articulated entries and checked
  thirteenth slice1dbeee0 pass matching constructor/entity subset3/3. Owner native+portable420k/
  14.4M0 history evidence remains separate; articulated real-capture coverage remains unavailable.
- Logs world-init-{pin.txt,suite.log,syntax.log,regenerate.log} and articulated-bindings-{pin.txt,
  suite.log,syntax.log}. Initial syntax-command/fixture errors retained in first logs; no runtime
  correction or numerical tolerance change. Full startup/world handles/residency and Feel remain open.

## 2026-10-04 03:00 — Native world-region and list lifecycle boundaries

- Publishedf8a5e92573b6a5da0315567cc1175d51696b3065 Linux/WindowsPASS;20/20 shared entity,
  registration,counter,callbacks,AI,budget,world-init,region-helper and list testsPASS. Exact pin/logs
  world-lifecycle-{pin.txt,suite.log}. Complete world/frame gameplay is still unverified.
- New15c6d30/c1f7a0/787030/e153e0 direct+actualboot each80000 cases/179184 controlled calls/
  400000 CPU,heap,guest-stack,globals,ordered-call checks0. Native signed region index/count/null/
  active/epoch and entity type/component/model gates retained;actual region count is word2e9e7e2.
  33333 queries,17620 callback-mutated list counts,1190 empty lists. The existing791610 selector is
  exported from f03890 without copying or expanding its traced coverage; unseen type5/pool paths stop.
  Selector791610 and reactione14fa0 are controlled in this wrapper oracle and mandatory at runtime.
- Native9412e0 constructor and940940 node replacement direct+actualboot each40000 cases/233297
  controlled calls/200000 CPU,heap,stack,globals,order checks0;159964 removed nodes,13333 appends,
  1177 empty lists,10000 invalid-manager gates. Actual encoded manager operations,object header,
  retained head/tail clearing,per-node decrement,next clearing and nullable append match original
  unchanged152/141B roots. Allocation and manager/pool/reference-construction services remain required.
  Native1597e0 is manager reset,not a lock; its exact body is the next producer dependency.
- The first9e267b853 helper suite retained directC71.2M0 but three fixtures aborted on duplicate
  bindings:the newly-created frame already owned the controlled helper target. The fixture now clears
  its own binding before installing the same native/ported leaf;production strict ownership guards
  remain unchanged. world-helpers-suite-first.log/pin retained; no tolerance/skip or root-body change.
- Corrected world-init callback-table span4454460..445459f and guards pass5810 direct+boot2/2,
  each100k/500k0. Earlier50cb suite omitted actual callback-table state by comparing entity registry;
  first logs retained. Full20-test suite retains this correction and all12 C7 roots1.2M0 per route.
- Four generated world bodies moved byte-identically to world_entity.cpp inside tse_traffic;
  world-split-body-check.json records their unchanged SHAs. The existingselector has one thin CPU
  export;small world ports now compile separately from the2M-line traffic tree. Full20-test regression
  exercises canonical direct/boot ABI and provider lifetimes after this source split.
- Canonical1dc1f50 fourteenth physics slice additionally composed using owner's currentTEB/fullCPU
  API;owner15.12M0 proof stays separate. BootWorldFrame11void+70fullCPU roots. Native startup has
  never returned;world caller,live handles,pools/residency,actor and reference producers remain open.

## 2026-10-04 03:22 — Actual population flags and manager reset

- Published c78c306f7d467ca3ef7524d52df476a2e654110a Linux/Windows PASS; flags/budget four targeted CTests PASS. Native1332470 direct+boot each100000 cases/300000 fullCPU,heap,stack checks0. Budget fixture now uses original+canonical flags reader as well as existing quality interpolation/getter; obsolete controlled flags stub removed. Each budget route50000 cases/299520 controlled calls/250000 checks0,7143 null zones,9520 sqrt imports,20744 positive budgets. d8cd20 body SHA unchanged; settings/player/sqrt services and parent population-cycle composition remain open. Evidence population-flags-{pin.txt,suite.log,body-check.json}.
- Published62db24edd0a4b4223dce01df50cdbd17030ae6b7 Linux/Windows PASS; world init/list/manager6/6 CTests PASS. Complete153-byte1597e0 reset direct+boot each50000 cases/409722 controlled calls/200000 fullCPU,heap,stack,order checks0;25000 allocations,334722 frees,2942 empty chains. Retained slots,zero-capacity allocation,slot0 encoding and linked payload releases are native. Existing9412e0/940940 body SHAs unchanged. Allocation/free andccca30 tail are controlled in this root oracle and mandatory at runtime. Evidence world-manager-{pin.txt,suite.log,body-check.json}.
- BootWorldFrame now11 void+72 fullCPU roots. Ambient transferred narrowccca30 closure/API/recipe boundary03:15; existing ambient body must remain canonical, with fullCPU18d0 service. No fullboot, live world frame, handles/residency or Feel claim.

## 2026-10-04 03:30 — Canonical linked-list clear and actual manager tail

- Published21a6bfada1e9e0d7b1453424f97e3cb204ccfc1e Linux/Windows PASS;11/11 shared CTests PASS. Existingccca30 remains one body inside ambient1df1e30; public AmbientRegisters/clearLinkedList API carries all16 GPR/XMM through required18d0 service at actual return slot. Legacy audio caller retains its existing Host free boundary. BootWorldFrame fullCPU bridge composes this canonical body; now11void+73 fullCPU roots. Ambient narrow ownership transfer03:15 retained; no boot recipe/caller edits.
- Original87-byteccca30 unchanged. Direct+actualboot each50000 cases/399979 controlled frees/2942 empty chains/200000 fullCPU,wholeheap,gueststack,order checks0,including callback-detached heads and inserted predecessors/search misses. Original1597e0 now tailcalls actual nativeccca30; port does likewise. Each manager route50000 cases/759701 controlled allocation/free calls/734701 frees/200000 checks0. Controlledccca30 answer was removed from fixture; allocation/free themselves stay mandatory controlled services.
- Regeneration uses current lifter: all79 closure functions retained;ccca30 instructions change only at free service/return slot plus comment whitespace. Other closure text picks up current CPU alias/G return-slot/native CRT lowering. Existing original ambient setup matches26618 calls/41.28MiB globals/1713KiB arena;200 entity cases/3053 updates0,2000 zone cases/83140 updates0,metadata4managers/152chunks/184523objects0. No unrelated semantic regression observed. Evidence world-linked-{pin.txt,suite.log,body-check.json};first syntax log retains unsupported site placeholder,corrected syntax uses actualCALLslot.
- Existing task bases1642ab0/15d5590 exposed only through TaskReleaseCall; generated f7 tree unchanged. Vehicle owner requested composition and owns teardown regression;1642ab0 active+40 paths still stop at original unseen instructions. No fullboot/live world/Feel claim.

## 2026-10-04 03:42 — Reference stores with actual pool slots

- First published85424c0642448012ecc156b04006e322c4567058 Linux/Windows+10/10PASS. Complete1293-byte93e670 reference constructor direct+boot each20000 cases/120000 controlled calls/100000 fullCPU,wholeheap,gueststack,globals,ordered-call checks0. Pool pointer transforms,bitmap marks,object index,dual headers and679944 retained records match original. Each route20000 narrow/20000 wide pool configurations;these counters count configured pools,not repeatedDIV instructions. Initial board summary miscount was immediately corrected;world-reference-suite.log is authoritative. Earlier9412e0/940940/1597e0 bodies remain SHAexact.
- Publisheddc256be74c0658fdcbb3e04f5597f06f3d8fc00f Linux/Windows+10/10PASS. Same constructor now uses original and canonical existing1e700f0 body for all80000 pool pops per route;only40000 storage159880 calls controlled. Each20000 cases/100000 fullCPU+heap+stack+globals+order checks0,679944 records. Native pool head/count mutations and complete outputs compared within parent;controlled pool-pop answers removed. PopulationSlotAllocate exports existingf7 body without copying/regeneration;size/free-count failure paths remain explicit original unseen stops. Runtime never initializes pools. Evidence world-reference-slots-{pin.txt,suite.log,syntax.log}.
- Eight checked contact pool/history/flag/release/model-getter roots composed through runSlicePhysics with actual thread state:1dbecb0/1dbefc0/1dbed40/1dbedb0/1dc1eb0/1dc1de0/1dc3c60/98c610. Owner115f4e6cb native+portable720k/21.6M0 proof retained separately;our ten constructor/lifecycle tests check composition regression,not new complete physics invocation. BootWorldFrame11void+83 fullCPU roots. Live boot,world caller/handles/residency still pending.
- Vehicle teardown owner85424c064 checks4/4PASS after requested1642ab0/15d5590 routing;100k/1.4M direct+boot0,active clip/helper/last-owner/physics gaps explicit. No DRIVING1 or Feel promotion. Missing159880 storageallocator is next native world dependency;15a180/159a90 coalescing/reinsert bodies still require ownership audit/services.

## 2026-10-04 03:52 — Retained storage allocator boundary

- Publisha90847e1d2cdad4485c2e96a1d2f295090644bbb Linux/Windows+14/14 shared CTests PASS. Complete523-byte159880 direct+actualboot each50000 cases/96828 controlled calls/200000 fullCPU,heap,stack,order checks0;10084 compaction callbacks,31933 header allocations,22878 remainder insertions,7143 empty stores. Tests include interior-fit/null paths,wrapped SIMD capacity sums,retained node insertion and callback-mutated free counts. Native root bytes unchanged;four prior world bodies SHAexact. Runtime allocation/free-block producers remain mandatory.
- Firstb1927a051 suite12/14 passed existing callbacks/init/list/manager/reference;new storage tests crashed before comparison. Native18a0/18b0 are16 bytes apart;24-byte tagged fixture stubs overlapped. GDB stopped at overwritten18b0. Fixture-only fix uses5-byte entry jumps to separate controlled thunks, preserving CPU and return slots. Failedsuite/pin/rc retained as world-storage-*-first plus first-crash.log;new authoritative world-storage-corrected-{pin.txt,suite.log}. No runtime body/tolerance/skip changed.
- BootWorldFrame11void+84 fullCPU roots. 159880 storage callers still require15a180 actual compaction,18b0/18a0 heap and159a90 remainder insertion. Full native353-byte15a180 and895-byte159a90 sources read;15a180 moves64-byte storage via existing boot2479f20 then rewrites owner headers/indices,not just merging free counts.159a90 grows/inserts/joins its sorted ranges;15d270 insertion helper remains absent. Continue with canonical helper ports/parent composition; no live frame/fullboot/Feel claim.


## 2026-10-04 04:14 — Actual retained storage closure and reference constructor

- Shared3f6997855b90c6fb37375ebc6503274716b1ce93 Linux/Windows PASS;16/16 world CTests PASS. Native15a180353B compaction,159a90895B free-range merge/growth and15d2701163B insertion translated in the same world_list recipe/API; prior5 root bodies SHA exact. Mandatory allocation/free services and live manager/storage remain caller-owned. Runtime reuses actualboot2479f20 memmove; no generic memory substitute or captured storage.
- Direct+actualboot each150000 cases/600000 wholeCPU-heap-stack-order checks/0:28571 actual installedUCRT memmoves,11538 actual nested insertions,41457 allocation/free calls,21323 allocations/20134 frees,2621 allocator-overlap cases,7220 nonpositive insertions. Original3 roots untouched. Includes scalar/SIMD prefix+tail shifts, linked-header/index rewrites, adjacent free-range joins, null arrays withzero capacity and allocator overlaps. Logs world-storage-helpers-{pin.txt,suite.log,body-check.json}.
- Shared10b6e8eecd0e02bd05950b1fc9934b6f7e8db2c1 Linux/Windows PASS;18/18 world CTests PASS. Composed93e670 uses actual existing1e700f0 pool pops and actual159880/159a90 storage allocation/reinsert, removing its two controlled storage answers. Each2000 cases/12000 wholeCPU-heap-stack-global-order checks/0,8000 actual pool pops/8000 controlled heap allocations,5248000 actual64B records,2000 narrow/2000 wide pool configurations. Entire2720-record retained backing and headers/list/free ranges compared. Original1293B unchanged; the distinct20k small-header caller boundary proof stays labeled controlled storage. Logs world-reference-storage-{pin.txt,suite.log};allocator services still mandatory.
- BootWorldFrame now11void+89fullCPU roots, including the owner-checked1dbddb0/1dbce10 canonical APIs (ownerf7113b015 native+portable760k/23.04M0 proof separate). Full startup has not returned; Gameworld caller/handles/residency and Feel remain pending. Fragment-childff1b00 export/boot binding prepared next; six unrecorded branches retained, no full-path claim.


## 2026-10-04 04:26 — World construction/init composition and fragment-child query

- Sharedcd31aa135facdcce41f46215bf76a7497ee3b67e Linux/Windows PASS;8/8 query/reference/construction tests PASS. FragmentChildEnabled(LiftCpu&) exposes existingff03890::fff1b00, retaining a single canonical traffic body and its six explicit unrecorded null/type1/type2 stops. Direct+actualboot each100000 cases/300000 wholeCPU-heap-stack checks/0:49951 enabled/50049 disabled/5883 signednegative slots;105B original unchanged, no leaf answers. Physics owns further branch evidence/import from ped. BootWorldFrame11void+90fullCPU. Logs world-construction-suite.log and pin.txt; earlier771edPENDING merge rejection retained, both owners' row updates preserved on clean requeue.
- Same sharedworld9412e0 constructor composes actual1597e0 reset+canonical ambientccca30 clear, complete existingboot15a7c0 slot allocation and actual93e670/1e700f0/159880/159a90. Each2000 cases/12000 CPU-heap-stack-global-order checks/0/5248000 retained records; native152B root unchanged. Includes the terminal pool slot generation/tail stores in existingboot15a7c0; its five partialtrafficcopies were not relifted or copied.
- Shared37db1599aeb1c39b3e0df0de7e50f2dd3f20c6a5 Linux/Windows PASS;8/8 reference/world/init tests PASS. Complete CGameWorld c4f210 mode1 now uses original+canonical registration(clear+15callbacks),world9412 constructor/storage93 and940940 attachment. Each2000 cases/12000 fullCPU-heap-stack-global-order comparisons/0,8000 existing pool pops/12000 controlled heap allocations/5248000 actual64B records. All callback table guards, published3ed9ac0 and global list heads/tail/count compared, original569B unchanged. No constructor/attach/storage/pool answers in composed mode; native allocator services remain required. Logs world-initialized-{pin.txt,suite.log}; first fixture array-signature syntax failure retained/fixed only.
- These are bounded differential fixtures. Full native boot has not returned; actual Gameworld caller/handles/model residency and live allocator/Feel remain required. Currentc1ea30 existing component query export prepared next, no body regeneration; vehicle16d5790 canonicalization narrowtransfer04:18/24 authorized to vehicle-runtime and does not change this proof.


## 2026-10-04 04:48 — Component query and native zone arrays

- Shared bd1423bbe3b349062db5a8ad73ccf4db9118131d Linux/Windows PASS; six component/region/fragment CTests PASS. WorldComponentQuery exposes the existing c1ea30 closure without body regeneration. Direct+actualboot each100000 cases/300000 wholeCPU-heap-stack checks/0:50000 type3/50000 type4,50000 actual53eef0 getter tails/50000 actual975500 read-only tails,14286 absent resources. Original c1ea30/c1ea70/53eef0/975500 unchanged; null/type5/create edges still stop. Logs world-component-{pin.txt,suite.log}. Canonical27 checkedphysics roots composed separately, using actualTEB and retained timer; owner840k/25.2M proof remains separate.
- Shared019bddb2ca72bf93285e62333d356947d67499cd Linux/Windows PASS; eight zone/storage-helper/construction/init CTests PASS. Ordinary CPopZones dae3e0(304B) anddae510(322B) translate native56B/20B arrays in existing world_list recipe/API. Each direct+actualboot100000 cases/400000 wholeCPU-heap-stack-ordered-call checks/0:130299 controlled heap calls,66667 allocations/63632 frees,12118 allocator overlaps. Copies retain native scalar/SIMD order; authored defaults retain unwritten fields and bit masks. Original roots unchanged, previous8 world root bodies SHAexact. Existing storage helpers each150k/600k0 and worldconstructor/init each2k/12k0 retained. Logs world-zone-arrays-{pin.txt,suite.log,body-check.json}.
- BootWorldFrame now11void+96fullCPU roots. Protected CPopZones/Cycle/PathFind init d90a30/d8c8c0/f64070 scattered prefixes remain unported; ordinary zone helpers do not bypass them. Ambient04:44 transferred domain init/API ownership while retaining protected decoding support and boot recipes/callers. Full boot has not returned, actual runtime heap/world handles/model residency still required; no live world/Feel claim.


## 2026-10-04 05:12 — Complete fragment and resource-handle queries

- Shared b8a295c8a8f637db510093e000867981c783fd51 Linux/Windows PASS;10/10 query/zone/helper CTests PASS. Canonical existing ff1b00 now covers all31 native instructions, removing exactly six null/table1/table2 stops with physics owner's independent native proof. Each direct+actualboot100000 cases/300000 wholeCPU-heap-stack checks0:25000 each null/default/table1/table2,75000 preserved upperEAX results,5883 signednegative slots,37801 enabled/62199 disabled. Original105B unchanged. Only this body changes in f03890; no additional translated copy. Recipe preserves inherited traces and vehicle16d5790 canonical extern after clean coordinated conflict resolution. Full affected held-traffic regression/repro waits vehicle owner's changed-tree verdict and capture quiet. Evidence world-complete-queries-{pin.txt,suite.log};physics owns ped import, not another world body.
- Same shared c6fd40(222B)/c67000(117B) direct+actualboot each100000 cases/500000 wholeCPU-heap-stack-globals-ordered-controlled-service checks0,89762 controlled calls. Includes8571 direct model resources,31429 resource queries,3928 missing handles,13675 inactive slots,7858 signednegative slots,33333 controlled pool lookups,25000 controlled handle writes. Native encoded42ea618/620/628 pointer, type gates, signed index and unwritten handle bits retained. Native registry/pool/handle services stay mandatory. Previous4 worldhelper bodies SHAexact. Logs world-complete-queries-* and world-handles-body-check.json.
- Shared e9badd6e06fbac57a79b1d452b59dcf39cc236b1 Linux/Windows+6/6 tests PASS. New actual93b6e0 resource lookup direct+actualboot each100000 cases/300000 wholeCPU-heap-stack checks0;33334 inactive/33333 unmapped/33333 found,5883 signednegative slots,16587 negative group keys,150000 chained collisions across three actual native hash tables. Complete264B original unchanged;previous6 helper body SHAexact. Constructed registry/pool state is required; division-zero and cyclic/missing hash-chain behavior is not new proof. Logs world-resource-{pin.txt,suite.log,body-check.json}.
- Shared3c1778afc20d827d78089ec7984d9b8ca2ff846b Linux/Windows+8/8 tests PASS. c67000 composed mode now executes untouched original and complete existingboot15a9c0/93f550 bodies, removing both controlled child answers. Each50000 cases/250000 CPU-heap-stack-globals checks0;33333 actual pool-index lookups,25000 actual handle writes,zero controlled calls. Signed quotients/remainders, unaligned source slots, nullsource and original no-write bits included. Original34B pool and15B writer unchanged. Distinct100k wrapper proof retains controlled invalid-pool-flag cases;composed mode uses valid constructed pools. Logs world-handle-writers-{pin.txt,suite.log};parent c6fd40 actual93 query composition prepared next, not yet numerical proof.
- Published9a1b4ee69098d36f428265a51255718bb0074dd7 Linux/Windows+2/2 completeworldinit regressions PASS,each2000/12000 wholeCPU-state-stack-globals-order0/5248000 actual records. BootWorldFrame11void+103fullCPU routes now composes all31 owner-checked slice roots;missing1dbe4f0/966a80 were added after route audit. Earlier100CPU queued wording ambiguously referred to owner's31-root proof while composing29;board correction05:06 retained. Unchecked32nd reaction710 remains owner-pending. No duplicated physics bodies, thread/registry/heap substitutes, fullboot/liveworld or Feel claim.


## 2026-10-04 05:26 — Actual resource parent and absent component branches

- Shared e634e95c77359eef61c58cfda21937777dd280ce Linux/Windows+8/8 query tests PASS. c6fd40 parent now executes untouched original and canonical93b6e0, with constructed3ed8d80 registry and encoded42ea618/620/628 pool. Each100000 cases/500000 wholeCPU-heap-stack-registry-pool checks0,62858 actual child calls,zero controlled query answers. Native three-table registry chains, absent/inactive records, returned signed slots/null handles and direct resource/type gates compared in parent. Root222B and child264B unchanged. Distinct100k wrapper proof retains controlled provider cases;runtime initialization is still mandatory. Logs world-resource-parent-{pin.txt,suite.log}. Queue837fe was coalesced into5dfe;waiting job retired before tests after ancestry and full fixture text were checked against published e634. No native failure/repeated comparison;coalesced.txt retains provenance.
- Shared9aaaee9029ad2ffee0d1be2ff9839e7c62fc81f6 Linux/Windows+6/6 tests PASS. c1ea30/70 absent component gates each100000 cases/300000 CPU-heap-stack checks0:50000 null returns,16667 disabled type5,16666 other absent types,50000 type3/16667 type4 inputs;16667 actual53eef0 getter tails/33333 actual975500 read-only tails,7143 absent resources. Exactly nine previously unexecuted instructions translated;active type5 tail1109390 and actual creation-query branches remain explicit stops. Original52/58B unchanged, inherited indirect dispatch cases preserved. Logs component-null-{pin.txt,suite.log};first no-open-sites scratch generation rejected unknown virtual tail,corrected generation retained actual traced dispatch. A duplicate label from replacing instruction blocks was removed before syntax/queue;no numerical failure or tolerance change.
- Full affected f03890 recipe regenerated only that root after vehicle owner's45-held verdict. All2144 canonical bodies SHAexact against the committed code,including expandedff/c1 gates;only generated provenance changed. Native trace union and canonical16d factory extern retained. Logs world-query-relift-{log,before.json,diff.json};diff is empty. Vehicle owns subsequent16d5b00 nine-stop completion after scope handback05:24. The full affected regression passed on published60e55bb37e9f774d9d5077191500cb2a8549e3c8 Linux/Windows build:45 retained traffic_22/23/24 captures,held port/native45 checks/0 differences +engine225 checks/0 differences,0 failed processes. All45 native-services captureSHAs are pinned;no recapture. Logs query-traffic/{summary.json,sources.json,pin.txt} and three session logs.
- BootWorldFrame remains11void+103CPU callbacks. Fullboot/live model registry,allocator,pools/world handles and protected d90a30/d8c8c0/f64070 initializers remain open. Native checks do not establish a live world frame or Feel acceptance.

## 2026-10-04 05:49 — Native population resource initialization

- Published cd9f3dd5d54a1424552a8409a573b3730eb62651 Linux/Windows+8/8 tests PASS. Full ordinary d8cb20 313B/73 native instructions mechanically translated into the existing population_tuning recipe and fullCPU InitializePopulationResource export. Each direct/actualboot100000 cases/500000 wholeCPU-heap-stack-global-order checks0:70588 first typeB matches,29412 default descriptors,20000 disabled tails,53333 nonempty assertion inputs,626647 model callbacks,40002 count mutations,12548 model-list pointer mutations and12547 registry-pointer mutations;1666627 controlled calls. Original root unchanged,previous budget/flags bodiesSHAexact. Native stack constructor/parser fields and all seven required service calls/tail inputs retained. Assertion provider,parser/reset/model leaves are controlled only in this oracle;no authored population data or runtime registry is fabricated. Logs population-resource-shared-{pin.txt,suite.log,check.rc},cycle-d8cb20.asm,population-resource-body-check.json.
- World boot router104 fullCPU roots plus11void;existing d8bf00/d8b150 reset bodies remain canonicalboot,not duplicated. Protected zone/cycle/path complete source and actual standalone init remain open. This caller proof does not establish a live population frame.

## 2026-10-04 06:08 — Model lookup, flags and actual resource composition

- Published dd11487f68ce23363a0847c8b67d87aa11567555 Linux/Windows model suite12/12PASS6.27s plus world_initialized2/2PASS0.58s on the SAMEpin. Initial selector had an incorrect world_initialized_constructor name; missing two tests ran separately, no numerical failure. Native c10830 complete97B model-tree query each100000 cases/300000 wholeCPU-heap-stack checks0:5883 empty trees,22042 matches,77958 misses,49990 upper-half keys. Actual nil nodes,balanced/ascending/descending trees,unsigned key comparison,unaligned record bases and native A8 descriptor indices retained. Original97B unchanged;7 previous helper bodiesSHAexact. Parentd8cb20 composedmodeeach100000/500000 checks0 with626647 real c10830 queries,zero query answers;1039980 remaining controlled calls. Logs population-model-shared-{pin.txt,suite.log,check.rc},population-model-world-suite.log,population-model-body-check.json. World107CPU roots compose owner-checked contact710/327 through existing API/currentTEB (33 checked physics slices);no body copies.
- Published649e9f0fe3693ec26aa1870e47623b9631e7fc6f Linux/Windows+16/16PASS. d90100 retained model-flag reset each100000/500000 CPU-heap-stack-global-order checks0:164102 allocations,141666 frees,17949 first/second zero-count inputs each,9267 allocated-buffer aliases,15384 live count mutations,49230 authored b98b07d0 matches/50770 absent-key inputs. Full426B original unchanged;previous budget/resource/flags bodiesSHAexact. Array lifetime providers remain controlled only in the fixture;runtime heap/allocation/free and authored32B model records mandatory. Logs population-model-state-shared-{pin.txt,suite.log,check.rc},population-model-state-body-check.json. World108CPU roots. Clean rebase conflicts in already-published PENDING/PROGRESS were resolved by retaining main after verifying it contained all owned results;duplicated applied commits dropped,no source conflicts.
- Published808464123f10e64c63b4fa233385006657360fd2 Linux/Windows+18/18PASS. Resource parent now executes actuald90100 +c10830:each100000/500000 fullCPU-heap-stack-global-order checks0,100000 real flag resets/626647 real model queries,1006646 remaining controlled service calls. Valid constructed flags+authored32B model records replace random state only in this fixture. Native initializer/reset/query bytes unchanged;resource reset/parser/model writer still required. Count/list/registry mutations retain positive proof. Boot110CPU roots compose owner-checked a31cf0/97e250 via existing physics API,35 physics roots checked. Logs population-resource-state-shared-{pin.txt,suite.log,check.rc}. Actual protected population/path initialization,constructed live registries/allocator/stream/model residency and Game world caller remain open;no fullboot/live frame/Feel claim.

## 2026-10-04 06:11 — Resource parser wrapper

Published2e2d8393a427f789c3243e5bfe7fb30a2c016858 Linux/Windows+20/20 tests PASS. Native9398e0 92B path/stack/status wrapper each100000 cases/400000 wholeCPU-heap-stack-service-order comparisons0;200000 controlled builder/parser calls,66667 true/33333 false status outputs,all100000 retain the native upper return bits. Native local path buffer and stack-passed filename/descriptor inputs compared before each service;controlled builder writes bounded path bytes and parser writes actual request+10 status. Original92B unchanged;previous4 budget/resource/model-flag/entry-flag bodiesSHAexact. Existingboot102020/938dc0 implementations remain mandatory services,not copied. Boot111CPU roots;actual stream/file/resource loading still required. Logs population-parser-shared-{pin.txt,suite.log,check.rc},population-parser-body-check.json.

## 2026-10-04 06:30 — Actual parser/context caller closure and recipe reproduction

- Published75514be736d6c30852fda9dd73a8d28f7351feec Linux/Windows+22/22PASS. Resource parent each100000 cases/500000 wholeCPU-heap-stack-global-order checks0 now executes80000 actual9398e0 parser wrappers/100000 actuald90100 flag resets/626647 actualc10830 queries;1086646 remaining controlled calls include builder/parser stream services,heap/reset/model application. All original bodies unchanged;37 owner-checked physics roots composed into113 fullCPU world callbacks. Logs population-resource-parser-shared-{pin.txt,suite.log,check.rc}.
- Published a834b1fcc0d31a3309b4913e2a7b218c64240e80 Linux/Windows+24/24PASS17.13s. Native939940199B context constructor each100000 cases/600000 CPU-heap-stack-TLS-global-order checks0:33334 cold/66666 warm,73335 required initializer calls/100000 thread polls,20000 postpoll clears/33334 worker-pointer changes/75000 nonnull workers. Native context fields and cached-worker flag selection retained;actual TLS638/7c0 read on the guest thread. Initializer/thread-poll services are controlled in this oracle and mandatory at runtime. Original199B unchanged;previous5 population bodiesSHAexact. World114CPU callbacks. Logs population-parser-context-shared-{pin.txt,suite.log,check.rc}.
- Normal regeneration caught an incorrect earlier recipe edit:102020/938dc0 parser overrides were inserted into the LOD stanza,while the manually emitted parser source was correct and already tested. Corrected exactly the population stanza,removed unused LOD overrides,added explicit --gs gTeb for newcontext. First missing-parser and second missing-GS generator failures retained;successful regeneration recovered the temporarily truncated OWNED output from the canonical recipe. Current normal recipes reproduce2/2 LOD and6/6 population function bodies exactly;all5 existing population bodies preserved. Scratch output is checked before replacing source. Evidence population-context-repro.json and population-parser-context-regeneration*.log. No numerical failure or tolerance changes.
- Syntax failure26775 (missing native_teb.h include in world_entity.cpp) was inspected after queuing5d244,then immediately fixed. Explicit fixed syntax rc0 preceded replacement commit+queue5f5b74105;both source tips merged into tested a834. Failed and fixed syntax logs retained. No native verdict was claimed for the failed compilation. Complete boot/frame/live pools,protected zone/cycle/path initializers and actual stream/thread/heap services remain pending;this is not a live world/Feel result.

## 2026-10-04 06:52 — Resource initializer with actual parser context

Publishedc2518815da46112d49422f14b972d48511879080 Linux/Windows+26/26PASS11.53s. Originald8cb20 now calls actual939940 context,9398e0 parser,d90100 flags andc10830 model query in the composed fixture. Direct+actualboot each100000 cases/500000 CPU-heap-stack-global-order comparisons0,80000 contexts/80000 parser wrappers/100000 flag resets/626647 model queries/1098074 remaining controlled service calls. Cold/warm TLS bytes are included in whole-state comparison;native root bodies unchanged. Builder/parser streams,thread initialization/poll,heap/reset/model application remain mandatory actual runtime services. Evidence population-resource-context-shared-{pin.txt,suite.log,check.rc}. First4addd9a27 queue rejected PENDING conflict before any tests;clean manual rebase preserved current main row and reapplied exact own status;requeuedb2c3a217b once. No numerical failure or source change. Full startup has NEVER returned,so this is not live world/Feel evidence.

## 2026-10-04 07:11 — Native model resource application and list lifetime

Published74a4ee0b63bb1cb982fd130685e0889ac29821dc Linux/Windows+28/28PASS18.45s. Complete d8c030 application1205B,dadfa0 resize667B,dae240 nested-copy413B andd8a890 release301B:eachroot25000 native cases perroute,total100000/500000 wholeCPU-heap-stack-globals-order checks0 direct+actualboot. Both routes123176 allocations/391901 frees/104920 clones/254788 releases/3743 allocator-or-self aliases/25000 resource lookups/8334 missing-resource cases/61899 actual nested helper calls. Actual authored three-list banks,duplicate ID scan,capacity+16,unwritten32B record fields and nested16B pointer/reference lifetime compared. All four original byte ranges unchanged;all six earlier population function bodiesSHAexact. Existing bootac68a0 lookup+d8bf00 reset are required boundaries,not duplicated;the fixture controls lookup results/reset/allocator/virtualclone-release only. Actual live source/model objects,streams,heap and lifetime providers remain required. Boot router118CPU+11void roots,37 owner-checked physics slices;no fullboot/live frame/Feel. Evidence population-application-shared-{pin.txt,suite.log,check.rc},population-application-body-check.json.

## 2026-10-04 07:21 — Native retained model cache and canonical getter

Published728a2b0f8da9741ad5e283e2f0ed364c4e466c95 Linux/Windows+30/30PASS21.05s. Complete d902b0 cache623B direct+actualboot each100000 cases/500000 CPU-heap-stack-global-order comparisons0;100000 actual canonical bootaa4680 wrappers,32821 duplicates,33590 capacity growths,3054 overlapping or identical allocations,2051 native post-free count mutations and100000 retained upper getter words.366795 controlled calls perroute. Duplicate IDs still call application and tail flags;SIMD/scalar overlap branches,unaligned arrays,capacity+16 and64B new-tail clearing retained. Actualaa4680 remains one boot body25B;fixture installs only its mandatory getter-table target. Applicationd8c030/flagsd90100 andheap services remain controlled for this caller oracle. Original623/25B untouched;ten earlier population function bodiesSHAexact. Boot119CPU+11void roots. Prior4ee queue rejected PENDING beforetests;manual clean rebase preserved currentmain row and only reapplied own phrase;ababbe397 requeued once. Evidence population-cache-shared-{pin.txt,suite.log,check.rc},population-cache-body-check.json. Full startup/model registry producers remain required;no live frame/Feel.

## 2026-10-04 07:40 — Initializer with actual retained cache and complete slice routing

Publishedcf43a5f0dff866dd76067d53090a0187461fdd27 Linux/Windows+32/32PASS18.73s. Originald8cb20 now composes actual939940/9398e0 context/parser, c10830 query, d902b0 cache, canonical bootaa4680 getter wrapper and d90100 flag reset. Direct+actualboot each100000 cases/500000 wholeCPU-heap-stack-global-order comparisons0:80000 contexts/80000 parsers/690173 caches/690173 getters/790173 flag resets/690173 model queries. Count40002/list12548/registry12547 executed mutations remain checked. Application/reset/heap/thread/stream/getter-table targets are mandatory controlled services for this caller test; this does not construct live resources.

The first new composition on1aceaa3a1 failed both new tests by SIGSEGV while30 earlier tests passed. GDB identified the65th400B callback log record overwriting adjacent fixture cursor/tag globals. Increased only fixture storage64->256, added a native bounds trap before writes and reported actual maximum per case:79. All original root bytes remain unchanged. Failed pin/suite/rc preserved in population-resource-cache-first-failed-* and GDB in population-resource-cache-first-crash.log; passing pin/suite/rc in population-resource-cache-shared-*. Earlier fixtures retain identical counts and inputs. No tolerance or runtime source change.

Published9e598a24e82ef8a6cd6c37622e62342773c8e7ab Linux/Windows+6/6 constructor/entity/worldinit regressionsPASS2.99s. BootWorldFrame now has125 fullCPU+11void roots, composing all43 owner-checked slice APIs: added1dbdec0/1dc2d40/1dc2ff0/20e8370/20e84a0/20e84f0 through canonical runSlicePhysics with actual thread TEB. Existing physics4405cad9d native+portable each36.72M0 whole-state proof is reused; no physics body copied or new source producer claimed. Evidence world-contact-routes-shared-*. Watcher first launch had a scratch quote SyntaxError before any test/PID read; fixed and compiled before the one numerical run. Board result first used a mistyped commit label, immediately corrected to this actual pin. Full startup/live queues/allocator/model residency and Game world caller still required; no live frame/Feel claim.

## 2026-10-04 07:50 — Canonical reset and composed application lifetime

Published2cb7dfa17e94c96ad65dccf5cb426ed064893d12 Linux/Windows+33/33PASS20.77s. Existing canonical bootd8bf00 reset301B and actual18d0 free97B compared on100000 cases/600000 wholeCPU-heap-stack-TLS-global-order checks0.995863 actual warm allocator calls/799968 object releases/69614 executed mid-call allocator switches/123104 cases where list capacity differs from count,max34 service events. Native list reset iterates capacity,retains the third ID list and clears only the first two headers. Actual18d0 rereads TLS638/5c0 before its allocatorvf50 tail. Only allocatorvf50/objectvf30 are controlled; both original bodies remain unchanged. Cold18d0 TLS initialization is an explicit unported stop and excluded from this warm-thread proof. Evidence population-reset-shared-{pin.txt,suite.log,check.rc}.

Publishedb0220855ad0457010c3ddaaecef2d10635e33339 Linux/Windows+35/35PASS24.47s. Four application/list roots now compose canonical bootd8bf00 and actual18d0 on both native and translated routes; controlled reset/free answers removed only in the new mode. Eachroot25000 cases perroute,total100000/600000 wholeCPU-heap-stack-TLS-global-order comparisons0 direct+actualboot:391901 actual allocator dispatches/25000 actual resets/61899 nested helpers/62815 executed allocator switches,123176 controlled allocations/104920 clones/254788 releases/25000 lookups/8334 missing-resource cases,max34 events. All four roots plus reset/free original ranges unchanged;prior application counts/inputs remain identical in separate regressions. Actual backend allocation,lookup and virtual clone/release providers remain required. Evidence population-lifetime-shared-{pin.txt,suite.log,check.rc}. Next initializer composition needs valid parser-produced bank state;no fixture initialization enters runtime. Full boot/model residency/live world/Feel remain open.

## 2026-10-04 08:00 — Resource initializer with complete application/list lifetime closure

Publishedd893708a9fdc71a0def58275e236e4f2e06611a3 Linux/Windows+37/37PASS26.45s. Originald8cb20 now composes actual context939940/parser9398e0/queryc10830/cache d902b0/canonical getteraa4680/applicationd8c030/listdadfa0-dae240-d8a890/resetbootd8bf00/flagsd90100 and actual warmTLS free18d0 on both routes. Direct+actualboot each100000 cases/600000 wholeCPU-heap-stack-bank-TLS-global-order checks0:80000 contexts/parsers,690173 query/cache/getter/application calls,793699 actual list helpers,790173 reset roots/flag resets and3450865 explicit free wrappers.7555063 remaining required service calls,max188 per case. Count40002/list12548/registry12547 executed mutations retained;all original root byte ranges unchanged.

Valid separate native-layout banks preserve earlier35 fixture inputs. The required938dc0 parser service supplies48B three-list state at its actual request+0 destination; ac68a0 lookup supplies bounded typed source lists, including missing results. Actual reset executes before parsing, so the new caller proof uses a warm actual TEB and initialized allocator5c0/vf50; cold-context modes remain independently checked. The original18d0 cold TLS initializer is still an explicit unported boot stop. No runtime TLS flag/bank is seeded, no canonical body copied, and allocator backend/thread polling/stream I/O/resource lookup/getter-table targets remain actual runtime prerequisites. Evidence population-resource-application-shared-{pin.txt,suite.log,check.rc}. Prior d893542e0 documentation queue rejected PENDING before tests;manual clean rebase kept whole current peer row plus exact own phrase. Full startup/world models/residency/Game/Feel remain open.


## 2026-10-04 08:19 — Canonical metadata hash in cache and complete initializer

Published0f5bdf80b223064af6c9bfcecd35d332a3307757 Linux/Windows+39/39PASS26.95s. Cache now composes canonical bootaa4680 ->aa3e60 ->11a530, replacing100000 controlled getter answers per route. Direct+actualboot each100000 cases/500000 wholeCPU-heap-stack-globals-order checks0:9091 null names,712 empty names,22524 quoted names,32821 duplicates,33590 grows,3054 allocation aliases and2051 executed count changes;266795 remaining controlled calls. Native15B wrapper/139B hash algorithm/25B table wrapper/623B cache remain unchanged. Bounded names contain every nonzero byte and quoted prefixes/suffixes; native hash probes place duplicate keys then restore the entire input CPU/stack before the actual comparison. Actualaa2f70 installsaa3e60 at G41518d8 (aa3177 LEA,aa3227 store); this fixture table binding does not initialize runtime. The old terminal-RAX upper-word metric describes the controlled free/application result, not the real hash result. Evidence population-cache-hash-shared-{pin.txt,suite.log,check.rc}.

Published30829f08eb3e3f012a0400d0277e6605c9153cc8 Linux/Windows+41/41PASS29.68s. Full resource initializer composes the same canonical hash with actual context/parser/query/cache/application/list/reset/flags/warm free. Direct+actualboot each100000 cases/600000 wholeCPU-heap-stack-bank-TLS-globals-order checks0:80000 contexts/parsers,739274 actual query/cache/getter/application calls,842800 list helpers,839274 reset roots/flag resets and3696370 explicit free wrappers.7306799 remaining required service calls,max161 per case. Executed count40002/list12548/registry12547 mutations remain positive. Per-case64B bounded native names alias16 descriptors; actual model-query misses call the native null-name branch. Previous39 fixture modes retain their inputs/counts. All original ranges unchanged. Evidence population-resource-hash-shared-{pin.txt,suite.log,check.rc}.

First syntax edit inserted a hash guard before declarations; removed only the premature duplicate, retaining the final guard. Direct+boot syntax both passed before commit/queue; edit-failure.log is retained. Actual table initialization, parser streams, lookup, heap backend, warm TEB producer and complete protected population initialization remain required. No runtime bank/TLS initializer, copied canonical boot body, full boot/live world or Feel claim.


## 2026-10-04 08:30 — Active type-5 component query, awaiting shared comparison

Complete1109390 source read and CFG audited:152B,48 reachable instructions,two indirect vf78 calls,no tail/scattered transfers. Earlier50 linear-instruction count included two unreachable padding instructions; exact CFG/source saved component-1109390-{cfg.json,full.asm}. Native source is a query, not allocation: disabled574 or fragment560+b0 returns null; otherwise it reloads vf78 and scans the SECOND returned model's nullable68/160/header8 flag chain, then returns actual owner+450 or null. FullCPU helper export reuses the world helper translation;all8 prior bodies exact. Boot router126CPU+11void/all43 checked slice APIs. Activec1ea70 tail now calls canonical1109390 through required fullCPU services; other unproved creation paths stay explicit.

Normal f03890 recipe regeneration on the published current lifter retains2034 bodies exactly,changes onlyc1ea70 tail plus80 bodies exclusively nativeLOCKINC/DEC→simd::lockedAdd;2115 roots retained,none added/copied. Mechanical normalization verifies the atomic-only differences including all addresses/types/flags. First hash audit assumed all preexisting bodies unchanged and failed; failed audit outputs and final component-f03890-body-check.json retained. Board premature79/2035 count corrected to80/2034. Native atomics are retained; full45-held traffic regression is required. Original image bytes are never patched by this port.

Added direct/boot query and actualc1ea30→c1ea70→1109390 caller oracles,100k cases each planned:NULL/fragment/model/header/count/first-middle-last flags,unaligned arrays,first-vs-second getter results,executed count/flag/vtable mutations,actual existing53eef0/read-only975500 tails. Only modelvf78 remains a controlled mandatory service. Original152/52/58/5/176B guards retained. Direct syntax passed;first boot syntax invocation lacked-Iengine/src/boot,corrected invocation passed before queue. No numerical active-component verdict yet. Actual model/vtables/boot/frame producers and975500 creation remain required;no live/Feel.


## 2026-10-04 08:35 — Active component and retained traffic comparisons pass

Publisheda03f94537efae384f091d2057bb3da2f0b9c1a8e Linux/Windows+47/47PASS36.21s.1109390 direct+actualboot each100000/400000 wholeCPU-heap-stack-order checks0:168750 required vf78 calls,43750 null/56250 embedded component results;6250 executed count/flag/vtable mutations each. Actualc1ea30→c1ea70→1109390 parent each100000/4000000:47059 null/52941 nonnull final values,23530 positive53eef0 tails and29411 positive read-only975500 tails,with same mutation coverage. All five original ranges unchanged. These are mandatory controlled model-getter callbacks,not live model producers. Evidence component-active-shared-{pin.txt,suite.log,check.rc}.

Samepin full retainedtraffic22/23/24:45 translation-vs-original held checks0,225 engine-memory checks0,45 captureSHAs pinned,0 failed processes. Original-vs-recording and original-twice checks retained; unchanged single-side worker writes remain labeled by the existing comparator. First summary parser counted all three comparison families(306) instead of only the held translated family; fixed the summary selector only,no rerun or tolerance change. Final component-traffic/{summary.json,sources.json,pin.txt,rc} plus15 native and45 engine logs retained. All watcher/PIDs endedrc0;no games/locks/network changes. Full boot has NEVER returned;actual pools/model residency/Game world frame and975500 creation remain open.


## 2026-10-04 08:40 — Actual model-info closure, awaiting shared comparison

Complete installed-vtable scan finds c1ea70 vfC8 owners with vf78 bound to4831d0,f33740,1b849c0;source list in component-model-getters.json. Full getters read6/2/2 instructions,17/8/8B. All are already complete canonical f03890 bodies and remain unchanged;new fullCPU EntityModelInfo export reuses those bodies only. Wrapper hunk coordinated with vehicle owner before edit;DD/SeatedTask/header scope untouched. World router129CPU+11void/all43 checked slices. Standalone getter oracle covers3x100k unaligned owners,nulls,high-half pointer values and flag40 on/off;original17/8/8B guards retained.

Composed query and c1ea30 parent modes replace both controlled vf78 answers with actual4831d0 and use actual installed26cf240 vtable (vf78=4831d0,vfC8=c1ea70);its entireD0B span plus all original roots remain guarded. Model fields are caller-owned native-layout test inputs,not runtime-created assets. Earlier47 modes retain exactly their random inputs/control mutation paths. New mode has zero controlled model answers/mutations;full original parent outputs/heap/stack compare. Direct+boot syntax passed before queue. No numerical53-suite verdict yet. Model residency/actual field producers,pools/complete boot/975500 creation remain required;no live/Feel.


## 2026-10-04 08:47 — Actual model getters and query callers pass

Publishedd234169a44ae8f89917d601cb342388660392553 Linux/Windows+53/53PASS36.39s. Three canonical model getters each100000 cases,total300000/900000 wholeCPU-state-stack checks0 direct+actualboot:85715 null/214285 upper-half results/262500 unaligned owners. All17/8/8B untouched,all2115 f03890 bodies/provenance unchanged. Actual1109390 and actualc1ea30 parent each100000/400000 wholeCPU-heap-stack-order checks0 perroute,159722 real4831d0 calls,zero controlled model answers,zero fixture callback mutations. Root34722 null/65278 embedded results,parent38562 null/61438 final values,24836 positive value/36602 positive readonly tails. Installed26cf240 vtableD0B and all original root guards unchanged. Old47 fixture modes retain exact counts/inputs. Evidence component-model-shared-{pin.txt,suite.log,check.rc}. FullCPU model/query APIs now available via129 world routes;actual entity/model field initialization,residency,pools,protectedstartup,resource creation andlive Game frame remain mandatory. No live/Feel claim.


## 2026-10-04 08:53 — Complete component creation query, awaiting comparison

975500 complete176B/37 native instructions replaces28 guarded instructions in its existing f03890 body. Required vfB8 creation and1dc1b70/1dd2c10 calls preserve every CPU lane, pushed return slot and native scalar/stack inputs. Both physics bodies already exist complete in canonical boot;1dc1b70 also remains complete in the population tree. Runtime native services reuse the fullCPU boot dispatcher;no physics/kernel body copied or replaced. Source/code reuse audit component-creation-reuse.json;full child sources59/39/2/11 instructions read before this edit. Normal recipe reproduces2114 previous bodies exactly with only975500 changed,no newbody;component-creation-body-check.json. World130CPU+11void roots/all43 checked slices.

New direct/boot wrapper oracle plans100k/500k fullCPU-heap-stack-globals-order cases. Original176B stays unpatched;only required creation/physics providers controlled in this caller test. Eight modes cover no-request,existing resource,failed/successful creation,zero/high-bit debug flag,resource-owner alias and a callback mutation of the actual scalar global before it is reloaded. Native globals289c250/289c20c/29445b8 and descriptor27dd2aa derived from full Capstone operands,not guessed addresses. Actual allocator/physics/registry/event providers stillrequired. Prior53 positive suite/native getter closure unchanged;newnumerical verdict pending,no live/Feel.


## 2026-10-04 09:03 — Complete component creation query passes

Published9af2860905d374b6b71093318b3a03d52c51ec01 Linux/Windows+55/55PASS37.02s. Full975500 direct+actualboot each100000 cases/500000 wholeCPU-heap-stack-globals-order checks0:62500 creation requests,50000 physics initialization calls,37438 response calls,12500 failed creations,37500 existing/read-only queries,12500 resource-owner aliases and20834 executed scalar mutations. Original176B untouched,2114 other f03890 bodies remain exact,all previous53 fixtures retained. Required constructor/physics services controlled only in this caller proof;actual runtime dispatcher uses existing complete boot1dc1b70/1dd2c10 bodies. Evidence component-creation-shared-{pin.txt,suite.log,check.rc}.

Samepin full retainedtraffic22/23/24:held translated/native45 checks0 +engine-memory225 checks0,all45 captureSHAs retained,0 failed processes. Evidence component-creation-traffic/{summary.json,sources.json,pin.txt,rc} and15 native/45 engine logs. No new recording,tolerance or bypass. All owned jobs collectedrc0. Manual clean PENDING conflict kept the entire current peer row plus only the own53-proof phrase;PROGRESS kept all peer appends plus only own08:47 entry.130CPU world routes/all43 checked slices;actual allocation/model/physics/registry producers andcompleteboot/live frame remain open. No Feel claim.


## 2026-10-04 09:07 — Canonical population-cycle reset, awaiting comparison

Existing bootd8b150390B/92 reachable instructions resets12 typed48B channels per260B record,then frees inactive capacity in reverse channel order and the owning bank. Entire native source/CFG read;existing complete boot body and actual warm18d0 reused only,no production export/body copy or edit. New one-path canonical-boot oracle plans50k/250k wholeCPU-two-banks-stack-TLS-order checks. Count/capacity bounded0..6;first callback may change bank pointer,actual TLS allocator,count within capacity,or later capacity. Count cached by the first loop and late pointer/capacity rereads remain native behavior. Only allocatorvf50 is controlled;both original390/97B guarded. Actual warm TEB is scoped in this fixture,cold initializer and runtime bank/model producers remain required. Prior55 proofs retained;no newnative verdict/live/Feel.


## 2026-10-04 09:25 — Canonical cycle reset passes

Publishedb46a7f4fa93a2281dab36d579a2ea75f1348d6e7 Linux/Windows+56/56PASS37.37s. Existing canonical bootd8b150+actual warm18d0,50000 cases/250000 fullCPU-two-banks-stack-TLS-order checks0:3823109 real warm frees,3847 null banks,9231 bank-pointer changes,9231 actualTLS allocator switches,9230 cached-count changes,9231 late-capacity changes,max166 service calls. Original390/97B unchanged. No production bodies/exports/fixtures copied into runtime; only allocatorvf50 controlled. All older55 comparisons retained;heap/TLS/model producers,cold initializer,protected complete startup and live Game world remain required. Evidence population-cycle-reset-shared-{pin.txt,suite.log,check.rc};all owned jobs completedrc0.


## 2026-10-04 09:39 — Authored schedule parser closure, awaiting shared comparison

Complete ordinaryd8b2e0 source555 instructions/2382B plus six record helpersd8aaa0/d8aea0/d8bc30/dad750/dad890/dadc20 read before editing:1527 reachable native instructions,no pseudo-return/scattered/tail cuts. All seven absent from canonical trees;source/CFG/reuse audits saved population-cycle-{parser-cfg.json,parser-reuse.json,*asm}. New exports remain in existing population_tuning unit;all11 prior body hashes exact,population-cycle-parser-body-check.json.137 fullCPU world routes reuse actual boot/context services. No boot body,file reader,heap or model bank copied/initialized. Ambient owns4f92a0 file-line service,ACK09:30;vehicle16e7d50 narrow transferACK09:37.

Canonical aa4680/table0→aa3e60/11a530 retained;existing11ade0/247a2f0 and originalIAT5122784 atoi are required fullCPU boundaries. Ten register calls use the same native loaded slot; exact pushed return addresses from2-byte CALL instructions retained. Initial scratch lift used an incomplete command snapshot and failed before generation; corrected source recipe. First syntax exposed literal{entry_rsp} in raw--site statements; switched to explicit native g[4]-8/return slots and regenerated,all11 prior bodies still exact. Failures retained;final source/direct+boot syntax passed before queue.

New direct/actualboot oracle plans5000 nonempty/EOF/comment/short-line cases per route,actual temporary constructor,weight normalization,record growth/deep copies/cleanup. Peds/cars and missing keys,0..24 pairs,0-weight and multi-group/missing-END cases,positive existing records and source/destination layouts are native test inputs. Only file,token/integer/strcmp/memset and heap boundaries controlled;actual canonical hash retained. FullCPU/bank/gueststack/globals/order compare;original ten roots guarded,originalIAT/hash table pointers restored afterward. No numerical verdict yet. Installed streams/actual CRT effects/heap/TLS/model producers,protected cycle startup/full3030 and live Game world remain required;no Feel claim.


## 2026-10-04 09:48 — Schedule parsing and native record lifecycle pass

Publishede5ca17fc4e71bdb9501f5dc0c5e95d24992a16c3 Linux/Windows+58/58PASS39.09s. Full schedule closure direct+actualboot each5000 cases/25000 wholeCPU-bank-stack-globals-order checks0:7790 committed groups,4473 positive allocation cases,2922 owning-bank grows,229129 allocations,145402 frees,2355783 actual canonical hash calls,110019 line reads,max5312 services. Actual temporary ctor,normalizer,growth/deepcopies execute;all10 guarded original ranges intact,all11 prior population bodies exact. No native input or tolerance changes. Only terminal file/token/integer/strcmp/memset/heap services controlled;actual model banks remain fixture inputs,not runtime boot producers. Evidence population-schedule-checked-{pin.txt,suite.log,check.rc}.

First shared9c5dfdf4d failed at fixture2048-event bound;originalGDB vectorend-start819200B proves2048 exact. Raised bounded storage16384,the actual maximum is5312. Boot CTest originally named wrongtarget;fixed to existingtse_entity_boot_update_oracle. First watcher stop racedpublication,an orchestration assertion failed and a second watcher launched afterward;both were inspected/finishedrc8 andcollected. Their interleaved file is explicitlypopulation-schedule-first-invalid-suite.log,not a valid suite verdict. Both native failures/GDBstate retained. Root CMake was briefly changed by wrongcwd;inspectedsoleownhunk andrestored before furtherqueue,netroot unchanged/peerWIP untouched. Corrected one58-test watcher completedrc0. Protected fullstartup has NEVERreturned;actual installed file/CRT/heap/TLS/model inputs and Game world remainrequired.

## 2026-10-04 09:57 — Zone schedule application, awaiting comparison

Complete native d90520 resource wrapper47ins/184B andd905e0 application208ins/870B read;both absentcanonicaltrees. Existing939940/9398e0 context/parser andboot11a040 lifetime reused as required boundaries,no copies. Same population unit now20bodies;all18 previous body hashes exact,population-zone-body-check.json.139 worldCPU routes. d905e0 maps authored names through actual hash,scans56B zone records,resolves both schedule indices through the actual produced260B record bank,then preserves native packedflags/ARGB/float clamp+integer-conversion order.

Direct+boot planned5000 cases eachfor application andresource parent,following the actual checked d8b2e0 parser in the SAME retained heap. No synthetic schedule lookup answers. Native raw metadata fields include sentinel/missing/first/middle/last indices and IEEE float edges. Resource parent terminal context/parser/cleanup services controlled;these existing bodies are not a new stream or allocator producer. Original12 ranges guarded;old58 fixture inputs/counts retained by keeping Heap/RNG unchanged foroldmode. Finalsyntax3/3+diffPASS beforequeue. New numerical verdict pending;actual resource/zone producers/protectedstartup/liveworld/Feel remainopen.


## 2026-10-04 10:03 — Schedule-produced bank and zone application pass

Published1cf27ed4f31f22f15049f5107be812fab4ad2851 Linux/Windows+62/62PASS44.33s. d8b2e0 followedby actuald905e0 direct+actualboot each5000 cases/30000 wholeCPU-bank-stack-globals-zone-order checks0;4444 positive requests/4182 changed zone+index arrays,2375773 actualcanonicalhashcalls. Resource parentd90520 adds actualapplication on positive parse,each5000/30000 checks0;3346 changed zone+index arrays,5000 resource requests,2371777 actualhashes,169836 requiredfrees,max5323 calls. Full same retained heap contains actualparser-produced260B schedule records;no synthetic schedule indices. New raw metadata fields compare native packedARGB,bitflags,floatMIN/conversion IEEE edges and current source/bank reads. Original12 ranges guarded;all18 prior body hashes exact. Existing58 modes retainexact parsed7790/growth2922/229129alloc/145402free/2355783hash/read110019 counts.

Parent context/parser/cleanup andterminalfile/CRT/heap services remaincontrolled;actual runtime routes use existing domain/boot bodies with actualcaller inputs.139CPU/all43Slice dispatch available; actualzone/model/resource/stream producers andprotectedcomplete startup remainrequired. No Game/world/Feel promotion. Evidence population-zone-shared-{pin.txt,suite.log,check.rc};watcher4031collectedrc0. Manualclean PROGRESS/PENDING conflicts keptallcurrentmain content andonly exactown09:48/status changes. Ambientactual4f92a0 canonical wrapper54k/486k proof d710b4ddc ACK received;nextcompose existingreader,notcopy it.


## 2026-10-04 10:16 — Canonical file reader in population schedule comparison

The existing complete4f92a0/103bd0/1037e0 chain is composed through actual boot fullCPU dispatch, with original127/149/332B ranges unpatched and guarded. Source204 instructions read; ambient tests/boot/file_lines.cpp ABI reused, no reader/boot body edited or copied. The native reference maps the installed UCRT via existing gta_dump.h so native2479f10 memcpy executes normally. Only two device virtual leaves (read+size), Open/Close and previous parser terminals are controlled. Output includes full file object/device/table/buffer/data/position/counters, whole parser CPU/bank/stack/globals and ordered fullCPU service inputs. Cases alternate LF/CRLF, six16..512-byte refill capacities, bounded short reads, empty and missing-END inputs; reader tracing disabled consistently. Pending-write services remain required and are not exercised by this read-only composition.

New direct/boot cycle-file1000 cases planned; all previous62 fixtures retain their exact inputs/RNG/Heap and guards. Final syntax direct+boot and diff checks PASS before queue. Numerical composition verdict pending; actual installed-data device/Open/Close/heap/model producers, protected startup and liveworld remain open. Evidence population-file-{cfg.json,4f92a0.asm,103bd0.asm,1037e0.asm,syntax.log}; no game/Feel claim.


## 2026-10-04 10:20 — Canonical entity and contact teardown routes

Physics-runtime2a573069f passed all8 checks (constructed teardown each602707 state/order0; six retainedphysics regressions). Its subsequent15e9312f3 published7a94d4d59 retires three guarded traffic copies to solecanonical20e7a30 and exposes actual1db9290/1db94b0 via runSlicePhysics. This owner adds only three entries to existing BootWorldFrame fullCPU callbacks (142 total/45 Slice entries); domain bodies, native teardown order, caller stack and actualTEB remain unchanged. Existing source/API reused, no copied destructor or teardown bridge. Syntax PASS; shared six-world regressions pending; no boot startup/liveworld/Game/Feel claim.


## 2026-10-04 10:22 — Native file chain and schedule composition passes

Publisheda98873841d956e9d4f8f3c4abcd32712d80002ad Linux/Windows+64/64PASS47.08s. Actual unpatched4f92a0→103bd0→1037e0 +nativeUCRT memcpy feeds d8b2e0, direct+boot each1000cases/6000 wholeCPU-bank-stack-file-globals-order checks0. Eachroute3140557 inputbytes/58456device reads/1000EOF/1000size queries;1558 parsedgroups/895positiveallocationcases/585bankgrows/45486allocs/28855frees/468942actualcanonicalhashcalls/max5463 serviceevents. Allold62 modes pass; oldschedule5000 counters retained. Reader127/149/332B andall12parser/hash/zone originalranges remain unpatched/guarded. Watcher11096collectedrc0;pin/suite/rc in population-file-shared-*. Terminaldevice/Open/Close/token/integer/strcmp/memset/heap services remaincontrolled;actualinstalled-data producer+protectedstartup/modelresidency/Game/liveworld/Feel remainopen.


## 2026-10-04 10:28 — World teardown routes and actual population phase target

World142CPU/45Slice route addition published4060ff745f438c998c2ba7fee6574f219bb89f59 Linux/Windows+6/6PASS3.03s. Domain teardown proofs reused fromphysics2a573069f;no duplicate bodies. Watcher91911collectedrc0,world-teardown-routes-shared-* logs.

Protected d8c8c0 static19-ins prefix and originalguard candidate3targets did not cover the initializer. A complete entry audit mode4/8 stopped533d316 reading unmapped7ffe0014; mapping a controlled zero sharedpage let nestedguard17ca536 resolve actual5906b63→d8c911. Mode8 returned;mode4 reached requiredactuald8cb20 resource. This is Unicorn source analysis, not runtime/native platform proof. Updated guardcandidate set12(target5906b63 included);time/guard service remainsmandatory,handed to ambient decoding support. Originalcode unpatched;no recorded runtime world/bank/clock seed.

Complete actual5906b63 phase/controller106 instructions read (25B prologue+588B phase region). Added a single population_cycle_phase.inc via lift_pools.sh, all existing domain bodies untouched. Actual source preserves four -1 profile defaults, first-init memset, mode8 counter resets,mode4 reset/resource/schedule/zone order and rereads live file-manager header/count after required calls. New PopulationCyclePhase fullCPU API and continuation callback143CPU/45Slices;this continuation is never called as a replacement startup entry. Actual d8c8c0 guarded entry remainsunbound,full3030 neverreturned.

Direct/boot continuation50000cases planned: modes0/1/2/4/8/16/ffffffff/12,typed/fallback descriptors,liveheader switches/count/fallback mutation,wholeCPU/heap/stack/allglobals and orderedfullCPU service arguments. Allsix terminalcallscontrolled in this controller proof;existing actual reset/resource/parser/zone bodies reused by runtime services. Guarded25/588B remainoriginal. First syntax caught incorrect vector member use in fixture;corrected byte writes, no simd/intrinsic added. Final syntax direct/domain/router+boot PASS, previous20 population bodies unchanged (separate controller only); new numerical phase verdict pending,protectedentry/platformtime/resource/heap/model/Game/liveworld/Feel stillopen.


## 2026-10-04 10:37 — Actual cycle controller and retained registry routes

Actualguard-selected5906b63 continuation44e58c058 publishedf12f3d14bb512561e4b5c0e17a4b7dca967fdfba Linux/Windows+66/66PASS45.59s. Direct+boot each50000/250000 wholeCPU-heap-stack-allglobals-fullCPU-service-order checks0:12500first-init clears/6250resource phases/2474schedule parses/2263zone tails/1923liveheader switches/35987controlledcalls/max5. Modes andprofiledefaults,typed/fallback descriptor search+source/count reloads are exact;25/588B originalphase ranges unpatched. Allold64counts pass,previous20populationbody sources untouched. Watcher52947collectedrc0;population-phase-shared-* pin/suite/rc. Controllercallee terminals controlled in this parentfixture;actualruntime domains reusecanonicalbodies. d8c8c0 guard/platformtime service remainsmandatory/unbound,not a directcontinuation startup replacement;full3030 NEVERreturned.

Physics-runtime8a5c6b765 actuala84250/a9c120 canonicalregistryhelpers each15000roots/630812state-order0;24checksPASS plusfull45held/225engine0 with45captureSHAs exact. This owner's addition isonly two WorldEntityHelper callbackentries (145CPU/45Slices),no helperbody/recipe/fixture copy. Native actualmanager/source/node-stride/handles+lock provider stillrequired. Syntax/sharedsix-world routing checks pending;no live/Feel claim.


## 2026-10-04 10:47 — Registry routing and grouped zone bounds

World b85a7dfb5 published7955fb5adef2514481fb720754d245ba2c03556c Linux/Windows+6/6PASS3.02s,145CPU/45Slices. Adds only canonicala84250/a9c120 dispatch with exactfullCPU/currentTEB;physics15k/6308120 andfull45held+225engine proofs reused. First0253 queue rejected PROGRESS conflict before any checks; oldwatcher dead,clean manualrebase retainedcurrentmain+onlyown10:37entry. Watcher58974collectedrc0;world-registry-routes-shared-* evidence.

Complete ordinary zone-group calculationd90c50 read129ins/542B,absent canonicalboot/world. Added once in existing population_tuning via normal lift_pools recipe;20 prior bodies exact,population-bound-body-check.json. Actual56B zones group by+4 key,20B bounds supply signed16-bit min/max. Native signed midpoint/division truncation and source outer-record Z width in every member distance retained. Flag3 compares the sum of per-member CVTT distances to201;all other flagbits preserved. New PopulationZoneBounds fullCPU API+world146CPU/45Slices,actualcaller-created arrays/count required. Negative sqrt import boundary remainsrequired;valid typed16-bit widths sum finite nonnegative squared terms,so fixture refuses any terminalcall. No duplicate zone/controller/guard body.

Direct+boot100000cases each planned:0..32zones,singleton/all-same/mixedgroups,min/max signed coordinates,zero and swapped extents,aliased bounds/zone banks,raw priorcenters/flags+retainedglobal uppercount bits. Native542B unpatchedguard;wholeCPU/heap/stack/global exact. Syntax directdomain/router+boot+diffPASS;allold66 inputs retained. Numerical grouped-bound verdict pending;protectedzone d90a30 controller+guard/platformPEB/time andactualinstalled region/datafile producers stillrequired. Ambient10:44 proved shared7ffe0014 isSystemTime.LowPart (not uptime/X11);nativeguard oracle WIP,actualcadence/RDTSC mandatory. No nativeclock seed or bootstartup bypass/liveworld/Feel.


## 2026-10-04 10:54 — Grouped bounds verified and actual pipeline composition

Native groupedzone d90c50 d4d756e66 published3c1b5504867ac7ceadfabb41c0e64778aa5e1b1e Linux/Windows+68/68PASS46.78s. Direct+boot each100000/400000 wholeCPU-heap-stack-global0:3031empty/14286aliased banks/899392negativecenters/1200117large+399768small flags. Original542B unpatched;21bodyunit containsall20prior bodies exactly. Whole typed signed-coordinate midpoint/division,sourceouterZ width in grouped distances andsum(CVTT(distance))>=201 bit3 checked. Watcher50261collectedrc0;population-bound-shared-* pin/suite/rc. Board firstpin label was wrong(a15d4 speculation),immediatelycorrectedto3c1b fullpin;no otherpin verdictclaimed.

New fixture-only pipeline modes actualfile4f92a0/103bd0/1037e0→d8b2e0 schedule→d905e0 application(or d90520 resourceparent)→d90c50 groupedbounds,allnative executable roots unpatched. Same native-produced schedule260B bank andzone56B/bounds20B arrays retained between roots,fullFile+Heap+Stack+CPU+globals+orderedservices compared after the whole pipeline. Two new modes1000cases eachdirect/boot planned,normalLF/CRLF/refill/short-read/EOF retained;13root+3reader originalranges guarded. Actual groupedstep/change metrics positive required. Onlyterminaldevice/Open/Close/parser/metadata/context/heap/CRT services controlled; no synthetic group-bound answers. Old68 inputs/RNG/counters preserved (newbooldefaultsfalse),checks now correctlyadd zone+file whenboth present. No production/API edits,actualprotectedentry+installeddata/runtime producers stillrequired. Finaldirect+bootsyntax/diffPASS,composed numerical verdictpending.

Ambient52 nativeguard source1350 audited instructions queued55e9c7571 protection.h API,mandatory cachedSystemTime/RDTSC+controller;awaitpositive native+portable256entry wholeCPU/stack/image comparison beforebinding. Actualstartup neverreturned,no Game/Feel. Vehicle15d1e30 lookup47ins/152B narrow body/API transferred;canonical15c96a0 leaf mustreuse.


## 2026-10-04 11:05 — Full file/zone pipeline and protected boot entry

Composed b4c635de4 published1d5a38e9a13d28b6f8c89aab63cf2ca0388891fc Linux/Windows+72/72PASS48.79s. Four actualfile→schedule→zone/resource→bounds modes direct/boot each1000cases/7000 wholeCPU-Heap-Stack-File-Zone-globals-order checks0;1000 actualbounds steps/941changedgroups each. All thirteenroots+three file-reader native byte ranges intact,old68 inputs/counts pass unchanged. Application has28855 frees,resourceparent33739;actualhash472938/472141 calls. Reader/device3140557bytes/58456reads/1000EOF+size retained. Watcher25952collectedrc0;population-composed-shared-{pin.txt,suite.log,check.rc}. Onlyterminaldevice/OpenClose/metadata/context/heap/token/integer/strcmp/memset controlled;actual nativefile/hash/parser/application/bounds bodies run. Actualinstalleddata/clock/boot/pools/model producers andGame world stillrequired.

Engine-ambient7c944d915 protected d8c8c0 wholeentry proof reused: native+portable each256entries/192retained/1539 fullCPU-16KiBstack-wholeimage-clock-target checks0,64actualRDTSC/64sharedSystemTime.LowPart/256actual5906b63 targets. Originalguard bytes remainunpatched;decoder-only4B self-decryption overlay and alternatefault signalstack corrected priorfailed oracle. Canonical protection.h/provider/body stayambient-owned. New world boot route supplies fullregister state to that API and dispatches original selected5906b63 through existingboot/domain controller once. Required actualcached-time+physicalRDTSC clocks passed as retained functions,with no TimerHost/QPC/WinMM/X11 or freshFILETIME substitute. Defaultunbound clocks fail at entry;no directcontinuation startup bypass. Fullcallback148CPU/45Slices includes newly owner-checked a87520 activation via canonicalWorldEntityHelper. Physics6230aab84 each10k/23.11M0 plusold24/full45held225engine/sixphysics all32PASS;metadata/update callbacks mandatory. No copiedphysics orprotection body.

Initialworld-header syntax lacked functional include;added directdependency,finalrouter syntaxPASS. Newboot composition numerical checks pending;actual installedclock producer ambient-owned,full3030/startup/frameStack/Game remainsgated.

Ambienttest-helper183795361 published01f849e4f native/portable2/2PASS9.07s perprotection-clock-shared.log,original256 inputs/192retained/1539 checks0 unchanged. New cycle-guard fixture reuseshelper (no copy),executes originald8c8c0 plusunpatched5906b63/d8c8d0 controller through actualnative return rewrites. SamecurrentHeap/fullCPU/stack/service logger asoldphase;256cold/retained cases,modes4/8,wholeimage restoredbetween native+port,actualphysical-clock boundaries controlled ONLYfixture. DirectchecksphaseCalls==1;bootroutesactualchosencontinuation. Oldphase50k inputs/RNG/counters unchanged. Finaldirect+boot fixtures/router syntaxPASS againstexacthelper beforequeue;newtwo numericalchecks pending,allold72 regressions plusbothambientguard tests planned. Nativeguard/headerprovider/source remainsambient-owned.


## 2026-10-04 11:15 — Guard/controller fixture tag diagnosis

2519f836f publishede527a010fe6b9d83c66232a0deac61e261e45370 Linux/Windows;76sharedchecks ended74PASS/2FAIL71.62s,watcher36338collectedrc8. Originalguard→actualcontroller bothnewmodes256 cases haveexactallCPU/Heap/Stack/fiveglobals/537orderedfullCPUevents and64RDTSC/64cachedtime;each192wholeimage differences at instrumentationtag32014f0. Nativecontrolledtrampoline writesits targettag beforeService::call;portable fixture hadneverwritten that tag,since oldphaseonlycompared actualgameglobals. Newguarded-only Service tagWrite reproduces the exactsame controlledinstrumentationwrite;doesnotcopyexpectednativeoutputs ormask/excludeimagebytes. Productionguard/controller/router unchanged,oldphase50k tagbehavior/inputs retained. Corrected successline no longerclaimswholeimageexact beforeverdict. All72prior+ambient2 guard checks passinfailedpin;correctedsharedfull76 verdictpending. Logs population-guard-shared-* retained,not overwritten.


## 2026-10-04 11:24 — Protected cycle passes; zone controller frame

Corrected4278313f7 published93545c9c433e7c04a52f008a4ceb08424bffd19d Linux/Windows+76/76PASS70.27s. Actualoriginal d8c8c0→5906b63/d8c8d0 native+direct andnative+boot each256cases/192retained/64physicalRDTSC/64cachedSystemTime.LowPart reads,64first-init/128resources/43schedules/46zone tails/41liveheader switches/537orderedfullCPUservice events. Direct2304+boot2048state/image/clock/order checks0,fullimage exactaftermatching onlynativecontrolledtagstubwrite;productionunchanged. All72previousinputs/counts+bothambientguardoracles pass. Watcher94373collectedrc0;population-guard-corrected-shared-* retainedalongsidefirstfailedpin. BootWorldFrame148CPU/45Slices d8c8c0 guardentry+a87520 activationroutes nowchecked. Actualclock producer,metadata/resource/heap/model installedstate/fullstartup remainmandatory;boot/frameStack/Game stillgated.

Actual zone continuation1a6db12 source99instructions/14+511B complete:mode2 clearsbotharrays/sharedvectors,registersauthoreddefault type/group names,addsone56B zone and20B bound;mode4 restoresXMM6/RBX/RDI/RSI thentailscanonicald90c50;othermodesrestoreandreturn. InputRSP isactuald90a30root−0x48 (mod16=0),returnRSP=input+0x48. Newmechanical population_zone_phase.inc generatedoncefromnormal lift_pools recipe; all priorpopulation units untouched. API PopulationZonePhase preserves suppliedpost-guardframe,world149CPU/45Slices registered. Ordinary runCallback accepts onlyalignedordinaryentryRSPmod16=8;requestedcanonical narrowcontinuationdispatch frombootowner,NEVER fakedalignment. Actuald90a30→13eb36 guard/PEB remainsmandatory/unbound. CFG/source/sha inzone-controller-cfg.json,source zone-body-1a6db12.asm.

Newphase fixture original1a6db12+d90a45 unpatched,onlytestbridge placescallerreturnatpostRSP+0x48 andjumpsbacktolivepost-guardRSP. SavedXMM6/RBX/RDI/RSI stackbytes areactualcalleeinputs. Two50k modes planned,onecomposesoriginald90c50 unpatched. Modes0/1/2/4/8/ffffffff/12,oldarrays/nulls/aliases/signed20B bounds/typedgroups/liveheader mutations;fullCPU/Heap/Stack/0xe0 globals/orderedfullCPUcalls. Terminal18d0/hash/register/56B+20B allocation arecontrolled ONLYfixture,actualruntime reusescanonicalboot/WorldList bodies. Normalcallbackalignment remainsunmodified;newcontinuation API/proof andnumericalphasechecks pending. Finaldirect+boot fixtures/domain/router syntaxPASS;old76 modes retained.


## 2026-10-04 11:31 — Zone phase passes and canonical continuation dispatcher

284f362db published9baed1a83561c8847bc019fef485c20c0350d2ec Linux/Windows+78/78PASS70.28s. Originalzone1a6db12/d90a45 two50k directmodes/250000 CPU-Heap-Stack-0xe0globals-fullCPU-order checks0 each;12500init/6250group passes/20804freecalls/25000registrations/10714growths/12500boundappends. Actuald90c50 composedmode5755changedgroups and94018services;baseline100268services,max8. Native14+511B controller andactual542B bounds unpatched. All76priorinputs/counters retained andpasswith testdriverreturnoffset0. Nativebridge onlysuppliesreturnslotaboveexistingouterframe; actualguard/PEB/fullzoneentry staysunbound. Watcher48661collectedrc0;population-zone-phase-shared-* evidence. World149CPU/45Slices domainroute registered; normalpublicrunCallback cannotacceptpost-guardstack,soordinarybootentrynotclaimed.

BootownerACK11:26 transfersonly narrowboot.h/lifted.cpp continuation API hunk. AddedrunContinuation(VA,CallbackRegisters&),acceptsonlyactual1a6db12 +nonzero aligned16post-guardRSP; same existingliftDispatch/external provider, fullnativeCPUin/out. No fabricatedCALL/returnslot/prologue,normalrunCallback alignment8 preservedexactly. Two actualbootphase modes nowuseAPI andeachthree invalidtarget/null/misalignedframe checks rejectwithoutregisterwrites. Native/direct50k inputs remainexact,prior78regressions plusnew2 planned80. Finalbootfixture syntaxPASS;sharedcompile/provider/API proofpending. Actuald90a30guard/PEB/installed-zone producers andfullstartup/Game remainrequired.


## 2026-10-04 11:42 — Boot continuation passes; native zone arrays compose

e0644f265 published dce8bec85bea91a291ceadf40c1ced309e0d8ff3 Linux/Windows+80/80PASS78.96s. Two actual boot runContinuation modes each50000 cases/250003 wholeCPU-Heap-Stack-0xe0globals-fullCPU-order checks0,includingthree invalidtarget/null/misalignedframe rejections with unchangedregisters. Old78 modes/inputs/counters retained;two direct modes each250000 checks0. Shared continuation uses existingfullCPU dispatcher,known1a6db12 post-guard stackmod16=0 only;ordinaryCALL validationmod16=8 unchanged. Watcher37215 collectedrc0;population-zone-boot-shared-{pin.txt,suite.log,check.rc}. Actuald90a30 guard/PEB/installed-data/metadata/heap producers remainmandatory;fullboot neverreturned,Gameworld stillgated.

New fixture-only zone-phase-arrays composes original1a6db12/d90a45→dae3e0/dae510→d90c50 and canonicalWorldList constructors. All five original14/511/542/304/322B ranges unpatched. Actual zone56B andbound20B default records,copy/free/order nowrun;only18b0/18d0 andmetadata/hash/register terminals controlled. Newmode retains old50k generator andbanks,liveheader change can trigger realcapacity-growth/copy/free. Direct andboot use canonicalexisting constructors;no production/API/recipe changes. Old80 inputs/counters unchanged,82 sharedchecks planned;direct+boot syntaxPASS. Numerical arrays verdict pending;actualzone startup/hash/heap/metadata providers stillrequired.


## 2026-10-04 11:53 — Native arrays pass; authored type1 hashes compose

c74d9e991 publishede46f838a4e765408a46e67880f005439a2c48d67 Linux/Windows+82/82PASS69.87s. Native+direct/native+boot newmode each50000 cases/250000(+3boot) wholeCPU-Heap-Stack-0xe0globals-fullCPU-order checks0;23810actual allocations/canonicalarraycalls/21400frees/11310zonegrows/12500boundappends/5755boundchanges,95210terminalevents/max9. Allfive14/511/542/304/322B controller/constructor/bounds ranges intact;old80 counts/inputs retained. Watcher70869collectedrc0;population-zone-arrays-anchored-shared-* evidence. Two previousqueues19ae/f5b3 rejectedPROGRESS EOF conflicts before any numericruns (watchers11642/87777collectedrc1). Cleanmanualrebase preserved allmain entries andonlyown11:42 entry,nowanchoredafterown11:31;fixture/CMake diffs unchanged.

New fixture-only zone-phase-hash composes actualaa4680 type1→aa3e60/11a530 within originalinitializer→actualarrays→bounds. Uses actualauthorednames28042fe/27f7776;table41518b0 type1stride80/hashslot+28 is4151928,distinct fromoldcachetype0. This fixture alone supplies the canonicalhash target atthat requiredmetadata dispatchslot,restorespriorvalue afterchecks;actualruntime tableproducer remainsmandatory. All8 root byte ranges intact,onlyhash wrapper/service replacement removed innewmode,canonical bootreader reused;no production/API/recipe changes. Original50k inputs/banks retained,expected25000hashqueries required;old82 modes unaffected. Direct+boot syntaxPASS,84shared numericalverdict pending. Metadataregistration remains controlledterminal;completecanonicalaa4460(1ins)/aa4470(128ins) source reviewed/saved zone-metadata-{source-audit.txt,native-source.json};actualTLS+7d0/5c0 list/abf060/heap/lock services stillrequired. ProtectedzonePEB/clock/provider andbootreturn/Game remainopen.


## 2026-10-04 11:55 — Retained registry update dispatch

Physics-runtime0c9149bbd publishednative+portable a839b0/a83ae0 original40000 retained roots/1480000 checks0 each;34 checksPASS includingold26+sixphysics360.21s,full45held/225engine0+45sourceSHA exact per registry-update-fixed-shared. Ownership/source metadata/virtual/lock services remainmandatory. This owner's newworld_boot.cpp change onlyroutes bothentries to existingcanonicalWorldEntityHelper;no source/helper/recipe/fixture copy. Neitherentry has a boot dispatcherbody,so the existingfullCPU external routes are selected. Runtime151CPU/45Slices;constructor/destructorregistration orderunchanged. Finalrouter syntax/diffPASS,sharedsix-existing world/entity routing regressions pending. No newhelper numericalproof claimed beyondowner's retainedset;actualsource/metadata/boot producers andGame remainopen.


## 2026-10-04 11:59 — Authored hashes and registry routes pass

9ea0e26c7 published8e266226feae95ca7a961ad944ed66ab010c946a Linux/Windows+84/84PASS71.76s. Newactual type1 hash initializer/native+direct+boot each50000 cases/250000(+3boot) wholeCPU-Heap-Stack-0xe0globals-fullCPU-order checks0,25000canonicalhashqueries/23810originalallocations+arraycalls/21400frees/11310grows/5755boundchanges. All8 rootsunpatched;old82 inputs/counts retained. Onlyfixture supplies/restores type1 hashdispatch target,actualboot-created tableproducer staysmandatory. Watcher73427collectedrc0;population-zone-hash-shared-* evidence.

d5bba82cf publishededd1d7a821ca250560bd92ac635126f002e7cb8f Linux/Windows+6/6existingworld/entity routing regressionsPASS3.15s;151CPU/45Slices,canonicala839b0/a83ae0 no bodycopy. Owner's34/full45nativeproof reused,not repeated/relabeled as a new whole-frame test. Watcher44126collectedrc0;world-registry-update-routes-shared-* evidence. Actualsource/metadata/virtual/locks andboot producers remainrequired.

Read-onlyzoneguard sourceprobe addscontrolledcold/retained counter andPEBfixture variants, stops atoriginal1a6db12 beforecontroller. First12fixedcountercases335uniqueinstructions/2self-decodedRDTSCsites21e6f9+278499/selectsameSP-48;PEBread notexecuted inthese fixedcountercases thoughpreviousactualcounterprobe reachesgs60+2. Varyingper-read counter deltas audit pending. No runtime/nativewholeguard claim;originalunit ownership transfer requestedambient11:47, no sharedguard edits beforeACK. Files zone-guard-{source-audit.*,counter-source-audit.*};previousauditnot overwritten.


## 2026-10-04 12:08 — Canonical protected zone entry WIP

Engine-ambient transfer12:00 authorizes protection.h/cpp/inc +ownedrecipe andprotection_clock.h source-site extension;old256cases retained. Read itscompleteprotectedentry handoff/docsection andallnew335instructions,then96 sourcecases withdistinctper-read TSC deltas. Counteraudit391unique starts/87boundary arrivals+9requiredprocess/PEB branch faults;bothself-decoded hardware slots21e6f7/278497. This is controlledUnicornsource analysis,notnative/runtime proof. First12-row JSON was briefly overwritten bymissed outputpathreplacement;restored exactlyfrom retained12-row firstlog/335-instruction asm plusnewunion native bytes; both distinctJSONs nowretained,correctedscript outputpath,no repeatjob.

Newcanonical d90a30/13eb36 extension inexistingprotectionunit58functions;all31prior functionbodies exactlyunchanged per protection-zone-body-check.json.334 newmeasured instructionstarts (terminal1a6db12 externallycanonical) preserveactualpushRSI/RDI/RBX/sub30/savedXMM6 andguard return rewriting;selectedcontroller receives RSP=rootRSP-48. Decoder-onlyvalidatedslots54fac/21e6f7/278497 overlay privateimage,originalnativeguards remainunpatched. Zone TSC service validatesactual0f31 atmeasuredinstruction beforephysicalprovider. Slowcounter/PEB/process branches remainexplicituncovered stops;notzeroPEB/forcedcounter/hash substitution. NewzoneAPI requiresboundactualPEBprovider inaddition toclocks/controller;caller storage retained,actualruntimeproducer remainsambient-owned.

Extendedexisting native/portable protection executable with zone argument andtwoCTests;old256 input RNG/alignment/counter/outputs retained. New256 cold/retained wholeCPU-16KiBstack-wholeimage-actualtarget-clock cases use controlledRDTSCdelta0/1/1000 +requiredprovider guards. Nativeclocksignal helper nowrecognizesnewtwophysicalsites andper-read deltas;default0 preservesoldcyclefixtures. Additional2test lines onlyinprotection CMake section;no otherambienttest/provider files edited. Finalnative+portable fixture/unit syntaxPASS;86shared numericalverdict pending. ActualPEB/clock/message/source/metadata/heap/data/fullboot/frame/Game remainrequired.


## 2026-10-04 12:11 — Zone fixture incoming alignment

Firste2cd7aafdaf7bd7c618d20346877f1c69fc775e3 nativeandportable zone tests stopbeforeanycomparison:originald90a37 MOVAPS has#GP/address0 becauseoldcyclefixture's firstRSPmod16=0 isnotlegal forzoneouterpush3/sub30/savedXMM6. Cyclehasno outeralignedsave andretains itsbothalignments. Corrected ONLYnewzonefixture RSPmod16=8 (actualWindowsCALL contract);all256 RNG/states/counters/nativecode/portedbodies unchanged. Oldcycle256inputs stillbothalignments;no comparisonmask/tolerance/expectedoutput correction. First86suite savedpopulation-zone-guard-shared-* stillfinishingold84;newnumericalzoneverdict pending.

Firstzoneguard watcher29113 nowcollectedrc8:84/86PASS71.51s,onlytwozone nativealignment stopsfail;oldcycle256state/clock counts andallprior82domainchecks pass. Correctednewzonefixture includesactualscheduledphases2/4 plus8/1 (oldcycle4/8 unchanged). Onechanged-source86 runfollowslatestpublication;no duplicatefirstjob.


## 2026-10-04 12:16 — Real-alignment guard source extension

9957f8435 publisheddf57995509c3265190d45b0e0abcafb3fd020e09 Linux/Windows;86tests84PASS/2FAIL70.16s,watcher94383collectedrc8. Neworiginalzone entries nowreachactual1a6db12 buttranslationstopsuncovered1d57e8a beforecomparison. OriginalsourceprobehadsentinelRSPmod16=0;realCALL8 selectsadditionalguard stack-saving branches. Newread-onlyaligned96casecounter/PEBaudit393starts/87boundaryarrivals+9sameprocessfaults. Added13 realalignmentinstructions toexisting executedunion(normalroot/protectionrecipe unchanged),source fullyread savedzone-guard-aligned-added.asm. Regeneratedcanonicalunit58functions/all31oldSHAexact;native+portable syntaxPASS. No fixturecounter/inputmask/outputcopy/tolerance/body shortcut. Initialeditassertexpected12 butactual13,stopped beforeexecutedfilewrite;corrected count13+set-e preventsfollowingcommandsfromclaimingunfinishedstep,finalbodymanifest replaced. Firstalignment sourceaudit retained. Nextchanged-source86 job stops atfirstfailure;bothpreviousfailurelogs retained.


## 2026-10-04 12:25 — Explicit zone counter instruction sites

5c2ec5f56 published76638d07b2d0971c44a4e52058f805afd888a315 Linux/Windows; stop-first86 selection ran oldcycle2PASS/newzone1FAIL9.91s,watcher55420collectedrc8. Failure is not numeric: newzone reads called oldcycle liftRdtsc validator,which correctly rejects its still-encrypted54fac slot. Existing --site only applied CALL/JMP,so two RDTSC overrides were silently ignored. Engine-ambient explicitACK12:23 transfers only narrowRDTSC emitter opt-in hunk; no otherlifter edits/jobs. Default emission unchanged; supplied statement emits at exactexistinginstruction site. Normalrecipe adds required statement semicolons and regeneratesonlycanonicalprotection.inc. All31oldfunctionbodies byte-identical; of58onlytwozonefunctions replace those counter-read statements. Bodymanifest protection-zone-rdtsc-body-check.json; bothold/new decoded instruction sites preserved. Initialbodycheck regex used wrongfunction spelling (zero matches),asserted beforevalidation; corrected actualstaticf/Cpu spelling,finalmanifest andnative+portable syntax PASS. No fallbackcounter/PEB/outputmask/body shortcut. Failedsource-shared log retained; one newexactpin86stopfirst check follows. SlowPEB/process/FLAGS andactualproviders stillrequired.


## 2026-10-04 15:44 — Preserved guard failure and source dispatch closure

User resumed after reboot/RTX3060 removal. Trackedclean, failed ebe266aab guard watcher51681 rc8 alreadycollected beforepause; no namedoldjobs survive, no duplicatechecks. Two oldcyclechecks PASS/newzone nativefixture stopsGS60 atcoldtrial4/delta1 aftertwoRDTSCreads(10.48s). GDB pinned originalboundary verifiesstamp180003000bebc200/delta1; nativefixture hadnoGS/PEB backing, whereastranslatedAPI hadrequiredprovider. No newzone numericPASS. FirstGDB condition usedmissing debugarg symbol,secondunquotedglobals failed; corrected machineargument/quoted minimal symbols capturesactualfault. Full logretained; unwindingrandomgueststack wasnoisy, futurebtlimited6.

Read-only exact256 epoch/mode/counter audit (zero CPU/stack,explicitPEB byte0) gives196actual1a arrivals/24unmappedthread-import faults/36instruction limits,571 uniqueinstructions;212new relativeprior393-start audit. Clockfamilies vary64cold epochs withthree actualper-read deltas; priorfour-epoch audit missed coldtrial4. Source-not-numerical evidence zone-guard-epoch-source-{audit.json,audit.log,summary.json}; session40636 collectedrc0. Earlystackaudit countrelativeguard.STACK differsactualrootRSP8,sofinish-64 means actualroot-72(0x48),not alteredouterframe. PEB/threadcontext/guestFLAGS needactualproviders/translation; no forcedzero/debugtrap/counter orfakebootready. Actualzoneworldentry d90a30 staysunbound.

Physics-runtime5b5bef7456d001e009a0eb0ab364bd78dc0fc085 savedcomplete.json verifies34CTests+45held/225engine0/all45sourceSHAs. Sourcepaira83720/a83d40 andfourlowerregistryhelpers nowpublished through canonical WorldEntityHelper. This owner'schange addsONLYsix fullCPU WorldEntityHelper routes in existingworlddispatcher,157CPU/45Slices; no copied body/recipe/fixture and no bootdispatch duplicate for any six target. Owner'sretainednumericproof reused, notrelabeled as anewwholeframe proof. Router syntax/diffPASS; sharedsix existing world/entity routing regressions planned. Runtime source/packet/reference/metadata/virtual/clock/boot producers remainmandatory; no fullboot/liveGame/Feel claim. Physics a9c140/a9be90 normalbody/API transfer ACK15:40 retained; peerowns those newproviders, finalworldroutes afterpositive.


## 2026-10-04 15:56 — Source dispatch routes pass; slow guard dependency named

48ed6dee0 published7c1996b4f1fb9d369523d70c7923eb591298bd07 Linux/Windows+6/6existing world/entity routing regressionsPASS2.88s;watcher90300collectedrc0. Runtime157CPU/45Slices;canonicalhelper source andphysics34/full45held proof reused,not relabeled as anewwholeframe claim. Source/packet/reference/metadata/clock/virtual andfullboot/Game producers remainmandatory.

Controlled context sourceaudit256epochs preserves firstfailed epoch audit and suppliesONLY explicit current-thread pseudohandle plus six nativeCONTEXTdebug-register writes (flags100010). Gives1961a arrivals/24requiredloader faults/36instruction limits,639source starts;session67207collectedrc0. Scratch invalid-hook insertion hadsyntaxerror beforeexecution,correctedindent then py_compilePASS. Zero-register/stack source probes are not randomCPU differential proof. Failed/limited retainedcases cannot establish runtime coverage;no executionunion blindly added.

Single actualcoldtrial4/delta1 dependency audit follows sameunmodifiedguard through PEB/debug-register gates;firstrequiresLoadLibraryA("ntdll.dll") at596394e/51215b4. Next sourceprobe resolves that installedDLL's REALPEexport metadata (preferredbase170000000,no DLL execution),GetProcAddress("NtQueryInformationProcess")=RVAed20/VA17000ed20,then stopsbefore export execution. Exactquery inputs RCX=fffffffffffffffe,RDX=1f,R8=4Boutput,R9=4,[RSP+28]=return-length pointer. No fabricated query/module result or debugger default. Boardfirstpost mistakenly saidclass7/exported20;immediatecorrection class31/RVAed20 andexactJSON authoritative. Files zone-guard-{context,loader,export}-source-audit.{py,json,log}; actualboot existing runImportCallback/module APIs reuse requestedambient. GuestRFLAGS site opt-in ownership requestedbutnotyetACK,so no additionallifter edits. ActualPEB/thread/context/processorflags/query providers remainexplicit; fullprotectedzone entry/controller composition andruntime d90a30 route staypending.


## 2026-10-04 16:08 — Exact CMP/PUSHFQ snapshot WIP

BootownerACK15:53(PUSHFQ) and16:02(CMP) transfer only explicit --site opt-ins; otherwise prior CMP emission unchanged/PUSHFQ unsupported. NewZoneProtectionFlags retains requiredinitial guestprocessor state,computes full32bit CF/PF/AF/ZF/SF/OF atactualCMP53df036,thenPUSHFQ59629f9 writesstackmasking nativeRF/VM. Arithmetic snapshot capturedbefore interveningstores canalias sourceglobals; no reread/fixedAF/TF orhostflags inengine. RequiredzoneAPI processorFlags callback is fifthtrailingprovider;oldcycle threeproviders/inputcases unchanged. Thread-local scopedflags owner restores nesting/lifetime with existingservice scope. This onlycovers nativeCMP→PUSHFQ flags path; actualPEB/threadContext/NT query/load providers andotheruncoveredinstructions stillrequired.

Normalprotectionrecipe adds exacttwo sites and11source-checked flagpath instruction starts fromprioralignedaudit; unit58functions/all31oldbodySHAexact,onlyf57dbe79 changed. Bodymanifestprotection-zone-flags-body-check.json;firststatement countassert included generatorcomment aswell asbody,corrected exactline check beforevalidation. NewtwoCTests reuseexistingnative/portable protectionexecutable flagsargument. Oracle executesORIGINAL2B CMP+1B PUSHFQ,linked bytest-onlyflag-preservingJMP atoriginalJBE (restoredafterward); no generichostcomparison replacement. All100k independent32bit argument pairs/fullCPU/256Bstack/pushedflags includingzero/15→16/signedlimits/unsignedlimits/equalities,actualnativeoracleinitialnonarithmetic flags suppliedONLYtest. Fullguard/sourceflow isnotclaimedby thisprimitive oracle. Originalbranchsignature correctedusingactualGTAbytes beforequeue (0f86a1395800); originalCMP/PUSH bytes validated. Finalunitnativeportable+fixture syntaxPASS. One shared86selection old84+newflags2 planned,stopsfirstfailure; two knownfailedzonewholeentry checks deliberatelynotrepeated without GS/importfixturechange. Actualwholezone256 numericalproof remainspending,notcovered byleaf result.


## 2026-10-04 16:12 — CMP/PUSHFQ pair passes; record providers route

bafcbe607 published37925a9b0062b326253c9b7b16f76d4f29823332 Linux/Windows; selected86/86PASS65.50s (84prior domain/cycle checks +2newflags primitive checks). Eachnative/portable100000 originalCMP/PUSHFQ instructionpairs/300000 fullCPU-256Bstack-pushedFlags checks0;CF45247/AF42729/OF22724/EQ9098. Initialnonarithmeticprocessorstate suppliedfromnativeoracle ONLYfixture,notenginefallback. Test-onlyflag-preservinglink restoresoriginalbranchbytes; originaltwo sourceinstructions intact. Allold31guard bodies exact;onlynewzonefunctionsites/11instructions changed. Fullprotectedzone2knownfailedtests were NOTrerunwithout newGS/importfixture;their outstanding failure remainsdocumented separately. Watcher82722collectedrc0;population-zone-flags-shared-* evidence. RequiredactualPEB/threadContext/NT query/guestentryFLAGS andfullboot/controller/Game stillopen.

Physics-runtime dd49ae9806940bf9b8512b349acee36b61e38855 complete.json verifies38CTests+45held/225engine0/all45sourceSHAs exact. Actuala9c140(12ins)/a9be90(112ins) source-provider API nowcanonical;thisowneraddsONLYtwo WorldEntityHelper routes,159CPU/45Slices,no bodycopy/recipe/provider mutation. Originalbootdispatcher hasneitherbody;existingfullCPUexternal routing preservesall outputs. Owner'snative/portable/whole-retained38 proof reused,not ownnewwholeframe claim. 6ad7381d2 publishedb2703fa78812ae11d404e711f568647e15ce596a Linux/Windows+6/6existing routing regressionsPASS2.86s;watcher66307collectedrc0. Evidence world-registry-record-routes-shared-{pin.txt,suite.log,check.rc};no duplicatehelper orwholeframe numericalclaim. Actualrecord/pool/packet/clock/backpressure/metadata/boot producers remainmandatory.


## 2026-10-04 16:39 — Slow guard source imports; process-identity correction

Canonical protection unit extends only207 source-audited instructions in successful cold/retained chains;normalrecipe58functions/all31oldcycle bodies byte-identical,onlynewzonef57dbe79 changes. GS60 read consumes requiredprocessEnvironmentBlock callback before defaultTLS-onlyTEB storage could be read; actualnativeTebScope retained. Six ordinary IAT routes use boot::runImportCallback with truecallee entryRSP and fullCPU outputs,generatedCALL return-slot writes retained. Actualslots5121404 GetCurrentThread,51213f4 GetCurrentProcess,5122974 GetThreadContext,51215b4 LoadLibraryA,51214b4 GetProcAddress,51213dc FreeLibrary. DynamicNT query at5973681 remains an explicit required dispatch; no result or module substitute. Body manifest protection-zone-import-body-check.json. Regeneration firststopped atmissing GetCurrentProcess import before artifact was copied; currentbuild firstsyntaxrequired explicitteb.h include,thenfixednativeportable syntaxPASS. Wholezone numericalproof and actualPEB/process/processor-state providers remainpending.

Important correction to15:56 sourceprobe: original55833ef loads GetCurrentProcess from51213f4, so actualquery handle is processpseudo -1, not threadpseudo -2. Previousexport/query/lifetime/valid audits omitted thatimport; the scratchmapped importpage containedzero instructions atunknown GetCurrentProcess and fellthrough to nearbyGetCurrentThread hook. This was source-probe error,not originalgame/runtime behavior. Those fourJSONs retained andexplicitlyinvalidated forlateprocess identity; none were numericalproof,none oftheir broadfailed/limitedsourceunions used. Allunchanged CMP/PUSHFQ native100k primitive proof retained. Corrected sourceprobe recognizes sixactualimports andstopsany otherexternalinstruction instead of executing scratchpage bytes. SDK processquery fixture is actualkind0/class31/len4,success+DWORD1+returnLen4,recorded2705checks0 bybootowner; usedONLYdeclaredsource-analysis fixture,neverruntime default.

Corrected256zeroCPU/stack sourceprobe gives220controller arrivals/36instructionlimits,192arrivals inentirelysuccessfulcold/retainedchains;onlytheir562 starts yield207newgame instructions (terminal1a6db12 external excluded). Failed/limitedretainedchains cannot establish coverageandremainexcluded. RealPE metadata borrowed forloader/export identity with controlledlifetime; no DLL executes. Querysourceinputs -1/class31/len4 nowstrictlyvalidated;24controlledquery calls. Files zone-guard-process-source-audit.{py,json,log},process-added.asm. ActualrandomCPU wholezone256 andcontroller composition pending bootowner'snamed-export API/provider proof; rootruntime d90a30 route staysunbound.


## 2026-10-04 16:49 — Named NT export composition and native fixture WIP

Bootowner25eddcf30→f493f3b8e Linux/Windows+3/3PASS: original NT class31 parent nativeportable100k each/state-buffer-image-order-export-lifetime0;actualSDK120/2705checks0. Newprotection5973681 site delegates existingrunExportCallback with realGetProcAddressidentity/trueCALLret-slot+calleeRSP/fullCPU. No NT/helperbody copy orcapturedquery answer. Regenerated58functions/all31priorcycle bodies exact/onlyf57dbe79 changes;protection-zone-export-body-check.json. Nativeportable unit andfixture syntaxPASS;newsharedwholezone pair pending.

Native256 fixture nowprovides actualscoped GS base/PEB slot, six controlledIAT boundaries andnamed-export trampoline;originalroot/guard/decode/control-selected1a6db12 boundary remains intact. FullCPU assembly storesCPU tofixture storage,switches toownedhoststack beforeC++ services/restoresflags/CPU andreturns throughoriginalguestCALL. No added guest stack footprint or executedDLL. Sixordinary imports andresolvedNT route reuse same checkedboot API;required threadcontext/kernel reply explicitlycontrolled ONLYfixture. Query nowactualprocesspseudo -1,contextactualthreadpseudo -2;PORT_NOT_SET reply normalizes nativeNT status andwritesdebugFlags1. Missingcontext/close/unexpectedimports reject. Scopedprovider lifetime/IAT/GS/mappedexport page cleanup alsohandles failedconstruction. All256 initialRNG/epoch/deltas/phases retained;oldcycle cases/counts unchanged,zone adds provider-order comparison towholeCPU/16KiBstack/wholeimage/clockchecks. This is originalguard/requiredcallee boundary proof,notliveboot oractualkernel/PEB producer evidence. CurrentactualPEB/kernel/processor-state/clock/startup/Game remainmandatory.


## 2026-10-04 16:52 — Canonical bank creation world routes WIP

Physics175541931→26d694ea1 complete.json retains40targetedchecks+45held/225engine0/all45sourceSHAs;173new nativeinstructions/all24previous bodies exact. Changedfixture4aa1a1487→dcc2bef9d twoonlychecks each2000originalroots/3000fullCPUlock-init callbacks/78000state-order0,priorfull40/45held proof retained,boot-querySHAexact. Finalworlddispatcher addsONLY twoexisting WorldEntityHelper routes1fab540/a9a910,161CPU/45Slices;no boot-body duplicates/bodycopy/recipe/provider changes. Owner'ssource/wrapper/genericbank/CRT proof reused,notnewwholeframe claim. Actualallocator backing/resource/clock/metadata/locks/startup/Game stillmandatory. Router syntaxPASS;sharedsixexisting world/entity routing checks follow queue.

## 2026-10-04 17:25 — exact guard metadata-decoder source

The named-export pin `b2cf9df05` built Linux/Windows, then its first whole-zone native check stopped at `liftUnreached(0x56320dc)` before comparison (0.48 s). The original returned to `1a6db12`. The watcher stopped there and did not repeat the prior86 suite. Saved failure: `population-zone-export-shared-zone.log`. Native GDB identified retained trial11, phase1, zero RDTSC reads. `zone-guard-decoder-input-gdb.log` records the exact384B initial CPU, initial20KiB stack window, actual GS128/explicit fixture PEB64 and paired original whole image; all ignored source artifacts stay in own scratch.

The first Unicorn locator exceeded its page-section limit because it mapped the whole image one page at a time; a single image mapping fixed that analysis-only error. Instruction tracing then stopped at its200k limit while hashing bytes. Basic-block tracing of the same exact input, with no loop shortcut, reached the real controller after46,322 blocks, SP−0x48, phase1, no import/counter calls. No external page executes. This is source location, not a numerical or runtime proof. `zone-guard-decoder-source-audit.json` includes all input SHAs. Only the291 missing native instruction starts from this successful trace were added; every byte matches the installed original source. Entire added source was read, including the two-byte-stream variable-length decoder `1233599` and its actual rolling hash/copy callers. No existing canonical decoder was found.

Normal `lift_protection.py` regeneration now has59 functions. All31 original cycle bodies remain byte-identical; among the prior58 only the newly-owned `f1d57e45` gains coverage, and `f1233599` is added. Manifest `protection-zone-decoder-body-check.json`; native/portable syntax both PASS. Native guard/controller/import fixture and all256 RNG, stack, epoch, counter-delta and phase inputs remain unchanged. One changed shared pin checks both whole-zone variants first; only if they pass does it run the retained86 tests. Actual PEB, guest flags, physical/cached clock, kernel and metadata/startup providers remain required; no whole-zone or boot-return claim yet.

Bank2 routing is positive: queued `ab38070ee` published `d6d63e941`, Linux/Windows and six existing routing tests PASS2.89s.161CPU/45Slices reuse canonical `1fab540/a9a910` without copying helpers. Physics40+45held/225engine0 and changed-lock2 proof reused, not rerun. `world-registry-bank-routes-shared-suite.log`; actual backing/resource/startup/Game remain required.

## 2026-10-04 17:32 — whole zone guard positive; controller composition

Decoder `fbe0292d6` published `f4d0fc90b4faed62bed1dca2d82962bad977f4c4`, Linux/Windows. Whole-zone native and portable each256 original entries/192 retained/1797 wholeCPU-16KiB-stack-wholeimage-clock-target-import-order checks0,128 RDTSC reads/256 actual-target arrivals/5 required-provider guards. Both PASS9.22s combined; retained86 regressions PASS65.14s on the same pin, total88/88PASS74.36s. Source291 extension and all31 original guard body SHAs as above. Logs `population-zone-decoder-shared-{zone,suite}.log`, rc0. This closes the earlier native GS/uncovered source fixture failures; actual PEB/NT/kernel/guest flags and runtime clock/data providers remain required.

Next composition extends the existing zone-phase oracle only with `zone-guard`,256 new cold/retained cases; all four older50k zone-phase modes retain their existing RNG/inputs. Original `d90a30`, `1a6db12`, controller, bounds, arrays and authored type1 hash remain intact. It reuses the exact checked import fixture, actual source hardware sites, and original CPU call bridge; no fake controller frame. Compared state includes entire image and original import order as well as full CPU, stack, heap, globals and terminal-service order. Native registration/free/allocation boundaries remain controlled.

`BootWorldFrame` adds only the162nd callback `d90a30`. Its selected `1a6db12` continuation uses the existing `runContinuation` actual post-guard stack contract; cycle continues via ordinary callback. `PopulationProtectionClocks` adds mandatory trailing PEB/guest-processor-state providers, no synthesized defaults. This source-compatible expansion keeps all161 previous routes and requires actual providers before the new root can execute. Syntax direct/boot fixtures and world adapter PASS; two new tests then retained88/six routing checks on one changed shared pin next. No fullboot return/Game claim.

## 2026-10-04 17:35 — canonical singleton routing

Physics singleton producer proof `9a74fd4cf1ba6767cdccd2b59a96a3563e1d6909` passes Linux/Windows+2/2 checks1.49s: each8000 retained roots/8000 allocations/320000 fullCPU-state-order checks0. Original parents and CRT remain intact,47 measured instructions/all26 earlier helper bodies exact. Their full40+45held/225engine0 and19 Euphoria lives proof is retained in `data/scratch/physics-runtime/registry-startup-singletons/complete.json`. No boot duplicates exist.

The only new runtime code here adds `a76ed0/20e7970` to `WorldEntityHelper` routing,164CPU/45Slice callbacks including the guarded-zone root from the prior commit. All162 earlier routes remain unchanged. Metadata/backing/heap/guard/resource providers remain explicit. A narrow changed shared pin runs the six existing routing regressions; no duplicate helper implementation/private build or new whole-frame claim.

## 2026-10-04 17:38 — composed zone and singleton routing positive

`eda59090189655fa681c193124322dcfd7cdab73` passed Linux/Windows. Both actual guard→controller→authored hash→native arrays→bounds modes PASS9.20s: each256 original entries/192 retained/128 RDTSC/0 cachedtime,128 actual hashes/122 actual array constructors/59 changed bounds;64 initializations/64 group passes/110 frees/128 registrations/58 grows/64 bound appends/360 required terminal calls. Direct2560 and actual boot2304 fullCPU-heap-stack-globals-service-order-image-clock-import-order checks0. The same pin retained all88 tests PASS76.26s and six routing tests PASS2.83s. `population-zone-composed-shared-{zone,suite,routing}.log`, rc0. No guard/controller/body patch, fake postframe or changed old50k inputs. Fixture PEB/kernel/heap/metadata terminals remain controlled, actual providers mandatory.

Singleton2 final routing `548954767` published `6d1665475`, Linux/Windows+six existing routing PASS2.83s. All162 previous routes retained;164CPU/45Slices. Peer47-ins singleton parent proof, retained40/full45held/225engine0 and19 lives reused. `world-registry-singleton-routes-shared-suite.log`, rc0. All own watcher jobs are finished; no games/builds/tests retained. Actual boot state, metadata/resource/heap/clock/PEB/kernel/guest flags and Game integration remain required.

## 2026-10-04 17:49 — canonical metadata registration composition

New fixture-only `zone-registration` retains the original protected root, controller, authored hash, arrays and bounds and replaces the controlled `aa4460` answer with the existing canonical boot `aa4460→aa4470→abf060` chain. These5/528/556B original ranges are unpatched and their128/149 native parent instructions are already complete in boot; no body, recipe, production API or port is copied. Actual `18a0→16b0` selects the supplied allocator via native TLS+5c0 and vtable+40. Only that abstract heap allocation is a fullCPU required fixture boundary, alongside the earlier free/array backing/PEB/kernel providers.

The fixture supplies caller-owned native TLS+7d0 local16B hash headers, separate global16B headers at actual `4152138`, typed descriptors and already initialized TLS/allocator inputs. It alternates cold bucket construction and three genuine existing key nodes in both namespaces; live inputs and complete TLS/local/global/bucket/node/arena outputs are compared, including untouched bytes. Source image string lifetime bounds are actual `2e1bfe0/2e1bfe8` read by `abf16a/173`; no authored name copy or inferred runtime catalogue. These controlled startup inputs are not installed metadata/heap startup or Game state. Capacity growth and external-string copies are not exercised by this bounded fixture.

`NativeZoneImports::setTlsSlots` binds the actual caller-owned slots into its private native GS:58, reused by the original and portable parent; GS:60 remains the required PEB boundary. Existing six IATs and named NT fixture stay unchanged. Existing native fullCPU service bridge and `BootTrafficServices` are reused for the heap virtual call. All older50k/256 generators and modes are untouched; extra metadata RNG runs only in the new mode. Two additive CTests and direct/boot syntax PASS. New2 first then retained90 tests on one changed shared pin; no numerical/actual metadata producer claim yet.

## 2026-10-04 17:52 — metadata fixture diagnostic correction

First metadata pin `5343d9b87d7cc5cbafe80e2592fb46735eeecf5b` built Linux/Windows, then stopped at the first new test after4.84s. All shown phase2 cases match fullCPU/stack/globals/serviceorder/wholeimage/clocks and all complete metadata TLS/local/global/buckets/nodes/arena state comparisons; the main fixture Heap differs because the portable service path increments its former controlled registration counter before calling real AA code. Original native AA bypasses that former service entirely. This was a fixture-only side effect, not a native parent discrepancy. Failed `population-zone-registration-shared-zone.log` retained; prior90 never started.

Removed that portable-only counter write. The diagnostic now counts actual local-header inserted nodes from native before/after state, leaving complete heap and metadata comparisons intact; no exclusion, output copy, tolerance, RNG/input or original/canonical body change. Capacity growth and copied external strings remain outside this bounded stage. New changed pin checks two modes first then retained90 and routing6 only if positive.

## 2026-10-04 18:08 — metadata registration positive and actual CRT composition

Corrected registration pin e3ded8ff17e43c3d8e0b2957253440d4fdce7492 passed Linux/Windows, new2 PASS12.29s, retained90 PASS88.82s and routing6 PASS2.86s. Each mode256 whole TLS/local/global/arena comparisons0,300 required heap-vf8 calls/128 actual inserted nodes; direct2816 and boot2560 full-state/order checks0. Original128/149-ins parents remain intact. Failed5343d9 logs retained; correction derives diagnostics from original registry changes without output exclusions. `population-zone-registration-fixed-shared-*`, rc0.

The new zone-metadata mode reuses already complete canonical boot aa2f70→aa3b40 before original protected d90a30, with cold and warm constructor calls. All502 aa2f70 instructions and complete aa3b40 source were read; no engine body/recipe/API copy or edit. It removes the fixture-supplied global-header pointer, type1 hash callback, flags and heap descriptor from this new mode. The original initializer writes its18 primary and9 secondary descriptors and65521-entry type1 bucket table from native static storage. Existing startup_registration.cpp already checks1000 cold/warm initializations; this composition additionally compares full CPU at both constructor returns and subsequent guard/controller/registration/hash/array/bounds state.

Required allocator roles(vf12) and allocations(vf8) use the existing fullCPU native service bridge and normal boot callbacks; explicit thread TLS/local headers and PEB/kernel/clock boundaries remain controlled. The original installed UCRT memset export is mapped/bound exactly as startup_registration.cpp; no C++ memory shim or new import default. A separate1MiB arena belongs only to the new mode, retaining all older92 input generators/RNG sequences. Whole image, stack, TLS, descriptors, arena and service order remain exact comparisons;3016+786 original initializer bytes are checked unchanged. Two additive own CTests, direct/boot syntax PASS. Numerical comparison pending one published pin; no live boot return/metadata heap/thread/Game claim.

## 2026-10-04 18:15 — actual CRT to protected zone positive

Queued8cf0c0139 published b4a0ec3bf67ef2c4e2c7761f6823fc108bbfd6bf, Linux/Windows. Two new modes PASS9.90s, retained92 PASS101.99s and routing6 PASS2.90s. Each mode512 original cold/warm initializer returns match fullCPU;256 guard entries/192 retained/128 RDTSC/0 cachedtime match whole image, TLS, registry and1MiB arena. Original3016+786B metadata initializer ranges remain unpatched, as do the guard/controller/hash/array/bounds/AA parents. Each1152 required heap-vf8 calls/6912 allocator-role calls/128 actual inserted nodes/128 hashes/128 arrays;64 initializations/64 group passes/63 changed bounds/106 frees/64 grows/64 appends/8298 terminal services(max40),3328 direct and3072 boot full-state/order checks0. `population-zone-metadata-shared-{zone,suite,routing}.log`, rc0; no failed comparisons on this changed pin.

All own jobs finished. Actual global metadata production now occurs inside the tested native chain, instead of fixture descriptor/hash/header writes. Required thread-local TLS/header, actual allocation roles/heap backing and PEB/kernel/clock/guest flags remain explicit controlled boundaries; no completed3030 boot or live Game frame claim. Existing older92 generators retain their RNG/inputs. Final world explosion/passenger routes are claimed only after physics-runtime publishes its corrected native/portable whole-source proof.

## 2026-10-04 18:18 — checked explosion producers in world dispatch

Physics-runtime's corrected67df6712a8b408d02d16465ca45f7cddd0354ac0 passed Linux/Windows, two new producer tests and two completion regressions: each96000 original wave/passenger/getter roots/3648000 fullCPU-state-order checks0,75122 queued records/147056 actual CPed reads. Four complete native producers529 instructions remain intact; canonical boot1827de0/b81ef0/12cd100 body hashes retained, prior19 Euphoria lives6644 and14 actual simulator callback calls unchanged atfc97bf4. The first invalid NULL vehicle-model fixture was corrected by its owner; failed logs retained. `scratch/physics-runtime/explosion-wave-vehicle/complete.json` is the domain evidence, not a new world/full-frame replay.

World routing adds only1827650/1827580/1827ad0/1827c80 to existing Slice→runSlicePhysics handling. All164 prior entries are exact and unique;168CPU/49Slice, `world-explosion-routing.json`. No copied body, boot initializer, physics policy or new dependency. All actual wave/level/collision flags, installed metadata, vehicle/passenger policy, event/damage/reference providers remain mandatory. Existing six routing regressions run on the published changed pin; full world startup/Game remains unclaimed.

## 2026-10-04 18:21 — explosion routing positive and nullable metadata cache

Four routes49df6691b publishedd83e252a21271eca0fa00e114b43860e5368bca5 Linux/Windows, six existing routing tests PASS2.88s. All164 previous routes exact/unique,168CPU/49Slice; original four producer529-ins proof67df reused, no new whole-frame comparison. Existing1b849c0 is already registered as WorldEntityHelper→EntityModelInfo; actual CPed reader remains the same2 instructions, not an absent fifth world route.

The next additive zone-metadata-global mode supplies native NULL TLS+7d0, exercising actual aa44b8/aa4529 global-registration branches after the same cold/warm aa2f70 initializer. No nonnull thread-cache header/table or descriptor/hash/global pointers are supplied in this mode. Canonical/original bodies remain intact; generic TLS/allocator/PEB/kernel/clock providers remain required. Whole CPU, stack, image, metadata/TLS,1MiB arena and order comparisons retained; diagnostics count native global inserted nodes when the optional local cache is absent. All older94 input generators remain unchanged. Direct/boot syntax PASS; new2 then old94 and routing6 on one published changed pin. Ambient18:19 ACK transfers locating the native cache writer, while generic TEB/thread startup stays theirs; fixed displacement/address audits alone do not prove no bulk/copied writer exists.

## 2026-10-04 18:28 — installed nullable cache and delivery gate

31f6fc91f publishede91a335e11ccb6da192fc592ebf24ca5aa3e3417 Linux/Windows; new NULL-cache modes PASS13.92s, retained94 PASS130.60s and routing6 PASS2.89s. Each512 original cold/warm fullCPU0+256 wholeimage/TLS/1MiB arena0,960 heap-vf8 allocations/6912 roles/128 actual global inserted nodes/128 hashes/128 arrays;3328 direct+3072 boot full-state/order0. Existing94 RNG/input generators untouched. `population-zone-metadata-global-shared-*`, rc0; all own watchers finished.

Installed—not recorded—PE TLS directory: raw5083000..5098ce8,89320 bytes/zeroFill0, Index2e97518, Callbacks283abe8. Raw initialized638/7d0/7d8 bytes are zero; dump source template matches at those fields. `zone-thread-installed-tls.json` records file provenance. Native NULL-cache is an authored cold TLS input, not an inferred missing-writer default. It does not establish later allocator638 initialization or absence of a nonnull cache writer. Read-only near-displacement/GS scans show AA readers/teardown but no nonnull writer; generic thread/TEB startup remains ambient-owned and required. Ambient18:19 ACK permits locating cache producer; no boot-body edit.

User18:25 delivery direction supersedes starting another isolated helper family. Read-only production audit: `engine/src/game/game.cpp` Boot constructor77 only maps GTA data and initializes timers/XInput; it never calls boot::boot. BootWorldFrame is constructed only by oracles; no actual Game frame consumes its168 callbacks. `engine/src/boot/lifted.cpp` frameStack183 rejects until boot returns; boot's live retained thread/startup/graphics/physics ordering remains mandatory. Therefore the next playable world milestone is actual boot-created skeleton/pools→BootWorldFrame→one population/entity frame with live counts and native service provenance, then NPCs visible in Game. Neither composing test fixtures nor copying replay globals qualifies. Scope Game hosting belongs lead, full boot/thread/input/services ambient; world owner owns frame/population dispatch after readiness. Current Game source remains untouched. Concrete delivery assignments/brief are pending; no new unrelated leaf port.


## 2026-10-04 19:13 — observed boot message gap and native handle producer

Delivery target is actual boot-created world advancement. Ambient shared8bac3bf3eea313bd389362f9f853aabe5ca9412b reaches real5090 window paint with actual100ns counter, then exits134 at boot.cpp335: posted MessageSource unbound. Its bounded actual SDL batch contains initial device/lifecycle notifications without native packet timestamps; no MSG was synthesized. Exact probe argv/log are in scratch/engine-ambient/boot/delivery-boot.json and delivery-{boot,source,events}.log. Existing startTls already copies the installed89320B template and sets638=1; no TLS-startup fix is needed. Generic boot/source/dequeue/backend stay ambient-owned.

World accepted narrow input-server registration/provider composition. Full installed constructor/lookup/handle sources are retained/read in scratch/world-population/input-server-*.asm; input-server-provider-audit.md records dependency layout. The current boot SDL_Window pointer cannot be truncated into a native32-bit userhandle. Ambient18:59 confirmed the native user-handle producer and will wire serialized window/thread creation/focus/geometry/removal hooks after the source API. Actual server desktop/thread/class/shared/ref/sync providers remain required; no fabricated record is created.

New owned input_server.h/cpp implements complete installed allocation7eb30, object lookup7ec30, full-handle lookup7eca0 and release7ed80. Reuse generation wrap, sign-extended type/generation stores, partial/special/stale handles, real caller thread/process IDs, shared-locator RAX/RDX and invalid-release global/thread error writes are preserved. InputServerHandles owns only the actual cold linker bank (32744 object slots, native freelist/count); it does not supply desktop/window/thread records or successful missing services. A nonnull shared record needs the actual shared-locator callback, and allocation requires an actual current server thread.

New oracle keeps all four original native roots unchanged and binds only the mandatory shared-locator leaf. It compares12000 retained operations over whole shared table, object table, caller/process memory, globals and service order, plus64 original parent calls using the production-owned cold bank. Existing constructor sources/tests are untouched. Native/portable syntax and diff checks PASS; numerical proof pending one shared pin. No actual boot-return, posted-input, Game/world frame or playable claim yet.


## 2026-10-04 19:19 — user-handle bank positive, live registry still required

Queued3ae1f709257b1c6762ebb6c3956cca8363215a4d publisheda2e35cdf799390228ed6894c713590edfe8e6600 Linux/Windows. New native/portable2 PASS3.29s; retained input/queue construction+window4 PASS1.27s. Each12000 retained operations/72390 whole-bank/object/caller/globals/order checks0:3000 allocations/2258 reuse/6000 lookup/full/3000 free/735 invalid/2000 required shared locators/506 wrap inputs. The production-owned cold bank additionally runs64 original allocation/free parents/384 state/order checks0. All four original native entry ranges remain unpatched; the required shared-locator leaf alone is controlled. No new tolerance/mask/default and no changed older constructors. `input-server-shared-{new,retained}.log`, rc0. Initial watcher matched a short queuedSHA against full merge rows and launched no tests; after verifying ownedPID/no children, corrected matching and relaunched once. No duplicate test/job or numeric retry.

Ambient18:59 accepted actual user-handle producer and will wire serialized creation/focus/geometry/destruction hooks. Published API requires actual native server thread/window/shared records; neither a guest bootThread pointer nor truncated SDL/XID constitutes one. Actual posted-source/lifecycle/root record producers remain required, and full boot has not returned. Ambient's later186317 raw platform feed records actual Property/Expose/Enter/Focus; reached own-window PropertyNotify needs retained atom/state/original-time +client decode, not guessed MSG metadata. Registry/source integration should remove this observed boot gate before more isolated helper families. No playable change is claimed from the bank proof.


## 2026-10-04 19:51 — reached Expose driver-record parents

Actual boot714988 sees own-window XdndAware263/_NET_WM_ICON248 (native PropertyNotify ignores them), then Expose12. Ambient892e6 ports the exact Expose CPU parent and owns source/dequeue/redraw/hook wiring. World read complete installed allocation37c60, lookup3bb40/release3bbb0, WindowPosChanging40540, DestroyWindow3b3f0 and whole/client producers. The new input_driver API preserves calloc438, actual Display/HWND/visual64, native context lookup/borrowed recursive lock, source-produced three rectangles and teardown order. Whole+58 and attached client+60 XIDs remain distinct, and actual creation/attachment/thread/desktop/window providers stay mandatory; no captured/native header or SDL pointer truncation.

Queueddb1387 then fixture-onlya12503 published58e2c7b7122963d97455fe7e3db15b03ec6bc3e5 Linux/Windows. New native/portable2 PASS0.03s, retained handle/mouse4 PASS3.28s. Each30000 original parents/210008 whole-record/thread/context/TEB/mutex/order checks0:6000 allocation/353 failure/6000 position/6000 destruction/737 whole producers/1128 pixmaps. All five original parents remain intact; only explicit required services are controlled. Firstcb25 fixture crashed in native diagnostic before comparison because six ELF-local channels share the same name; corrected fixture uses actual source channel767c0 (WINEDEBUG=-all), production unchanged. Failed input-driver-shared logs and positive input-driver-debug-shared logs retained. No full-boot return, MSG/live world frame or playable change.

Created/destroy hook contract agreed with Ambient: serialized guest creation after actual UI construction, before NCCREATE; removal after NCDESTROY/before UI destruction, including rollback. Native process/thread/Desktop/class/shared-window producers must supply the real server identity and user handle. The next exact constructor dependency is complete create_window7f9b0, reusing the checked canonical handle table and required queue/reference/class/shared providers. Runtime source remains blocked until those live providers and native whole/client creation are bound; no unchanged fullboot rerun requested.


## 2026-10-04 20:02 — server window constructor positive, live bootstrap open

Queued65d9bb84b515c645e1516292f8f91936d72585e6 publishedbf331ce04e55a347e847c13d2f064445089ca0ef Linux/Windows; new native/portable2 PASS0.13s and retained handle/driver4 PASS3.29s. Each10000 intact create_window7f9b0+canonical handle parent calls/60006 whole arena/window/shared/bank/globals/order checks0:7099 records,2901 failures/rollback,1905 queue initialization,1254 cross-owner input attachments,140 process-default desktop writes. Actual object/reference/class/shared/queue provider outputs are controlled in this proof; no runtime class or process/thread/Desktop record is seeded. Original constructor+cold assertions+four native handle roots remain intact.

createInputWindow in input_server now produces actual native window fields, shared seqlock/descriptor, canonical user handle, hierarchy/list/thread count and cleanup/error order; it forwards required class/Desktop/object/ref/shared/queue/default-desktop services. It does not invent a current native server thread/process or retype the boot Thread pointer. Driver whole/client platform creation and source/redraw remain required. Logs input-window-shared-{new,retained,watcher}.log,rc0. All own jobs finished and no game/capture/private build was launched.

Delivery scope decision20:02: same actual Expose12 still gates fullboot. World owns window/class/object state; requested Ambient concrete native thread/process/Desktop bootstrap ABI/services handoff before broad source expansion. Ambient owns real Display/visual/context backend and boot hook wiring. The next confirming run is the same fullboot after live creation/record bindings, not another unchanged source capture. No boot-return or playable change is claimed.


## 2026-10-04 21:40 — boot object/session/class providers and ownership split

The same observed first Expose12 still blocks full boot return. Ambient supplied the checked actual kernel process/thread ABI and resumed World20:38 for native object/shared/session/class providers. World owns those records; Ambient owns kernel process/thread/FD/sync/token and the boot-created/removal hook/X11 binding. Lead21:21 assigned Desktop/get_handle_obj to the existing vehicle owner and cold token startup to the existing audio owner. Renderer accepted the complete temporary-file36650 parent21:13 and published its intact-parent proof4bab04b4a plus actual physical file/kernel backend. No captured records, OS-ID substitution or native-header seeds were introduced.

Object/shared parents published1588bf62a: new2 PASS2.63s and retained6 PASS0.36s, each16000/96012 whole-arena/mapped/globals/order checks0. The nine original parents are intact;3096 object allocations,2134 destructors,2133 shared reuse,1005 growth and191 failure branches. InputObjectStorage owns only cold list heads/counter; actual heap/name/kernel/destructor/session/FD/page services remain required. Shared storage preserves55/fe fills, native size/reuse/strict-capacity policy, ordered seqlock and locator values.

Session38430→37920 fixed SEC_COMMIT/filehandle0/access3 path published3c6be2d39: additional4000 original roots retain prior16000 RNG/cases,3154 session records/228 existing;112124 checks0 each. New2 PASS2.50s, retained6 PASS0.36s. The whole original mapping parent remains intact; other generic mapping branches are not claimed ported. Actual named-object/temp-file/anonymous-FD/caching/ref services remain mandatory.

Class parents publishedec1b669d2: new2 PASS0.61s plus retained6 PASS2.68s. Each12000/72012 whole-class/process/arena/error/free-list/order checks0,1061 creations/2274 lookups/2227 removals. Twelve original class/object/shared roots are intact. Current-thread request fields, real process class list, native atom refs, UTF16 suffix, instance matching, shared seqlock and lifetime/rollback order are preserved, including native allocation-failure ref behavior. Atom services were controlled only in this proof; actual atom backend is the next reached class requirement.

Requested native ops/type definitions now include Process/Thread/Window/Desktop/Mapping/EventSync/Fd/HandleTable/InProcessSync/AtomTable/WinStation/Token. Native unnamed type/counter is shared by all six relevant kinds; WindowStation/Token preserve separate type/access/name records. Code fields hold source identities for required typed dispatch, never host callable pointers. Original object/session inputs are retained:4bab04b4a ten-kind2/2 PASS2.49s/112239 checks0 each,245ef9c5a twelve-kind2/2 PASS2.49s/112283 checks0 each, Linux/Windows. No unchanged broad world/traffic suite or game capture was repeated.

Evidence scratch/world-population/input-{objects,session,classes,types,bootstrap-types}-shared-*. All these watchers finishedrc0. Atom source312d05182 published19c8aa55d: new2 PASS0.42s plus retained6 PASS3.26s. Each600 cold/5000 retained/65536 Unicode cases and153494 checks0,598 created tables/399 registrations/26 removals/902 reuse/47 failure inputs. Sixteen original atom/object/Unicode/NLS parents remain intact; the actual2694B uppercase case-map table matches byte-for-byte. Runtime loads actual installed l_intl.nls; no ASCII approximation, global case-map seed or guessed atom counter. The original NLS opener and heap boundaries are controlled only in this proof. All own watchers finishedrc0. Actual runtime atom/Desktop/name/security/kernel/window/redraw bindings remain open, and Game still has no boot-created world frame. Next confirming integration is the same Ambient fullboot after those published APIs are actually bound.


## 2026-10-04 21:54 — reached sync-object cleanup parents

Ambient's changed actual input_platform factory b7c3629fa used the real PlatformFile backend, canonical allocator and owned metadata to create deviceFD3/eventFD4. Its first release reached the mandatory common cleanup26a10, not a boot return. World accepted that exact next blocker and read complete free_kernel_objects26a10/cold16549, unlink_named_object3d9e0, no_kernel_obj_list25370 and default_unlink_name3d060 sources before editing.

New InputObjectCleanupServices in owned input_objects.h keeps kernel-list/name virtuals, actual IRP ops/allocation/queue/release/tree/free providers explicit. freeInputKernelObjects executes the exact25370 zero-list branch for that source identity, otherwise invokes the required live virtual and preserves reference assertion, delete-IRP packet/init/queue/release and intrusive-list/tree/free order. unlinkInputNamedObject preserves clearing the object name before virtual unlink, post-callback parent ref release and name free; source3d060 reuses the existing exact list unlink helper. Fresh objects with actual no-kernel ops and name0 reach native no-write exits; no generic success/default callback is supplied. Nonempty kernel/tree/IRP boundaries remain required, not newly ported policy.

Queued56ac7129b published4babf06536094dc64fd46f449bc484d2f6d4fb92 Linux/Windows. New native/portable2 PASS0.09s, each8000 retained roots/24014 whole-arena/global/order/result checks0:6400 kernel records,2667 names,5486 queues,1143 allocation-failure inputs. Nine original release/allocator/kernel/name/ref bodies remain intact; original release→common parents are composed. Required queue/tree/destructor effects are controlled only in the proof. Two final direct-identity cases check original25370 and3d060 without external virtual answers; only the declared native-function-address/source-identity word is normalized in the latter. Retained object/atom4 PASS2.82s,112283/153494 checks0 each. All own jobs finishedrc0, no numeric failures on this pin. Logs input-object-cleanup-shared-{new,retained,watcher}.log.

API returned Ambient21:53 for the same real device/event release confirming probe. Boot/X11/kernel wiring remains theirs; no World edit to input_platform or boot.cpp, no runtime header/counter seed. Fullboot, live world frame and playable session remain unclaimed. Shared documentation append conflicts were resolved preserving peer progress; Ambient's current PENDING boot row remains authoritative, dedicated log/PROGRESS hold World component evidence.

## 2026-10-04 22:43 — reached native process lifetime

Ambient's same actual cold bootstrap returned native process ID32/session1 using real UNIX endpoints, poll/sync/handle table/Admin token. Canonical release stopped at process kernel-list getter3e870. The22:31 transfer assigned that getter and destructor3f5d0 to World;22:37 ACK extended it to the two immediate unported helpers close_process_handles31a70 and free_ptid3f570. New input_process.h/.cpp reuses canonical releaseInputObject and the existing borrowed InputProcessIds. No kernel constructor or boot/platform owner file was changed.

Complete original getter/destructor/cold assertion/helper sources were read before editing. The destructor preserves all four invariants, handle release/status write, sync signal and fresh reread, job/list unlink order, remaining references, native ID return, live fsync cache/query/cleanup and three payload frees. The header, security descriptor and final object free stay with canonical release. No constructor snapshot, runtime header, OS-ID replacement or missing-provider success was added. Actual signalSync/fsync support and cleanup remain explicit required providers.

Queued827f79b4c published6c61381712784a99acfc7685311c9133103a7ad9 Linux/Windows. New native/portable2 PASS0.11s, each8000 roots/32028 whole-arena/ID-bank/global/order/fault checks0,4000 destructions/3555 signal calls/1333 support queries/1999 fsync cleanups. Twelve original getter/destructor/cold/handle/ID/release/allocator/kernel/name/ref parents remain intact. Child signal/destructor/query callbacks mutate later fields to test native rereads; four original cold assertions are compared without masking state. Required child signal/fsync leaves are controlled only in this proof. Retained kernel/object-cleanup4 PASS0.17s,64004/24014 checks0 each; prior constructor inputs and RNG unchanged. Logs input-process-lifetime-shared-{new,retained}.log; all own watchers finishedrc0.

API returned Ambient22:43 for the same real process-release confirming probe. Bind3e870 to inputProcessKernelObjectList, and3f5d0 to destroyInputProcess with types.ops(Process), actual kernelState.ids, syncState.fsync and lifetime services. The next reached child/provider should determine the next narrow transfer. Client Desktop namespace, boot hook and X11 wiring remain Ambient; fullboot return/live world frame/playable session are still open.

## 2026-10-04 22:54 — reached handle-table destructor

The confirming real bootstrap on6c6138171 advanced canonical process release through3e870→3f5d0→31a70, then stopped at actual HandleTable ops+a0 source31680. Ambient22:46 transferred only that parent to the same input_process lifetime unit. Complete31680/16c22/16be0 and the original checked31aa0 allocator sources were read. destroyInputHandleTable reuses canonical object release, actual type/handle counters and entry backing, forwards the actual close-handle source identity/owner/handle when required, preserves the live signed loop bound and current-ops reread, and frees the native backing pointer at the same stage. No constructor or client/Desktop owner file was edited; no missing close virtual is treated as success.

Queued776e1080e publishedf056ee5d99bf3527a83b6b904090bb1cb306a6a6 Linux/Windows. New native/portable2 PASS0.28s, each16000 total process/table roots/88042 state/order/fault checks0. Prior8000 process inputs/RNG retained;8000 new original allocator→table/process release compositions,9178 close calls/1600 negative-last empty tables/4200 child last-owner destructions. Sixteen original parents remain intact; constructor independently compares to the checked existing allocation API before destruction. Controlled virtuals change the live last index, backing and object ops; both native cold assertion partial-write paths compare exactly. Retained kernel/object-cleanup4 PASS0.18s,64004/24014 checks0 each. Logs input-handle-table-shared-{new,retained}.log; prior6c6138171 logs kept.

API returned Ambient22:53/54 for the same actual process release. Bind31680 to destroyInputHandleTable with actual types.ops(HandleTable) and InputHandleTableLifetimeServices{objects,closeHandle}. Empty actual tables skip the virtual naturally; nonempty owner-bound entries require the exact source identity callback. Final header/SD/type/list/free stay canonical. Next reached child is pending that changed integration probe; no fullboot return/live world frame/playable claim.

## 2026-10-04 23:21 — reached server directory request/name/root parents

The same actual process/thread namespace preflight requests session1 NTdirectory access6 and the installed Sessions/1/Windows/WindowStations path. Ambient's checked ntdll requestf4 reaches the required server handler. World accepted the narrow28500→32560→3d950→3d770/getRoot27f60 transfer23:07. New input_directory APIs preserve defined request/reply fields, absolute/relative path validation, signed recursion guard/wrap, full16B name advancement/remaining copy, live thread/global errors, reference ownership, desired type checks and canonical handle allocation. InputObjectTypes appends the exact Directory opsb37e0/typeb7600; old12 definitions are unchanged. Required lookup ops70 and actual startup root remain explicit; cold storage refuses a missing root. No subtree, handle, PEB/header or captured namespace was seeded.

Queued3dd51ae51 published51221b32473a539d8b375eea5b306f100a7bf064 Linux/Windows. New native/portable2 PASS1.03s, each24000 roots/240057 whole-arena/global/type/ref/output/order/fault checks0:3041 allocated handles,7269 multi-object chains,4000 original cold stops,1342 backing growth cases. All16 original request/open/lookup/handle/ref parents remain intact; namespace/security/realloc virtuals are controlled only in this proof. Direct null-output and aliased remaining-name inputs preserve full defined bytes; request private stack padding is unspecified and never substituted for defined producer state. Retained object/Desktop4 PASS3.42s,112283/160020 checks0 each. Evidence input-directory-shared-{new,retained,watcher}.log, allrc0.

API returned Ambient23:20 for the SAME actual NTnamespace preflight. It must expose the coldroot producer27f80 before native namespace creation can be claimed. Complete init_directories27f80/create_directory27b10/create_session27b90/create_namespace3db40 sources were read; startup constructs devices/types/links/maps/atoms in order. No partial Sessions/1 replacement is authorized. Lead23:22 assigned the reached create_named_object3e210/name-record provider to the existing anim owner; World retains root/directory orchestration, Ambient client request/launch parameters and kernel bindings. Actual server lookup/root/namespace, Desktop attachment, boot return/live world frame/playable session remain open.


## 2026-10-04 23:46 — complete reached root startup and canonical type registry

Ambient's changed6cc97c15c preflight uses actual process32/thread36/current association and requestf4/name68/access6/attrs0/root0. The checked server request/open path now reaches “input directory root producer required”; the earlier process-only/current0 issue is resolved. Log input-platform-directory-root-shared.log is preserved by Ambient. The named-object parent was transferred narrowly to Anim and published with actual security-descriptor composition; its live directory lookup/link providers remain explicit. This is a startup dependency for the same firstExpose12, not a new traffic/population family.

World read the complete original init_directories27f80, create_directory27b10, create_namespace3db40, session27b90, directory lookup/link sources and actual main194b0 caller. The new input_directory_startup API preserves unnamed permanent-root creation, Driver/Device/ObjectTypes/KernelObjects/??/NLS ordering, five mandatory device identities, session0/1,22 live object types, links/events/maps/atom setters and exact release order. It requires the actual incoming NLS FD produced by7e700 BEFORE27f80. Device/session/link/map children are typed mandatory services, not successes or partialnamespace defaults. Creation/ns parents reuse canonical allocation/release, including existing-object and allocation-failure behavior.

InputObjectTypes appends actual ObjectType ops/schema and fifteen additional authored type descriptors; all prior13 ops/eight descriptors remain byte-exact. namedTypes borrows the ordered22 live descriptors and preserves aliases to prior canonical counters. Installed42 UTF16 names are immutable source policy, not captured object records. InputDirectoryStorage now owns cold root/typeDirectory/recursion; the startup API receives borrowed references and writes them only in original order. Missing named creation fails before a root or registry-link write.

Queued1bed8f04b publisheda1ccefc1cb44da7cf2ca0db3c52688625bf9caa4 Linux/Windows. New native/portable2 PASS0.47s, each3600 roots/29208 whole-arena/globals/type/order checks0,600 complete original27f80 calls,5829 namespaces/214 existing/1173 failure inputs. All six original parents remain intact. Additive CMake conflict was resolved preserving the already-published Anim named-object targets. Retained names/directory/atoms6 PASS2.76s. Final cold registry link and missing-provider guard34b8 published6e8bda3a0bb5fe8625bf91c0a128d1d487a508ad; changed2 PASS0.48s, each29211 checks0 on unchanged3600 inputs. No repeated unchanged regression or game/render capture.

API returned Ambient23:46/48: InputDirectoryStartupDefinitions(types), initializeInputDirectories(actualIntlFd,defs,{directoryState,storage.typesDirectory()},services). Canonical createInputNamedObject can bind creation.namedObject. Actual NLS file/open path remains Ambient-owned; actual directory lookup279b0/find3da30/getPath3d5e0, link27ee0/namespace_add3d490 and remaining session/device/map children remain required until the changed integrated startup names them. No root0/FD0/partial Sessions tree is a valid substitute. Same7e700→27f80 startup is the next confirming run, and fullboot/world frame/playable session remain unclaimed. Evidence input-directory-{startup,storage}-shared logs and input-directory-startup-runtime-handoff.json.


## 2026-10-05 00:04 — canonical NLS parser for the reached full file producer

Ambient's full1067B load_intl_file7e700 producer requires the parser previously private to InputCaseMap. Narrow extraction was accepted23:52; InputCaseMapReadServices/readInputCaseMap in input_atoms preserves three exact header reads, allocation size, live casemap publication BEFORE the fourth payload read, and fatal path forwarding. The existing byte constructor delegates to that one parser; a decoded-word constructor validates the actual produced table for hash consumers. Index validation stays after raw parsing, preserving the original acceptance/failure order and pointer state on read or allocation failure. Hash and atom bodies are untouched. Ambient initially read the ACK as permission to implement the extractor too; their rejected d737 parser hunks were dropped, retaining their new full file parent/test against this canonical API.

Queued874ea84c6 published77a937463cf82b70e2544b86239a596c52992bfb Linux/Windows. Changed atom native/portable2 PASS0.59s: each153576 checks0, including eleven complete original NLS parent cases and80 new read/allocation/global/fatal checks. Cases cover actual installed data, each failed read, three zero headers, null allocation, zero-size table and invalid indices; original parent/cold paths remain intact. Actual2694B table is exact. Prior600 cold/5000 retained atom inputs, RNG and65536 Unicode cases remain unchanged; created598/registered399/removed26/reused902/failure47 counts retained. Existing16 original atom/object/NLS bodies are still intact. All own watchers finishedrc0, no unchanged old suite or game/capture rerun.

API returned Ambient00:04: readInputCaseMap(fd,path,liveMap,services) returns actual tableBytes; InputCaseMap(span<const uint16_t>(liveMap,tableBytes/2)) then validates hash consumers. Full NLS opener/path/native FD policy remains Ambient-owned; their c16 full-parent test is separately published1516122cc and awaiting its own verdict. Same real7e700→27f80 startup must report the next required provider, not use a captured table/FD0/root seed. FirstExpose/fullboot/live world frame/playable session remain open. Logs input-case-map-shared-{new,watcher}.log and runtime-handoff JSON.
