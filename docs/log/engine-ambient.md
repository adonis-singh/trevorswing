# engine-ambient log

PENDING Phase 2 row 6: police/wanted, weather cycle, day-night, ambient audio.

## 2026-10-01

- Split with engine-render: this agent ports CClock/CWeather and fills `tse::Conditions`; engine-render keeps the
  timecycle and the renderer.
- CClock decoded and ported (`engine/src/ambient/clock.cpp`, notes in `docs/re-gta/clock-weather.md`).
  `tse_clock_oracle` runs the exe's update, SET_CLOCK_TIME, ADD_TO_CLOCK_TIME, ADVANCE_CLOCK_TIME_TO and the
  hms/minute/day helpers in-process on random clocks (edge years, out-of-range fields, paused/held states,
  timer behind the minute start, elapsed past 2^31). 300000 cases, 0 mismatches; coverage 10.2M game minutes,
  10372 day changes, 456 year changes. Nine planted mutations (leap rule, float order, clamp, December
  wrap, weekday offset, minute wrap, flag clear, hold mode, msAdvanced order) were all caught.
- CWeather ported (fbea548): update 0x12cff80 with its subfunctions, SET_WEATHER_TYPE_NOW 0x12d2350,
  SET_RANDOM_WEATHER_TYPE 0x12d24c0, on the exact 0x1cb0-byte object (`tse/weather.h`). `tse_weather_oracle`:
  25000 single updates, 1129100 frames in 50-400 frame sequences, 5000 set-now, 5000 random; 0 mismatches over
  the object, the globals written (lightning 0x41a6d58, cloud request 0xb281d0's bytes, water block 0x2fa6a74)
  and both RNGs. The imports rand/cosf/timeGetTime are bound to the same generators as the port; the tail call
  0x12d1690 (wind field) is stubbed and its arguments checked. 10/10 non-equivalent mutations caught (4 more were
  equivalent: exact x0.5 regrouping, +0*v, the h == 50 and r == 0 boundaries where both branches agree).
- weather.xml loader written (weather_load.cpp; CycleDuration and the cloud chances from visualsettings.dat).
  The water block has 19 floats and weather.xml lists 21 water fields per type, so the order is checked against a
  live peek (`engine/tools/weather_peek.py`, `engine/tools/weather_layout.py`), requested on the board.
- CWanted located (docs/re-gta/wanted.md); tunables are dispatch.meta's CDispatchData.
- 08:20 CWanted difficulty 0x12cdd30 ported (4d169ed), tse_wanted_oracle 500,000 cases 0 mismatches, 10/10 mutations.
- 08:24 engine-vehicle's session ran weather_peek (13 samples, clock held at 12:00, EXTRASUNNY override). Loader
  fixed (RippleDisturb before RippleVelocityTransfer, TimeCycleFilename, overrides -0.01): tse_ambient_live 900 load
  checks + 167 step checks, 0 mismatches. SET_WEATHER_TYPE_NOW_PERSIST / SET_OVERRIDE_WEATHER / apply-type ported
  (33c3276). tse_game runs Ambient from --cond (2311ac6, 1268a01).
- Next, CWanted::Update 0x12c8eb0. Plan: port the state machine; every callee that is perception, blips, scanner
  audio or stats (0x163d700, 0xd3ff30, 0x12ec670 block, 0x12c9c50, 0x12c9d40, 0x12ca870, 0x12ca8e0, 0x12cab80,
  0x12caed0, 0x1a16cd0/0x1a16da0, 0x1a0fac0, 0x12cb100, 0x20e9610) becomes a host hook; the oracle patchJumps the
  same callees to stubs that log their arguments and return scripted values, and compares the whole CWanted object
  and the call log. The 400.0 static at 0x4716688 is behind a TLS guard (gs:[0x58] -> [tls_index] + 0x634 vs
  0x471668c): the oracle needs a fake TEB via arch_prctl(ARCH_SET_GS). Then 0x12c89f0 (level from points).
- 08:46 CWanted::Update 0x12c8eb0 ported (wantedUpdate, WantedHost for every callee but 0x12cdd30). tse_wanted_oracle
  patches the callees to logging stubs with seeded results, sets a fake TEB (arch_prctl ARCH_SET_GS) for the 0x4716688
  static guard, and compares the object, the call log and rand(): 993,817 frames, 0 mismatches; 26/26 mutations caught
  after adding exact boundaries (escape time, cooldown expiry, NaN +0x4cc, difficulty period). Next 0x12c89f0.
- 09:05 0x12c89f0 (level from points) and 0x12cb8e0 (spotted report, cop optional) ported; Update now calls the
  port. Oracle: the originals run with their callees stubbed (audio, speech, ped resets, network, 0x12cb770,
  0x12be1b0, the vehicle velocity virtual, REQUEST_NOOSE over fake nearby peds): 993,925 calls (595,845 updates,
  199,480 level-from-points, 198,600 reports), 0 mismatches; 60/60 mutations caught.
- 09:45 Crime pipeline ported, story mode only (the network flag 0x29cb211, crime mode 0x4713334 and the ped's
  network object must be 0): raise 0x12be1b0, set 0x12cca70, report 0x12cc6b0 (crime points from the crime info
  table or the factor table of 0x12cbd40, the 32-entry crime ring, the grace time), witnesses 0x12ca8e0 with
  0x12cd760. Oracle: 998,074 calls over the seven entries, 0 mismatches (133,088 crimes, 377 witness dispatches);
  mutate_crime.py 49/51 caught, the 2 others equivalent. wanted.spec: the entries record their own inputs and
  0x12ca870 the witness records; tse_wanted_replay replays all six entries (f501fdb).
- 10:00 0x12c9c50 ported (wantedRelations, tse/relationship.h for 0x10ae470/0x10ae4b0): oracle runs the original
  with fake groups per side, 995,532 calls, 0 mismatches, 82,134 relation changes; mutate_relations.py 9/9.
  wanted.spec dumps the four groups and 0x4716038 around Update for the replay.
- 10:10 0x12caed0 ported (wantedEvasion): oracle 1,003,174 calls, 0 mismatches, 1,303 hidden evasions, 6,991
  decay resets; mutate_evasion.py 20/20 after a seenMs + 5000 boundary case. The replay now takes the vehicle
  velocity from a hook on 0xeb6ea0 (callers 0x12caed0, 0x12cb8e0) and the search area from 0x12caed0's record
  (5e683f3). A command ran twice at once and two mutation runs mixed mutants into wanted.cpp; the oracle caught
  both (1,364 and 118 mismatches) and the file was restored and re-verified.
- 22:10 Simulator step 0x1080ae0 translated whole (5621c2ef, engine/src/physics/simulator, 409 functions,
  165k lines), replacing the standalone solver 0x1f164c0 (deleted). lift.py: double-precision SSE, pmaddwd, bsr,
  bswap, movzx in jump tables, open indirect tail jumps (01bcab24; simd_test 2341 ops, 0 mismatches), and
  `--qsort CMP`: the qsort import becomes liftQsort (Wine msvcrt quick_sort/small_sort in runtime.h) comparing
  with the translated comparator (0x10a7db0 for 0x10714e0; it never returns 0, so the algorithm decides the
  order). Cuts: locks 0x1388f0/0x138920/0x138150/0x1381b0 as no-ops (paired, one thread), the enqueue and
  thread-static paths as traps, the QueryPerformanceCounter import reads 0 (the replay binds the original's slot
  the same). Serial path: six job count/inline flag pairs at 0x4ef09b8..0x4ef09f4. tse_simulator_replay
  (renamed from tse_solver_replay) holds the step at entry (ragdoll.spec sim_step) and Update's next call
  0x1ec8f30 from 0x1080ea7 (sim_after_step, `callers 1080eac-1080ead`); smoke-tested on a fake recording. The
  ragdoll session (engine/tools/gta_ragdoll_session.py) captures data/recordings/gta/rag_step when the gta5 lock
  is free. Open: the vtable sites (inst vf +0xf8, broadphase [[level]+0x180] vf +0xb0, bound vfs) from --trace.
- 22:58 tse::Heightmap (b1fcc9e4): GTA's 0xc86240 on heightmap.tsc, bit-exact on audio_walk's 2766 recorded calls
  (tse_ambient_replay, which now takes <heightmap.tsc> and answers the call with it). tse_game's ambient audio uses
  it in place of a collision ray. The live peek of the two map objects (ragdoll session, gta5b) showed the island
  map 0x42ebe80 disabled (+0x98 = 0), so 0xc85fa0 always returns the main map; layout in docs/re-gta/audio.md.
- 22:50 gta-re hook `hold_return` (b6c5c3ec): moves the hold of a call held at its entry to its return, for held
  captures without an after-hook. Untried in GTA. The first rag_step capture died after 20 page rounds when
  gamescope-wl segfaulted (three gamescopes within 41 s, kernel log 22:45:59); the rag_probe recording and the
  heightmap peek finished before that.
- 23:15 Second ragdoll session (gta5b, 23:04): hold_return works in GTA. rag_switch was held inside
  SET_PED_TO_RAGDOLL (trigger thread, the plugin replied after the release), 9 rounds, 1024 pages, but the original
  stops at 0x1878 (the allocator: TLS +0x5c0, vf +0x40) because the replay's TLS block is the dump harness's. The
  rag_step hold died after 26 rounds (about 2,000 pages, about 2 min held) when gamescope-wl segfaulted again
  (kernel log 23:08:38). Fixes (115492fb): held_step.h points the TLS slots at the held thread's live TLS block
  (hook dump tls_block), and its pages are fetched like the heap's; the DLL's peek_pages reads a round's pages plus
  two pointer levels in one command (12 ms per page per command before). The wanted session at 23:12 failed at boot:
  the worktree's plugin, from before 0f6ea8ee, rejects the TSAIR010 tuning; rebased.
- 00:20 Third ragdoll session (gta5b, 23:37): both held captures completed. rag_switch: 14,736 pages, held 34.8 s;
  rag_step: 17,242 pages, held 54.4 s, the original returned with 0 missing pages. GTA kept running past 54 s
  held. Offline, rag_switch stops in the CRT's thread-safe static init: _Init_thread_footer tail-calls
  WakeAllConditionVariable through the .data pointer 0x2e97510, now bound after each page placement (Call
  placed); 10 pages missing after that, for the next live round.
  Simulator step: the translation traps at the TLS bump allocator 0x16b0 (vf +0x40 0x138dc0: TLS +0x600 aligned,
  advanced, checked against +0x608), followed now (--site 188f=@138dc0). Following every traced site pulls in
  3,438 functions (vehicle code from 0x1f1b649 into BCrypt and aesenc), so the step is lifted along its trace
  (--executed, data/scratch/engine-ambient/exec_1080ae0.txt, 38,580 instructions, 47 sites from
  icall_sites.py minus the obfuscated `jmp [rsp-8]` returns lift.py resolves itself).
  held_step.h now runs both on the game's stack: the original through heldEnter with every recorded register and
  rsp = the game's entry rsp, the translation with lift.py --rsp-arg on the same rsp; the stack below is filled
  from a seed, and a second original run on another fill marks the words that came from stack memory the call
  read before writing (the step copies 0xb0 bytes from a 0xa0-byte local, and the w lanes of local matrices).
  rag_step: the original wrote 6,350 words, 81 from unwritten stack; the translation differs in 0. The original
  differs from the game in 32 more (NaN w lanes, 0xffffffff here, 0xffc00000 in the game), and the game changed
  7,066 words the original did not write: other threads wrote during the 54 s hold, so pages read in early
  rounds were stale. gta_held_step.capture now re-reads every page into pre.bin right before hold_return, and
  reads all post pages (post.bin had been cut at peek_pages' 10,000-page cap). Needs a recapture.
  Fresh wanted session (23:50, gta5b): tse_wanted_replay 0 mismatches on wanted_run1/run3/still/crime/shoot (all
  seven entries recorded there), tse_timer_replay 11,452 updates 0 mismatches. tse_wind_replay on wind_walk had
  304 mismatches, all the player record's velocity w lane (a denormal 0x00000b33, the game 0): the replay did not
  run under GTA's MXCSR 0x9f80 (flush-to-zero). Now it does, and so does tse_game: 653 updates, 7,836 checks, 0
  mismatches (ad02cdf5).

## 10-02 00:50

- Audio RNG seeding located: the audio engine init 0xa87c40 (tail-called from 0xa87810) sets 0x3fa337c to
  timeGetTime() (1 if 0), 0x3fa3380 to rol(t,16)^t and clears 0x3fa3384. Found by filtering all 706 writes to the
  state and carry words for those without the 0x5cdcfaa7 multiply. entityStartState now does the same with the game
  timer; tse_ambient_entity_oracle 200 cases, 3,053 updates, 0 mismatches; tse_game swing_street ambient.csv equal
  over two runs (03311735).
- Weather audio entity order located: 0x9611b0 calls the entity controller update 0xa839b0 at 0x961c03 (vf 0x50 on
  every entity in its list, time [0x3f58538] = game timer stored at 0x961224) before the ambient entity update at
  0x962163. The ambient entity's vf 0x50 is the base request pass 0x1da3170. Its fields stayed zero in all oracle
  frames (3046cceb).
- Audio clock 0x3fa02a0: timer 0 of six 12-byte {ms, rate 1.0, 0} timers, no rip-relative, displacement or nearby
  references; gta_wanted_session.py audio_clock puts a write watchpoint on it (queued after the ragdoll session).
- The unset variables: 0xd38cc888 is 0x2e4210()'s result and 0x8be286cd the +0x58f8 float of 0x3f4afe0
  (0x1db6430), both set in 0x9611b0; 0x34596512 is only compared (0xa88090).
- lift.py --export/--extern (252cd114): LiftCpu in runtime.h; exports are extern "C" lift_<rva>(LiftCpu&) wrappers,
  externs are called with the usual return-address push and not followed; --executed repeats as a union. The
  simulator tree exports 0x1077ec0/0x10768f0/0x10767e0 with engine-vehicle's exec files (271 functions);
  rag_step translation 0 of 6,350 words. A scratch importer (0x1080800 with --extern 1077ec0) compiles to an
  undefined lift_1077ec0, which simulator.cpp.o defines.

## 10-02 02:10

- simd.h: the native add/sub/mul/div/hadd (packed and scalar, float and double) are strict inline asm with
  `{vex3}`. Strict asm alone still lost the NaN order: LLVM's assembler re-encodes inline asm and swaps the
  operands of commutative VEX instructions when src2 is xmm8-15, to reach the 2-byte VEX prefix (seen at
  1cb491d `addps xmm12, xmm2` compiled to `vaddps %xmm5, %xmm13, %xmm9`; MIR after every pass had the right order,
  the swap is in the MC layer; reproduced on 15 lines of IR). held_step.h targets link with -z now: the lazy PLT
  resolver wrote on the game stack below the call. rag_step: translation vs original 98 -> 35 -> 1 -> 0 diffs.
- The simulator tree has the switch 0x1b44430 as a second --entry (611 functions; 34 --export: engine-vehicle's
  3 and euphoria's 31). Traces moved next to their captures: data/recordings/gta/rag_step/trace.txt (merged with
  the earlier one), rag_switch/trace.txt (29,683 instructions, 174 sites after the 8 `jmp [rsp-8]`). The switch
  path needs crtRand (rand), timeGetTime 0, WakeAllConditionVariable and the critical sections as no-ops, and
  `bsf` (lift.py). tse_simulator / tse_ragswitch_replay link one library.
- rag_switch: the original now writes a heap page outside pre.bin (allocator split at 0x13ab7d writing the
  remainder header at 0x13ea21a0); the capture ran with the lazily bound binary. Recapture.
- rag_step original vs game 148: words the original clears that the game keeps (0x78d6318), counters reset by the
  original and counted on in the game (0x7d04fe4 0x54 -> 0x69a), pointers. The game ran the step's jobs on its
  workers; the replay runs them serially. The hook gains `poke <expr> <hex>`; gta_held_step.capture sets the
  replay's serial flags (`<replay> --serial`, held_step.h) in the game before the last page read and restores
  them after the post read.
- Euphoria and this tree share 171 functions: their 31 RAGE entry points are exported; the 11 NM functions this
  tree calls (0x2112cc0 .. 0x211b390, the activation 0x2114060) proposed as their exports.

## 10-02 03:20

- Recapture (gta5, 02:37-02:44) with the serial flags poked in the game (old values: counts 0x20, flags 01).
  rag_step: 15,033 pages, 38 rounds; translation vs original 0 of 11,582 words; original vs game 148 -> 10.
  The game stopped answering the poke that restored the flags after the step returned; the capture no longer
  restores them (the session stops the game after the step).
- The 10: nine words at 0xb0f8fe4 + 0x100 k are elapsed ticks of the step's profile timers (0x10789f2
  `mov [rsi+0xe4], eax` after `call 0x12c8a0`, QueryPerformanceCounter): the replay's counter read 0. The tenth,
  0x13e3edfc, is lane w of a matrix row the articulated body copies from the stack (0x1ca5fa3); its low 16 bits
  are bits 32-47 of a return address pushed there earlier in the step (0x1ca3710), so 0x0001 with the image at
  0x140000000 and 0x6fff in the game at 0x6ffff7470000.
- The counter: ragdoll.spec hooks 0x12c8a0 on the step's thread (`keep step_thread [teb+0x48]` on sim_step,
  `when [teb+0x48] in step_thread`), gta_held_step records <rec>/run from the release at the entry to the hold at
  the return, and held_step.h gives the recorded values to both runs in order (Call.counter; --missing reads 0,
  as the game has not run the call yet). simulatorStep takes a tse::timer::TimerHost.
- rag_switch: the capture stopped at round 4 on "fault at rva 0x1cbe460, 0 missing pages": pre.bin had two
  .text pages (0x1cbe000, 0x21e1000), placed read-write without exec. A run continues on the dump's .data for a
  page it faults in, and the dump's pointers are live; reads through them mapped live .text addresses as heap
  pages and asked the game for them. The run now stops on a live image address, and the capture raises when the
  original stops with nothing missing. Recapture queued.
- Audio clock watch (gta5, 03:09): 0x3fa02a0 is written by 0xa88e00 on the audio thread (< 0xa8895c < 0xa887f0 <
  0x13871e), u32 ms then float 1.0; variable 0x8be286cd (0x3f508d8) by 0x1e203e3 (< 0x1e17db3 < 0x1e169ce <
  0x9621ae < 0x957f03), float 0.001 in the high half.
- held_step.h maps the dump at the recording's image base (gta_dump.h load_images(exe, base); rebase() to the
  mapped image, unchanged for the replays at 0x140000000): the dump's .data keeps the live pointers the game wrote
  at run time, and the stack's return addresses match the game's (the 0x13e3edfc word). The live-address stop
  above is gone with it (a live address is a mapped one now).

## 10-02 04:10

- Captures: gta_held_step.capture re-reads every page once a round misses none and goes on until a round on the
  re-read pages misses none and the original returns (euphoria's 03:29 handoff; rag_switch 03:57 stopped on a null
  part pointer at 0x1ca0bcc with no page missing: pages read in different rounds disagreed). The serial pokes come
  before the rounds. held_step.h takes the hook's last entry record as the held call (Recording::calls drops calls
  without a post record, and a held call has none when the hook has post dumps).
- CWanted::Update 0x12c8eb0 lifted whole (engine/tools/ambient/lift_wanted.sh -> src/ambient/lifted/12c8eb0.inc,
  25 functions, tse_cwanted). wanted_step (gta5 04:00, 2 stars standing, 6,962 pages, 12 rounds): translation vs
  original 0, original vs game 0 of its 5 words. More held frames queued: wanted_step_chase (3 stars, run pad),
  wanted_step_hidden (1 star, teleported away), wanted_step_crime (REPORT_CRIME, no stars). When those pass, the
  hand port wanted.cpp, WantedHost, tse_wanted_oracle and tse_wanted_replay go.
- Euphoria split stage 2: engine/tools/ambient/lift_simulator.sh replaces the command kept only on 1080ae0.inc's
  line 2. --extern the 11 NM exports; --export the vehicle list and engine/tools/euphoria/rage_externs.txt, now the
  88 functions both trees had (euphoria's 56 + 32 RAGE helpers both reach); --executed adds nm_*/trace.txt. Sites
  come from icall_sites.py over the current traces only (the old list kept targets of earlier captures whose code
  is no longer executed). 1080ae0.inc: 371 functions, 150,950 lines (210,564 with the NM copies). tse_simulator
  builds src/euphoria/nm.cpp; timeGetTime is liftTimeGetTime (0 in the replays) on both sides.

## 10-02 06:05

- rag_step 05:52 (step only, gta5) died like the 05:28 one: broadphase 0x10854d0 found 1-7 pages per round, round 14
  at 66 s faulted at 0x1085512 address 0x20, then the game stopped answering. Each round cost a full replay plus a
  peek. held_step.h --fetch <ctl>: the run's fault handler writes "w <page>" to <ctl>/fetch.in, sends
  `peek_pages fetch.in fetch.out 0 1` on the ctl channel, polls out.txt (1 ms, 10 s cap, exit 2), appends the record
  to pre.bin and maps it. A page the game cannot read is listed in --missing as before. gta_held_step passes
  --fetch every round and counts pre.bin's pages as read. Offline test: wanted_step_chase with every other page of
  pre.bin dropped and a Python stand-in for the DLL serving the full pre.bin: 42 fetches, 2.1 s, original returned,
  next run 0 diffs; without --fetch the same run lists 13 missing pages.

## 10-02 07:30

- With --fetch, held captures converge in one or two rounds: rag_switch 424 pages in 4.9 s, sim_step 565 pages in
  5.0 s, the five new CWanted calls 3-7 s each (gta5b 06:26-06:34).
- CWanted: wanted_step_set (0x12cca70 inside `wanted 3`), wanted_step_level / wanted_step_drop (0x12c89f0 inside
  `wanted 3` from 0 and `wanted 0` from 3), wanted_step_spotted (0x12cb8e0 at 3 stars on the run pad),
  wanted_step_raise (the next 0x12be1b0 after `wanted 3`: SET_PLAYER_WANTED_LEVEL does not call it, and its caller
  finds the level reached, 0x12be1de). Re-lift fixes: --vtables-global (a vtable stored into an object was the host's
  copy, the drop's one word), Enter/LeaveCriticalSection no-ops (0x33e90), the scanner's
  POLICE_SCANNER_IN_DIRECTION_%s vsprintf (0x9983b2), lift.py jump tables with `add rsi, 0x140` between ja and the
  table lea (0x1054464). 12c8eb0.inc 119 functions, 40,976 lines. All 11 held calls: translation vs original 0;
  original vs game 0 except wanted_step_spotted's audio words (police scanner lines 0x3f5989c..0x3f59c28, time stamps
  0x3f5fb88 / 0x3f79bf0, audio RNG 0x3fa337c), which the audio thread writes during the call (Call.handedOff).
- sim_step: the original reads QueryPerformanceCounter 9 times, the game's recorded 8: the timer start 0x12d3c0
  reads it without the wrapper 0x12c8a0. ragdoll.spec step_timer (post timer [rax] 8), held::Call.timer.
- rag_switch: the first switch after boot initialises a thread-safe static (guard 0x47d4524): the CRT's
  _Init_thread_header 0x241a5bc / _footer 0x241a624 are translated now instead of trapping. Translation vs original
  13 words: w lanes of a stack vector at 0x1ca5d0f ([rdx+0x4c]) that Wine ucrtbase's float math left on the game's
  stack in the original (high dword of a ucrtbase address); the translation's crt* math runs on the host stack.
  They become Call.residue on the next capture. Original vs game 15,995 words (9,252 in the body at 0x13d3xxxx, whole
  matrices different) and the game wrote 2,936 words the original did not: different paths. Two inputs the replay
  did not have: rand at 0x116dcd8 (now Call.crt, ragdoll.spec crt) and other threads writing while the call runs
  (the freeze, 1895bcb1, covers the last pre.bin read). Recapture queued.

## 10-02 08:10 ragdoll held calls on the 07:15 capture (freeze, crt, step_timer)
- Both translations reached code no earlier trace had; retraced (rag_switch 30,076 instructions, rag_step 35,091),
  re-lifted. rag_step then stopped at `call [qsort]` 0x105a67c with comparator 0x1059e20 (lift_simulator.sh --qsort).
- rag_step: translation = original = game in all 16,425 written words; the counter reads match the game's count.
- rag_switch: the return record of the held call is the only rag_switch record in <dir>/run (recording starts at the
  hold), so the game's crt dump is read from that phase-1 record. rand seed 0fd26ff8 -> 06552edb in original,
  translation and game. Original vs game 15,995 -> 53 words, all w lanes 0xffc00000 (original) vs 0xffffffff
  (game) written by 0x1ca5fa3 from 0x1ca5850's stack array: garbage w lanes multiplied by 0 give 0 for any random
  fill, then 0 * inf is the default NaN; the game's stack has NaNs (0xffffffff) there and propagates them. The second
  original run (otherStack) now fills with quiet NaNs with random payloads (held_step fillStack): 50 of the 53 become
  from-stack words. Translation vs original 12 words: joint 18 (rbx 0x13df03e0, r13 = 18) +0x11c/+0x15c/+0x16c
  (0x1ca5850) and +0x1fc..+0x27c, +0x3bc..+0x40c (0x1cb46f0), the same joint and functions as euphoria's activation
  residue; path [[[[ped+0x30]+0x68]+0x190]+0xc8+8*18] read after the run (the body is built by the switch).
  --poison 7: 16 writes replaced, 0 other words differ.
- The last 3 original-vs-game words are the NM agent's random generator (multiply-with-carry at +0x261c/+0x2620,
  0x219ff3f), seeded at 0x2120eeb from timeGetTime (thunk 0x12c880), which the replay returned as 0. ragdoll.spec
  switch_time (0x12c880 on the switch's thread) and held::Call.time serve the game's values to both runs; recapture.
- 07:56 recapture (gta5, new image base, so no seeded pages: 424 pages fetched on demand; the earlier 10,698 were
  mostly seeds of older captures). Path 29,645 instructions; the 07:15 trace is kept as rag_switch/trace_build.txt
  in the lift. rag_switch: translation = original = game in all 30,875 written words, 12 residue words (--poison 3:
  0 other words); the game changed img+0x2e974d0 (another thread's static init epoch) and the placed WakeAll slot.
  rag_step unchanged (16,425 words, 0/0). nm_activate under the NaN fill: original vs game 424 -> 3, the same NM
  random generator words (timeGetTime read 0).

## 10-02 08:30 five consecutive simulator steps
- gta_ragdoll_session.py chain: rag_step and rag_step_1..4 are held calls 383-387 of sim_step, back to back
  (capture keep=True, euphoria's d25d9b96), 521-691 pages each on demand. A new path at 0x1078329: traced all five
  (40,481-43,730 instructions), lift_simulator.sh lifts along them plus the 07:15 step (trace_0715.txt);
  1080ae0.inc 215,606 lines.
- Each step: translation = original = game, 0 other words changed by the game (written 12,373 / 10,890 / 6,724 /
  13,338 / 8,976). --chain over steps 1..4 from the translation's --chain-out of the step before: 0 diffs, 0 words
  carried. rag_switch (30,875 words) and nm_activate/prestep/step/post still 0 diffs on the re-lift.
- gta5 08:07 attempt lost its lock right after boot (gtalock 'not held'), game gone; retried 08:15 fine.

## 10-02 08:55 drop landing steps, body residue
- gta_ragdoll_session.py drop: Trevor dropped 25.5 m at Legion, the 8 sim_step calls from origin < ground + 1.5 m
  held back to back (rag_drop_0..7, calls 518-525). New paths (0x1ca541d, 0x1caf8d5, call 0x1f1c870 from 0x10721f5);
  traced, lifted (1080ae0.inc 219,110 lines). All 8 then translation = original = game; chained 0 diffs (step 3
  carried 5 w lanes from step 2).
- rag_drop_2: 31 translation-vs-original words, all w lanes of joints 14/15 (0x1ca5850's inertia blocks
  +0xe0..+0x130 and rows computed from them) and links (+0xcc). Poisoning the inertia lanes of every joint shows the
  closure: every changed word is a w lane of a link row (+0xac..+0xcc) or joint row (both kinds +0x5c..+0x16c; one
  axis +0x1ac, +0x1cc; three axes +0x1cc..+0x27c, +0x2fc..+0x40c), never a four-lane row (axes +0x180..+0x1bc,
  frames +0x290..+0x2e4, muscles +0x410.., one-axis muscle +0x1fc). With a NaN poison value the NaN reaches more of
  these lanes than a number does (lanes the original already has as 0xffffffff), so the residue is all of them:
  engine/tests/body_residue.h, 911 words for the player's 21-link body, shared by tse_ragswitch_replay and
  tse_simulator_replay. --poison seeds 11/21/31 on all 14 captures: 0 other words.
- held_step 'game changed N words the original did not write' now requires both original runs to leave the word
  (rag_drop_0's 426 were w lanes the NaN-fill run writes).

## 10-02 11:10 GTA boot in tse_game (engine/src/boot, docs/re-gta/boot.md)
- Crash cause of CPhysics init in tse_game: it reads the ped pool +0x18 (pool 0x434a928, null). Plan: run GTA's
  boot order: static initializers, common:/ files, game config, pools, CPhysics init.
- Game config: 0x1554d0 parses common:/data/gameconfig.xml (importer exports it to cache/files). The pool size
  lookup 0x149060 lost its first 28 bytes to the dump's jump stubs; rebuilt as hostPoolSize from its tail and
  0x155390. Live map (08:52 dump) 146 entries: 145 from the xml in file order, 1 (0x9f0123e3 = -1) from 0x93f980.
- Static initializers: 0x118340 / 0x5198f0 alone fail (the allocator table 0x41518b0 is filled by 0x12be8a0), so
  boot runs GTA's table from slot 3 through 0x5198f0 (1022 functions) in order. 2043-function tree; needed
  aesenc/aesenclast/pclmulqdq/pmovzxbq/byte shifts in simd.h (simd_test 2406 ops, 0 mismatches) and host statements
  for registry, files, VirtualAlloc, crypto random, gethostname, getaddrinfo (fails, offline).
- lift.py: --open-sites dispatches to any tree function (liftDispatch, --call statements included); --root,
  --call-entry, --rdata-global (.rdata read in place, refuses the 9 ranges the player's exe differs from the dump:
  protection-decrypted strings, IAT), --taken RVA (functions RVA takes the address of). --rdata-global took
  boot.inc from 52 MB to 16 MB (1906 copied constants gone) and keeps .rdata pointers equal to the exe's own.
- Lifting every vtable the tree stores reaches 15,425 functions (WinMain); every taken address 10,956. So the
  boot adds vtables (lift_boot.sh vtables=) and --taken functions as runs reach them.
- Run fixes so far: header page mapped (0x1020 reads GetModuleHandleA(NULL)'s section table); TLS block = copy of
  .tls (0x15ce8 bytes, gTlsBlock was 0x1000), +0x638 = 1 as the TLS callback 0x241a759 (empty list 0x283abb0);
  timeGetTime has an uptime base (0x145ad0 waits for nonzero).
- 0x509bf0 lifted with --stop 0x509ecd (after the config load; lifting it whole pulled in all of GTA's init).
  Its parser init segfaulted on the unregistered structure 0x4ef0388: registered by initializer 0x1ec3490 (slot
  1136), so boot runs all 1171 initializers (slots 3..1173). Bink's 0xbd80e0 starts BinkStartAsyncThread (result
  unused): host returns 1, no thread.
- 0xac1fb0 calls a list [0x4152180] of {fn, next} .data nodes that 398 initializers push (lea fn is sometimes
  stored after the push). engine/tools/boot/init_list.py finds them by following lea constants through registers
  and rip-relative stores; they are roots. Tree 4864 functions, boot.inc 54 MB.
- zsh does not split unquoted variables: loops over "$slots" in zsh produced one merged --icall; scripts run in bash.
- 10-02 afternoon: init list has 2315 functions (next chains), all run. 0x4f8660 needed vswprintf, the BitLocker
  query (fails under Wine, so SHCreateItemFromParsingName fails) and Documents. The mount 0x4f72f0 is obfuscated:
  both .text sections are encrypted on disk (gta_code.bin from the dump, mapped RW); guards rewrite return
  addresses (lift.py --return-rewrites), read .text constant pools (--text-pool), rdtsc, cpuid (AMD values, so
  GTA's software AES); aesdec/aesdeclast/aesimc/aeskeygenassist added to simd.h (simd_test 2434 ops 0 mism).
- One unlifted guard target per 12-min rebuild was too slow: engine/tools/boot/guards.py emulates each of the 946
  tree calls into the protection .text on the dump (python-unicorn, 30 s); 25 targets, fixpoint after one pass.
  The guard 0x53f3486 writes 9406 .text values, all equal to the dump.
- The mount always sets the packfile name (common.rpf, x64.rpf, x64/audio/audio_rel.rpf at 0x4f7382..): GTA's
  working directory is now --gta; the importer's loose common/ export goes once the packfile reads work.
  MessageBoxW (GTA's error report 0x100480) is a fatal with its text.
- rpf.cache failed the version check (0x3adbdbf3): the versions at 0x286b720 / 0x286b724 come from the exe's version
  resource in GTA's startup 0xff7c0, which runs on the main thread WinMain creates. boot now runs WinMain 0x1970
  (to the thread's creation), the thread wrapper 0x138660 (TLS, FTZ via 0x1c47840, routine 0x1940 to 0x1003f0, stop
  at the routine's return 0x13871e) on its own TLS block and 4 MB stack, then 0x509bf0. MXCSR 0x1f80 at each thread
  start; main.cpp no longer sets kGtaMxcsr itself (boot checks GTA leaves it).
- 0xff7c0's Win32 answers measured, not guessed: engine/tools/boot/wine_probe.c (mingw, run under GE-Proton 11-3 in a
  prefix with the reference's x: -> home): HARDWARE registry keys (volatile, from wineboot), GetFinalPathNameByHandleW,
  GetVolumeNameForVolumeMountPointW 123, \\.\X: storage query 50, GetProcessGroupAffinity 120 (so 0x141990 with
  GetLogicalProcessorInformation: 68 entries, generated in boot.cpp, byte-equal), DLL and export addresses, admin
  membership 1. Fixed: RegOpenKeyExA was "not found" for keys that exist under Wine; OpenProcessToken failed.
- Not taken under the reference (traps): DirectStorage 0x107700 (-forceds, or build >= 22000), Breakpad's crash server
  client (no pipe), GetLogicalProcessorInformationEx / CallNtPowerInformation (after a group affinity success).
- Agent processes run in swarm.slice on CPUs 8-15,24-31 (probe: process mask 0xff00ff00); gamescope and the games
  get 0-31, so the host's process mask is 0xffffffff, to confirm with the watcher on the next GTA launch
  (data/scratch/engine-ambient/cmdline: argv, environ, affinity).
- 10-02 evening, boot to game init: the watcher could not work (Wine rewrites /proc cmdline; the game process is
  named -nobattleye). Read instead from the hook's dump_memory files (ew_memory.bin, veh-drive-19/memory.bin) with
  gta_memory.py: argc 5, argv `-nobattleye -noBE -nobattleye -scOfflineOnly -rglLanguage=en-US`, affinity
  [0x286b7c0] 0xffffffff, version 0x486000d/0x10000, [0x2e1dc38] -> "en-US" (so 0x12f440 never asks the locale).
- `--taken RVA` lifts what the function at RVA takes with lea, not RVA: the wrapper 0x138660 needed --taken 138370.
- A --stop deep in a callee breaks the caller's return check (rsp not restored): the main thread now ends with
  `--site '1003f3=hostGameLoop(g[4])'` (throws to boot(), which runs game init on that rsp).
- cpuid: 0x119d00 walks every extended leaf up to 0x80000028 with ECX = "cAMD"; table captured on CPU 8 (APIC 0x10),
  subleaf-specific for 0x8000001d/20/26. GetConsoleWindow 0 for a GUI exe (mingw -mwindows probe).
- Error code files: no BOM, CRLF, BMP only; hosted as whole-file UTF-8 streams (fgetws, wcstok_s, wcstombs ASCII).
- Game init creates C:\users\steamuser\Documents\Rockstar Games\GTAV Enhanced\ prefix by prefix: hostPath now maps
  C:\users to cache/files/users (steamuser/AppData/Local, steamuser/Documents).
- Indirect targets added: exit file slot 0 0x1ff0, startup hook 0x1f00, packfile vtable 0x2488e90, zlib zcalloc/zcfree.
- sscanf hosted (%d, %s only): version.txt and "1158.13" parsing.
- With the startup run, 0x1dd0's GPU check failed (ERR_SYS_SYSREQ_GPU): the boot had failed LoadLibraryA D3D12.DLL.
  Now the adapter query 0x1ecd390 is hosted call site by call site (CreateDXGIFactory2, EnumAdapterByGpuPreference,
  GetDesc3, D3D12CreateDevice, GetNodeCount, 12 CheckFeatureSupport sites, 4 Release). Answers from
  engine/tools/boot/d3d_probe.c run under umu-run + headless gamescope with run-gta5.sh's env (GAMEID umu-3240220,
  RTX 5090 filters): desc3, LUID 0x3f3, every feature and all 119 format rows equal the reference's adapter table
  0x2e89660 in ew_memory.bin (0 mismatches). Next run passed 0x1dd0 and reached gameconfig.xml's parser, which
  needed the memory: device vtable 0x2489660.
- Game config load (0x1554d0, rage's parser 0xac6ff0): GTA's own operator new/delete now run on GTA's heap (the
  parser frees blocks it allocated through them). Lifted: the parser's xml/rbf streams, visitors and format handlers
  (every vtable the parser range 0xa90000-0xb20000 takes with lea), errno (_set_errno/_get_errno) and Wine's
  strtol/strtoul/_strtoui64 semantics, and from engine/tools/boot/registrations.py: the parser callbacks of the 33
  structure registrations under fwAllConfigs and CGameConfig (0x12bb4e0, joaat 0xfbc958e3 case-sensitive, the only
  type gameconfig.xml names), the container factories of the static inits that list them (0x15d7d0, 0x137c590), and
  the container vtables those factories build. All 2314 registrations' callbacks would add 10.7k functions.
- GTA's threads in the boot (boot.cpp): every CreateThread starts a host thread, but one runs at a time and they
  switch at waits on semaphores, mutexes and critical sections, at Sleep and at `pause` (lift.py `--pause`). Sleep and
  timed waits use the boot's millisecond clock, which advances to the earliest wake only when no thread is ready.
  Critical sections follow Wine's layout, measured with wine_probe.c under GE-Proton11-3: DebugInfo -1, LockCount -1
  when free, deleting zeroes all fields but the spin count. The CRT startup now runs both of the exe's tables in order:
  the C initializers [0x283abb8, 0x283abd8) (UCRT setup, thread-safe statics through the api-ms synch module) and then
  the C++ [0x28386f8, 0x283aba0). Rooted routines: the streamer 0x1279090 and 0x127a6b0, 0x1277210, the shape test
  manager 0x10835f0, 0x10ec70, the hang watchdog 0x12c4c0 and Breakpad's thread 0x241dd80. Breakpad's minidump writer
  traps.

## 10-03 11:01 Codex resume
- Preserved boot/thread scheduler WIP. The saved 03:04 binary's 06:27 run stopped at unlifted telemetry thread
  0x1300a0 (run1.log); lift_boot.sh's 06:29 skip at 0x132b89 had not been regenerated. Regeneration now succeeds:
  9149 functions, 2049693 lines; data/scratch/engine-ambient/boot/lift-resume.log. No boot completion claimed.
- git diff --check, bash -n lift_boot.sh and py_compile of lift.py/thread_routines.py pass.
- Main has Game extraction; port the startup call to shared Game setup during rebase, retaining tse_play.
- Rebased 29 retained commits on current main; removed duplicate SIMD byte-shift/conversion declarations and
  duplicate differential vectors. Game setup integration remains unqueued until boot returns.
- Boot-only diagnostic (`data/scratch/engine-ambient/boot/develop.sh`, -O0) reached CPhysics fragment loading,
  then watchdog 0x12c4c0 deliberately crashed at 0x12c6eb after 60 missed heartbeats. Main waited on semaphore
  0x1c74; streamer consumer waited on completion event 0x1c78. Read worker 0x10ec70 completed three reads but
  signaled no event (`signals.log`, `waits.log`). Cause: lift_boot.sh's duplicate --icall mappings for
  SetEvent/ResetEvent silently replaced hostSetEvent with g[0]=1. Removed the stale mappings; lifter now rejects
  conflicting duplicates (72e82b91; duplicate.err). No startup completion or shared-head verification yet.

## 2026-10-03 consolidated world checkpoint

- Continued inherited traffic/vehicle/Euphoria in their preserved worktrees.
  Euphoria 19 lives/6,644 calls PASS on shared08dbd6c2; all five XML body tables
  match the full vehicle dump (3,260 words/240 Boolean bytes). Traffic held
  evidence and creation pointer relocation are in docs/log/engine-traffic.md.
- Boot now passes fragment completion; added conservative streamer switch
  recognition (4/4 targets, invalid index write rejected), callback roots,
  portable fence/cache flush and atomic generation. Synchronous InitOnce probe
  five cases PASS; REP string native oracle 800,000 cases PASS.
- CPU device factory closure reveals display initialization dependency. Added
  exact translated graphics export resolver (Streamline proxy identities from
  installed PE); latest diagnostic stops at unhosted RegisterAdaptersChangedEvent
  0x148464. CPhysics/boot completion is not claimed. Game invocation WIP stays
  separate while the uninvoked boot library goes through shared headcheck.

- Foundation merged d024ca76 with Linux/Windows headcheck. Pinned shared
  libraries reproduce the display148464 stop; Game remains uninvoked. Sampled
  SIMD2501 ops/134,044,256 comparisons0 (new AES/CLMUL/conversions included).
  Corrected an initial stale merge-result reading: e1b51d1a was a 10-02 result
  with no retained binary, so that launch did no checks. Current build path is
  recorded in shared-build.txt and binary availability checked before launch.
- Native display probe completes all requested API rows, including adapter1
  NOT_FOUND; outer gamescope exits139 during shutdown. Registration80004001
  leaves deadbeef cookie untouched/event unsignaled; factory tearing query0/out1.
  Installed DXVK vf+f0 at RVA2a100 independently confirms E_NOTIMPL/no writes.
  d3d_probe.display.out and display.log retained; this was an API probe, no GTA
  game or gameplay/render result.

## 10-03 13:58 Display and Windows version boundaries

- Hosted measured factory registration E_NOTIMPL (untouched cookie/event) and
  tearing0/out1; display adapter/desc/device queries reuse the existing native
  probe's interface checks. Boot passes native driver helper23eae40's
  GetModuleFileNameA (same ASCII executable path as startup's W query), then
  stops explicitly at LoadLibraryExW, return RVA23eafb2. Unsupported imports
  now print their PE name and translated return address; no success is guessed.
- Exact VerSetConditionMask from installed ntdll3e530: 524,288 native calls/0.
  VerifyVersionInfoW build>=threshold:22 probe requests (size0 and284)/0 with
  GTA RT_MANIFEST. Unmanifested probe reports6.2/9200 and was correctly rejected
  as the game's environment. Success leaves last-error, false sets1150.
  Probe versions-manifest.out; host version-check.log. These are adapter tests,
  not startup completion or gameplay. Latest dev build remains diagnostic only.
- Lifter AVX immediate extraction fix f8cc1f7b handed to engine-render:160
  Capstone-decoded register/memory forms x4,096 random states,655,360 checks/0
  both native and portable C++; selectors retained, extractps masks selector2bits.
  data/scratch/engine-ambient/boot/extract-check*.log.

## 10-03 14:28 Driver module and local-block boundaries

- Published ae9a3e4f Linux/Windows headcheck and shared boot diagnostic both reach LoadLibraryExW
  (return23eafb2); display/version adapters are confirmed on the shared library. No boot return.
- Own Wine probe holds driver libraries together: msasn1, cryptnet, wldp, cryptbase, nvapi64 load;
  drvstore/devobj are absent/error126. Flags0/800 measured; success error203. FreeLibrary preserves
  error except nvapi detach sets6. Hosted load/free24 requests/0; local allocation/free13 requests/0
  including size0, fixed/zeroed blocks and unchanged error. Fixtures/probes remain under scratch.
- Latest development diagnostic passes these boundaries and stops at native NvAPI QueryInterface
  23a6668. Bare Wine probe resolves the four requested IDs (three absent, Initialize present) but
  initialization reports NVIDIA_DEVICE_NOT_FOUND and is rejected as the reference environment.
  Under GTA's Proton/display setup Initialize returns0/error122, later calls preserve error;
  NVAPI7 requests/0. Private three IDs absent; module identities normalized by RVA. Outer gamescope
  shutdown exits139 after complete probe outputs, so no process PASS claim. Latest diagnostic passes
  this bootstrap and reaches the next driver-version query23a695b. No runtime DLL execution.

## 10-03 15:10 NVIDIA metadata boundary

- Driver bootstrap21022d5c merged626139d6. Native --nvapi display-context probe now covers driver
  version61571/branchr61050_v0.9.2, one display/physicalGPU, display→GPU identity, full GPU name,
  core count NOT_SUPPORTED(-3), physical/virtual framebuffer33389568KiB, and clockV2/boost
  error-104. All error queries leave outputs/LastError unchanged; successful string writes leave
  the64-byte tails untouched. Whole arrays, scalar tails and264-byte clock buffer checked.
- Host NVAPI30 measured requests/0 (scratch/engine-ambient/boot/nvapi-check.log). Diagnostic
  completes these calls, then explicitly stops at missing gdi32.dll metadata; no boot return.
  Native DLL code is only used in own Wine probes, never in standalone runtime. Native probe
  output COMPLETE; outer gamescope shutdown139 remains separately labeled, not a process PASS.

## 10-03 15:24 GDI exports

- GPU metadata5fc4b0fe mergedfa90e2a5 with Linux/Windows headcheck. Published standalone
  boot reproduces missing gdi32.dll frontier (shared-build.txt/shared-probe.log).
-22f0030 loads GDI then resolves49 kernel-thunk APIs:20 present (mostly win32u forwarders),
  29 absent0/error127; success preserves LastError. Host module/export50 requests/0.
  New diagnostic passes resolution and stops CM_Get_Device_Interface_List_SizeW1ecc14d.
  No native DLL execution/runtime graphics initialization/boot return is claimed.
- Native CM adapter interface count195; each of the two strings occupies97 UTF16 units.
  List clears the entire requested capacity, writes only complete names, returns CR_BUFFER_SMALL26
  when a whole next name does not fit. Capacity194 succeeds without the additional terminalNUL;
  195/196/32768 preserve the extra zero fill, and bytes past capacity remain unchanged. Checked
  capacities0/1/2/96/97/193/194/195/196/32768; LastError unchanged. Adapter service in WIP.
- Host CM11 size/list requests/0, whole observed buffers and capacity guard checked
  (boot/interfaces-check.log); diagnostic passes list and reaches D3DKMTOpenAdapterFromDeviceName
  call1ecc32e. Adapter open/query/close probes in own prefix next. No boot return.

## 10-03 16:07 Adapter memory and compatibility queries

- GDI/CM metadata checkpoint 2d714ebe merged d3ae626c with Linux/Windows headcheck.
  Native open/query/statistics/close on both CM interfaces: 24 requests / 0 host differences,
  whole 80-byte query buffers and 824-byte statistics request/result checked. Type70 writes7;
  types15/63/62 return STATUS_NOT_IMPLEMENTED and preserve outputs. Statistics0 returns success
  with no writes. Open writes handle/LUID only; close preserves its input. Opaque handles are
  normalized identities: earlier DXGI allocations change their numbers. Warming DXGI as GTA
  does makes both opens preserve LastError; cold first-open clears it and is excluded.
- IDXGIAdapter CheckInterfaceSupport at146d8d, IID248f158 (IDXGIDevice), writes driver version
  002300000013270f and returns success with unchanged LastError from zero/CD buffers.
  Device queries at146e24..146f4b reuse measured ARCHITECTURE/OPTIONS5 responses and RGBA8
  MSAA counts1/2/4/8 (one quality level each). OPTIONS5 accepts its output-only uninitialized
  stack buffer: native zero/CD inputs both produce {1,0,11}. Earlier zero-input validator
  rejected the second site; removed only this unsupported input assumption. COM fixture 8/0,
  with scalar guards and whole poisoned output buffers (adapter-com-check.log).
- Development boot passes these sites and stops on missing D3D12Core.dll module metadata.
  No boot return. Probes run installed DLLs in an isolated Wine prefix; runtime hosts their
  measured contracts without executing them. Complete native outputs retained in probe/
  {adapters-display.out,d3d_probe.display.out}; outer gamescope shutdown139 remains labeled.

## 10-03 16:26 Display enumeration

- Adapter-memory/compatibility checkpoint d0ec75f5 merged c1e93328 Linux/Windows PASS.
  Published libtse_boot repeats GDI24/0 and COM8/0; published boot reproduces the missing
  D3D12Core metadata frontier (shared-build.txt/shared-probe.log). No boot return.
- Native GetModuleHandle(D3D12Core.dll) returns module identity6ffffc5e0000;
  D3D12SDKVersion is data at RVA461be0, value619, preserves LastError, stable on repeat.
  Host returns owned immutable data instead of a pointer into a DLL; identity normalized.
  Module/export fixture3/0. GTA's first SetProcessDpiAwarenessContext(-4) succeeds/preserves
  LastError, later calls fail with5; manifest-bearing native probe and host fixture3/0.
- Desc1 is312B, writes308B and leaves its four padding bytes/tail intact; same native
  adapter fields as Desc3. Zero/CD fixtures check whole328B buffers. EnumOutputs exposes
  one output: first0 sets LastError183, repeat0 and out-of-range preserve it; absent output
  overwrites object pointer with0. Output desc name\\.\DISPLAY1, rectangle0,0,1920,1080,
  attached1/rotation0/monitor identity1. GetDesc preserves LastError and its tail guards.
  Display10 requests/0 for these defined contracts; object identities and unspecified name
  suffix are normalized. Installed DXVK RVA1e7f0 copies an uninitialized local descriptor
  produced by1e880; DeviceName bytes after its NUL contain stack residue in native probes.
  Host zeroes that suffix; this is not a whole-byte native descriptor equivalence claim.
- Development boot now reaches the second output GetDesc at147241, before work-area/mode
  enumeration. Current fixtures under boot/{sdk-check,dpi-check,display-check}.log; native
  outputs under probe/{d3d_probe.display.out,dpi-display.out}. Runtime executes no DLL code.

## 10-03 17:04 Output6 and display modes

- SDK/DPI/display checkpoint3cee7c4a merged fbf18895 Linux/Windows PASS. Published SDK3,
  DPI3, display10 contracts/0; shared boot reproduces147241 output GetDesc stop. No boot return.
- Native Output6 QI at146f9b/147311 aliases its parent and increments the reference count;
  releases return1 then0. Host COM objects now retain that reference rather than free on the
  first Release. Native Desc1 writes measured 10-bit/SRGB/chromaticity/luminance words at96..147,
  leaves its four padding bytes/tail; DeviceName suffix normalization remains explicit.
- Warm GetMonitorInfoA size40 returns full/work rectangles0,0,1920,1080 and flag1; preserves
  LastError. Native cold first query clears error0; excluded after matching DXGI setup order.
- Mode-list1 flags0: formats28/29/24/10/87/27 share31 modes, with requested format written into
  each32B row. Count query writes31; insufficient capacity fills that many entries and returns
  MORE_DATA887a0003/countcapacity. Enough writes31/0. All nonempty queries set LastError18;
  format0 returns empty/preserves error. Whole768-row poison buffers/count guards checked.
- EnumDisplaySettingsW display1/current/dmSize0 copies name throughNUL, writes bytes64..187,
  preserves name suffix40..63 and the220B structure's32-byte tail. Native header specs401,
  size188,fields7c00a0;32bpp/1920x1080/60Hz. Initial broad prefix clearing failed the poison
  fixture; fixed to preserve the name suffix. SM_REMOTESESSION4096 returns0/preserves error.
- Combined61 native requests/0: aliases/release lifetime, descriptor guards, warm work area,
  seven formats/count and six capacities each, current settings zero/CD, metrics first/repeats.
  Identity/undefined output-name suffix normalization is labeled; this is not whole-byte
  equivalence for that output string tail. Log:boot/output-modes-check.log; native d3d_probe
  follows GTA's device-creation-before-output order. Current diagnostic stops EnumDisplayMonitors
  return1477af; next step runs its translated GTA callback. No runtime graphics/boot return claim.

## 10-03 17:33 Monitor callback and display configuration

- eb9d46f1 merged73cbd465 Linux/Windows PASS; published Output6/work-area/modes fixture61 native requests/0.
- EnumDisplayMonitors1477a9 runs GTA's translated callback147740, rather than executing its exe pointer.
  Native API calls one monitor1/DC0/rectangle0,0,1920,1080, preserves LastError, returns callback BOOL.
  Callback original/lift200k dirty cases/800k comparisons0: random monitor/DC/arrays, counters0..9 and
  arbitrary large unsigned counters, whole arrays/counter/guard/return. Eight-slot limit retained.
- QueryDisplayConfig1ecb85b flags2/cap256 returns one path and two64B modes on display LUID3f2
  (GPU adapter is3f3). Source-mode union tail36..63 stays unchanged; target mode and72B path written.
  Capacity0 returns87/no writes. Capacity1 writes only source prefix36B then returns122, counts
  unchanged. Six zero/CD native requests match whole256-entry buffers, tails/count guards/LastError.
- MonitorFromPoint primary0,0/flags1 and nearest1,1/flags2 return1/preserve error. Effective
  GetDpiForMonitor0 writes96/96 only, both poison guards and error preserved. Repeated host
  enumeration/point/DPI checks included in800015 total callback/API comparisons0.
- Diagnostic passes these imports, next virtual call15b916d reaches device1eccd90 (three native
  instructions: ready+40=1, slot+8=0). Added that pdata-less root; diagnostic compiling.
  No boot return, Game invocation, runtime graphics or traversal/Feel claim.
- Scratch evidence:boot/{monitor-callback-check,config-check,output-modes-check-shared}.log;
  native probe/{monitors,config}-display.out. All native probes ended COMPLETE; gamescope shutdown
  status is distinct from their API evidence. No GTA session was launched.

## 10-03 18:00 CPU device metadata

- Monitor checkpoint90d51c44 mergedb8a5eb49, Linux/Windows PASS. Published callback/API800015
  comparisons0 and QueryDisplayConfig6 whole-buffer contracts0. Device-ready leaf passes in diagnostic.
- Base adapter GetDesc781f05 is304B, rather than Desc1's312B. Split common descriptor fields
  fromFlags: base preserves its16B tail, Desc1/3 keep their originalFlags writes. Native zero/CD
  base buffers2/0; changed Desc1 family regression10/0.
- Streamline cold-stage slIsFeatureSupported at3e2cee0: installed SDK before slInit returns21
  for IDs4,0,1,2,3,5,1000,1001,1002,9999, leaves AdapterInfo/LUID/guards and LastError. Native20
  requests/0, both initial zero/CD including unspecified pad44. Initial strict zero-padding
  validation caught GTA's untouched word and was removed after matching poison-buffer probes.
  No initialized-SDK/game-frame feature equivalence is claimed; this boot has not called slInit.
- Blend-state factory1e87b00 at118dc1a allocates80B CPU metadata. Exact production-emitted
  body vs native200k cases per native/portable SIMD:2.4M comparisons0. Allocation boundary
  controlled identically; whole96B poison buffers/guards, return, input and count, classifications
 0/1/ff covered81350/4/118646 per path. No GPU resource boundary is replaced with a dummy.
- Format switch1c11e00: recognize unrelated self-XOR between bound/table load, while rejecting
  index/base self-XOR.55 cases/16 targets recognized; mutable-index negative rejected. Native
  exhaustive256 low bytes plus dirty upper bits65536 return comparisons0,15 nonzero outputs covered.
- Declaration-cache1190374 vf+a0/1e7a380: CPU allocation0xb0+4*n, zero header, vtable,
  trailing-array and out pointers. Native200k/2M comparisons0 for counts0..64, whole poison
  allocation/object/guards and pointer normalization; allocator boundary controlled identically.
- Input-element conversion119055c vf+2a0/1e87930: native200k/1.8M comparisons0 for counts
 0..32/255, dirty packed declarations and all eight semantic IDs. Whole object/input/output/guards,
  AL return/allocation count, only owned allocation pointer normalized. CPU service only.
- Current diagnostic11929ce reaches1e89450/1e88030 buffer placement, already reached by the
  inherited fragment placement. Its D3D resource allocation/GPU-address/upload calls need
  real render-backend services; no fake resource/arena added. Investigating exact interface.

- Evidence:boot/{feature-check,display-check,blend-state-native,blend-state-portable,format-check,
  monitor-check-shared,declaration-check,input-elements-check}.log. No boot return or Game/runtime driving integration claim.

## 2026-10-03 18:47 — buffer allocator and descriptor boundary

- CPU metadata checkpointf04cf405 published1c0260c9, Linux/Windows PASS.
- Buffer11929ce follows1e89450/1e88030; callback1ea2a5e follows1e9f460.
  Unsupportedcmpxchg16b1e9f0b3 now emits simd.h memory/expected-register/ZF effects;
  native/portable2M cases/8M comparisons0 (plain and locked, low/high failure,
  success, special words, same-value replacement, whole memory guards). Portable-only
  compilation also passes2M cases; that path uses an expected model, not native execution.
  Serialized translated-thread RMW model retained, not concurrent atomics.
- Exact production-emitted committed-resource CPU wrapper200k cases per native/portable
  SIMD:2.8M comparisons0. Controlled context query and failing creation boundary;
  no successful resource allocation/lifetime claim.100k custom-heap selections each,
  size clamp/guards and all defined descriptor/IID/state/flags/returns/call counts match.
  Descriptor padding4..7,52..55 is untouched and excluded explicitly.
- Diagnostic stops on missing deviceglobal4e87af0. Its native writer is device initialization
 1e7fc20 (RAGE vf+300), beyond the factory. ID3D12Device::CreateCommittedResource vf+d8
  at1e9f5e7 needs renderer service; no device pointer/resource/GPU arena fabricated.
- Evidence scratch/engine-ambient/boot/{atomic128,atomic128-portable,committed-check,
  committed-check-portable,resource-stop,resource-arguments}.log. Boot has not returned.

## 2026-10-03 19:25 — device initialization CPU stage and window boundary

- Published4bda805c Linux/Windows PASS; actual shared simd_atomic1282M cases/8M
  comparisons0 (atomic128-shared.log), no full SIMD sweep repeated.
- Native init1e7fc20 (RAGE vf+300) added before Physics, exact0/1 return checked.
  Both spawned workers1e7afd0/1e813f0 translated. Diagnostic now stops explicitly
  on graphics window creation1f42dd0, then1f43400 would pump messages. These need
  the standalone SDL/platform-window bridge; no HWND/surface/device resource fabricated.
  Handoff to lead/engine-render19:23; real device/resource services still required.
- Native API adapter fixture27 contracts0: event3, NULL monitor3, live Device0..6
  query/create aliases14, initial device create1, six init DLL exports. State/refcount,
  LastError, pointer output guards compared; DLL identity normalized by module+RVA.
  CreateEventExA auto-reset,error0; NULL MonitorFromWindow error1400; device creates203,
  queries/exports preserve error. Metadata objects do not implement GPU resources.
- Canonical native probes wine_probe/d3d_probe extended; native outputs COMPLETE,
  gamescope later shutdown139. Runtime does not execute those DLLs. Native outputs
  scratch/engine-ambient/probe/{graphics-event,device-init}.out; host fixture
  boot/device-init-check.log. No render, boot return or Game/world-driving claim.

### 2026-10-03 20:12 — narrowed boot/platform scope

Ten-owner transfer acknowledged: vehicle-runtime owns1337d50/134b400/TRAILER
and driving clocks; world-population owns population/scheduler; physics-runtime
owns simulator/Euphoria. No inherited code WIP moved or overwritten. Own branch
was clean; old boot/probe jobs ended. fee4ae248 published graphics event/device
fixture27 native contracts/0 (`boot/device-init-check-shared.log`).

Window creation1f42dd0 and rectangle1c39490 now translated in boot.inc; platform
imports remain explicit unsupported boundaries. Diagnostic reachesLoadIconA at
1f42ec1 (not a successful boot). Original/emitted rectangle native and portable
SIMD each200k cases/800k comparisons0: whole caller record/guards and ordered
controlled OS requests. Window/message and committed heap schemas in
`docs/re-gta/boot.md` handed renderer. Added existing translated callback dispatch
and guarded retained frame stack for physics/world owners; retained timer lifetime
is required by frame services. Shared build and dispatch checks pending.

20:20 checkpoint:86154a890 mergedb161c5aec Linux/Windows PASS. Public
runCallback vs original device-ready leaf100k/12.8M guarded bytes0
(`boot/callback-check-shared.log`). Message loop1f43400+input pump6d8220
translated to individual OS boundaries; outer loop original oracle200k/4,245,612
ordered calls0. Input pump, WndProc and SDL event conversion not verified.
Next: actual GPU buffer COM adapter over renderer published402033498.

20:29 resource adapter WIP:6-heap native probeCOMPLETE (outergamescope139).
Real GpuBuffer factory binding, layout decode, resource/device ownership and
Map/Unmap/VA/heap services added; opaque vtable tokens dispatch translated C++.
Default/customCPU1+badsubresource Map E_INVALIDARG/no-write; CPU-visible nested
map aliases; invalid advisory range accepted natively, normalized conservatively.
Test tests/boot/resource.cpp uses actual GPU allocations and guarded native
contracts; syntaxPASS, generator/shared build next. No boot/window success.

20:36 publishedc50240edf Linux/WindowsPASS. boot_resource_test6 actual Vulkan
heaps/222 checks0, clean validation (`boot/resource-gpu.log`); count corrected
on board from an unconfirmed288. No integrated startup/window claim. CRT helper
integration: production-emitted2479f10/20/30 vs native300k/10.2M0. Boot33 import
tails regenerated with exact entryRSP; other generated trees remain owner work.

20:59 window/callback checkpoint:WndProc1f435f0 and native message router6d8570
translated through their real platform imports, including explicit IME/XInput
stops (no guessed input answers). Fullboot remains gated by SDL/Win32 adaptation.
Native --window-metadata probe completed72 DPI/style rectangle requests +6 metrics,
real GTA group-icon32512/default arrow/black brush; process exit139 afterCOMPLETE
is not a process PASS. `probe/window-metadata.out` preserves native outputs.
Public runCallback now acceptsRCX/RDX/R8/R9 and rawscalarXMM0..2,returnsRAX;
existing dispatcher owns execution. Added native leaf callback oracle and routed
real resource Map through allfour arguments. SyntaxPASS, shared tests pending.
CRT a458aca8d requeued after vehicle helper POP-alias/snapshot fixes; emitted
2479f10/20/30 oracle300k calls/10.2M checks0 including destination-stack aliases.

21:11 resumed Sol/xhigh; branch clean at31fd48727. Published callback/resource
CTest2/2PASS; callback300k native leaves/300k guarded comparisons0. Window icon
native probeCOMPLETE,32px group32512 selectsRT_ICON12; all4096 top-down RGBA bytes
match installed DIB after BGRA conversion. Other selectors16/24/48/64 choose4/8/16/20.
Outer probe exits139 afterCOMPLETE (not process pass). Native UI worker/thread
constraint handed renderer/lead. Population requested full volatile register output;
adding caller-owned CallbackRegisters export over existing dispatcher, no memory seed.

21:18 emitter {entry_rsp} follows native CALL(g4-8)/tail(g4) in explicit call
and import mappings; dispatcher restores caller-style g4 before expansion.
Generated CALL/import-tail memory snippets compared with installed UCRT:300k
calls/10.2M register/vector/whole-stack/overlap checks0 (`boot/entry-rsp-check.log`).
Window resource reader retains measured32-bit exact-size group entries, decodes
bottom-up BGRA toRGBA; native32px4096 bytes0 differences. LoadIconA now owns that
asset and forwards its identity to native WNDCLASS. No fake window; other platform
services remain stops. Native executor shared build is renderer-owned dependency.

21:24 native import-call export generated fromexisting boot --icall/CRT mappings;
original IAT slot RVA selects translated host service, unknown slots fail. Entry
stack is converted to existing host-call convention before each service and
restored afterward; fullCPU stays caller owned. Import/body oracle pending.
Queue consumers handed renderer:DIRECT desc2717070{0,0,0,1},COMPUTE2717094{2,0,0,1};
CreateFence1e8072b value0/flags0→G4e89998. Upload1e88efa/1e7ef21 queue+50 executes
one command list,then+70 signals fence at incremented caller value. Incorrect
second descriptor address2707094 was corrected on board immediately.

21:36 current-module icon fixture resolves identity uncertainty: embedded installed
icon group in probe's current module, native firstLoadIcon error0, repeat aliases
handle and preserves previousLastError. DATAFILE handles do not alias, so earlier
fixture was unsuitable for repeated GTA calls. Adapter now matches first/repeat.
Native RegisterClass firstsuccess preservesLastError; duplicate returns0/1410.
WindowServices borrows actual PlatformVideo plus synchronous executor; cursor is
actual SDL default, stockblack brush/class records retain native metadata. Native
CreateWindow still explicitstop. New worker/UI metadata regression queued for shared
build, no initialized window/boot claim. Published29138f14e import-memory dispatcher
300k/10.2M GPR/XMM/stack/overlap0 (`boot/import-registers-check.log`).

2026-10-03 21:48: published5014b6d52 window metadata test15 contracts/0 via actual PlatformExecutor+SDL cursor on UI owner; resource/callback/icon CTest3/3 PASS. Current-module installed icon fixture establishes repeat identity/LastError preservation; API probe COMPLETE, outer139 remains separate. No window/boot-return claim.

External worker dispatch now retains process-wide full-register providers behind the boot tree's existing cases. New lifter --dispatch-fallback boolean expression cannot override known translated bodies; an absent external target retains liftBadTarget. Providers receive the existing native entry RSP and every GPR/XMM, and may invoke nested translated/import services without a registry mutex held. Duplicate binding/active removal rejects; owners stop/join jobs before unbinding. f02a30/94ec30 remain world-population-owned; controlled callback test routes native leaves through these absent target slots and checks cross-thread binding/lifetime, not their worker algorithms.

2026-10-03 21:56: world-population found CRT rand seed was process-wide despite UCRT thread_data+1c. Changed the existing seed to thread_local(default1), preserving replay setters, and reset once at a new guest runThread start because process and GTA-main guests share one host thread. Resumption never resets. Real installed-UCRT Wine probe --rand-threads: both unseeded worker streams start41/18467/6334; independent seeds12345678/fedcba98 +main76543210 produce distinct exact streams, LastError deadbeef preserved; COMPLETE followed outer139. Canonical random test compares 8 concurrent native UCRT streams through production rand/srand import slots, high32 seed masking and main-thread seed retention. No population/live boot claim.

Random fixture correction: native msvcrt_get_thread_data reads GS:30/TEB+68 to preserve LastError even when TlsGetValue is hosted. First Linux fixture lacked a Windows TEB and crashed5fe73 before comparisons. Each test worker now temporarily installs its own native TEB and restores prior GS; port unchanged. Direct core/native8-thread proof:2,400,064 rand draws/4,914,425 return+seed checks/0. Canonical production-slot proof remains pending shared build. Host init also explicitly seeds its fresh process guest1.

2026-10-03 22:32: published37e161a20 native upload COM adapters: boot_resource_test, boot_commands_test and boot_callback_test3/3PASS (Linux/Windows headcheck). DIRECT+COMPUTE64 actual GPU uploads/262144 byte comparisons/265060 total checks0 via original vtable layout and translated dispatch. Native queue/list/allocator/fence creation and GetDevice public refcounts, E_FAIL for open allocator/list reset and repeated close, LastError preservation, guarded entry stacks, real pending/immediate completion events and finite/INFINITE waits pass. Pending events retain backend fences and are published only on serialized guest turns; allocator generations reject stale recordings. Actual GraphicsDevice and command/buffer factories remain externally owned through GPU completion. Native probe --queues completed before outergamescope139; no boot-return claim. Evidence boot/command-shared.log and probe/queue-fence.out.

Canonical random sharedf56a0c793 completed8 concurrent native streams/2400064 draws/7428777 return+seed+production-slot stack checks0, main seed retained. Earlier direct-core proof4914425 remains separately labeled.

Next CPU DPI boundary uses new native --window-dpi probe: process context34 equals pseudo-handle-4; SetThreadDpiHostingBehavior returns0 on every0/1/-1 request, on actual new worker and parent, preserving LastError (reference Wine behavior, no inferred Windows state). Expanded window-metadata probe records99 exact rectangle and6 system-metric calls at96/144/192 DPI. Actual display extent comes from PlatformVideo on the UI executor. Native class/icon metadata retained; CreateWindow/WndProc event delivery remain explicit. API probes COMPLETE followed outer139; shared DPI check pending.

2026-10-03 22:47: DPI bundle93d14ba87 Linux/WindowsPASS; boot_window_dpi_test99 native rectangle/6 actual display/7 context/5 hosting calls/2835 checks0 through original IAT services, output guards and high-word masking. Real shared boot diagnostic now binds actual GraphicsDevice/buffer/queue/fence +PlatformExecutor/Video: first stop is missing native window-style virtual1c393b0 at1f42f71 (not a platform failure/boot return). Added1c393b0 and1c39410 roots, extending callback oracle over original wrappers/live globals2e1db18/4f07578 and native config flags. Pure style outputs require16 additional known window styles; native API probe expands99→243 rectangle calls before allowing them.

Native --window-create protocol probe COMPLETE before outer139: actual visible overlapped/popup creation sends synchronous GetMinMaxInfo/NCCreate/NCCalc/Create and subsequent focus/size/position messages. Native create styles10cf0000/90000000 return valid windows/error0, requested640x360 client/window rectangle preserved in the headless reference. Native window DPI context18, hosting0; process DPI context34 is distinct. SetWindowPos(flags3) preserves actual position/size despite nonzero supplied numbers and synchronously delivers window-position callbacks. These measured schemas are not implemented CreateWindow success or message delivery. Whole startup remains blocked before real window creation.

2026-10-03 23:15: Published9f16aff36 boot_callback_test passes 600000 original monitor/style/scalar/point comparisons,0 mismatches. Actual GPU+UI startup now stops at1f4303b -> window virtual1c39690 (width/height32-bit stores). Translating that leaf with the existing callback oracle. Claimed shared actual-TEB accessor after physics/vehicle/world requests: thread-local default TEB/TLS, scoped actual pointer, regenerated --gs gTeb emission. Added 8-worker original TLS getter/setter test; syntax passes, shared differential proof pending. Full startup has not returned. Renderer ACK23:10 actual pointer confinement backend; native window creation/WndProc adapter stays here.

2026-10-03 23:26: TEBscope fb0463ced mergedd65b31797 Linux/WindowsPASS. boot_teb_test8 workers/2,400,000 original TLS calls/4,803,325 checks0, including actual pointer mutation, default separation, nested exception restoration and main default retention. Callback700k0 and random regression pass (3/3). Actual GPU+UI startup now reaches CreateWindowExW at1f4311e. Owners notified to regenerate only their own --gs gTeb trees; host imports remain serialized.

Native window-create probe extended with exact CREATESTRUCTW fields, style queries, DPI and failure callbacks. Installed Wine COMPLETE; gamescope outer139 remains separate. CREATESTRUCT retains requested style10cf0000/90000000, normalized ex100/0, exactxy40,50/wh640,360/module. GetWindowLong reports clipped styles14cf0000/94000000. EnableNonClientDpiScaling returns0/error120. WM_NCCREATE false and WM_CREATE -1 each send WM_NCDESTROY then returnnull/error1400. Successful creation's LastError depends on nested/native focus history (0 then1400 in this lifecycle); it is not a general preserve/reset guarantee.

WIP actual PlatformWindow ownership and construction callbacks marshals SDL only to UI executor; callbacks remain on requesting guest. Added guarded create/property/rejection/destruction test with a controlled translated callback. Unknown default messages remain explicit stops; focus/position/full message queue are not hosted yet. New shared build/tests pending; no native game WndProc/boot return claim.

2026-10-03 23:38: Actualwindow a5ec9ea2e merged904de0fc7 Linux/WindowsPASS. boot_window_create_test4 actual creations/166 callback/rectangle/style/DPI/rejection/lifetime checks0, actual Xvfb1920x1080/UI executor. Original GTA WndProc now enters its native WM_CREATE/input router; next explicitstop GetKeyboardLayout return6d8cdc. Evidence boot/window-create-shared.log,boot-window-shared.log. No fullinputpump/bootreturn.

Independent development per-thread LastError/errno/strtok continuation patch: existing rand oracle extended, original UCRT errno/token streams plus production import dispatch over8 concurrent threads13,985,522 checks0. Compiled only owned boot.cpp/random.cpp against published d65b31797 libraries; shared verdict pending, not a published-tree claim. Fresh guest reset runs once at creation, not serialized resumption. Native keyboard-layout metadata probe added for current startup boundary; no fixed HKL assumption before result.

2026-10-03 23:46: Keyboard probeCOMPLETE confirms actualHKL08090809, current0/currentID and capacities0..8 output/LastError guards. Count-only clears0; positive lists preserve. No assumedUS0409. Native startup getter/list contract emitted; canonicalwindowUItest expanded, nextshared proof pending. Actual keys/layout changes remain platform services. CRT queue b64f8e40f conflict script briefly dropped35 PROGRESS lines; immediate diff audit caught it, corrective59164b031 restoresexactparenttext+ownappend and requeued. Final branch diff onlyownappend; no peer notes intentionally removed.

2026-10-04 00:05: character-audio requested shared REP STOSD support at MSM2 audio4dc0ebb. Production lifter now emits DF0 REP STOSB/W/D/Q through each mapped write, preserving flags/RAX and consuming RCX/RDI exactly. Canonical stos_test decodes actual instruction encodings through production one(), then compares native string instructions across400k calls/1.2M whole-buffer/register/flags checks0 (development build). Unaligned stores, null zero-count, all widths and guard bytes included; shared publication/test pending. No generic-site workaround or audio runtime claim.

REP build correction: headcheck406e58876 failed onlystos.inc generation because FindPython3 selected ~/.local/bin/python3.12 withoutcapstone; production/default PATH python3 has its required modules. CMake now finds that same PATH interpreter; no emitter/test change. Original failed build retained in merge/results.

Keyboard/window actual bd59b7443 check completed4 creations/214 guarded contracts0. Shared realboot then reaches1f431c4 -> window virtual1c39a90; this CPU method invokes ShowWindow3/9 before toggling object54/56, and still needs its platform protocol. Native --window-show probe completed18 real requests across overlapped/popup windows: prior visibility, max/restore/minimize/hide bits and pointer-normalized messages captured; COMPLETE followed outer139 separately. Actual size must come from platform requests/events, not the captured1920x1080 answers. No boot-return/input-complete claim. Evidence boot/window-keyboard-shared.log,boot-keyboard-shared.log,probe/window-show.out.

2026-10-04 00:14: REP bundle2582f04bd mergedbe2c07d45 Linux/WindowsPASS; canonicalstos_test400k original calls/1.2M whole-buffer/register/flags checks0 from publishedtree. Audio owner notified to regenerate/remove temporary helper.

Native --window-show expanded52 requests across hidden/visible overlapped/popup +13 invalid HWND calls. Already visible normal requests1/9 preserveLastError, bounds/style and emit no messages; invalid HWND returns0/error1400. Added onlythis guarded actual-platform no-op edge to hostShowWindow (visible+normal+actualkeyboardfocus), all transitions remain explicit gaps. Native1c39a90 CPU body/root translated; extended original callback oracle compares100k object updates through measured invalid-window boundary with current TLS/protected caller stack. Original function invokes API3/9 and writes54=BL,56=BLxor1. Shared800k callback and expanded actualwindow tests pending; no boot-return/maximize hosting claim. Renderer asked for nonconsuming UI event pump before actualfocus queries.

Native --window-position probe COMPLETE:10 exact flags3/zero-coordinate requests for TOPMOST-1, repeated-1, NOTOPMOST-2, repeated-2 and TOP0. Changing callbacks carry requestedWINDOWPOS(defined36 bytes); post callback onlywhen topmost changes, with actualouterxy/wh and flags1803. Repeatedsameorder calls omit post; extendedstyle toggles8. Native successful LastError differs by lifecycle5/1400, not used by this boot call and not claimed equivalent. New adapter hosts only-1/-2 flags3, marshals realtopmost mutation toUI, respects supported callback rewrites, then queries actualoutergeometry for post. Def defaults46/47 require NOMOVE/NOSIZE, no fabricated size event. Canonical actualwindow test extends payload/order/style/guard checks; shared pending. Otherz-order/geometry/activation transitions remain explicit gaps.

2026-10-04 00:32: Publishedbed733c8b callback800k/800k guarded native0 and4 actual windows/254 checks0. Publishedcc09a6782 topmost protocol4 actual windows/446 checks0. RealGPU/UIstartup nowpasses ShowWindow+firsttopmost callbacks but stops at WndProc1f443e4→1e97440 (fullscreen query). Added originalCPUroot/currentTLS/native pre-swapchain fallback oracle100k; no supplied fullscreen answer. Nonnullswapchain requires actualGetFullscreenState service; native failure/report paths remain in the translation.

Native position probe additionally proves initialUpdateWindow sends oneWM_PAINT, subsequentupdate none; alreadyfocusedSetFocus returns samehandle/preservesLastError/no messages. Added guarded self-focus service and pending-region/default-paint boundary. WindowPaint takes actualPlatformWindow +nativeCOLORREF, invoked onlyonUI; it must finish/release painting resources before return. Empty painter stops explicitly; regionvalidates onlyafteractualbackendreturns. Renderer ACK00:30 owns checked one-shot Vulkan clear/present. No positive paint/default-draw/fullboot proof yet. Canonicalwindowtest adds self-focus/invalidhandle checks; actual painter integration remains pending its API.

Renderer paintWindow actual one-shot API published648b1b6ad. Canonicalwindow_create now binds realGraphicsDevice/paintWindow onUI and checks firstWM_PAINT→actualblackpaint, secondUpdateWindow→no callback/paint, then focusedreturn; GPU/presenter completes/releases before callbackreturn. Ignored realboot probe consumes same nativeCOLORREF→RGB decoder and owner. SyntaxPASS; shared numeric/pixel backend proof pending, no render/paint-success claim yet.

2026-10-04 01:06: Actual published09c1040b4 startup passes native fullscreen query and stops at window/input vtable2708e00 slot118 ->1c39fb0. Added seven pure getter/setter roots1c39f90/1c39fa0/1c39fb0/1c39fe0/1c3a300/1c3a310/1c3a320; native storage is global bytes481db08..0b, not the window object. Existing callback oracle now compares each original block over100k randomized32-byte flag/guard states, full window object and caller stack; getter EAX is compared, void setter return excluded. Production generator2134456lines and syntax/diff checks pass; shared1.6M-call differential result pending. No actual boot return or input/message-loop claim.

2026-10-04 01:09: Added borrowed native XInput provider binding and original GTA ordinal2/3 IAT routing through vehicle-runtime's published adapter. Provider acquisition releases its registry lock before external calls; active replacement/removal rejects. Missing provider explicitly throws. Native DWORD user masking/statuszero-extension and actual allocation pointers remain the import contract. No invented ordinal5 import, no input polling/frame/packet synthesis. Syntax/diff checks pass; production regeneration and same-original-wrapper boot-route oracle publication pending (vehicle-runtime owns the existing fixture). Lead owns actual SDL report/motor/lifecycle producer.

2026-10-04 01:12: Flagroots published28c3a3017 Linux/WindowsPASS; canonicalcallback1,600,000 original calls/1,600,000 flags/object/stack/getter checks0. Actualstartup using publishedlibraries+realGPU/UI reached WaitMessage return1f43426 in nativewindowworker,so previous missinggetter no longerstops. Painter printedbufferedstdout beforeabort; logcannot prove its actualcount. Diagnosticnowlinebuffersstdout fornext changedstage,not rerunjustforlogging. WaitMessage must suspend/yieldguest until actualqueuedplatformmessage; no dummywake/loopskip. Fullstartup stillneverreturned. Evidenceboot/window-flags-shared.log,boot-flags-shared.log.

Originalmessage API probeCOMPLETE:48-byte posted MSG writes/padding/guards, PM_NOREMOVE clearsnewqueuebits, nativeWait blocks60ms until actualsecond post, orderedtwo removals,emptyqueue output/error preserved. Probeouter139 separate; no GTA/MSM2game. Source wine_probe.c --window-messages, data/scratch/engine-ambient/probe/window-messages.out. ActualWaitMessage adapter must preserve distinct queued/new readiness and serializedguest ownership; runtimeimplementation next. XInputbinding62f32b108 published a0392b829 Linux/WindowsPASS, owneroriginalbootroute oraclepending.

2026-10-04 01:34: Added nativeMSG48/newness queue and guestWait/Peek scheduler entry through originalIAT51219cc/512191c. MissingactualMessageSource,unknownowner/unsupportedfilter/windowvalidation reject; no unconditionalsuccess. Queue distinguishes queuedold messages fromnewwakebits. Activeprovider/parkedwait prevents removal. Canonicalmessages.cpp replays actualuser32probe48B/time/point records, then checks productionIAT GPR/XMM/whole stack/error and originalpeek→real60mssecondpost→wake/removal chain with controlledsource/lifetime edges. Developmentcore21checks0; fullsource syntax/diffPASS, production/shared runpending. ActualSDLproducer/windowMSGvalidation remainownwork; not runtime/fullboot proof.

2026-10-04 01:49: MessageCPU/scheduler3ca93f0e7 publishedc51c8023e; correctedfifthargfixture7b2a329c6 publishedefa75021d Linux/WindowsPASS. Canonicalboot_messages_test onefa passes61 whole48B/guard/newness/GPR/XMM/stack/error/lifetime checks0, originalpeek→real60mssecondpost→wake/removal, missingprovider/unknownowner rejection. Extraoriginalwindow API probeCOMPLETE:validWindowPostedPeek preservesDEAD, capturedMSG padding+c=1 (threadmsgs=0; do not generalizepaddingzero). WM_APP23 Translate0 preservesDEAD; Dispatchfull64-bit XORreturn11077617031522785655/onecontrolledcallback, nullthread dispatch0/errorpreserve, destroyedwindow dispatch0/error1400/noextra callback. Outer139 remains separate.

Added same-thread livewindowvalidation beforePeekwrites/removal, measuredWM_APPTranslate/Dispatch IATs51219b4/5121814. RealguestWndProc callback staysserializedrequestingthread withfreshalignedframe; missing/system/key/timer/paint contracts remain explicit. Existingactualwindowtest optionallyreads originalprobeMSG, normalizesonlyopaqueHWND to its ownactualwindow, verifiesfull48B/error/full64-bit controlledguestcallback/thread+deadwindow edges. Syntax/diffPASS;sharedUIextension pending. Queueimplementation movedprivate toboot.cpp, avoiding generatedtranslation rebuilds whenqueueinternals change; redundantprivateclass test removed in favour of productionimport fixture. ActualSDLposted-message producer/time/point remainsrequired; no boot-return/frame/Feel claim.

2026-10-04 02:16: Geometry91b450741 published7db7656a0 Linux/WindowsPASS. Native --window-geometry eight hidden real windows/56 WM_WINDOWPOSCHANGED calls proves actual client geometry, flags1000/800, Move-before-Size versus popup-create Size-before-Move, signed64-bit LPARAM for negative origin. CanonicalactualSDL test12creates/2devicepaints/56native routes/1034 callback/whole-record/entry-stack/error/lifetime checks0; originalCOMPLETE followed outer139. Evidenceboot/window-geometry-shared.log +probe/window-geometry.out. Complete visible creation/focus/nonclient paint and actualposted-event producer remain required; fullboot hasneverreturned.

2026-10-04 02:47: Visible geometry/DPI27753b83b published800749265 Linux/WindowsPASS: original16 windows/112 geometry requests/273 POINT calls; canonical actualSDL20creates/2devicepaints/2401 contracts0. DPI96 conversion is identity only within inclusive actual outer bounds; outside points return0/preserve error and bytes, NULL HWND0/error1400 preserves guard. Source negative/extreme coordinates and full64-bit geometry LPARAM included. ActualpublishedGPU/UIstartup nowenters WM_SIZE1f43b62 andstops1c39340,proving the previously omitted notification matters. Evidenceboot/window-visible-geometry-shared.log +boot-visible-geometry-shared.log. Fullshow/focus/nonclient-paint/source stillpending; no bootreturn.

Rectangle-store1c39340 queued88147b3b4: actual16-byte copy then native flag getter and monitor-change routine, complete body/no skipped service. Existingcallback oracle extended100k overlapping RECT inputs/cache flag true and false with current-HWND NULL, completed singleton initialization and exact object/stack guards. Native nonnull monitor lookup still requires separately checked platform schema. Newactualmonitor adapter uses sole SDL display identity, rejects multiple displays; native48 realwindow calls prove primary/preservedLastError (probe COMPLETE/outer139 separate), shared numeric proof pending.

2026-10-04 03:09: window geometry now includes16 hidden/visible framed/popup sourcewindows and112 original default-position routes. Shared800749265 checks20 actualcreations/2 GPUpaints/112 geometry/273 DPIpointcalls/2401 guardedcontracts0. LogicalToPhysicalPointForPerMonitorDPI preserves guardedPOINT bytes at referenceDPI96 and returns1 onlywithin inclusiveactualouterbounds; non-unitDPI remains explicit. Native rectangle-store1c39340+monitor tail translatedwhole; originalcallback9e267b8531.7M surroundingobject/stack/globalchecks0, onlyearlymonitor-null oracleedge checked. Actual liveMonitorFromWindow routes actualsoleSDLdisplay, shared5810a111b48originalmonitorcalls/2497windowcontracts0. Multi-display remains required. Actual5810GPU/UIstartup prints NATIVE PAINT0 then explicitly stops at missingposted-message source; fullboot has NEVERreturned. Evidence boot/{window-visible-geometry,rectangle-store,window-monitor}-shared.log and boot-rectangle-store-shared.log.

Published139fe8f41 messagecheck66/0: original WM_CHAR TranslateMessage returns1, preserves whole48B input/guard/error/productionGPR/XMM/stack. Changed native --window-key-messages fixture observes fourcontrolled Shift/Caps combinations a/A/A/a; CHAR is queued with a newtime/point, not copied from KEY. MSG+c is indeterminatepadding, not aUnicode tag (varies0/5555 on sameUnicodewindow). Thecontrolled PostMessage/SetKeyboardState fixture is not physicalinput proof. Native keytranslation and original-clock mapping remain required. Renderer992ba28d9 nowretains originalX11key time/rootpoint across laterwarps; SDLprocessingtime is not Win32 MSG time. Windowcreation stillrequires nativeShow/focus/nonclient/erase lifecycle before initialSDLnotifications canbe acknowledged. Noempty-source parking substitute.

2026-10-04 03:18: published639c7ca4c Linux/WindowsPASS show/query stage. ActualUIwindow20creates/2GPUpaints/112geometry/273DPI/48monitor/10nativepuredefault routes/2567guardedcontracts0. Native explicitShow18 delivered before physicalshow; perwindowGetIcon0/1,UIstate129 andpalette30f have originalzero/preserveDEAD/geometry-style-focus unchanged. Existing installedclassicon retained; no perwindowSETICON occurred. Fullactivation/focus/nonclient/erase protocol remainsrequired. Native --window-create nowlogs scalarLP and realeraseDCrelationship(type3/windowSame1); native defaultprobe COMPLETE/outer139 separate. Evidence boot/window-show-query-shared.log and probe/window-lifecycle.out.

2026-10-04 04:05: TimeGetTime now consumes the required PlatformVideo nativeClock
on the UI executor. Renderer c2c896ea7 independently checked its actual X11
PropertyNotify roundtrip, available before any window. Published e6b753d80 passes
Linux/Windows and 2,649 window contracts: 20 actual creations, two real GPU paints,
112 geometry, 273 DPI, 48 monitor, ten default and ten character routes. Nine
pre-window clock brackets preserve production GPR/XMM/stack/LastError and verify
the actual unsigned timestamp lies between independent backend readings; unbound
calls reject. The removed fabricated uptime constant also fed the retained
protection RDTSC model; failed build 5150632b0 is preserved and that model's origin
is now named separately, without claiming real hardware timing. The compound
syntax/commit command was corrected to gate mutation on successful checks.

The physical-key Wine fixture still receives zero keyboard MSGs despite its
independent X11 observer seeing keys, so no Win32 posted-key clock conversion is
inferred. Published-library startup prints NATIVE PAINT 0, then stops at missing
posted-message source (boot-clock-shared.log). No empty source, fabricated events,
or boot-return claim. CPU3030 startup ordering audit found missing prefix/tail and
factory stores 30d8/30f4; canonical intelligence constructors remain world-owned.
Native registry-start aa52f0 and full group preparation aa5a60 are being translated
as the first dependency. Initial differential scope is ready groups/empty registry
and retained counter wraparound; cold allocation/sort paths remain unchecked.

2026-10-04 04:20: native startup registry aa52f0 and its complete aa5a60 preparation
closure published cbda20e71. The canonical test compares 100,000 retained pairs /
200,000 original registry calls / 500,000 guarded state checks, including 533,317
prepared-group visits and 33,333 counter wrap edges. Both original enum sort roots
abf290/abfde0 use the installed UCRT strcmp/memmove: 12,000 native roots / 36,000
pointer-order, record and caller-frame checks. Six thousand cold/warm preparation
pairs add 12,000 original roots / 36,000 group, member, allocation, TLS and frame
checks. Existing18a0/16b0 dispatch remains real; only its vf8 allocation service is
controlled, once per cold pair. Total224,000 original calls/572,000 checks/0.

The first sorting fixture permitted equal names for distinct records, which the
unmodified original rejects at abfc09. Unique generated identities fixed that
fixture without changing the port; first native trap/GDB logs remain. Static
registry cold-guard initialization, duplicate-name error behavior and actual
runtime allocator construction are outside this result.3030 itself remains
unwired, and its protected78e0 registration/core initialization ordering still
requires translation. No boot-return, live-world or Feel claim.

2026-10-04 04:45: canonical buffered-state query2a9ab0 published149624dfa,
shared Linux/Windows PASS. Original100k caller-owned TEB queries compare every
GPR/XMM, stack, TLS, selected raw byte and LastError directly and through the
required boot provider:600k checks/0. Legal initialized TLS only; the original
uninitialized638 trap remains. Wind20k updates, audio83140 zone updates and3053
entity updates all0 mismatches after dedup/regeneration. Audio now routes both
old duplicate query bodies to the existing wind closure; native/replay use the
actual scoped nativeTeb, not the wind-private default TEB. Physics/world owners
received wind::queryBufferedFlag(fullCPU); actual runtime binding remains theirs.
Evidence boot/buffered-flag-shared/{buffered-flag,wind,ambient-audio,ambient-entity}.log.
No fullboot or liveworld claim.

2026-10-04 04:57: live WinMM clock-domain probe disproves the TimeGetTime X11
assumption:32 actual timeGetTime/GetTickCount64 pairs fall about4987ms outside
X11 server brackets,64/160 differences. Independent CLOCK_MONOTONIC_RAW brackets
match all32 native pairs, while the existing production host yields32/160
failures. No epoch subtraction/guessed offset is applied. The renderer owner
ACKed narrow platform_window.h/vk_platform_window.cpp ownership04:55. Added
nativeUptime() using actual raw clock on Linux and unavailable elsewhere;
nativeClock still retains its original X11 event domain. Boot TimeGetTime now
consumes that distinct required uptime service. Canonical clock fixture32 pairs
uses independent raw POSIX brackets, actual WinMM DLL and LastError guards;
canonical window fixture retains nine production-IAT CPU/stack/error brackets.
Shared build/tests pending, not yet original-clock success.

First handshake failures were fixture readiness buffering: Wine's redirected
stdio did not flush the line-buffered marker until exit. Added explicit fflush,
retained handshake-incomplete/path-incomplete/readiness-buffered traces. Exact
live X11-domain failure stays probe/time-clock-*.x11-domain-fail; independent
raw-clock run stays probe/time-clock-*.raw-domain-before-fix. Original physical
posted-key/MSG conversion still unproved; this clock test creates no window and
sends no keys. No game lock taken or original game launched.

2026-10-04 05:08: native78e0 phase registration direct closure regenerated
whole after full scattered119-instruction entry read. Added14 registration
builders, core list helpers and existing hash helper through normal --follow;
20,277 generated lines added, two dispatch-order lines replaced. lift_boot.sh
check completes with no unsupported instruction/import. The phase retains its
original init/exit callback addresses as data; it does not run those domain
initializers or bypass3030 ordering. New canonical startup_registration fixture
compares process table, whole controlled heap, allocation/free order and caller
frame across cold/warm pairs, using actual18a0/18b0/18d0 dispatch and controlled
allocator vf8/vf10. Syntax passed; shared original execution pending. Native
feature29cb211 varies0/1; process table starts empty, not a recorded snapshot.
No fullboot/source-state integration claim.

2026-10-04 05:13: clock correction0e9e1fa4d Linux/Windows PASS. Canonical32 live
original WinMM/GetTickCount64 pairs and independent raw time +actual production
nativeUptime match160/160; host/native rc0 and originalCOMPLETE. ActualSDL
window20creates/2paints/2649contracts0, including nine uptime IAT brackets and
unbound rejection. X11 nativeClock API unchanged. Evidence boot/clock-domain-
published.log and window-uptime-published.log. Both failed X11-domain and
pre-correction raw-domain traces retained; no numeric epoch subtraction.

2026-10-04 05:19: registration3f28869e5 published Linux/Windows. First original
execution faults1565d3 following old pointerG29c7c50 from dump. Fixture had only
cleared first64B of its owned object and omitted its actual CRT constructor.
Native36e70 calls1561f0 with G29c7b10; complete29-ins ctor already in boot clears
+130/+138/+140 and allocates/initializes the native0x1400-byte phase table. Fixture
now runs that actual ctor in both original and boot paths before cold/warm78e0;
compares complete0x148-byte object plus guards and controlled heap. No translation
changed. First SIGSEGV/GDB retained boot/startup-registration-{shared,gdb}.log.
Shared corrected test pending; no phase-state/startup success claim.

2026-10-04 05:36: constructed registration fixture99377f3cc reaches second
original prerequisite: aa4680 calls metadata hash callback at G41518b0+28, still
holding old process VA6ffff7743e60. GDB/SEGV retained in boot/startup-registration-
constructed-{shared,gdb}.log. Existing native aa2f70 installs that callback and
its bucket state through its actual allocator vf12; no callback replacement or
translated body changed. Fixture now executes aa2f70 cold+warm and actual1561f0
before cold+warm78e0 in both paths, binds native installed UCRT memset at its
original IAT51223cc, and compares complete metadata/guard/phase object/1MiB
heap/ordered allocator services/cursor/caller frame. Development fixture-only
link against published99377f3cc libs passes1000 pairs/5000 original roots/7000
checks0 with591000 allocator service calls. Canonical publication remains
pending. This proves neither3030 orchestration nor full boot return.

2026-10-04 05:39: corrected fixture03adf9af8 merged97ae74522 Linux/Windows.
Canonical startup_registration1000 initialized cold/warm pairs/5000 original
roots/7000 metadata-state-heap-order-caller checks0,591000 allocator services;
startup_registry retains224k original calls/572k checks0. CTest2/2PASS3.72s,
authoritative boot/startup-registration-initialized-shared.log. No domain init
callbacks were invoked;78e0 registers their addresses as data. Full3030 and
complete CPU/window/posted-message startup remain incomplete.

World protected reuse audit: d90a30/d8c8c0/f64070 plus all9/3/3 emulator candidate
continuations are absent as boot dispatcher entries or internal labels. Their
first guard-call targets1bde755/3c36f6/1822b16 are absent too. Ordinary4c1c0 and
e2f040 already translated+dispatchable, handed off for fullCPU reuse; ee63f0 is
absent. Static function_insns yields8/19/722 instructions, not complete protected
execution. Artifact boot/world-protected-boot-reuse.json; world retains domain
closures and I retain boot recipe/caller. No duplicate guard code added.

2026-10-04 06:03: requested physics math exports reuse actual ambient bodies
f1df37d0::a859e0/a85280 and fa31ea0::a9ccc0, no copied arithmetic. Original
fixture uncovered missing CRT setup (old process pointer, then missing imports,
then actual GS self); all crash/GDB traces retained. Reused existing gd::load_images
and thread_setup. Correct original then exposes a real curve CPU/stack gap at
case7: legacy sinf/powf boundary only retains scalar output. FullCPU leaf now
requires AmbientMathServices at those actual9 CALL sites, with real return slot
and entryRSP; unbound stops. Existing audio path preserves prior scalar service
and CALL-slot write. No production DLL execution or default fullCPU math answer.

Extended existing boot_callback_test instead of creating another fixture.
Original curve/ramp returns are patched individually (two ramp exits overlap
14-byte hooks);50k cases each path, four FTZ/DAZ modes,16 curve kinds/nulls,
retained ramps/time/flags/special floats. Native original and direct+actualboot
fullCPU paths compare every register and whole stack/object/table; CRT oracle
service runs installed code only in tests and retains its actual CPU/stack
outputs. Development shared-library link passes150k roots/900001checks0,
45000 required originalCRT service calls +unbound rejection; existing1.7M callback
checks0 retained. Native/portable shared publication and audio regressions next.

2026-10-04 06:12: ambient math d65c5cd7c published808464123 Linux/Windows.
Shared boot_callback native+portable each150k original roots/900001 wholeCPU-
stack-object comparisons0,45000 actual installed CRT oracle calls; unbound
fullCPU math rejects. Existing1.7M callback checks0 each, buffered100k/600k0,
audio83140 zone updates/entity3053 updates retained. CTest5/5PASS5.94s;
authoritative boot/ambient-math-shared.log. Production CRT provider remains
required; no production DLL execution, audio-host math replacement or fullboot.

2026-10-04 06:19: startup phase executor156e00 whole91-instruction entry
translated through existing boot recipe. Its stream collectorac30e0/ac27b0,
debug pump12f8e0 and callback pollce16b0 remain required fullCPU providers at
actual CALL entry; missing provider rejects. Native phase chains, group count
caching, index bounds, callback order and manager counter wrap/reloads retained.
New canonical startup_phase fixture varies legal phase/group/record tables and
compares retained original caller CPU/stack/state/order with controlled external
services, including service counter/table writes and global manager replacement.
No runtime domain initializer,3030 order or boot-return claim. Generation adds
255 body lines plus provenance/dispatch; shared original check pending.

2026-10-04 06:33: native phase156e00 publishedbba2943f5 first original run
rejected a fixture context assertion:156efb LEA is42fa028, not4308030.
Original body and translation unchanged. Initial SIGABRT/GDB retained in
boot/startup-phase-{shared,gdb}.log. Corrected fixture c04c974c1 published
d9235b1f0 Linux/Windows;60k retained original roots/240001 completeCPU-stack-
state-order checks0,354237 required service calls/native return slots,54157
domain callbacks,43770 flushes and5507 manager replacements. Three canonical
startup CTests PASS9.37s; registry224k/572k and registration5000/7000 retained.
Missing fullCPU services reject; no3030 orchestration or fullboot return.
Authoritative boot/startup-phase-corrected-shared.log.

Optional registration schema published28bbeadbb exposes actual metadata/
constructor/registration phase lists. First dump taken after the second78e0
call revealed232 entries and duplicated group contents: native registration
appends group indices on each call (entry table stays232). This is valid retained
fixture behavior but not startup's
single registration. Moved optional dump after FIRST78e0 and labeled callcount1;
cold/warm differential test itself remains unchanged. Original twice-registered
schema retained as startup-phase-schema-warm.json; corrected shared dump next.

Complete ordinary3030 source read:6ebec0 21ins atomic list registration,
4d9a80/cf1650 7ins poll registration,fe60f0 2ins reset,ff0080 7ins ctor,
ff0040 2ins singleton placement. Added roots through normal recipe, no domain
initializer invocation. Existing startup_phase fixture expanded to350k original
leaf entries/1.4M guarded wholeCPU-stack-fields-object checks, including retained
linking, already-owned/null/disabled/wrap edges and constructor-to-caller-stack
aliases. Syntax passed; shared source check pending. No guessed phase ordering.

2026-10-04 06:41: ordinary helpersb1c1704f4 published800fcc50e Linux/Windows.
Canonical three startup CTests PASS9.60s;350k original leaves/1.4M completeCPU-
stack-fields-object checks0, retained phase60k/2400010, registry224k/572k0
and registration5000/7000 remain0. No primitive/domain body copied; original
atomic CMPXCHG list ownership, cached fields and caller-stack aliases exercised.
Evidence boot/startup-ordinary-shared.log.

Actual single-registration schema from published original fixture:
232 entries, ordered phases1/2/4/8/16; group lengths respectively
[57,11,20]/[31]/[29,2]/[5,84,18]/[3]. Every scheduled index is valid. Both
feature29cb211=0/1 samples match; this controlled field variation does not
claim all startup configuration paths. Native second registration duplicates
group indices, not entry table; first/warm schemas retained distinctly.
Domain membership handoff:c4f210 phases2/8,d90a30 phases2/4,d8c8c0 phases4/8,
f64070 phase8,e1f230 phases2/4,f2f4a0 phase2,10478d0 phases2/8. Source-only
callback RVAs/order schema, no init callback execution/snapshot runtime seed.
Artifacts boot/startup-phase-schema.json and startup-phase-schema-cold.log.

2026-10-04 07:10: packed-key a9b510 already canonical boot body; new original
fixture published d4f4c0587 Linux/Windows, native+portable each100k roots/400k
wholeCPU-stack-table-object checks0;20448 hits,35065 null/empty/negative edges,
50000 table/output aliases. Five retained callback/buffered/audio/entity CTests
PASS11.30s. ABI is RCX pointer-to-packed-table,RDX outputDWORD,R8d unsigned key;
RAX remains output pointer. No copied body or physics scalar ABI substitute.
Evidence boot/packed-key-shared.log.

Actual GUI physical-key probe now finishes under reference gamescope WM after
-mwindows removes competing conhost. Both native probe/owned-focus observer
COMPLETE/rc0; outer gamescope teardown139 remains separate. Six key MSGs match
six X11 events by type/rootpoint;three extra unpaired X11 releases retained,
not silently paired. Three native mouse-move MSGs retained. Successful actual
window Peeks preserve DEAD LastError, original48B padding/tail copied; native
GetMessageTime equals MSG.time. Events were462..487ms old at retrieval. X11
minusWin32 timestamp5090ms only in this capture; it is NOT a production offset
or clock provider. Runtime posted source/clock conversion remain unbound; no
boot retry/return. Artifacts probe/key-clock-correspondence.json +raw capture
window-key-clock.out/key-clock-observer.out/key-clock-gui-unfiltered.launch.log.

Physics requests canonical a91950 fullCPU retain helper. Exposed unchanged
existing body through AmbientRegisters; actual offset+50, not guessed+8.
Lifter LOCK INC/DEC now emits one portable mutex-serialized unsigned RMW,
including unaligned storage, preserving existing flags from the prior value.
Canonical1df37d0 recipe regenerated only its two lock leaves; source syntax
PASS. Extended existing callback oracle300k retained roots/direct+hosted CPU,
stack/object,overflow and caller-stack aliases, plus8-worker native/ported
200k increments each. Shared numerical check pending; no atomic/boot claim yet.

2026-10-04 07:15: complete stream array insertionac2d70(227ins) added through
existing boot recipe; collector phase boundaries remain mandatory. Existing
18b0/16b0/18d0 TLS/allocator bodies reused, no heap leaf copies. Canonical
startup_phase fixture now60k retained original insertions/fullCPU+8192B stack+
64B header+16KiB heap+allocation order, grow/in-place prefix/suffix SIMD paths,
source/header/stack aliases. Controlled native allocator vtable only in oracle,
actual CALL return slots preserved by fullCPU provider. Original count/capacity
legal, null storage onlycapacity0; caller TEB/TLS restored before later checks.
Generator complete2159902lines; existing LOCK INC/DEC sites also regenerated
from newly committed portable emitter. Source syntax/shared numerical pending.

2026-10-04 07:26: canonical sound retain986cd50f4 publishede2da58a93
Linux/Windows. Native+portable each300k retained original roots/1,800,001
CPU-stack-object checks0,50k caller-stack aliases,8-worker/200k native/ported
increments each. Six callback/buffered/atomic128/audio/entity CTests PASS10.60s.
Physics owner received retainSound API and will compose its actual queue calls.
No production audio/boot claim; boot/atomic-ref-shared.log.

Stream insertion97d250583 published95b00726e Linux/Windows. Original60k
retained roots/300k wholeCPU-stack-header-16KiBheap-order checks0;9335grows/
30k value-source aliases/18655 required allocator calls. Actual18b0/16b0/18d0
bodies and TLS/vtable dispatch reused. Seven boot CTests PASS16.14s, phase/
registry/registration/callbacks retained. Entire canonical boot regeneration
now210 locked INC/DEC sites from the one portable helper(194DWORD/12WORD/
2BYTE/2QWORD); no claim each site executed. Collector bodies/platform-message
source/full3030 startup stillrequired; boot/array-insert-shared.log.

Native clock conversion source read in installed GE-Proton11-3 winex11.so:
EVENT_x11_time_to_win32_time1d380(size93),adjust.1 DWORD76b68,
NtGetTickCount GOT758c8. Portable WindowMessageClock preserves coldzero,
firstnonzero calibration,32bitwrap/unsigned ordering and native<=9999 future
recalibration. It requires actual event time and actualuptime,not hard-coded
5090ms or retrieval timestamp. OriginalELF-only clock fixture maps installed
segments and binds this one controlled clock import; production never executes
ELF or has an executable dependency. Extended existing boot_clock_test with
500k retained original calls/result-state-guard comparisons; syntaxPASS,
shared verdict pending. Physical live source/initial event order stillunbound.

2026-10-04 07:48: WindowMessageClock published2e0a86e60 Linux/Windows;
original installed GE-Proton11-3 winex11.so EVENT_x11_time_to_win32_time
retained500k calls/1M return+adjustment+guard checks0. Native ELF only in oracle,
NtGetTickCount controlled once per call;52382zero/76194cold/260065future/
147184adjusted edges. One CTestPASS0.02s. Production actual eventclock/sample/
first-event ordering remainsrequired; no hardcoded5090ms, no boot retry/return.
Evidence boot/message-clock-conversion-shared.log.

Stream collectorsac30e0/ac27b0 whole174/350ins regenerated via canonical boot
recipe. Required phase callbacks now default to these same bodies while old
phase terminal-service oracle deliberately binds controlled collectors; no
production controlled collector. Recursive ready-drain uses the same native
body, checked ac2d70 +actual18b0/18d0/TLS +memoryhelper reused. New canonical
stream_collectors oracle intended60k retained roots, fullCPU+16KiBstack+64KiB
heap+manager+TLS+globalguards+execution/free order; only allocator/task vtables
controlled. Native DebugInfo0 lock branch, worker0/allready for blocking drain
remain bounded; real lock/wait services not proved by this fixture. Numerical
shared proof pending, no actual startup/streaming or boot-return claim.

2026-10-04 07:56: first shared984479667 collector proof60k/420k0 passes3.80s,
but old startup_phase final guard SEGV. GDB proves all retained phase comparisons
finished; final guard removed ALL service providers and then called newly
available actualac27b0 on deliberately random/uninitialized controlled-manager
storage, without a process context. Corrected ONLY this fixture: keep controlled
collectors and unbind remaining mandatory debug12f8e0 on explicit phase13/group.
All9508 prior generatedbody hashes exact; two newcollector bodies only.
First17.12s suite/GDB retained in boot/stream-collectors-shared.log and
stream-phase-first-fault.log. Corrected shared check next; no port/guard bypass.

2026-10-04 08:01: corrected collector+phase suite publishedd893708a9
Linux/Windows+2/2PASS10.41s. Actualcollectors60k/420k wholeCPU-stack-manager-
heap-TLS-global-order0;28232nested/437934queued/4620busyguarded;
72344allocator/661100execution/1178896destruction/1452002free calls across
bothsides. Native manager lockDebugInfo0 +worker0 blocking fixture scope
retained, real OS lock/wait composition open. Phase60k/2400010,ordinary
350k/1.4M0,array60k/300k0 unchanged; mandatorydebug unbound rejection passes.
All9508 existing generatedbody hashes identical. Source/CPU proof only,
no boot-return or live streaming claim. boot/stream-collectors-corrected-shared.log.

Startup timing pollce16b0 full19ins nowcanonicaldefaultbody in boot recipe;
existing12c8a0 QPC wrapper reused. Original controlled QPCleaf matches current
import ABI only in test; production uses borrowed TimerHost, callback remains
actualregistered code. Existingphase oracle extended150k retained roots with
fullCPU/stack/context/counterguard/callback-resampling order across4FTZ/DAZ
modes. Native multiplier+threshold installed bytes untouched. SyntaxPASS;
shared numerical pending. Original callback+QPC state after polling must match,
no dt/framecounter substitute.

2026-10-04 08:14: startup poll31e5d9004 publishedc690ed1ef Linux/Windows;
sharedphase+collectors2/2PASS16.45s. Poll150k retained roots/750k fullCPU-
stack-object-counterguards0;156660actualQPCqueries/6660registeredcallbacks.
Collectors60k/420k0 retained. boot/startup-poll-shared.log. No boot return.

Narrow platform mouse metadata transfer ACK engine-render08:02. Existing SDL
native hook now correlates core/XI2 absolute motion/buttons/wheel with original
server timestamp+root point, copying live XI2 cookie before SDL frees it. Strict
window/kind/button/local-coordinate checks; relative, fractional-root and
synthetic producer provenance unavailable. Existing key/clock/UI executor
semantics retained. Source reviewed against installed SDL3.4.16 release X11+
mouse handlers; no engine X11/Xi link dependency added. Ownboot window_events
fixture observes real XTest requests on independent XI2 connection, delays UI
pump then changes pointer twice; UI/worker synthetic +actual relative negatives.
Syntax only at commit; numerical shared proof +existing rendererwindow regression
pending. Actual native guest MSG conversion/postedsource remain required.

Mouse shared1fd6f8c7c existingwindow regression passes:6presented566784RGB +
6paint589824RGB0,27clockbrackets/key/executor negatives intact. Viewed
boot/mouse-window/sheet.png:colour fields+whiteUI,nocharacter. FIRSTnewfixture
fails independentobserver, pinnedGDBunsymbolized. Addedfailure-specific source
records only;shared79d8fd1f2 proves exact missing XI_ButtonRelease1 atlocal19,31,
zeroobserverevents after first down metadata passed. SDLautomaticcapture holds
pointergrab for down→up so separate nonraw observer loses release. Fixture
now explicitlydisables automaticcapture; actualcapture service test unchanged,
production metadata unchanged. Native captured-event provenance remains outside
this independentpaired fixture. Firstlogs retained; changedfixture proof pending.

Observerfixture7de1c205f still misses same buttonrelease with autoCapture0;
first causal claim was incomplete: server implicitmaster grab persists independent
ofSDLcapture. Installed SDL XI2handler receives source-device events duringthat
grab. Primary SDL commit0fc9db9b82c318b44562778cd4709e9638a57087 documents
source-device delivery independent ofmastergrab. Observer nowselectsXIAllDevices
rather thanmasteronly; restoresactualdefault autoCapture. No runtime edits.
All failurelogs preserved. Numerical sharedproof follows changedfixture.

Mouseobserver ae929c1fd still lacks release: XIAllDevices selection doesnot
bypass SDL/server grab on this actual Xvfb. Retained same failure; no unchanged
retry. Added independentXRECORD corepacket observer (libXtst alreadylinked):
actual delivered packet time/root/local points, no statequery inference or grab
competition. XI2 selection remains for ungrabbed events. Original grabbed
packets expose the exact same event to independentserverinstrumentation.
XRecordProcessReplies is bounded/nonblocking per officialrecordlib; callback
reads native-order32B Xproto events and leaves unsupported/swapped packets out.
Syntaxinitialclosurecast corrected; sharedproof pending, runtimeunchanged.

2026-10-04 08:35: platformmouse proofca3d9c112 Linux/WindowsPASS:
88 actual motion/button/wheel roots/264 independent native time/root/clock
checks0;all88 pre-routing RECORD coredevice packets. Original source survives
25ms UI delay and two later pointermoves;8UI/worker synthetic +1 actual relative
movement remainunavailable. Defaultcapture restored. InstalledXvfb RECORD
reportsfixed32B forGenericEvent, so failedXGEheader proofretained; finalfixture
uses actualcoredevice events beforegrab routing, root/time copieddirectly.
Localfixturecoords derivedfromfixedindependentlyobserved windoworigin; neither
runtime norreference substituteslaterpointerqueries. Allfailurelogs kept.

Backend+header fingerprints1fd6f8c7c/ca3d9c112 identical; existingwindowproof
12frames1.156608M RGB0 +clock/key/executor/capture/icon lifetime retained.
Viewed boot/mouse-window/sheet.png colourfields+whiteUI/nocharacter. Evidence
mouse-observer-device-records-shared.log. No MSGproducer/fullbootreturn claim.
Engine-render receivesactualWindowEvent.native withclockX11ServerMilliseconds,
originaluint32time/int32rootpoint; unavailableabsent onsynthetic/rawrelative/
fractionalroot/otherbackend. NativeWindowsconversion/owner/messageproduction
isboot-owned and remainsopen. Nextnative non-keymouse Translate/Dispatch.

2026-10-04 08:43: original installeduser32 --window-mouse-messages COMPLETE,
90 controlled actualposted MSG cases(all15 mousekinds0x200..20e ×6 raw64bit
wparam/lparam pairs). Translate0 preservesLastError/input;customWndProc xor
return/callorder full64 preserved; threadHWND0 returns0, deadwindow0/error1400.
Probe uses separatecallback so old app/character fixtures unchanged. Existing
installedicon+manifest resources linked into ownscratch probe. GUIwrapper139
AFTERnativeCOMPLETE retainedseparately; no GTA/MSM2 game/capture/hook involved.
Nativecontrolledposts areAPIproof, not physicaltimestamp/root ingress.

CanonicalhostTranslate/Dispatch nowpermitonly measuredmouse kinds alongside
existingapp/WM_CHAR; otherkeyboard/system/timer/paint cases remainrequired.
Existingwindow_create oracle accepts exact90-case reference +20actualSDLwindow
lifetimes; whole80B guard,actualCallbackRegisters/XMM/stack/LastError +callback
count/thread/deadwindow checks. Source syntaxPASS;2preexisting missing-field
warnings unchanged. Numericalsharedproof pending. Full actual event→MSG
producer/lifecycle/firstclockinit remainopen, bootNEVERreturned.

2026-10-04 08:46: mouse MSG5af803b71 published84f14e57b Linux/Windows;
sharedWindowCreate20actual windows/4635production contracts0 withallold112
geometry/273DPI/48monitor/10default/10character routesretained. 542 newmouse
imports(all15kind×6raw64bit pairs ×Translate/liveDispatch/threadDispatch +
2deadwindow checks);whole80B guard/CPU/XMM/stack/LastError/callorder0. Original
user32 controlledposts retained, actualprovider/callbackowner supplied bysame
existingNativeWindow; no event→MSG source or keyboard/focus guess. Evidence
boot/mouse-msg-shared.log +probe/window-mouse-messages.out. OriginalouterGUI139
separateAFTERCOMPLETE. Expandedpreviousplatformsheet toall12presented+paint
frames andviewed:colourfields+whiteUI,thenblack/solidbrushes,nocharacter.

Cleanup: successful88/88 source records allcamefromRECORD, so removedunused
XI2 observer anditsXi linkdependency in SAMEreplacementcommit. Runtimebackend
stillhandlesactualXI2 cookies; testnowonepre-routingserver-record observer.
Changedfixture syntax/sharedproof next;existingbackend/API proofs unchanged.

2026-10-04 09:06: explicit vehicle callback override8591dff30 published
1e90ebfdd612fb953cde578ba8f51e89749e21bc Linux/Windows. setCallbackOverride
accepts only original image VAs162d430/162d380; runCallback selects that retained
provider before its known boot copy. Ordinary setExternalCallback stays fallback
only. Direct internal generated calls are unchanged, not intercepted by this API.
Shared callback native/portable fixtures each6144 API calls/18432 wholeCPU-stack-
object checks/0; eight parallel workers, nested existing1082320 dispatch,10
invalid/duplicate/active-removal/exception guards. Ordinary provider on known
1c39f90 never runs during100k original-body comparisons. Exact DD/native body
proof belongs to vehicle-runtime, not this controlled ownership fixture.
Callback native/portable +startup_phase+stream_collectors4/4 PASS12.90s; prior
1.7M native callback roots per fixture/300k retained sound/350k ordinary/60k
array/150k poll/60k phase/60k collectors retained, all0differences.
Evidence data/scratch/engine-ambient/boot/callback-overrides-shared.log.
No boot-return/frameStack or actual vehicle integration claim.

2026-10-04 09:15: startupdebug12f8e0/12f6e0/12f930/12f620 full397
instructions translated in canonicalboot tree;9511 existingfunction bodies
byte-identical, only4 added. Eight register-held API calls retain actualCALL
returnslots explicitly; same existing Wait/Semaphore/critical/QPC services.
StartupCPU default now calls actualdebug closure; controlledphase oracle may
still bind its measured boundary first. No realworker/handle creation implied.
Enqueue fixture composes50 originalinstructions with32-entry full/wrap/repeated
head/slot/source aliases andactualregistered boot semaphore on runtime side.
NativeReleaseSemaphore fixture onlycontrolled ABI(no originalOS claim). Full
CPU/stack/header/source/semantics sharedverdict pending. Existingphase guard
now removes dynamicdomain target, rejects in isolated child withoutcoredump;
oldunbound-debug negative expired asdebug got a defaultbody. Whole drain/barrier
root differential coverage pending; not verified.

2026-10-04 09:22: debug closurecd5f3190b published70d95418a
Linux/Windows; callback/nativeportable+phase+collectors4/4 PASS12.55s.
Enqueue30k retainedoriginal roots/150k wholeCPU-stack-owner-message-semaphore
checks0;13332appends/16668full/416wraps/24000sourcealiases. Runtime actual
registeredsemaphore; nativeRelease boundary controlled. Missingdomain570f000
rejects atoriginal156ed9 inisolatedchild(no core), priorphase240001 checks0.
Full drain/barrier originalroot fixture nowWIP in samephase oracle: controlled
OS/callback ABIs, warmcurrentTLS, actualruntime semaphore/event/criticalservice;
worker0..32messages, ringindices, flag2/4 packetedges, callbackremoval, task
wait/refcounts andbarrier0/1 gates. Source syntaxPASS; sharedverdict pending.
No actualworkercreate/input/lifecycle/full3030/boot-return claim.

2026-10-04 09:27: original debugdrain/barrier/wrapper oraclefbcd66049
published076a84c88 Linux/Windows+4CTest12.41sPASS. 12000 original roots/442486
wholeCPU-stack-global-list-task-TLS-clock-order+handle checks0;47462callback
calls/41573waits/23717releases/6502activebarriers/2400removalcases. Existing
30k enqueue150k0 andallphase/callback/collector proofsretained. Native APIs
and taskcallbacks controlled onlyoracle; productionusesregistered handles/
existing critical/QPC services. Correctedfixturebeforelaunch tooneprocess
andretainedTimerHost; repeatedhost::init leavesextra ready processguests and
isinvalid forPAUSE scheduling. No runtime schedulingchange.

Native initializer sourceaudit foundactualcreator: C++initializer145760
(768ins) alreadytranslated. At145f1e it calls12e880 on2e1dc60: setsbarrier
flags+1f0/+1f2=0; createsfourzero-count semaphore handles+28/+30/+38/+40,
max0x7fff; lock+1c8 initialized1000spincount. At145f70..14600f fills32queue
slotswith24835e0/type1, initializes lock2e1e080, createszero-count/max0x7fff
semaphore2e1e0b8, zeroescount/head/tail. Constructor12e880full56ins already
canonical;12e9a0 six-ins queue teardown closessem/deleteslock. Barrier+10/18/
20 andenableflags requireactual registration/worker lifecycle; do not setflags
or injectreadywaits inproduction fromthefixture. 12eb00 isdispatch/control,
notthisconstructor. Nextworld requested4f92a0 native line-read service.

## 2026-10-04 09:48 — native file line service for population schedules

84c90a99c merged d710b4ddc; Linux/Windows shared builds pass. Added canonical
4f92a0 only: all 9,515 prior generated function bodies are byte-identical
(file-line-body-audit.json). Full original wrapper 49 instructions, existing
103bd0 48, refill 1037e0 107, tell 103ad0 3 and device-size 101460 6 were read
before editing. No copied file parser or replacement stream. Population owner
uses runCallback with its actual device-owned file; its schedule parser remains
in its own unit. Existing 4f8450 open and 4f85d0 close stay canonical.

boot_file_lines_test compares 54,000 retained original wrapper/byte-reader/refill
roots and 486,000 complete CPU, 16KiB stack, file, device, buffer, backing data,
output, cursor and callback order checks: zero differences. 143 output aliases,
28,560 zero results, 343 negative results; both sides perform 244,018 reads,
19,192 size calls, 1,042 pending writes/flushes, 92,664 trace callbacks, 64,600 EOF
reads and 1,930 injected errors. Native UCRT memcpy and original readers remain
unpatched; required device leaf services are controlled, retaining native ABI
spills/volatile outputs on both sides. No installed-data or boot-return claim.

Five shared tests pass in 13.74s: native/portable callback fixtures,
startup_phase, stream_collectors and file_lines. Evidence:
data/scratch/engine-ambient/boot/file-lines-shared.log.
The next claim is same-packet mouse button/modifier metadata, transferred by
engine-render at09:46; touch only platform_window header/backend and existing
window_events observer. Voxel/device edits remain renderer-owned.

## 2026-10-04 10:12 — same-packet pointer metadata

Renderer transferred the narrow platform_window header/backend/window_events
observer at09:46. d5d2ffde4 published736611831, Linux/Windows pass:88 actual X11
RECORD events/528 independent timestamp/root/clock/modifier/button/known-mask
checks, zero differences. Delay25ms; actual Shift/Control/middle-button releases
and two later moves precede SDL pumping. UI/worker synthetic8 +relative1 retain
metadata absence. Runtime never samples later pointer/modifier state.

Higher XI2 field proof remains open. Follow-up8db10e4cf onffee3417c failed in
RECORD collection; official libXtst1.2.5 XRecord.c reports every nonreply as32B.
46f8f579d oncaf10f818 joins advertised same-client fragments but still has no
correlated delivered XI2 state prefix. GDB binary has no debug locals; no runtime
conclusion from it. Removed the unavailable follow-up inafd2f91d6 (601562b56).
Header/backend/observer git blobs exactly match passing736611831; restored actual
X11 check passes88/528 again. Both failed logs and source audit retained. No
fallback, tolerance, padding mask or unknown-button fabrication was added.

Evidence: boot/mouse-packet-{shared,xi2-shared,xi2-fragments-shared,
restored-shared}.log plus libXtst-Record.c (official1.2.5 release source).
Window backend ownership returns to engine-render. Actual posted input producer,
first clock mapping and activation/erase lifecycle are still required; boot has
never returned. Next own useful task: native physical mouse→MSG clock/state
probe in the isolated SDK prefix, not a GTA/MSM2 recording or capture hook.

## 2026-10-04 10:22 — actual mouse/MSG protocol in the SDK prefix

Added --window-mouse-clock to owned wine_probe.c. Physical XTest input in own
Xvfb and isolated probe/umu prefix; native popup, focus/activation and ordinary
DefWindowProc. No PostMessage/SetKeyboardState, game/harness hooks or game lock.
Independent scratch mouse-clock-observer records actual core packets before
routing and supplies left/middle/right/wheel4/5/Xbuttons8/9 plus Shift/Control.
Actual mouse actions71/packets71, native messages55 (eight wheel releases and
physical modifier keys do not produce mouse MSGs). Seven fields per native MSG,
385 checks0: IDs,64-bit WPARAM/LPARAM, global point, HWND ownership, preserved
DEADBEEF LastError and GetMessageTime. Client origin40,50; wheel LPARAM is screen,
others client. Native after-edge MK state, wheel signed120 and highword Xbutton
identities agree exactly with the actual action sequence/core packet fields.
Higher pre-packet bits remain separately unproved by the earlier XI2 observer.

All55 clock offsets are exactly5264ms for this run; not a production constant.
Actual first converter call occurs before readiness or at a prior event, so this
corpus does not establish first-event ordering. No runtime source/time policy
changed. Both native SDK and observer COMPLETE/rc0. Evidence in probe:
window-mouse-clock.out,mouse-clock-observer.out,mouse-clock-correspondence.json.
Run wrapper/observer under scratch mouse-clock-run.py/cpp. First launch stopped
before observer because its compilation lacked<cstdint>; fixed include and
compiled before one actual input run. Missing-observer logs retained separately.
No further unchanged runs required; next useful extension is actual keyboard
+Translate result after this mouse activation, using the same native window.

## 2026-10-04 10:52 — protected population-cycle entry WIP

World transferred canonical guard/platform-read support only; its checked
5906b63 controller remains world-owned. Read the complete780-instruction taken
cold guard and573 added retained-path instructions.32 controlled Unicorn source
entries retained full image guard state within4-call chains, both RSP alignments,
RCX4/8, advancing shared time and supplied RDTSC. All reached5906b63 with original
RSP/RCX;1350 distinct instruction starts,124 image-write bytes,8 RDTSC calls.
The initial100k step bound truncated a legitimate retained decode loop; expanded
3M bound completed(max356976). Original bytes at54fac..54fae self-change the
RDTSC location within its4-byte slot, preserving its operation; native oracle
controls either instruction address without changing guard code.

New protection.h/cpp/inc +lift_protection.sh/protection.executed expose the actual
d8c8c0 entry, with required cached SystemTime.LowPart/RDTSC/controller providers.
No whole-boot regeneration/default lifter change. Guard-stack opt-in preserves
native fake-jump stack writes; unseen paths stop. Native+portable test prepared:
original guards unpatched, actual5906b63 boundary captured, original clock reads
provided by SIGSEGV/RDTSC fault service.256 entries, retained image/16KiB stack,
all GPR/XMM and whole-image/clock/continuation comparison. Numerical verdict is
pending; syntax passes for native+portable. No boot-return/platform producer claim.

Isolated installed OS512 shared-page samples completed;34 updates, repeated
highwords/LastError512/0, fresh API lag up to16.0497ms. Launcher124 after native
COMPLETE retained; no unchanged retry. No game/harness/capture hooks. Evidence
probe/shared-time-{launch.log,audit.json},shared-system-time.out.

First shared e12d2d017 native+portable trials fail atcase0: fullCPU exact, stack/
image/RDTSC count differ; four existing boot tests pass12.42s. Cause1: original
mapped54fac bytes48230424 are self-decrypted beforeexecution into90900f31 or
0f319090. Generic static decoder emitted the encrypted AND, omitting RDTSC.
Owned generator is now lift_protection.py: validates the four original bytes,
changes only its private decoder image toNOPNOP/RDTSC, with runtime checking
of either actual decrypted layout before required timestamp read. Original
oracle guard code remains unpatched. Cause2: SIGSEGV clock handler used guest
stack; alternate signal stack prevents unrelated Linux signal-frame writes.
The full16KiB/whole-image comparison remains unchanged. Two syntax checks pass;
changed-source shared rerun pending; failed protection-shared.log retained.

Corrected606ba9092 published7c944d915 Linux/Windows PASS. Native+portable
boot_protection tests2/2 PASS8.36s: each256 actualguard entries/192retained/1539
wholeCPU-16KiBStack-wholeImage-clock-continuation checks0;64RDTSC+64shared-time
reads+256actual5906b63 targets. Three absent-provider guards reject. No comparison
bytes excluded; original guard code unpatched, only its clock reads controlled.
Existing4 boot regressions passed onprior e12; no unrelated rerun. World/API
and renderer hardware schema handedoff. Actual shared clock cadence/TSC/runtime
controller binding remainrequired, boot hasNEVERreturned. Evidence
boot/protection-corrected-shared.log; failedlog kept.


### Physical keys and character translation (2026-10-04 11:14)

The installed user32 `wine_probe --window-input-clock` uses the same successful
physical activating click as the mouse probe, then ordinary XTest letter,
Return, Shift and Control edges. An independent RECORD connection captures the
original core packets before the user32 pump. Both processes finish rc0. No
PostMessage, keyboard-state injection, focus override, game or hook is used.

The run has33 actual packets and34 key-range MSGs:13 KEYDOWN,13 KEYUP and8 CHAR.
All26 physical edges match virtual key, scan/transition LPARAM, root POINT,
window, LastError and GetMessageTime. All34 TranslateMessage calls return1,
preserve LastError and the entire original48-byte input. Together these318
checks have zero differences. This does not extend the observed contract to
unrecorded key/layout/system messages.

Actual characters are a/A/Ctrl-A, Return13/Ctrl-Return10 and b; Shift+Control+
Return emits none in this corpus. CHAR keeps the source scan/POINT but obtains
a later queue timestamp,4..10ms after its KEYDOWN; copying the physical timestamp
would be wrong. Physical key timestamps have one observed5295ms X11/native
clock offset, distinct from the prior mouse run's5264ms. Neither offset is a
runtime constant or proof of the first clock anchor. The second held-B down
was suppressed by X11 (34 actions/33 packets), so no repeat-message claim follows.

Evidence: probe/input-clock-{run.log,observer.out,correspondence.json},
window-input-clock.out. Actual first-clock/input/layout/lifecycle producers and
runtime key translation are still required; startup has never returned.

The guard's hardware fault fixture is shared in tests/boot/protection_clock.h:
protection_test::{nativeBase,stamp,low,nativeTicks,nativeShared,ClockSignals::run}.
It controls only original RDTSC/shared-time reads on an alternate signal stack.
Shared01f849e4f native/portable2/2 pass9.07s, retaining all256 entries/192 retained/
1539 fullCPU-stack-image-clock comparisons0 per side. This is a test helper,
not a physical runtime clock provider.


2026-10-04 11:44 — shared clock CPU proof:826d0cb89→898c63063, complete536B writer+
117B counter,20k original/15kretained/80,001 wholeELF-page-service-order checks0;
178,633 observed native stores,6,211 TZ/3,801 DST,allthree monotonic paths +4k
no-page. Generic native ELF mapper factored from existingclock oracle;500k
conversion/1M0 unchanged. Cold sentinels bias65535/year−1 corrected6d44→ea63,
80,002checks0,1/1PASS1.10s. Platform32ACK adds actualwall/sec-usec andmonotonic/
sec-nsec getters only; existingwindow/observer code preserved. New realcache
source1a183 queued,watcher20582 active. Physicalcounter6102 queued behindit;
removes3GHz/+100read stand-in,addsindependent1024bootcounter brackets. Do not
claim positiveOS binding until saved watcherlog. Fullboot hasNEVERreturned.

Actualsource1a1830da1 published4d2c990c4 Linux/Windows+5/5PASS11.50s. Independent
wall/raw/monotonic64brackets+actualworker64waits+1024physicalRDTSC/1670checks0,
138UIcalls. CachedLow remainsunchanged duringreal2mswait;onlyexplicitrefresh
advancesit,within actualgettimeofday brackets. Threeuninitializedguards+
duplicateinit reject,offUIgetter reject. Oldguard1539each/sharedwriter80002/
conversion1M0 retained. Watcher20582complete0; physicalbootclock6102 remains
queued,newwatcher57622 runs ONLYchanged actualsource test afterpublish.

Physicalbootcounter6102→e195f8412 Linux/Windows+1/1PASS3.35s,2694checks0 incl1024
bootcounter brackets withoutGame/QPCinit. Old3GHz/+100stand-in removed. Allprior
clock/writer/guard positives retained. Realclock boundedXvfbstartup10616 (probe
PID3155064) reachesnativepaint0,thenabort134 unboundactualposted-message source;
no bootreturn. Probe/workerPID verifieddead,no game/prefix jobs. Test57622ended0.
Renderer clockgettertransfer returned52; sharedprotectionzone extension handed
World49(requiredactualgs60PEB+2,no zero default). Nextfirstinputanchor SDKreads
actualwinex11adjustment acrosscreation/pump+earlyindependentX11events;no gamehook.

## 2026-10-04 15:45 — cold input clock and actual cached tick

Preserved the five owned WIP paths across shutdown; no own old job/PID survived.
Cached reader5626c28eb→a42322d2d Linux/WindowsPASS; protection_time test1/1PASS3.31s,
2824 actual wall/raw/monotonic/cache/RDTSC checks0 and138 UI calls. Added a cached
shared-page+320 read, pre-init guard, unchanged-through-worker-wait checks and
independent raw-monotonic refresh brackets. Existing SystemTime.LowPart and
physical RDTSC behavior retained. Original ntdll.so NtGetTickCount5c410 reads+320;
GetTickCount64 uses the same cache, while kernel32 timeGetTime2d9d0 computes
fresh QPC*1000/frequency. Earlier commentary describing GetTickCount64 as fresh
was wrong; runtime code uses the cached source explicitly.

SDK --window-clock-anchor loads the actual X11 backend, reports a static memory
marker, and waits for its read-only adjustment address. Independent RECORD
starts first and retains crossing/property plus device/delivered packets. Owned
launcher descendants +marker memory identify the live SDK; actual ELF mapping/
symbol schema validates adjust.1. Failed PID/argv/image/marker attempts inspected
processes after the readiness buffer flushed at gate timeout. Explicit fflush
fixes this; unsuccessful setup logs retained pending cleanup. One scratch link
command omitted the SDK's documented libs, and one observer exception-handler
edit failed; both stopped before useful input and were corrected. No game hook,
code/state patch, native input injection or focus-repeat retry.

Completed before shutdown: NATIVE0/OBSERVER0,1692 adjustment/cache snapshots,
256 recorded packets,12 native physical messages (initial Enter→Motion plus11
real actions),15 total observed MSGs,8 Translate calls. Audit5188 checks0 includes
first output352948775 equal to pre-Peek cached read,0→5368 adjustment then5369/
5370,all physical time/root/type/parameters and Translate whole48/error. Internal
converter sampling is bracketed only; no first-call hook, fixed offset or full
runtime producer claim. GetTickCount64/cache read intervals all agree. Scratch
probe/clock-anchor-audit.json and audit-clock-anchor.py retain exact pairs.

Renderer15:48 transfers only existing MouseEnter packet metadata header/backend/
window_events observer hunks. Queued2bc6ef1b1→6d1ebfffa Linux/WindowsPASS; shared
observer88 prior motion/button/wheel+8 real enters/576 independent checks0,
10 UI/worker synthetic +1 actual relative event unavailable. Packet source stays
exact across25ms delay/modifier state/later moves. Both SDL enter and motion can
carry one original crossing packet; this metadata does not authorize duplicate
Win32 output. Full posted queue/lifecycle/keyboard hosting still open.

## 2026-10-04 16:35 — actual thread context and NT query

Published720d6ccaa wraps original KernelBase83e40/311c0 contracts, ordinary
IAT5121404/5122974 and mandatory NT leaf/status mapping. Native parent100k/
1,200,005 state-buffer-order-import-lifetime0; rand13.99M0/TEB4.80M0;3/3PASS0.41s,
Linux/Windows. All9517 CPU bodies exact; only import dispatcher differs.
SDK60/74395 checks0,24 valid-thread successes/36 invalid-handle failures. Actual
PEB/debug registers are observations, never runtime defaults. Evidence under
scratch/engine-ambient/boot/thread-context-* and probe/thread-context-*.

SDK --process-debug-query uses actual LoadLibrary/GetProcAddress, then120 retained
class31 calls. SDK+runnerCOMPLETE0;2705 full-buffer/status/error/length checks0.
−2 has c0000024 and DWORD0 written before returnLength4; processes succeed with
actual flags1, null/closed c0000008, length errors c0000004, null output c0000005.
First checker assumed no failure write and caught24 byte differences; corrected
against full source, failed JSON retained. No unchanged native rerun. Files
probe/process-debug-query*,audit-process-debug-query.py,process-query-source.asm.

Queued014a8efde adds class31 pure CPU port +actual named-export identity and
required info/close services. Both handle sign-extension rules and return-order
preserved; success closes object, PORT_NOT_SET normalizes without close, close
status discarded. No captured/debugger/PEB zero answers. Original Unix NT parent
with only server/NtClose leaves bound has100k retained oracle pernative/portable
variant; complete image/output/order and overlapping/unaligned returnLength,
status variants, callback registers and active binding tested. Shared watcher
session2386/PID125932 waits exact queued hash; no numerical verdict yet. Backend
platform hunk ownership returned renderer; protection/lifter optins World-owned.

First shared9e7583b86 process tests both aborted at the deliberate wrong-export
identity gate: inherited checkTarget uses fatal/abort, while the new public API
fixture expected an exception. No numerical verdict was printed. Changed only
this new public identity checker to invalid_argument before register mutation;
existing internal checkTarget policy and NT CPU body stay unchanged. Failed
shared log retained as process-debug-shared-first-failed.log. World16:34 corrected
its source probe: the actual query gets process−1 from IAT51213f4, not thread−2;
both cases are covered by SDK. Current doc reflects corrected source input.

Corrected sharedf493f3b8e Linux/Windows+3/3PASS1.49s. Nativeportable each100k/
600,012 wholeimage-buffer-order-callback-lifetime0,39,561 required server calls,
4947 closes,2,413,221 native initialized-request fields0. All original NT parent
instructions remain intact; only declared server/NtClose leaves bound. The same
threadcontext100k/1,200,0050 retained. No change to CPU query body after first
failed identity-gate fixture. World ordinary/native named-export integration may
reuse these APIs now; actual process/thread/PEB/kernel state still required.

2026-10-04 17:10 — actual native mouse CPU stages. ba919218f merged865e68d9b:
intact send parent native/portable100k/400013 whole-input/thread/order checks0
each,70000 deliveries/1661 rectangles/30000 drops. fad9659e6 merged66afcb14f:
intact Enter/Motion/Button→map/send/converter100k/800005 checks0 each,65193
ticks/35232 deliveries; request initialized-fields4908600.5/5PASS0.10s and
Linux/Windows, prior clock1M0/send800k0 retained. New boot/mouse_input API uses
actual raw driver/window fields and required window/cursor/hardware/cached-clock
services; no MSG synthesis/defaults. Native comparison preserves full INPUT40
including unwritten stack padding and input mutations from controlled leaves.
Original parent/helper instruction bytes unchanged, WINEDEBUG=-all matches SDK.
Both watcher jobs completed0, no game/lock. Hardware/server posted-input parent
is next dependency: installed win32u.so send_hardware_message dbbf0 size965B,
actual descriptor2 maps to delivery flags2. Reading its request7A/reply/clip/DPI
source before implementing; no complete input/startup claim.

2026-10-04 17:38 — native hardware/server prerequisites published.
cfc968962→6db4979bb mouse INPUT→hardware request7A/wrapper: nativeportable
each100k intact roots/500011 state-packet-order-status0;6.8M wire bytes,37418clip/
25057DPI/7114cursor/66666wait.7/7PASS0.12s, Linux/Windows. Required typed native
clip/DPI/server/cursor/reply services; original uninitialized reply-frame slots
never invented. Keyboard/HID still explicitly unsupported.
467cb5ef5→47be68bb4 hardware message allocator: nativeportable each100k/400004
whole-arena-order0,26667success/33333firstfail/40000rollback/9091alias/20000wide;
4/4PASS0.20s. Actual heap/error lifecycle remains required.
06bac354b→6d1665475 server key-state: nativeportable each800k intact calls/800001
whole320B table+guard0,138963 writes/640k warm;4/4PASS0.14s. Live256B state is
caller-owned, never copied from SDL queries/capture/default table. Source-only
req_send_hardware_message4b380/queue_hardware_message45700 read in scratch;
actual desktop/thread/queue/lifecycle must produce first posted input next.
Renderer17:30ACK owns optional original serial/XIDs/localXY/nativekind/detail
metadata +independent RECORD proof; I keep boot bridge/server. No platform edits.
All own watcher sessions71408/81544/2018 and event/key jobs completed0. No own
game/process lock or active detached SDK. Hardware message/queue source ASMs
remain useful prerequisites; no cleanup notice/deletion yet.

2026-10-04 18:16 — native server queue composition and clocks.
52f2646df→d3f9d5a7c coalescing: each nativeportable100k/418183 whole-arena0,
17700finds/62306merges/12698aliases,6/6PASS0.25s. Complete2795B queue parent
51dd→58e9 first2FAIL trial85: lock keyed on highbits in port, actual bits&5.
Corrected684214e21→678e45b54 each100k/300001whole arena/globals/order0,8/8PASS.
a19307256→3e47c3a9e removes two controlled key-writer slots; original454b0/44b70
retained inside queue,100k/300001each0,8/8PASS1.17s. Existing100k generator
retained.8f5bd3743→b2e06c85d adds actual finder44cf0→queue: each100k/6000010,
1004hotkeys/48488queued,10/10PASS2.41s. Native parent/find/key/coalesce bodies
unpatched; required actual window visibility/tree/thread services controlled.
Source cursor history preserves padding, queue masks/order/seqlock/live records;
no captured keyboard state or constructed desktop/thread provider. Queue tests'
service diagnostic counts include both executions; root/queued/hotkey counts are
native-only. First failed logs retained; no full boot/Game return.
25bbf24bd→5b065f305 exposes canonical58370 sampleMonotonicCounter, reused by
shared writer without changing old inputs. Each nativeportable20k fresh roots/
80000whole image/state/clock-order0; original writer80002 unchanged. Actual
ProtectionTimeSource getters bracket fresh100ns RAW samples and preserve
cached fields;3018actualUI/cache/physicalRDTSC checks0,5/5PASS5.63s. All shared
Linux/Windows builds pass. Evidence hardware-{coalesce,queue,queue-keys,window}-
shared.log and server-clock-shared.log. Actual rawInput/hook/desktop/window/heap
registration/dequeue remains required; mouse server request parent currently
queued4253343bd, no new verdict yet. Renderer original X11 packet proof received
e3ded8ff1; no platform/header edits from me.

2026-10-04 18:39 — delivery priority and actual startup blocker.
The already-running input/queue constructor check first failed at trial2:
original44600 writes QWORD1 at input+50, while the port used+150. Only this
address changed; failed logs remain hardware-creation-first-{shared,watcher}.log.
Corrected7e0106e40→8bac3bf3e Linux/Windows+changed2/2PASS0.17s. Each native/
portable40000 retained intact input/queue roots/160001 whole-arena/order checks0,
14666 positive input roots/14785 positive queue roots,10000 owned/10000 borrowed
input lifetimes/26782 required releases. Actual object/shared/sync/desktop
providers remain controlled. Previous server4253343bd→28e70d1cc12/12PASS3.19s:
each20000 original request→allocator→queue→finder chains/80001 whole-state/order0,
4686 deliveries/629 hook waits/1584 denied/29858 allocations. No playable change.

Read user delivery brief. Stop further isolated input/helper expansion pending
an observed integrated dependency/handoff. Current runnable full-boot diagnostic
was relinked from shared8bac3bf3eea313bd389362f9f853aabe5ca9412b only. Removed
scratch Counter0: TimerHost now samples canonical ProtectionTimeSource actual
OS100ns clock at10MHz, without refreshing cached shared state. One bounded
post-reboot run on5090 took11.5s/rc134. It creates the real window, executes native
paint and stops at boot.cpp335: actual posted-window-message source unbound.
Neither a missing LoadLibrary nor a zero timer is the current first stop. The
worker reaches WaitMessage from native1f43400; boot never returns, frameStack
remains gated. Full source/argv/pin/exit are retained under scratch/engine-ambient/
boot/{probe.cpp,probe-shared.py,delivery-boot.json,delivery-boot.log}. No game lock
or active diagnostic job remains. This is negative CPU startup evidence, not a
render/playable acceptance result.

Exact reproduction from repository root, after linking the shared pin:
python3 data/scratch/engine-ambient/boot/probe-shared.py 8bac3bf3eea313bd389362f9f853aabe5ca9412b
xvfb-run -a -s '-screen 0 1920x1080x24' timeout -s INT -k5 90 data/scratch/engine-ambient/boot/probe-shared data/engine/cache /home/adityas/Games/GTAV

Lead owns first Peter walk/jump/land Actor integration; full GTA boot is required
before World's actual native frame/traffic/driving. Offered a narrow reached
Actor/lifter/platform provider transfer instead of guessing another leaf family.
Actual server desktop/thread/window registration, hardware dequeue/client
processing and synchronous lifecycle remain required for the full posted-input
bridge. Empty source callbacks or synthesized MSG records do not unblock it.

2026-10-04 19:56 — actual boot packet provenance and reached client parent.
Opt-in WindowNativeEvents original Xlib FIFO e14d1fd90→186317ff7 retains
Expose/Focus/Map/Configure fields independently of SDL notifications, actual
XID/root and explicit unsupported Generic headers; no lifecycle timestamps.
PropertyNotify atom/state/originaltime bde8b5178→714988a3d matches two real
change/delete RECORD packets; four lifecycle packets and previous96pointer/
576checks0 retained. UI/duplicate owner/boundedwait/SDLqueue preservation
checks pass, Linux/Windows+boot_window_events_test1/1PASS3.16s. Renderer header/
backend/test ownership returned after proof. Files native-{feed,property}-shared.log.

One changed original-packet startup run on714988 took11.5s/rc134; exact source/
pin/argv/source+binary hashes in delivery-property-source.json. Actual first
own-window packets: XdndAware263, _NET_WM_ICON248, Expose12(0,0,1920,1080),
Enter7(time23056898), focus9/10, XI2extension131/subtype7. Outside clipboard
SelectionNotify31 is a separate native window. The isolated diagnostic prints
real atom names and stops without producing a MSG. Property19c00 ignores the
two observed properties after its actual atom table; Expose is the first live
driver-record consumer. No successful boot or playable change. Earlier actual
source and failed SDL-notification provenance runs remain intact.

Reached X11DRV_Expose1dcb0 parent b2354cd55→892e6ac7e now uses required actual
window record/clear_padding/root mapper/serverA6/HwndParam1c DPI/1b redraw.
Original parent bytes unpatched; each nativeportable20k/100001 whole-event,
driver,root and callback-order checks0,6032server rectangles/5000root mappings/
16000redraws/4000no-record returns. Both new and retained mouse-event checks
4/4PASS0.15s, Linux/Windows. Required leaves controlled; production live records
and surface/redraw services are not provided by this check. API window_events.h.

World owns actual userhandle/driver/server-window producer and lifetime; current
create/remove hook proposal in scratch boot/input-provider-handoff.md. +58 whole
XID and+60 attached client XID are distinct, not both assigned SDL topwindow.
Expose/creation need actual gdiDisplay/defaultVisual/context plus server process/
thread/desktop/shared/class producers. Requested narrow renderer backend context
owner transfer before editing; World sends constructor API, Ambient wires boot.
No unchanged boot rerun while these providers are missing. All own observers/
watchers and boot probes completed; no game/SDK locks or detached tests remain.


2026-10-04 20:50 — required first-Expose platform and kernel prerequisites.
WindowX11Context3503919bd→296131384 owns a real XOpenDisplay connection and
XrmUniqueQuark, exposes named default XVisualInfo/root fields, and delegates
Save/Find/DeleteContext to actual Xlib. UI-only; PlatformExecutor marshals
worker calls. Borrowed visual/data outlive driver records, closing the connection
releases its associations. No generated guest identities or missing-backend
fallback. Independent128 bidirectional native context cycles/1047 checks0,
actual connection teardown, worker rejection and UI marshaling positive;
new+retained packet/driver/Expose6/6PASS3.33s, Linux/Windows. Header/backend
hunks returned to renderer. No frame rendered by these service checks.

input_kernel.h/.cpp now ports whole native alloc_ptid3f450, create_thread63ad0
and create_process3f850. Actual16B ID table handles cold growth/reuse/failure;
process+98/thread+90 IDs originate from this canonical table. Native process
size2c8, thread298. Actual native process/thread/class/Desktop/fd/sync/token/
object providers remain required; neither OS IDs nor fixture headers fill them.
Thread API published626da1992: each8000 original roots/40002 whole-state/order0,
4614 created/1386 rollback/2203 Desktop/1358 reused, related6/6PASS6.67s.
First signature failure preserved: get_desktop_obj(process,handle,access),
not the initially mislabeled two-argument callback.

Process composition publishedce5d12ef6: each4000 original process roots/3273
created/1575 intact original process→thread chains plus prior8000 inputs/RNG
retained,64004 whole-arena/ID-bank/globals/return/service-order checks0.
Linux/Windows+changed2/2PASS0.23s. First fixture size guard stopped before
comparison, preserved in input-process-first-failed.log; corrected to installed
process_ops size2c8 with no production/body change. Native parent bytes remain
unpatched; external token/fd/handle/object/clock services controlled. Native job
attachment assertion edge is explicit/uncovered. No production bootstrap seed.

World resumed its existing owner for class/Desktop/object/shared providers;
Ambient retains native kernel/fd/token/sync/bootstrap and boot created/removal
hooks. APIs on main are input_kernel.h, input_server.h and input_driver.h.
The actual fullboot has not been rerun unchanged: its first Expose still needs
live driver/server records, whole/client/window geometry and surface/redraw.
No boot return, frameStack, live-world or playable completion claimed.
Evidence scratch/engine-ambient/boot/window-context-shared.log,
input-thread-shared.log,input-process-shared.log; original complete source ASMs
under scratch/engine-ambient/probe/native-server-*-source.asm.


## 2026-10-04 21:48 native kernel construction and real platform composition

The first actual Expose in fullboot714988 still needs the native process/thread,
Desktop, window/driver and redraw providers. Cold constructor dependencies now
include complete sync28d40, handle-table31aa0, FD2a4b0/2ce50, support30d30,
device34940, in-process event34a60, destructor348d0 and registration2ba80.
InputFdStorage/InputSyncStorage own only their documented native cold globals.
The handle-table ABI is signed32 initialSize; the earlier parent-pointer name
was corrected, leaving existing zero arguments unchanged.

Published bb54ba311 Linux/Windows plus6/6PASS7.01s: each12,000 roots/48,014
whole-arena/poll/object/order comparisons0,2564growth/1362reuse/31epoll failures;
previous8000 thread/ID and4000 process inputs retained. Actual original object
allocator and memory parents are composed, not replaced with a header snapshot.
14219691e support/device/event checks each8000/32008 comparisons0,733opens/
1525ioctls/1684fsync calls,2/2PASS0.44s. 8eaf2bb6f create-to-destroy each2000/
8000 comparisons0,1762releases/1222closes; original348d0/type assertion retained.
b9ee982417 registration each4000/16000 comparisons0,3348registered/1787CTL/
97ENOMEM poll closes,2/2PASS0.56s; prior12k+8k+2k inputs unchanged. Required
real device/heap/ref/error services were controlled only in these comparisons.

The exact kernel backend schema is scratch/engine-ambient/boot/
input-kernel-backend.md. ActualPROTON_NO_NTSYNC/WINEFSYNC lookups and signed64
base10 parse/errno order precede native support/cache decisions. Native ntsync
open flags80000, event ioctl40084e87 with8B{type,signaled}, epoll_create128 and
packed12B CTL{events,index,0} are physical services. Fsync allocation/free remain
required when reached. Native ENOMEM closes the actual pollFD before fallback;
other failures report epoll_ctl and still write native poll records. No selected
support result, fakeFD/shared index or synthesized message was introduced.

input_platform.h/.cpp now binds the published renderer PlatformFile providers,
actual standard environment/64bit integer parse/diagnostic functions and the
correct requesting-thread errno. Borrowed owner lifetime remains explicit.
Published factory b7c3629fab8e7ebc41590067286e77ca75405e7d Linux/Windows passed.
A one-TU probe linked solely to its published libraries opened actual deviceFD3
and created canonical World InProcessSync metadata/object with actual eventFD4.
No native image or recorded header was loaded. Actual object release stops at
required free_kernel_objects26a10 before unlink_named_object3d9e0/destructor;
World received that precise common-lifetime handoff. Probe cleanup is diagnostic
only and does not claim complete native object release or a full boot return.

Scope split: character-audio owns cold token/DACL/localSID, vehicle-runtime owns
Desktop/kernel handle attachment, World owns object/shared/class/atom/type and
common lifetime, renderer owns physical IO and temporary-file36650 parent.
Ambient retains kernel services and guest creation/removal/posted-source wiring.
No unchanged fullboot/capture or later-family sweep. User VPN clarification
fe696 allows local offline work without changing network settings.

Evidence boot/input-fd-shared.log,input-sync-shared.log,
input-sync-lifetime-shared.log,input-fd-events-shared.log,
input-platform-shared.log; intact full source dumps under probe/native-server-*.

## 2026-10-04 22:10 — actual cold ownership composition

Published token physical factory85c73f15a→a1f8630ae supplies actual standard FILE/unsigned parser/errno diagnostics; actualUID was requested and renderer26f619f2a supplied PlatformFile::userId (68 physical checks0). Security/object/lifetime providers remain mandatory. No machine-ID or OS-ID is used as a native process/thread ID.

Same real platform probe at a1f8630ae binds World4babf0653 common cleanup, original-source25370 null-kernel dispatch and unnamed branch, then native348d0 destructor. Actual deviceFD3/eventFD4 creation and canonical last-reference release restore heap/object list/type count and close the eventFD; no original image or recorded header is used. Evidence data/scratch/engine-ambient/boot/input-platform-release-shared.log. Extending the actual create_process FD allocation exposed fd_destroy2a160 as the next required ownership parent (input-platform-fd-shared.log).

Complete2a160/19f20 CPU source ports528238c7b published1a648b04432ab9ee0109e26b6154c8b1dc306aef. Native/Windows build and new lifetime2+retained kernel2 CTests PASS1.59s. Each path retains12000 original roots/36003 whole-arena, poll-global and lower-call-order comparisons0;93334 lower callbacks,6818 poll-index cases and5000 inode cases. Original FD/async/cold bodies remain intact; map/free/completion/locks/inode lower behavior is controlled only in the differential fixture and mandatory in the API. Native DEL's undefined event bytes are not consumed; actual epoll_ctl ignores them. Saved poll slots are retained across callbacks, unlike set_fd_events' reload. No change to the older kernel inputs/RNG.

Same real shared bootstrap now releases FD→real sync→poll slot through the canonical object parent; owned poll backing remains until owner cleanup. Actual FILE machine-id read + native InitSID + actualUID1000 reaches Admin688f0 SDvalidation. That required source is transferred to character-audio; no successful security answer is installed. Evidence input-platform-token-shared.log. New physical FD-lifetime factory only binds actual DEL/close and caller-supplied canonical release/free; remaining lower services stay explicit. Full boot still stops first real Expose driver/message consumer714988; no unchanged fullboot rerun, playable/Actor/acceptance claim.


## 2026-10-04 22:45 — actual cold process/thread constructors return

Published token/session3750192af removed the actual69cd0 stop. The one canonical
input-platform probe now reads machine-id/UID through actual FILE/PlatformFile,
creates Admin with the checked SD merger, and releases it through canonical
26a10/68290/68370, restoring heap/list/type counts. create_process returns its
own allocator-produced ID32/session1 with real connected UNIX FD, poll registration,
handle table and synchronization. No original ELF, recorded header or OS-PID seed
is used in this runtime probe; client init requests remain unbound.

The next actually reached call was create_thread's final3fe50 association.
Published48186937b→9e6800540 adds only that complete parent and native cold
process-list/running/user/timeout storage. Shared native/portable association2
plus retained kernel2 PASS0.56s: each12000 new roots/48003 whole-memory, global,
order and return checks0,6000 first/6000 retained chains/3200 cancellations;
original3fe50/grab3d670 intact. Previous12000 kernel roots/64004 checks0 and
inputs/RNG unchanged. Test/production are input_process_threads.cpp/input_kernel.

Same actual probe on9e6800540 returns threadID36, actual current-thread object,
clock time from checked refreshSharedTime and actual OS wall/monotonic leaves,
owned process/thread lists and active counts. Its next actual lookup returns
native INVALID_HANDLE: create_thread wrote desktop handle0 and no client
WinStation/Desktop assignment has occurred. Source audit located complete
win32u winstation_init16a500; it consumes actual process DesktopInfo/ImagePath
and native namespace/client request services. Full boot still first Expose;
no fake PEB/default Desktop/window/message is supplied. World owns independently
reached process cleanup; its3e870/3f5d0/31a70/3f570 provider is published6c6138171.

Runtime binding also needs full retained current_time, so ProtectionTimeSource
now exposes cachedCurrentTime without a refresh/truncation. Existing physical
clock test adds independent full64-bit wall brackets, retained-cache/no-UI-query
checks and uninitialized rejection; its shared verdict is pending publication.
Actual connected socket-pair backend ownership requested from renderer22:42.

Evidence: data/scratch/engine-ambient/boot/input-platform-token-process-shared.log,
input-platform-thread-association-shared.log, input-process-threads-shared.log
and shared pin9e680054087340faf240a7218debf091d9a7413d. All earlier failed named
service logs stay intact. Association watcher COMPLETE0; no own game/quiet locks.


## 2026-10-04 23:12 — actual cold process release and namespace request

Shared5c777d32c retained64-bit clock getter passed Linux/Windows and three
clock CTests5.56s; actualOS/UI3148 checks0, retained cache requires no new UI
query or hidden clock refresh. Native/portable shared writer proof is retained.
Renderer-approved physical connected-stream factory28e9c615a→f056ee5d9 passed
Linux/Windows and platform_file_kernel_test0.01s. Four real UNIX pairs compare
independent domain/type/flags/connected peers, bidirectional bytes and owned
close; a forked-child-only EMFILE limit compares the actual kernel error. Both
process and thread endpoints in the canonical runtime probe now use this API.

Same real fresh process release on e27bffe14 now binds World's HandleTable31680
and returns through canonical26a10/3d9e0→3f5d0→table/token/FD ownership. NativeID32
is freed, its ID-bank slot is zero, actual object list/type counts and rawFD are
restored; only three independently tracked poll/ID backing allocations remain.
No original ELF/header or controlled service answers are used in this probe.
This proves fresh-process release, not associated-thread shutdown or full boot.

Namespace19e2573f3→e27bffe14 preserves complete win32u1683a0's session→UTF16
name/NT attributes/status protocol: native/portable each12000 roots/48001checks0,
4000 positives; two CTests0.03s. The actual process-produced session1 protocol
preflight requests access6 to \Sessions\1\Windows\WindowStations, then stops
at the required NT directory provider. This preflight does not pretend the
client PEB/session handshake or launch parameters already exist.

NTdirectory ce866b077→0a87c3f0d adds complete ntdll5a190+56970 validation and
requestf4 encoding. Shared Linux/Windows and two CTests0.05s: each20000 direct
NT roots+4000 complete win32u→NT chains/64002newchecks0,9165valid/10835rejected/
1000 positives. Earlier12000 inputs/RNG and48001checks0 are unchanged. Three
original parents237+226+79B remain intact. The comparison covers null/invalid
attributes, odd buffers/lengths, root-handle narrowing, output cleared before
validation, complete defined64B request/name payload and signed reply handle
on success/error. Server namespace answers are controlled only in the oracle.
The API requires the actual server service; there is no successful fallback.

Same actual namespace preflight on0a87 emits request244/name68/access6/attrs0/
root0 and reaches the required server/root startup. World resumed for precisely
req28500/open32560/lookup3d770/getRoot27f60; init_directories27f80 is its actual
producer, with directory virtuals/services still required. No Sessions tree,
root, Desktop0 or PEB is seeded. Native process/thread constructors continue to
return32/36, but thread Desktop handle0 is unassigned and lookup returns native
c0000008. Fullboot's original firstExpose714988 is unchanged; no unchanged boot
or capture rerun, playable, loadedActor or acceptance claim.

Evidence: scratch/engine-ambient/boot/input-current-time-shared.log,
input-socket-pair-shared.log, input-platform-process-release-complete-shared.log,
input-namespace-shared.log, input-directory-shared.log,
input-platform-nt-directory-shared.log and input-platform-socket-thread-shared.log.
All earlier named-service failures remain. Watchers completed0, no own jobs/locks.


## 2026-10-04 23:45 — client policy proved; actual namespace reaches root startup

Published fc0893030ad1b47d41332579377bc8abf296799d completes native win32u
winstation_init16a500 CPU policy, preserving its full1599B plus directory237B
parents. Shared Linux/Windows and new native/portable client2/2 PASS0.16s;
each12000 roots/48002 whole-state, provider-order, launch and ownership checks0,
11666 station creations/11733 desktops/457 registry queries/1334 existing-thread
lookups. InputClientWindowServices requires actual launch/context, window/registry,
heap and namespace providers. WinSta0/Default remain authored policy branches,
not supplied provider answers. Defined seven station arguments, exact descriptor
lengths/options, mutable launch/name callbacks and all owned buffer releases are
compared. Production CPU remains unchanged across two fixture fixes: audited
free@plt.got uses GLOB_DAT1ddfc8; an eighth stack padding word is not an argument.
Both failed pins/logs are retained beside the positive call-ABI log.

Same canonical actual namespace probe now constructs its real process/thread
before requestf4, then borrows payload through actual thread+17c/+1b8 and restores
those fields. Published World51221 directory handler now reaches named required
init_directories27f80, not an absent current-thread record. Shared pin6cc97c15c
log input-platform-directory-root-shared.log retains actual process32/thread36,
request244/name68/access6 and the root-producer stop. No original ELF, recorded
header, assigned Desktop or synthetic root is used. World owns complete root
startup and its creation/link virtuals; the next changed preflight will bind that
actual producer in native startup order before process/thread creation. Client
PEB/session handshake and launch parameters are still required; preflight session1
is only actual server-produced protocol evidence.

The client API borrows DesktopInfo bytes/string, ImagePath and actual native
thread ID rather than constructing a substitute PEB. Source audit now located
ntdll init_startup_info16d80 (8400B) and startup serialization18e50 (1307B): the
received startup record's DesktopInfo length+54 is copied into process parameters
+c0/+c8; native current-process setup supplies those records. Existing boot
GetModuleFileName maps GTA's actual launch image, but GetStartupInfo/process
parameter provider is absent. Actual initialization must supply that contract,
not a literal Default/empty value. Fullboot remains original firstExpose714988;
no unchanged fullboot/capture or playable/loadedActor/acceptance claim.

Evidence: data/scratch/engine-ambient/boot/input-client-{shared,free-got-shared,
call-abi-shared}.log, input-platform-directory-root-shared.log and source dumps
under probe/native-client-startup-*.asm. All own watchers completed0, no game/UI/
quiet locks. Existing clock/socket/process/namespace proofs remain retained and
are not rerun for documentation.


## 2026-10-05 00:31 — actual NLS startup advances to native name production

The same firstExpose input prerequisite now follows startup7e700 before native
process/thread construction. Published1516122cc implements the complete1067B
NLS parent, consuming World's sole canonical readInputCaseMap. Native/portable
2 PASS0.37s; each2400 intact roots/9602 path, read, global, heap and ownership
checks0,1628 successful/376 invalid/396 missing paths. Duplicate parser proposal
d7376d56b was rejected; only our input_atoms hunks were removed. No alternate
parser remains. Caller install metadata, actual executable identity, real file
read and native FD object are mandatory.

Published a88a70239 completes open_fd2c670 (2006B) and get_unix_fd2cf00 (53B).
The first original comparison failed trial16 on flags after mkdir; the next
failed trial270 on directory access conversion. Native both directory edges
jump directly to open and clear its exact2c0 create mask. Corrected new2
PASS0.38s; each18k original roots/75601 state, args, order and ownership checks0,
1127 successes/714 inode calls/611 sharing checks/1800 descriptor errors.
Failed917aa/e4e7 logs and pinned original GDB retained. Failed native fstat
would consume uninitialized stack metadata; it remains an explicit uncovered
stop, not synthetic stat0. All physical/file/inode/sharing services are required.

Actual preflight then reached file_set_error2fb40 on the absent derived path.
Published55f2d219c preserves the950B hot/53B cold parents and exact76-entry
jump table93fc4, including required perror before current/global status writes.
Original error child is unpatched inside the opening proof. New2 PASS0.44s;
each18k opening+6k direct error roots/81601 checks0,5975 cold error cases and
provider state changes. Actual probe now opens the installed NLS file and
stops at required dup_nt_name2abf0. Publishedad2ed composes its437B+memdup88B
intact: new2 PASS0.62s, each18k+6k+12k roots/93601 checks0,2035 name failures
and2400 output aliases. The same actual probe then advances to required UNIX
name264B producer2bfd0. No returned FD yet supplies World's checked27f80 root.

One canonical scratch input-platform-probe.cpp is compiled as one TU against
published boot/file/memory libraries only. Namespace mode borrows explicit
TSE_INPUT_INSTALL_ROOT installation metadata and real executable realpath,
physical open/errno/pread, canonical allocation/destruction and SID/UID. No
original ELF, captured header, raw-FD substitute, Sessions tree or PEB seed is
used. Namespace startup precedes process/thread32/36; previous constructor
proofs remain retained. Scratch POSIX diagnostic leaves do not replace the
normal Renderer-owned platform boundary. Current firstExpose/fullboot714988,
client launch/session/PEB, Desktop/window services and live input remain open.
No boot return, loaded Actor, playable change or user acceptance is claimed.

Evidence: boot/input-intl-shared.log, input-file-{shared,mkdir-shared,
directory-flags-shared,error-shared}.log, input-file-first-gdb.log and
input-platform-{intl-required,file-errno-required,file-name-required}-shared.log.
Each changed oracle ran once per pin; unchanged boot/capture was not rerun.
