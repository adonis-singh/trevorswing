# gta-re workstream log (GTA V Enhanced reverse engineering and oracle recorder)

Owns `gta-re/`, `docs/re-gta/`, this log. Binary: `~/Games/GTAV/GTA5_Enhanced.exe` 1.0.1158.13 (RUNE), preferred
base 0x140000000. Addresses are RVAs unless marked VA.

## Handoff

- **Works.**
  - `gta-re/hook` builds `TrevorSwingRE.asi`: specs, the TSREC001 recorder, pad injection, per-frame `watch` reads,
    and the commands `dump`, `natives`, `crc`, `peek`, `polls` and `watchw`/`watchrw` (hardware watchpoints with
    caller unwind). Control goes through files (`gta-re/ctl.py`) because GTA closes sockets.
  - `gta-re/session.py start|reset|stop` wraps `gta/harness` under the gta5 lock and installs and removes the .asi.
  - Static tools run on the runtime dump `data/gta-re/GTA5_Enhanced.dump.exe`: `gta5.py`, `xref.py`, `disasm.py`,
    `trace.py` (deobfuscating), `natives.py`, `loco_rec.py` (recording decoder).
- **Docs.** `docs/re-gta/protection.md`, `structures.md`, `locomotion.md`.
- **Recordings** (all under `data/recordings/gta/`):
  - `loco_basic_002`: 1,228 frames, Legion Square, the pad script `gta-re/pads/loco_basic.pad`. This is the reference
    session.
  - `loco_basic_001`: an older start position.
  - `jump_probe_001`: a climb.
- **Located.** The per-frame locomotion chain:
  - stick to move-blend ratio: 0x18c1b90 → 0xd692d0;
  - animated velocity: 0xc15d50 and 0x15c7340;
  - desired velocity: CPed vf +0x3b8 0x1b67620 → 0x1b62070 → CTaskMotionPed vf +0x248 0x18eff30 and +0x2c0
    0x18f2590;
  - post-physics: CPed vf +0x370 0x1b42d00 → SetMatrix 0xc435e0.

  On-foot velocity is the anim mover velocity rotated by heading.
- **Open.**
  - The locomotion substate machine under CTaskMotionPed.
  - The physics step.
  - The standing jump never triggers with X.
  - Whether inline hooks trip the tamper checks (untested).
- **Lock.** Held by gta-re while a session runs; `session.py stop` releases it.
- **Next.**
  - Find CTaskMotionPed's FSM state field and its anim-network parameters. It has no subtask while moving; the
    motion tree is root (type 0x108) → CTaskMotionPed.
  - Read 0x18eff30 past line 180 (ground and slope handling).
  - Locate CTaskHumanLocomotion's clip blend.
  - Test inline hooks with `crc`.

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
