# claude-jobs: MSM2's job system (claude-standalone's separable item 4)

Owner: claude-jobs (Claude), worktree data/worktrees/claude-jobs, branch claude-jobs. Reader: claude-standalone.

## 2026-10-05 — CPU topology, JobScheduler, bec7150 queue, 2c8dce0: ported, oracled, hosted

### Ported (port/include/msm2/jobs.h, port/assets/topology.cpp, port/assets/jobs.cpp; namespace msm2::jobs)

State is native-layout images: CpuInfo c1c4b60 (0x1b0), Affinity c149e10 (0x38), Scheduler bd24db0 (0xc20: globals,
two 0x5a8 queues at +40/+5e8, dependency lists +b90, gate section +bf0), JobQueue bec7150 (0x8020). Layouts are
documented at the top of jobs.h.

- 31f35e0 CPU detection (GetLogicalProcessorInformationEx group/core/cache records, cpuid vendor/brand/family/model,
  AVX/AVX2/F16C checks, failure fallback 31f3570), 2a6ded0 thread topology (modes 0..4, worker count N, the
  scheduler's masks bd24db0..bd24dd8, affinity masks c149e10..c149e44 incl. c149e20).
- Static construction 264770/2647b0/2647c0 (2a6c1e0), 2a6cef0 startup (3083be0(6), gate section, m_Waiters/
  m_Dependencies/m_Parents/m_Children, 2a6d030 per queue: jobs/ready arrays, sections/conditions, worker stacks
  incl. the ThreadScratchSafety guarded-page path 31341e0/3133f50/30f7a90, worker scratch 3132ed0, 3083530 threads
  with priority 3 (queue 0) / 5 (queue 1) and affinity c149e1c/c149e18), worker loops 2a6d3f0 and 2a6d700 (Havok's
  47d75a0 FTZ scope, chosen by Physics.PhysicsEnable).
- Jobs: descriptor 2a6c250, submit 2a6e750/2a6e740/2a6e490/2a6de80, 2a6ce30, scheduling 2a6db80 (parent queued /
  dependency complete, wake policy), completion 2a6d800 (parent chain), release 2a6d8f0 (+2a6d740/2a6d770/2a6d7a0/
  2a6d7d0/2a6db70/2a6dab0/2a6e3c0/308e350), queries 2a6c690/2a6d310/2a6d3e0/2a6d380/2a6da90/2a6c3d0/2a6c670/
  2a6e680/2a6e660.
- Waits/help: 2a6eb60, 2a6ebf0, 2a6ec40, 2a6ef20, 2a6c950, 2a6caf0, 2a6cc60, gated (render-thread) help 2a6c780/
  2a6efd0/2a6c480/2a6c450, snapshot wait 2a6e940, idle 2a6ea90, frame reset 2a6c4d0, shutdown 2a6e690.
- Worker TLS queries 2a6c730 (worker scratch), 2a6c650, 2a6c6f0, 2a6c280/2a6e590, 2a6c350/2a6e5e0, 2a6e520.
- bec7150: 2bfe080 (flush job 2bfc880 over the release list, name 5d51030), 2bfc880 (incl. its item index
  first+k, which only matters with SingleThreadedInModelPlaceLoads off), 2bfe980 (serial chain by
  SingleThreadedInZonePlaceLoads), 2bfc6d0, 2bfec70, 2bfecb0.
- 2c8dce0: render-frame wait running jobs (RunOne) / 100 ms condition sleeps / 2e26f10 pump.

### Checks

- tests/actor/jobs_oracle: every function above runs intact against the port over the same .bss memory (original
  first from a snapshot, port from the same snapshot): 20,000 31f35e0 roots over random record sets (failures
  injected per relation), then 3,000 sessions of static construction + 2a6ded0 (random modes/CPU images/overrides)
  + 2a6cef0 (random capacity, PhysicsEnable, ThreadScratchSafety) + 50..300 random operations + 2a6e690. All OS
  calls and callees outside the module are controlled and logged; compared: call logs, results, the scheduler/CPU/
  affinity images, job/ready/list arrays, bec7150, module TLS, render state, MXCSR. Single-threaded: a blocking
  call (condition sleep, event wait, spin, main-thread query) is where a scripted step stands for the other
  threads. 540,613 operations, 11,460,246 checks, 0 differences. Uninitialized native stack bytes that reach a job
  (2a6de80's and 2bfe080's descriptor data blocks) are cleared on both sides; the port writes zero.
- engine/tests/msm2_jobs_test: (1) the original 31f35e0+2a6ded0 run in-process on this machine's answers
  (msm2_host_cpu) equal the port byte for byte: 32 logical, 16 cores, 2 L3, SMT, mode 0 (installed bd24ddc), N=16
  workers per queue, default mask 0x3ffff, c149e20 = 0. (2) Msm2Jobs on real threads over the user's settings
  (Engine.JobBatchMax 512, ThreadScratchSafety 0): 32 workers start (wineserver niceness: main -4 after 3083be0(6),
  queue 0 workers 0, queue 1 workers -1), 400 jobs with 1..8 items, dependencies and parents, waited for from the
  main thread: every item ran once, no job ran before its dependency completed, parents completed, idle cursors
  caught up, worker MXCSR has FTZ|DAZ, shutdown 2a6e690 stops the workers.
- Host processor records: msm2_host_cpu's RelationAll buffer (3744 bytes) and processor count are byte-identical
  to GE-Proton 11-3's GetLogicalProcessorInformationEx/GetSystemInfo on adipc (probe
  data/scratch/claude-jobs/probe: glpi_probe.exe under the GE-Proton wine vs host_probe).

### Determinism

Deterministic as in the original: topology, startup, handles (generation<<32 | slot<<1 | queue, slots in
submission order), every single-threaded path. Not deterministic in the original either: which worker (or the
helping main thread) runs a job or claims which items, the per-worker run counts, the order of ready-list appends
by concurrent submitters, and the shutdown race below. Tests therefore compare per-job outcomes and the
scheduler's guarantees (items once, dependency before dependent, children before parent completion, idle cursors),
never timing. 2a6e690 raises the shutdown byte and wakes workers without their section: a worker between its
shutdown test and its sleep misses the wake and 3083ec0 abandons it after 1000 ms; the Game does the same and
keeps the scheduler image alive for that thread.

### Host (engine/src/game/msm2_jobs.{h,cpp}, msm2_host_cpu.{h,cpp}, msm2_thread_priority.{h,cpp})

- Processor answers: Proton ntdll's create_logical_proc_info / init_cpu_info (Linux) over sysfs; the user's launch
  (umu GAMEID umu-2651280, GE-Proton 11-3) sets no WINE_CPU_TOPOLOGY. hardware_concurrency = Proton's builtin
  msvcp140 (GetSystemInfo().dwNumberOfProcessors = sysconf(_SC_NPROCESSORS_ONLN)). cpuid runs natively, as in the
  game.
- Thread priorities: wineserver's mapping (NORMAL class base 8, first-thread boost, niceness from RLIMIT_NICE /
  CAP_SYS_NICE) applied by ApplyNativeThreadPriority; Msm2Threads::SetPriority now uses it for every thread.
- Logger c1c4938 vf9 before PreInit writes nothing (its file opens at PreInit); before 3175880 creates it (31f35e0's
  first call) a log is the native null call and throws.
- Explicit stops (each names its native): 2a3fc30(bb51c20) (2a6c4d0's tail call), 2afcc80 (2bfc880's item
  release), 2e26f10 (2c8dce0's pump, only when a render thread is late), job functions without a registered body.

### API for the critical path

```
tse::Msm2Jobs jobs(nativeSettings,*actorHeaps,*actorScratch,*threads,{physics+4,physics+5,physics+0xb8});
jobs.detectCpu();            // 31f35e0 where 3175880 calls it (optional: 2a6ded0 runs it when not done)
jobs.initializeTopology();   // 2a6ded0  } 2a6bcd0 order: after InitAllocator 2af3fa0 (heaps, scratch),
jobs.initializeScheduler();  // 2a6cef0  } before FileSystem 2a418d0
// asset frame 295ea30: 2bfe080 runs every frame (returns at count 0); jobCount = bec7150+8008 of jobs.jobQueue()
jobs.flushJobQueue();
// 295f010 deferred completion: 2c8dce0(0) then 2a6ea90, then the 29606f0 retry loop
jobs.waitForRender(false); jobs.waitIdle();
jobs.submit(descriptor) / jobs.wait(handle) / jobs.registerJob(rva, body)  // e.g. 295d420 (295ef76's 2a6e490), 2e27280
msm2::jobs::* over jobs.scheduler()/jobs.services() for anything else
```
Needed on claude-standalone's side:
1. Physics settings container c143be0 (descriptor 9fff288, type 9ffeff0, ctor 2fea4e0 = 0xbc-byte memset, Reset
   2feae10: +4/+5 = 1, +b8 PhysicsEnable = 1; the authored text sets only DebugAssetEditorPIDOverrideMaxCount).
   Msm2Jobs takes references to its +4/+5/+b8 bytes; the Game has no Physics container yet, which is the one input
   this item cannot supply.
2. Msm2FileSystem::CreateThread: c149e20 from jobs.affinity()+0x10 (0 on this machine, same as the installed value).
3. Msm2ActorScratch's SelectionServices::WorkerScratch -> jobs.workerScratch() (2a6c730).
4. Shared hunks made here: PlatformSync::tryLock (TryEnterCriticalSection for 2a6c780), Msm2SettingsHost::
   recordObjectAllocation (30f7a90, the ThreadScratchSafety path), Msm2Threads::SetPriority -> wineserver mapping,
   CMake registrations (msm2port sources, tse_msm2_jobs, jobs_oracle, msm2_jobs_test).

Not ported (not reached by the asset frame or the scheduler): 2bfea60 / 2bfc970 (Physics serial release path) and
the callers that fill bec7150+4008 (2bfc6d0's users).
