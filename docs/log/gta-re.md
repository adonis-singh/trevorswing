# gta-re workstream log (GTA V Enhanced reverse engineering and oracle recorder)

Owns `gta-re/`, `docs/re-gta/`, this log. Binary: `~/Games/GTAV/GTA5_Enhanced.exe` 1.0.1158.13 (RUNE), preferred
base 0x140000000. Addresses are RVAs unless marked VA.

## Handoff

- Works: `gta-re/hook` builds `TrevorSwingRE.asi` (MSM2 hook design: specs, TSREC001 recorder, pad injection, plus
  `watch`, `dump`, `natives`, `crc`, `peek`, `polls`). `gta-re/session.py start [--menu] | stop` wraps the gta
  harness with the gta5 lock (`gta/harness/gtalock.py`) and installs/removes the .asi. Static tools copied from
  `re/` and adapted (`gta5.py`, `xref.py`, `disasm.py`, `decomp.sh`), not yet run (they need the dump).
- Not yet run in the game. Lock: none held.
- Next: `session.py start --menu`, `ctl.py dump data/gta-re/dump/image.bin`, `dump2pe.py`, then static index
  (`xref.py build`, `decomp.sh --import`), find InitNativeTables (YimMenuV2 pattern `EB 2A 0F 1F 40 00 48 8B 54 17 10`,
  function = match - 0x2A), `natives` command, `natives.py table`.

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
