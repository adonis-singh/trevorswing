# gta-re workstream log (GTA V Enhanced reverse engineering and oracle recorder)

Owns `gta-re/`, `docs/re-gta/`, this log. Binary: `~/Games/GTAV/GTA5_Enhanced.exe` 1.0.1158.13 (RUNE), preferred
base 0x140000000. Addresses are RVAs unless marked VA.

## Handoff

**Handed off 10-01 22:15 (user 22:05: the MoVE evaluator folds into engine-world; gta-re stops).**

- **MoVE evaluator (PENDING row 3) -> engine-world.** Code `port-gta/src/mv_network.cpp`, `move_ped.cpp`; test
  `tests/gta/gta_mv_network` run as `gta_mv_network data/recordings <list>` (list lines `gta/<session>`) or
  `gta_mv_network data/recordings trace gta/<session> <first> <last> [ids]` (per-frame inputs, gets, active states
  and `clips: <clip>@<phase>`; `MV_DEBUG=1` adds synchronizer targets and tag hits). Graphs: `gta-re/mrf_export.py`
  writes `data/gta-re/mrf/<name>.mvn` for the 11 networks the test loads (ped, pedmotion, onfoothuman,
  upperbodyaimpitch, onfootaiming, taskaimgunonfoot, taskjump, taskswapweapon, generictask, taskmeleeactionresult,
  taskscriptedanimation). Each network player picks its graph by definition id (`mv_create`, joaat of the .mrf
  name); an unknown id aborts with the id named. Every parameter call goes to its helper's network player
  (helper -> player from the SetFloat `npo` dumps); helpers that insert a driven network are pedmotion's.
- **Counts at a6a2e0d4** (21:07-21:29 recordings): 14 at 0 (gate_jump, gate_terrain, gate_turns, sync_jump,
  sync_sprint_stop, sync_turns, sync_walk_stop, ts_run_stop, ts_sprint_stop, ts_stick_sweep, ts_strafe,
  ts_terrain, ts_turns, ts_walk_stop); sync_strafe 4, sync_terrain 2, sync_run_stop 1; strafe_armed gate 57,
  sync 62, ts 66. ts_jump, sync_stick_sweep, gate_stick_sweep abort ('2 player CMovePeds').
- **Next, in order.**
  1. strafe_armed: the 70abe2b4/1c2b5199/d97c4c50 tags fire ~4 frames late from gate 5489 on. At the strafe
     insert (gate 5473, GTA frame 5474) GTA's transition synchronizer moves the new walk_turn clips to ~0.24 from
     the old layer's walk_fwd loops. Compare with `gta-re/mvsync_cmp.py sync_strafe_armed 0.0001` now that
     onfootaiming plays clips.
  2. Re-record ts_jump, sync_stick_sweep, gate_stick_sweep with the current mvparams.spec
     (`gta-re/record_testset.py --sync|--gate <pads>`, plain for ts_), plus gate_strafe and gate_run_stop. The
     three aborts were another ped's calls through a freed helper; the spec now keeps the player's live network
     players (`keep_post` at creation, `drop` in the destructor 0x15e1c90).
  3. The 7 tag events at the 0.01 weight gate (sync_terrain 6627, sync_strafe 4, sync_run_stop 1315) with the
     gate recordings (`gta-re/mvgate_rec.py`).
- **Euphoria (PENDING row 5, NM side) is unowned.** State and the lift scope are in `docs/re-gta/euphoria.md`.
  Next: a stack dump on nm_behaviour_on for GTA's start message, the snapshot spec (graph dumps of the character
  and ragdoll instance around 0x2116fd0 / 0x2116e00), then lift.py on 0x2116fd0 (38 functions block it).

- **Works.**
  - `gta-re/hook` builds `TrevorSwingRE.asi`: specs, the TSREC001 recorder, pad injection, per-frame `watch` reads,
    **inline call hooks on game code** (`hook <name> <rva>` with `pre|post regs` / dumps, the MSM2 spec language),
    and the commands `dump`, `natives`, `crc`, `peek`, `polls`, `stats` and `watchw`/`watchrw`. Control goes through
    files (`gta-re/ctl.py`) because GTA closes sockets. `script`/`wait_script`/`wait_frames` need a spec with
    `frame_source xinput` (frame.spec) loaded and return an error otherwise.
  - Inline hooks are safe: 7 hooks ran 17 minutes with stable prologue CRCs and no tamper response
    (`docs/re-gta/protection.md`).
  - `gta-re/session.py start|reset|stop` wraps `gta/harness` under the gta5 lock. `gta-re/record_testset.py [names]`
    loads frame/loco/mbr/phys/mover/stickmbr specs and records `gta-re/pads/testset/<name>.pad` as `ts_<name>`, logging hook
    health to `data/gta-re/hooktest.log`.
  - Static tools on the runtime dump: `gta5.py`, `xref.py`, `disasm.py`, `trace.py`, `fieldrefs.py`, `natives.py`,
    `loco_rec.py`. Ghidra (`decomp.sh`) needs `--import` first (not done).
- **Port and tests.** `port-gta/`:
  - `gta/input.h`: `IoValue_GetNorm` = 0x6d7ee0 and `SetMoveBlendRatio` = 0xd692d0;
  - `gta/stick_mbr.h`: `StickToDesiredMbr` = 0x18c1b90, with the sub-calls behind the `StickMbrCalls` interface.
  - `gta/cur_mbr.h`: `UpdateCurrentMbr` = 0x19087f0 (player), sub-calls behind `CurMbrCalls`.
  - `gta/mv_params.h`: `MovingParams` (0x190afe0 move-network floats) and `ClipRate` (0x190ca90).

  Tests `tests/gta/gta_io_norm`, `gta_mbr_set`, `gta_stick_mbr`, `gta_cur_mbr` and `gta_mv_params` run on
  `tests/gta/testset.txt` (9 sessions `ts_*`, re-recorded 10-01 09:33-09:36 with every spec incl. `mvparams.spec`
  and `mvcalc.spec`). All pass bit for bit: 173,549, 277,348, 26,328, 47,663 and 75,446 checks.
  Coverage gaps:
  - `gta_mbr_set` covers vector mode; `keep_y` and the clamps are uncovered.
  - `gta_stick_mbr` does not cover the pi+0x1060 hold, auto-move, keyboard or vector MBR.
  - `gta_cur_mbr` does not cover auto-move, 0x190f570, 0xc6b6f0, keep or the 0.5 rate scale.

  Build: `cmake --build build --target gta_io_norm gta_mbr_set gta_stick_mbr` (clang; tests/math requires it), then
  `ctest -R ^gta_`.
- The recorder has the `callers <lo>-<hi>` and `when <expr> == <expr>` filters (one hook per address still). Use
  them for hot helpers (0x1b5f3d0 runs about 550 times per frame) and per-ped functions. The player ped is
  `[[img+0x434a958]+8]`.
- `session.py stop` and `record_testset.py` exit unless gta-re holds the gta5 lock. On 10-01 02:21 a failed start
  piped into `tail` let the cleanup kill the gta workstream's booting game. Check exit codes and don't pipe start.
- **Docs.** `docs/re-gta/protection.md`, `structures.md`, `locomotion.md` (stick → MBR, motion-task states,
  physics slicing, mover extraction, jump rule, move network).
- **Move network.** The on-foot network is `onfoothuman.mrf`. Tools:
  - `gta-re/mrftool` (CodeWalker; `list`/`grep`/`dump`/`clipnames`, built to `data/gta-re/bin/mrftool`);
  - `gta-re/mrf_summary.py` (named outline, `data/gta-re/mrf/onfoothuman.txt`);
  - `gta-re/mrf_names.txt` (joaat-confirmed names);
  - `gta-re/mv_rec.py` (recorded params).

  The parameter ids are in `data/gta-re/mv_ids.txt`, from the initializer 0x19f5d90. 0x1bb0 is an obfuscated
  stub that returns 0.
- **Move network evaluator** (`port-gta/src/mv_network.cpp`, test `tests/gta/gta_mv_network`, data
  `data/gta-re/mrf/onfoothuman.mvn` from `gta-re/mrf_export.py` and `clipinfo_trevor.txt` from
  `mrftool clipinfo`). State machines, transitions, conditions, parameters, operations, events, clip tags, and
  the rage tag synchronizer (collect/rebuild/per-frame/apply, `docs/re-gta/locomotion.md`) and ForceStateChange are
  ported. The test feeds the network player's clip set variable bindings per frame (mvparams.spec mv_float dumps,
  3730531). Counts at 6c1a480: ts 155/76,429 (jump 138, strafe_armed 12, stick_sweep/terrain/turns/walk_stop/
  strafe 1, run_stop/sprint_stop 0); sync (`tests/gta/syncset.txt`, re-recorded 10-01 11:12-11:16) 191/70,321
  (jump 118, strafe_armed 70, terrain 2, stick_sweep 1, the rest 0). What is left outside jump/strafe_armed:
  f23a8571 (entry of idle 214601fe) at sync_stick_sweep 2719, ts_stick_sweep 2702, ts_strafe 4155 is a
  recording-start artifact (GTA's network was already idle; ours starts fresh and plays idle_intro for 121
  frames); 70abe2b4 MoveEvents near the 0.01 gate (sync_terrain 6495: run_down at weight 0.016 in 302c0079's
  unsynced BlendN while a nested transition runs; turns 7448, walk_stop 8394 the other way), for the gate
  recording. 3eb68a2 follows
  0x1fccd60's order: transitions first, a forced state only when none started and it differs from the current one.
  - The motion task builds a new network player on landing (sync_jump 487/649/856) and on aiming
    (sync_strafe_armed 5362); the test starts a fresh instance when the cs_h dump address changes (input kind 9,
    fc48b44). An insert's request names the helper that drives the new player from then on (d808008a). At d808008a
    all 22 ts_/sync_/gate_ sessions: 449/241,136, all in jump (ts 115, sync 100, gate 97) and strafe_armed (67,
    70). The jump remainder is CTaskJump's network taskjump.mrf (`data/gta-re/mrf/taskjump.mvn`): on landing it
    fades out linearly over ~0.35 s and the new onfoothuman is tag-synced to its move_jump/jump_land_r clip
    (locomotion.md). Next: locate the task-network slot blend, hook CTaskJump's setters, re-record gate_jump,
    evaluate taskjump next to pedmotion. GTA also runs a dt-0 update after the task in every insert frame;
    adding it to the test reproduces GTA's post-update phases but changes no counts without taskjump.
  - Transition sync weights (97d80c8, 40ff8aa): a layer whose state's root node is an inlined state machine
    counts twice in its transition synchronizer when it is a direct child of the transition blend (the new layer
    k; the old layer only when k = 1). Inside child 0 of k > 1 it counts once (sync_terrain 5944; this was the
    terrain phase drift). The crmt mechanism is not located (not the Merge's Zero-override child: Merge child
    weight 0x22e6260 gives it 0).
  - First updates (d3afe3a, be9a227, locomotion.md): a new layer is silent down to the next state machine below
    it, and a non-looping clip under a Tag synchronizer in its own state is silent on its first update; the
    state's root clips (rstop_*, wstop_quick_*) report (measured; the exe cause is not located, `mv_taghit` in
    mvgate.spec records it).
  - States being left (7bad072, c5e4664, 6c1a480): the ExitParameter is set when the layer is removed; machines
    inside them start no transitions; they report no tags.
  - Tag weight gate (docs/re-gta/locomotion.md): heels ARE gated at 0.01 like MoveEvents, but the gate's weight
    is the blend product below the nearest MoVE crmt node of type 30/31, not the pose weight. Ported (e3fe9b3) as:
    the weight restarts at 1 below each StateMachine, inlined machines pass it through. `mvgate.spec` +
    `record_testset.py --gate <pads>` (gate_<name>, own game run) + `gta-re/mvgate_rec.py` record it per call with
    the node chain; not recorded yet (lock busy 10-01 12:40).
  - Tag range test (iterator 0x1c68f90, called from the clip update 0x1c687a0): hit when the tag's start or end is
    in [p0, p1) or the tag spans p0 or p1; wrapping tags get +1; p1 == 1 with p0 == 0 takes every tag.
  - GTA's state per frame: mvsync.spec hook `mv_state` (0x1fccba0, callers forced 0x1fcceba / transition
    0x1fcdaca) and mvparams.spec mv_float dumps the network player (`npo`, 0x240 bytes).
    `gta-re/mvstate_rec.py <session> [first last]` prints, for every player tree (the sm+0x48 an npo holds),
    forced/transition, duration, flags, sm id, cur -> new. ts_* have no mv_state records.
  - sync_run_stop is out of the syncset: a story script binds clip set 8d428ca5 (move_m@drunk@moderatedrunk) from
    frame 1496 mid-session; the test aborts on unknown clip sets with the variable and set named. Re-record it
    first in a fresh session (`session.py reset` runs RESET_PED_MOVEMENT_CLIPSET). `MV_DEBUG=1` prints every
    synchronizer's targets and every transition entered per update (`gta-re/mvsync_cmp.py` parses it).
  - Per-clip ground truth: `gta-re/hook/specs/mvsync.spec` hooks 0x22d1e10 for every ped and dumps up to 20
    targets (weight, flags, map, clip time/delta) before and after the move. `record_testset.py --sync` records
    `sync_<name>` (own game run: a hook address loads once per run, a second load is fatal).
    `gta-re/mvsync_rec.py` keeps the player's syncs (every target's duration and heel phases match a clip of
    `clipinfo_trevor.txt`, called on consecutive frames; generic clips of a nearby male ped can still pass, e.g.
    sync_run_stop 1249; a clip outside clipinfo_trevor.txt gets the name of one with the same duration and heels:
    move_jump/jump_land_r prints as 0c698481/run_trans_bwd_-45_lf_fwd_-45). `gta-re/mvsync_cmp.py <session>` compares
    phases with the evaluator.
  - Synchronizer phases (`mvsync_cmp.py <session> 0.0001`, 6c1a480): off by more than 1e-4 at terrain 9 of
    27,810 targets, sprint_stop 8, turns 57, stick_sweep/walk_stop/strafe 0; jump 2,453 and strafe_armed 1,707
    (pedmotion). The idle_turn clips GTA plays in sync_terrain from 5902 have no evaluator target.
  - Unknowns: crmt clip node +0x104 (assumed 0), the MoVE Phase parameter resetting the tag start (assumed), and
    what the weapon clip set variables hold for weapons other than the pistol.
  - Armed (strafe_armed 5243 ts / 5303 sync, aim release -> moving): GTA's syncs hold three aim clips from a
    subnetwork the motion task inserts into onfoothuman's SubNetwork e7d67809: upperbodyaimpitch.mrf
    (definition 0x6bec8ca2, patchday2ng copy; `data/gta-re/mrf/upperbodyaimpitch.mvn`), inserted by 0x1639720
    from 0x190d827 with trigger 10 and the blend float written inline (the setter hooks never see them), fed a
    smoothed pitch each frame (0x1639c40). 207bfb9 records insert/pitch/release (mvparams.spec mv_aim_*).
    e88d868 plays it: `Instance::setNetwork`, SubNetwork nodes update/collect/pose the sub-instance, clip
    instances keep the ClipData their own network resolved. In ts_strafe_armed it plays 5344-5357 and the counts
    do not change (16, the same with the aim inputs dropped): the mismatches are parent-network heel tags (5346:
    clip 2de2d094 wraps while GTA reports no heel). sync_strafe_armed has no mv_aim_* records.
    Its flags (a46e4a78, id@47d5550, 6378b0cb) and duration params (13deef5e, 54c2a14a) have no recorded source.
  - gta_stick_mbr: the stick is read from the CControl 0x1b806f0 returns (ctl0 0x3d7ec30 or the second one
    0x3da71f8, stick 0), recorded by stickmbr.spec sm_1b806f0 (790b422, fc5bb3c).
- boot.py failed twice (10-01 03:23, 03:31) with 'gameplay camera not rendering' while the game was fine; after
  `session.py reset` the session works. Reported to the gta workstream.
- **Speech.** `docs/re-gta/speech.md`: fall scream trigger and line choice, landing grunt and interrupt, get-up and
  near-miss lines, and the verified native calls for the host.
  - Tools: specs `speech`/`fall`/`nearmiss`; `fall_rec.py`, `speech_rec.py` (decoder), `speech_native.py`.
  - `peek` needs `img±offset` or register expressions; a bare number kills the game (parser `fatal()`).
- **Recordings** (`data/recordings/gta/`): test set `ts_run_stop`, `ts_sprint_stop`, `ts_stick_sweep`,
  `ts_terrain`, `ts_turns`, `ts_walk_stop`, `ts_jump`, `ts_strafe`; jump-check probes `jump_tap_idle`,
  `jump_tap_walk`; older `loco_basic_002` (reference), `loco_basic_001`, `jump_probe_001`.
- **Open.**
  - Move network: the code-side state logic of 0x190afe0 (stop/turn triggers), the start/stop/idle state updates,
    the exe's Remap/transition semantics, and the Phase synchronizer 0x22cf6a0 (2 pair nodes).
  - 0x1b610b0 (desired velocity → collider) and the simulator internals.
  - `SetMoveBlendRatio` keep-forward flag and clamps are not covered by any session.
  - A port of 0x15c7340 mover extraction needs AMD `rcpps` emulation to be bit exact.
- **Lock.** Held by gta-re only while a session runs; `session.py stop` releases it. The `gta` workstream grabs it
  quickly after release, so poll `gtalock.py status` before starting.
- **Next.**
  - Recording start: sessions should begin with a fresh network (or a dump of its states) so the idle intro does
    not replay (f23a8571 at stick_sweep/strafe starts).
  - Port 0x15c7340 (mover extraction) against `mover.spec` recordings; the recorded frame buffer is not dumped yet
    (add a dump of the two DOF values at buffer+offset).
  - `record_testset.py` sends `<pad>.gtactl` lines to the gta plugin after the reset (used for the pistol in
    `strafe_armed`).

## 2026-09-30 19:40 — Protection survey of the on-disk exe

- Sections: two `.text` (0x1000, 0x2479400 bytes; 0x5123000, 0xa5e000 bytes), both entropy 7.99 over the whole
  section (x64 code is ~6.3). 71 of 9337 4-KB blocks of the first `.text` are below 7.5. The entry point
  (0x24790fc) is `sub rsp,28; call 0x14cbc46` followed by random bytes; the TLS callback (0x241a754) is a `jmp` to
  0x14cbbfe, which is plaintext (`push rbx; push r11; push r10; ...` register save). So the code is encrypted on
  disk and decrypted by small plaintext stubs at startup (Arxan-style). The first ~680 KB of the second `.text` is
  plaintext (entropy 5-6.4): protection runtime.
- `.pdata` is plaintext: 72,448 entries, 72,413 with sane begin/end, so function boundaries are known statically.
  `.rdata` entropy 5.0 (plaintext). No game-class RTTI (`.?AVCPed@@` absent; 17 `.?AV` strings in total).
- Imports: XINPUT1_4 by ordinal 2 (`XInputGetState`) and 3 (`XInputSetState`). A second `KERNEL32.DLL` import block
  (FirstThunk 0x5122974) holds `GetThreadContext`, `GetProcessHeap`, `HeapLock`, `HeapWalk`, `HeapUnlock`,
  `VirtualQuery` (protection runtime). Main block also has `IsDebuggerPresent`, `AddVectoredExceptionHandler`,
  `SetUnhandledExceptionFilter`, `VirtualProtect`, `CreateToolhelp32Snapshot`.
- Community (YimMenuV2 `enhanced` branch, cloned to `data/gta-re/community/YimMenuV2`): Enhanced queues Arxan
  integrity checks as sysDependency jobs (YimMenu drops queued jobs whose callbacks are `jmp` thunks into the image,
  `src/game/hooks/Anticheat/QueueDependency.cpp`), runs a `TamperActions` item in the "Common Main" game-skeleton
  group (`GameSkeletonUpdate.cpp`), and reads debug registers through `GetThreadContext` (YimMenu zeroes Dr0-3).
  Consequence for us: the on-disk image is unusable for static analysis; dump the decrypted image at runtime.
  Whether inline hooks trigger the tamper response in story mode has to be measured.

## 2026-09-30 19:58-20:15 — Watchpoint crash fixed; locomotion chain located; first recordings

- **Crash cause.** GTA died during a watchpoint session. The Proton log (`~/Games/logs/steam-3240220.log`, seh trace)
  shows `EXCEPTION_SINGLE_STEP` at 0xc43c64 with our VEH "returned 0". Wine had not filled Dr6, so the handler's
  `Dr6 & 1` test passed a genuine hit on to the game.
- **Fix** (`gta-re/hook/src/tools.cpp`): every single-step exception counts as a hit while a watch is armed (plus
  100 ms after disarming). Each new hit RIP also records four callers, unwound with RtlVirtualUnwind from the
  exception context. Nine 500 ms windows then ran in one session without problems.
- **Watchpoint hits** while running (see `docs/re-gta/locomotion.md`):
  - ped+0x90 ← 0xc435e0 (SetMatrix);
  - ped+0x300 ← 0x1b62070;
  - ped+0x560 ← 0x1b42d00;
  - ped+0x590 ← 0xd692d0;
  - `[ped+0x50]` animated velocity ← 0xc15d50 and 0x15c7340.

  All hits are on game thread 0x180. The primary motion task (0x1b38e00, cached at ped+0x1898) is CTaskMotionPed:
  vtable 0x26da400, vf7 returns type 0x10c.
- **Recordings** (spec `gta-re/hook/specs/frame.spec` + `loco.spec`, pad `gta-re/pads/loco_basic.pad`):
  - `loco_basic_001`: 1,276 frames.
  - `loco_basic_002`: 1,228 frames, after `session.py reset`.
  - `jump_probe_001`: 184 frames.
- **Checks on `loco_basic_002`:**
  - `harness/recording.py summary`: 0 index gaps, one poll per frame, median interval 16.66 ms.
  - `gta-re/loco_rec.py`: GTA frame_count steps exactly 1 per record.
  - Walk: MBR 1, 1.85 m/s. Run (A held): MBR 2, 4.65 m/s. Sprint (A tapped): MBR 3, 6.39 m/s.
  - Planar velocity equals |animated velocity| every frame.
  - Standing X does not jump.
- **Files:** `gta-re/hook/src/tools.cpp`, `gta-re/hook/README.md`, `gta-re/hook/specs/loco.spec`,
  `gta-re/loco_rec.py`, `gta-re/session.py` (reset), `gta-re/pads/loco_basic.pad`, `gta-re/pads/jump_probe.pad`,
  `docs/re-gta/*.md`.
- **Motion tree, live while sprinting.** Root task (type 0x108, vtable 0x26da780) → +0x20 CTaskMotionPed (0x10c) →
  +0x20 null; +0x18 is the parent link. The type-0x108 task seen during the climb is this root, not a climb task.

## 2026-09-30 22:15 — Phase 2 part 3: locomotion findings, hook safety, test set, first port

- Physics timeslicing explains the ~1.5 position/heading writes per frame: 0x1049720 runs one slice when the frame
  time is below 1/60 s, else two slices of half the frame time. Per slice: 0x1047ef0 (ProcessPhysics for all
  entities → CPed::ProcessPhysics 0x1b67620 → desired velocity), 0x1049a80 (phSimulator vf +8), 0x1049b30
  (post-physics write-back). Measured with `phys.spec`: slice dts sum to the frame time in 1,922 of 1,924 frames;
  walk_stop had 372 one-slice and 380 two-slice frames.
- CTaskMotionPed FSM state at +0x36: 1 idle, 3 start, 4 moving (walk/run/sprint are all state 4, differing only in
  MBR), 6 stopping. Current MBR follows desired at 4.0/s.
- Stick → MBR (0x18c1b90) read in full; the deadzone (0.33) plus the 0.35 start threshold means a raw stick
  deflection under 0.565 does not start moving from standstill.
- Standing X does not jump: INPUT_JUMP (control+0xa610, X) is accepted by 0x18be520 (returns 1 when standing), but
  the caller 0x18bb7d0 requires forward MBR > 0 (threshold -1.5 only in special cases) unless the climb probe
  0x19dbdd0 finds an obstacle. X after 6 frames of stick jumps (0.248 m); X standing 0.000 m.
- Mover extraction 0x15c7340: velocity = blended mover translation DOF (track 5, id 0) × 1/dt, angular velocity =
  yaw of mover rotation DOF (track 6, id 0) × 1/dt, with 1/dt from `rcpps` + one Newton step. Confirmed on 17,344
  recorded calls.
- Hook safety: seven inline hooks from 21:58:13 to 22:15:14 (25 health checks, 61,106 GTA frames at 59.85 fps); prologue CRCs
  constant after install. Safe. Two GTA deaths earlier were ours: an rw watchpoint on hot data (VEH re-trigger) and
  `stats` before any `load` (uninitialised critical section, fixed with `hooks_init`).
- Test set: 8 sessions (`tests/gta/testset.txt`). Ported `ioValue::GetNorm` and `SetDesiredMoveBlendRatio` to
  `port-gta/`; `gta_io_norm` 158,400 checks 0 mismatches, `gta_mbr_set` 258,992 checks 0 mismatches (scalar mode).
- Files: `gta-re/hook/src/{hooks,ctl,main,tools}.cpp`, `common.h`; specs `mbr`, `phys`, `mover`, `jump`;
  `gta-re/record_testset.py`, `gta-re/loco_rec.py`; pads `gta-re/pads/testset/`; `port-gta/`; `tests/gta/`;
  docs above.

## 2026-09-30 23:05 — Fall speech, landing sounds, near-miss lines (`docs/re-gta/speech.md`)

- The fall scream is pain, not ambient speech:
  - the fall task (type 0x1a7) requests pain type 1 every frame while its high-fall check 0x1944d80 holds (root more
    than 8.0 m above the ground; the player value comes from 0xd7e240);
  - the check first holds 11 frames after vz passes -1 m/s;
  - 0x971930 probes the drop: under 3 m no line, 3-15 m HIGH_FALL, 15 m or more SUPER_HIGH_FALL, from
    WAVELOAD_PAIN_TREVOR with SPEECH_PARAMS_FORCE; only the first request plays.
- Drops at Legion Square (fall_rec): scream from a 7.8 m root drop up (none at 7.3 m); SUPER_HIGH_FALL at 15.9 m;
  skydive with no scream from 18 m up.
- The landing grunt (pain 31 with an interrupt flag, from 0x981ff0) ends the scream 1 frame later in every run.
  PLAY_PAIN cannot set that flag.
- Host path verified in `speech_native`:
  - PLAY_PAIN(ped, 1) gives the same line choice;
  - STOP_CURRENT_PLAYING_SPEECH cuts the scream (STOP_PED_SPEAKING does not);
  - PLAY_PAIN(ped, 31) gives the grunt;
  - PLAY_PED_AMBIENT_SPEECH_NATIVE plays NEAR_MISS_VEHICLE, DODGE, GET_UP_FROM_FALL and GENERIC_SHOCKED_HIGH for
    Trevor.
- Near miss: NEAR_MISS_VEHICLE is driving-only (0x13bb6c0: player driver, 20 m/s, p = 0.15). DODGE/BUMP come from an
  AI task (type 0x89). 30 s standing in traffic (`traffic_stand`) gave no line from Trevor.
- Sessions:
  - `fall_{6.5,7,7.5,10,12,15,20}m`, `fall_10m_mortal`, `speech_native`, `traffic_stand`, `nearmiss_{1.8,3}m`;
  - earlier `fall_{1,2,3,4,5,6,8,25,50}m`.
- Files: specs `speech`, `fall`, `nearmiss`; `gta-re/{fall_rec,speech_rec,speech_native,nearmiss_rec}.py`;
  `docs/re-gta/speech.md`.
- A `peek` with a bare numeric address kills the game: the expression parser calls `fatal()`. Write addresses as
  `img±offset`.

## 2026-09-30 23:10 — Armed strafe session

- `ts_strafe_armed`: the `strafe.pad` inputs with a pistol given through `strafe_armed.gtactl`, 632 frames.
- `gta_mbr_set`: 287,296 checks with 0 mismatches over 9 sessions. The vector mode is now covered (119 `vector`,
  703 `vector_lateral`). `gta_io_norm`: 173,568 checks with 0 mismatches.
- Files: `gta-re/pads/testset/strafe_armed.{pad,gtactl}`, `gta-re/record_testset.py`, `tests/gta/testset.txt`.
