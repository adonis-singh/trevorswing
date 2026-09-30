# GTA5_Enhanced.exe 1.0.1158.13: protection and how we work around it

Binary: `~/Games/GTAV/GTA5_Enhanced.exe`, preferred base 0x140000000. Addresses are RVAs.

## Findings

- **Code encrypted on disk.** Both `.text` sections (0x1000 size 0x2479400; 0x5123000 size 0xa5e000) have entropy
  7.99 (x64 code is about 6.3). The entry point 0x24790fc is `sub rsp,28; call 0x14cbc46` followed by random
  bytes. The TLS callback 0x241a754 jumps to a plaintext register-save stub at 0x14cbbfe. Code is decrypted at
  startup by these stubs (Arxan-style guards). `.rdata` and `.pdata` are plaintext (72,448 `.pdata` entries), and
  there is no game RTTI.
- **Protection imports.** A second KERNEL32 import block (FirstThunk 0x5122974) holds GetThreadContext,
  GetProcessHeap, HeapLock/HeapWalk/HeapUnlock and VirtualQuery. The main block has IsDebuggerPresent,
  AddVectoredExceptionHandler, SetUnhandledExceptionFilter, VirtualProtect and CreateToolhelp32Snapshot.
- **Community knowledge (YimMenuV2 `enhanced` branch).**
  - Integrity checks are queued as sysDependency jobs (YimMenu drops them in `QueueDependency.cpp`).
  - A `TamperActions` item runs in the "Common Main" game-skeleton group.
  - Debug registers are read through GetThreadContext; YimMenu zeroes Dr0-3.
- **Decrypted image.**
  - A runtime dump (TrevorSwingRE `dump` command, then `gta-re/dump2pe.py`) gives a `.text` with entropy 6.5 and an
    ordinary MSVC-style CRT entry.
  - Two dumps taken 30 s apart were byte-identical: the code does not re-encrypt.
  - 72,414 `.pdata` functions lie in the first `.text`, 34 in the second.
  - The second `.text` holds obfuscated code, including most native handler bodies.
- **Obfuscation in the decrypted code.** Functions are split into chunks chained by `jmp`. Some control transfers
  are disguised:
  - fake return: `lea rsp,[rsp+8]; jmp [rsp-8]`;
  - fake jump: `push R; lea R,[rip+d]; xchg [rsp],R; ret`.

  `gta-re/trace.py` follows both patterns. Not yet handled: `push; lea; xchg` without a following `ret`, which is
  a pushed return address (call emulation).
- **Runtime layout under Proton/Wine.** Image base is 0x6ffff6ca0000, the same in every session so far. The Linux
  process name is `-nobattleye` (argv[0]), so `pgrep -f GTA5_Enhanced.exe` does not find the game.

## What works without triggering anything (measured)

- **Loading an .asi through the ASI loader proxy** and hooking the system `xinput1_4.dll!XInputGetState` (not game
  code). Sessions ran for over 30 minutes.
- **Reading memory every frame** (spec `watch`). This is how all recordings are made, so the oracle needs no inline
  hooks in game code.
- **Hardware data watchpoints** (`watchw`, `watchrw`): DR0 set on every thread with Suspend/SetThreadContext,
  cleared after the window, and a VEH counts the hits.
  - Nine windows of 500 ms ran in one session with no tamper response.
  - Wine does not always fill `Dr6` in the exception context. An earlier handler that checked `Dr6 & 1` passed a
    real hit on to the game, and the unhandled single-step exception killed GTA (Proton log: code 0x80000004 at
    0xc43c64, "handler ... returned 0"). The handler now treats every single-step exception as a hit while a
    watch is armed, plus 100 ms after disarming.
- **Calling game functions from our thread**: `InitNativeTables` (0x91bf20) with a fake program to resolve native
  handlers.

## Not yet tested

- **Inline MinHook hooks on decrypted game code.** The spec `hook` directive supports them, but the Arxan checks
  may hash that code. Test with `crc` over the hooked function plus a multi-minute run before relying on them.
- **Long-running debug registers.** The GetThreadContext checks may notice them. Windows up to 500 ms have been fine.
