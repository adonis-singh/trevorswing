# GTA's boot: static initializers, files, game config, CPhysics init (GTA5_Enhanced 1.0.1158.13)

What `tse_game` runs of GTA's own startup, translated (`engine/src/boot`, `engine/tools/boot/lift_boot.sh`), and
what it has to know of the rest. GTA's startup is linear code: the static initializers, WinMain 0x1970, whose main
thread runs the startup 0xff7c0 and then the game loop 0x1f90; its 0x23f0 calls 0x509bf0, which sets up the file
system (0x4f72f0), the game config, then the game skeleton's registered systems (registered from protected code;
CPhysics is 0x10478d0, whose mode 1 calls 0x10460e0).

## Static initializers

The CRT's startup 0x2478f88 runs, before WinMain, `_initterm_e` over the C initializers [0x283abb8, 0x283abd8)
(0x2478ea4 the UCRT's setup: app type, argv, onexit tables, environment; 0x2478f5c; 0x241a4ec the thread-safe
statics' lock 0x2e974e0 and condition variable functions), then `_initterm` over the C++ initializers [0x28386f8,
0x283aba0): the CRT's 0x2478f6c (its unhandled exception filter 0x241b2ec, `_set_new_mode`), then GTA's 1171 (slots 3..1173 of 0x28386f0). The TLS callback
0x241a754 is at 0x283abe8. The compiler merges the statics of a group of translation units into one function, which
constructs them and registers their destructors with atexit 0x241a7cc. `tse_game` maps only the image's static
data, so a static object exists only once its initializer has run. The engine runs both tables in that order; the
UCRT's own state (app type, file mode, locale, math error handler, new mode) is ucrtbase's, which the host's CRT
functions stand in for. Of GTA's: 0x5198f0 (the 1022nd)
builds the relative devices (vtable 0x2489490, among them 0x3dd4318) the mount uses, and 0x1ec3490 (the 1134th)
registers the parser structure 0x4ef0388 that the parser init in 0x509bf0 walks.
Earlier ones set up what later code calls through: 0x12be8a0 (the 4th) fills the allocator table 0x41518b0 that
0x118340 (the local file device, vtable 0x24892c0) and the device code allocate through. 0x1000 (the 1st) stores
the `.rdata` range (0x2e1bfe0/0x2e1bfe8) it finds in the section table of GetModuleHandleA(NULL), so the image's
header page is mapped too. A crypto library under 0xfbf60 uses `aesenc`, `pclmulqdq` and `pmovzxbq` (tse/simd.h).
The Bink initializer 0xbd80e0 starts Bink's async thread (BinkStartAsyncThread, result unused); the host returns
success without a thread, since the engine plays no video.

0x5198f0 also asks (0x1ed16f0, 0x242e92c, 0x242e950) whether an optional input library is installed, from the
registry and its version resource (at least 8.58.102). The host answers not installed, as it is under Wine.

## WinMain and the main thread's startup

WinMain 0x1970 takes the wide argv (`__p___wargv`, `_configure_wide_argv(1)` when it is null), builds a UTF-8 argv
itself (WideCharToMultiByte 0xfde9; `__p___argv` stays null), stores argc, argv and hInstance at 0x29a8300 /
0x29a8308 / 0x29a8310, creates the main thread with 0x12c930(0x1940, 0, 0x400000 bytes of stack) and waits for it
(0x138780). 0x12c930 starts every GTA thread in the wrapper 0x138660: it stores the thread's id and stack in its
TLS, turns on flush-to-zero (0x1c47840: MXCSR 0x1f80, which every thread starts with, becomes 0x9f80,
`kGtaMxcsr`), links the thread into GTA's list, calls the routine, and tears the thread down after it (0x12e280).
The main thread's routine 0x1940 calls 0x1003d0(argc, argv), which runs the startup 0xff7c0 and then loops on
0x1f90 with the app 0x2e1dc60. The engine runs WinMain up to the thread's creation, then the wrapper on its own TLS
block and 4 MB stack, with the routine up to 0x1003f0 and the wrapper up to the routine's return, then 0x509bf0 on
that thread; the engine's game loop runs on under its MXCSR.

0xff7c0, in order of what reaches the host: WerSetFlags, GetModuleFileNameW, the exe's version resource
(GetFileVersionInfoSizeW, GetFileVersionInfoW, VerQueryValueA "\\"), whose file version 0xffb44 stores at
0x286b720 / 0x286b724 (the rpf.cache check 0x111a60 compares its version dword with
`[0x286b724] << 16 | [0x286b720]`, else error 0x3adbdbf3), SetCurrentDirectoryW to GTA's directory,
timeBeginPeriod, Winsock (0x104080: WSACleanup, then WSAStartup(2)), and the argument scan 0x12cc70 (getenv
"xgJobID", IncrediBuild's). Then:

- The CPU topology 0x141bd0 -> 0x132580: GetProcessGroupAffinity is not implemented in Wine (error 120, not 122),
  so GTA takes 0x141990: GetProcessAffinityMask (stored at 0x286b7c0), then GetLogicalProcessorInformation through
  GetProcAddress, counting packages, cores and logical processors.
- The system description from the registry: `HARDWARE\DESCRIPTION\System\CentralProcessor\0` (Identifier,
  ProcessorNameString, ~MHz), `...\BIOS` (BaseBoardManufacturer, BaseBoardProduct, BIOSVendor, BIOSVersion) and
  `SOFTWARE\Microsoft\Windows NT\CurrentVersion` (ReleaseId, DisplayVersion, UBR, CurrentBuild).
- The file device choice 0x10c5a0: the win32 device unless `-forceds`, or, without `-forcewin32`, a CurrentBuild of
  at least 22000 (Windows 11) and a game drive that answers IOCTL_STORAGE_QUERY_PROPERTY (0x107b60 -> 0x1ecb040).
  Wine's CurrentBuild is 19045, so the DirectStorage device 0x107700 never runs.
- 0x142fc0: SHGetKnownFolderPath(LocalAppData), the directories `Rockstar Games\GTAV Enhanced\CrashLogs`, and
  Breakpad's exception handler 0x241d480 with that dump path and no crash server pipe: in-process (semaphores, a
  handler thread, dbghelp's MiniDumpWriteDump, rpcrt4's UuidCreate for the next dump name, the exception filters).
- The administrator check 0x113dc0 (OpenProcessToken, CreateWellKnownSid(BUILTIN\Administrators),
  CheckTokenMembership): under Wine the user is a member.
- The L1 data cache line size (0x1c477f0, cpuid 0x80000005).
- Last, the hook at 0x2b03e80, 0x1f00: GetConsoleWindow (0 for a GUI exe under Wine, so no ShowWindow), the flags
  0x2e1bff4/0x2e1bff1 (0x1263f0), the error code texts 0x100b00 and the hardware info thread 0x132b30.
  0x100b00 picks the language with 0x12f440 from `-rglLanguage` (the locale only without it) and reads
  `update/x64/data/errorcodes/american.txt` (else `x64/...`) as UTF-8 text with fgetws, `[key]` lines split by
  wcstok_s, into the maps 0x2bc3f20/0x2bc3f30. The thread 0x1300a0 (GetNativeSystemInfo, GlobalMemoryStatusEx, WMI)
  fills 0x2e1ea90/0x2e1ea98, which only the telemetry writers 0xedc10/0xee020 read; the engine does not run it.

GTA's command line, from argc/argv at 0x29a8300/0x29a8308 in two sessions' memory dumps (the hook's `dump_memory`):
`-nobattleye -noBE -nobattleye -scOfflineOnly -rglLanguage=en-US` (5 arguments; under Wine argv[0] is the
launcher's first argument, not the exe). The same dumps hold the affinity mask 0xffffffff at 0x286b7c0 and the file
version 0x486000d/0x10000 at 0x286b720.

The Wine answers are from `engine/tools/boot/wine_probe.c`, built with mingw and run under GE-Proton 11-3 in a
prefix with the reference's drive letters (X: is the home directory): the registry values (HARDWARE is built by wineboot from the
CPU and SMBIOS, so it is not in `system.reg`), GetFinalPathNameByHandleW (`\\?\X:\Games\GTAV`),
GetVolumeNameForVolumeMountPointW (error 123: the game directory is no mount point), `\\.\X:` (opens; the storage
query fails with error 50), the 68 processor entries, and the DLL and function addresses GetProcAddress returns.

## Protected code

Both code sections (`.text` 0x1000 and the protection's `.text` 0x5123000) are encrypted in the exe on disk (4 % of
the bytes equal the dump); the protection decrypts them at process start. Part of GTA's code is obfuscated: the
mount 0x4f72f0 starts with `jmp 0x1d07900; call 0x1d15c65; jmp 0xd6f743`, and that chain (0xb2f3a6, 0x532f277,
0x571667f, scattered over both sections) reads constants from a pool in `.text` (0x14d6948 = the image base; slot
indices; function pointers such as 0x141ec3859), fills a caller's function table with them and stores into
`.text` (0x72b17a). So `tse_game` maps both code sections read-write with the decrypted bytes of the dump
`boot.inc` is translated from (`gta_code.bin`, written by `lift_boot.sh`). lift.py `--text-pool` lifts the `.text`
addresses such a pool holds.

0x571667f (reached through 0x532f277, which aligns the stack) rewrites the return addresses on the stack: its own
(0xb2f3ab -> 0x1f0af8a), its caller's (0x1d15c6a -> 0x1ec3859) and the next (0x1d07905 -> 0x1343629), so the mount
continues at 0x1343629. lift.py `--return-rewrites` checks the return slot after every call and, when it changed,
dispatches to the new address. The guards decrypt code too: 0x53f3486 (through the stub 0x23e6) writes 9406
`.text` values, all equal to the dump, then returns to 0x1379cea, a `ret` to 0x599509, a `ret` to the caller's
rewritten slot 0x1d0644c. The targets do not depend on the caller, so `engine/tools/boot/guards.py` finds them all
by emulating each call of the tree into the protection's `.text` on the dump; they are `lift_boot.sh`'s roots
`guarded` (25; a second pass over the tree they add finds none).

The obfuscated code also reads physical `rdtsc`, through tse/simd.h independently of the game frame counter, and
`cpuid`: the host answers leaves 0, 1, 7 and 0x80000000-0x80000004 with the recording machine's values (AMD Ryzen 9
9950X3D). 0x238d0d0 reports AES-NI only on GenuineIntel, so GTA's software AES runs for the packfile, as on the
reference; the `aes*` instructions elsewhere go through tse/simd.h.

## Files

0x4f72f0 mounts `common:/` from `common.rpf` (fiPackfile 0x3dd4ad0: init 0x10f210, mount 0x10f610); the relative
device 0x3dd4318 on a loose `common/` (init 0x109b20, mount-as 0x109d80) is used only when the packfile name
[0x3dd6320] is not set, and 0x4f7389 always sets it ("common.rpf", then "x64.rpf" [0x3dd6348] and
"x64/audio/audio_rel.rpf" [0x3dd6370]). So GTA's working directory is the player's GTA directory (`--gta`): the
host's Win32 file calls (CreateFileW, ReadFile, SetFilePointerEx, GetFileSizeEx, GetFileAttributes(Ex)W) read it,
and GTA's own packfile code decrypts and decompresses. The local device's bulk read 0x10b680 passes an OVERLAPPED
with the offset and no event on a synchronous handle, so the read completes at that offset. Directories open with
FILE_FLAG_BACKUP_SEMANTICS, and CreateDirectoryW creates in the user folders; writes, deletes, directory listings
and asynchronous handles trap. SHGetFolderPathW gives local AppData (CSIDL 0x1c) and Documents
(CSIDL 5) as the cache's `files/appdata` and `files/documents`; the reference prefix has
`Documents/Rockstar Games/GTAV Enhanced/settings.xml`. A failure GTA reports goes through 0x100480 to MessageBoxW,
which the host turns into a fatal error with GTA's text.

0x4f8660 reads the BitLocker state of the game volume (0x113f10 -> 0x113cf0: SHCreateItemFromParsingName,
PSGetPropertyKeyFromName("System.Volume.BitLockerProtection"), IShellItem2::GetProperty). Wine's property system
does not know that name (GE-Proton 11-3's propsys.dll and shell32.dll do not contain it), so on the reference
machine PSGetPropertyKeyFromName fails, 0x113cf0 returns 0 and 0x113dc0 / 0x1136b0 do not run; the host fails
SHCreateItemFromParsingName (E_FAIL, null item), which leaves the same state.

## System requirements and the adapter query

Before the game config, 0x509bf0 checks the system with 0x1dd0: memory (0x138c40 above 0x20bfffff), cores
(0x142430 above 1), the OS (0x148310) and the GPU (0x148380). A failed check shows `ERR_SYS_SYSREQ_*`. The GPU check
needs the adapter query to have run ([0x2e96940] = 1; 0x1482e0 runs it once) and an adapter whose D3D12CreateDevice
at feature level 12_0 succeeded (bit 2 of entry byte 9). The query 0x1ecd390 fills the adapter table 0x2e89660
(count, distinct count, then 0x960-byte entries): LoadLibraryA D3D12.DLL and DXGI.DLL, CreateDXGIFactory2
(IDXGIFactory7), EnumAdapterByGpuPreference (high performance, IDXGIAdapter4) until DXGI_ERROR_NOT_FOUND, GetDesc3
(software adapters skipped, duplicates by vendor and device id), and for each adapter a device: CheckFeatureSupport
of FEATURE_LEVELS (12_0 to 15_2), OPTIONS, GPU_VIRTUAL_ADDRESS_SUPPORT, ARCHITECTURE and ARCHITECTURE1 per node
(ARCHITECTURE1 on Windows build 14394 and later), SHADER_MODEL (6.0), OPTIONS1, ROOT_SIGNATURE (1.1), OPTIONS2,
OPTIONS5, SHADER_CACHE and FORMAT_SUPPORT of 119 formats (the table 0x271a800), each result also a bit in entry
bytes 8, 9 and 0xc.

The answers are from `engine/tools/boot/d3d_probe.c`, which repeats the query under umu-run as
`gta/harness/run-gta5.sh` starts GTA (DXVK's dxgi, vkd3d-proton's d3d12, the RTX 5090 filters): one adapter, NVIDIA
GeForce RTX 5090 (10de:2b85, 0x7f5f00000 dedicated, 0xbb2f36c00 shared, LUID 0x3f3), feature level 12_2, 19 formats
unsupported (E_FAIL). They equal the adapter table in the reference's memory dump byte for byte.

## Game config

0x509bf0 allocates the config (0x20 bytes, constructor 0x155e10, vtable 0x25ef878), stores it at [0x2e96fb0] and
loads `common:/data/gameconfig.xml` with 0x1554d0: rage's parser 0xac6ff0 reads `fwAllConfigs` (structure
0x2e96f20), each `ConfigArray` item whose build and platform match (0x1556e0; platform type [0x2e1db60] from
0x241acd8, 1 = Windows desktop) is merged into the base config, and every `PoolSizes` entry is inserted by name hash
(atStringHash 0x11a530) into the pool size map at config +8 with 0x155400.

The pool size map is an atMap<u32, u32>: buckets +8, u16 slot count +0x10 (191), u16 used count +0x12; bucket
`hash % slots`, entries {u32 hash, u32 size, next}. The live map has 146 entries; 145 are gameconfig.xml's base
item (`Build` Any) and its x64 item, in file order, and the 146th (0x9f0123e3, size -1) is inserted by code
(0x93f980 through 0x155390, which sets an entry to -1).

The lookup 0x149060(config, hash, default) is damaged in the dump: its first 28 bytes were overwritten by two
`movabs rax, X; push rax; ret` jumps out of the image (the only ones in `.text`), and the on-disk `.text` is
encrypted. Its tail and 0x155390, which looks up the same map, give it whole: absent or -1 gives the default,
otherwise the size, raised to the default while [0x2e96fa8] is set. The engine runs it as a host function, and
lift.py refuses `push; ret`.

The parser's structures: 2314 registration functions (each calls the structure constructor 0xae9640, sets new /
placement new / delete with 0xae9720 and get-structure with 0xae9750, and registers its members' structures by
calling their registrations) sit on the list [0x4152180] that the static initializers fill. gameconfig.xml needs
fwAllConfigs' (taken by 0x15d7d0) and CGameConfig's (0x12bb4e0, 0x588 bytes, name hash 0xfbc958e3 = case-sensitive
joaat; the only `type` the file names), 33 in all, plus the container factories of the two static initializers
that list them (0x15d7d0, 0x137c590: 0x4f3420, 0x12bb4b0, ...). engine/tools/boot/registrations.py finds them.

## From game init to CPhysics init

After the config, 0x509bf0 sets pool sizes from it (0x76bc4f20 -> 0xfe9a10, 0x8da12117 -> 0xd516f0 = the ped pool
size [0x434ab4c], 0x74b31be3 -> 0xebb720) and copies CGameConfig fields (+0x54c, +0x550, +0x558) to globals, then
creates the window and render device (0x1c12400 at 0x50a05d). GTA's game state handler 0x23f0 (vtable 0x247b9f8)
runs 0x509bf0 in one state and 0x2540 in the next; 0x2540 calls 0x3030, which creates the ped pool (0xd4ef80:
0xd4e7a0 with [0x434ab4c]), the vehicle pool (0xed0620) and other managers, then runs the core init list
0x156e00(0x29c7b10, 1). That list (gameSkeleton: per-mode lists at +0x130, {mode, dependency levels, next}; systems
{masks, order, name hash, init, shutdown}, 0x28 bytes) holds CPhysics's init 0x10478d0 (hash 0xebfeb4c2, mode 1 ->
0x10460e0, mode 2 -> 0x1ef6fb0).

## CPhysics init 0x10460e0, in order

The physics world GTA's ped, vehicle and ragdoll code runs in: the level `[0x44696b8]` (also `[0x4ef0468]`,
phLevelNew's active level) and the simulator `[0x44696c0]`. CPhysics init is the only writer of either pointer;
the shutdown 0x1047580 clears them.

1. Sizes: `iVar2` = [ped pool +0x18] (the ped pool pointer 0x434a928, created by 0xd4e7a0 from 0xd4ef80, is stored
   xor-rotated with 0x434a930, valid when 0x434a920 & 1), `iVar3` = [[0x435f240] +0x10] (the vehicle pool manager,
   0xecf8e0 from 0xed0620); their sum n is the object budget. Thread-safe statics: max level objects 0x44697b0 =
   2n + 0x80, 0x44697b8 = 0xe4, 0x44697c0 = 2 * max, 0x44697c8 = half of it, 0x44697d0 the rest, 0x44697d8 = 4 *
   that, 0x44697e0 = the three pool sizes (0x10472f0, 0x1047340, 0x1047390) + n + 0xa3, at most 0x7ffe.
2. Three instance pools: 0x103c920 (default 0x8ba), 0x103ca50 (0x640), 0x103cb80 (size from 0xd4ea00 = [0x434ab4c]).
   Each asks the pool size map for its hash (0x149060) and stores the pool pointer obfuscated like the ped pool's.
3. The level: new 0x1d0, constructor 0x1ec61e0 (vtable 0x271a550), extents 0x1ec6c10 (-16000, -16000, -1700) to
   (16000, 16000, 2700) (centre +0x30, half size +0x40), max objects 0x1ec6c00, +0xc = max level objects, +0x44 =
   4000, 0x1ec6c60(0x708), 0x1ec6c80(0x108), the broadphase type +0x178 from the string "axisSweep3" compared with
   "level" (2), "axisSweep1" / "axis1" (1), itself / "axis3" (0), then 0x1ec6c70(4 * max level objects) and the
   level init 0x1ec6460: object array +0x50 (0x30 per object, state bits 3 = free), +0x58, +0x60 (0xff), +0x68
   (free list), +0x70 (instance pointers), the octree nodes +0x88 (0x30 each) with their free list +0x170, +0x1a0,
   +0x1b0 / +0x1b8, the deferred-update bitsets +0x100, +0x140, +0x150, and the broadphase 0x1ec6860 (+0x180).
4. The simulator: 0x1079700, new 0x968, constructor 0x10786f0 (vtable 0x2658410), 0x10786e0, init 0x1078eb0(sim,
   level, params): +8 the level, the managed colliders +0x868 (0x270 each, count +0x860), +0x878 / +0x880, the
   deferred add lists +0x918 / +0x928 / +0x938, pools +0x18 / +0x20 (0xd0) / +0x28 (0x358), the manifold lists
   +0x40 / +0x48 / +0x50 (0x105d1a0), the contact solver +0x10 (0x1f161b0), +0x30 (0x1066bb0), +0x38 (0x1079600).
   Then the contact callbacks 0x1079800 / 0x1079820, gravity 9.8 (0x1080f80), the sleep thresholds 0x1081400 /
   0x1081410 / 0x1081420 from the 30 Hz step, 0x1080fd0(1), 0x1080ff0(0.001), 0x1f16190(2), 0x1f161a0(2).
5. The material manager `[0x4ef0ab8]` (0x268, constructor 0x1ecdcf0, vtable 0x2656ec0): 0x1045630 counts the
   lines of `materials.dat` (asset folder "common:/data/materials", 0x1045120) and builds that many materials
   (0x70 each, +0x240) plus the material names 0x1045230.
6. Then 0x93a190 (the bounds store 0x3ed8d80, streaming module "BoundsStore"), the shape test scheduler 0x1047480
   ("ShapeTestAsyncSched": a 0x7850 object at 0x4469998 / 0x4f46398 and its worker thread), the fragment manager
   (0x3a28 at 0x3d73d60: 0x1004200, `common:/data/fragment.xml` 0x1004520, 0xd396c0), the rope manager
   (0x44696d8 / 0x44696e0 / 0x44696e8 / 0x44696f0, shader "rope_default"), 0x1002c00 (0x380 at 0x44696c8 with its
   callbacks), the 0xe0-byte objects at 0x44696f8, breakable glass ("breakableglass", 0x1ef6c10,
   "glass_breakable_crack"), and the job counts: 0x4ef09b8 = 0x141bc0 (the worker count), the five others the
   same or half, their inline flags 1.

The level's add-object 0x1ec7110(level, inst, state, ...) is reached from the simulator's add-fixed 0x107f1b0
(state 2; with 0x4469f33 set it also queues the instance at simulator +0x918 / +0x928).

## In the engine

One translated tree (lift.py `--open-sites --rdata-global --return-rewrites --text-pool`, 9154 functions): the
initializers (each a `--root`, run through `liftedCall`), WinMain and the main thread's start routine up to their
`--stop`s, the 2315 functions of the init list [0x4152180] that
0xac1fb0 calls (pushed by the initializers; `engine/tools/boot/init_list.py`), the methods of the vtables the boot stores (device, config), the functions
whose address the boot takes (`--taken`), the guards' return targets, 0x509bf0 cut at 0x509f9b after the config load and pool sizes
(`--stop`), CPhysics init
and the add-fixed. 0x509bf0's prefix before the config: 0x12e400, the parser [0x4152170] (0xac1ea0, 0xaf14c0),
0xaa02e0, 0xac1fb0, 0x137f00, 0x12e9d0, the devices 0x4f8660, 0x509270, and 0x1dd0, which reads the physical
memory size (GlobalMemoryStatusEx; the host reports the recording machine's). Calls through the `.00cfg` guard
slots go to the target (0x5081008 is `jmp rax`; 0x5081000 is `ret`). The host gives heap blocks, handles, files
and the CRT string and Win32 calls, the registry keys GTA reads from a table; COM, WMI and windowing calls the boot
does not reach trap, as do the imports on paths the reference does not take. The worker and job counts come from the
recording machine's 32 logical processors ([0x286b7bc], 0x141bc0): 30 dependency workers 0x142760 (0x142620), each
waiting on its auto-reset event (CreateEventA, SetEvent). GTA's heap runs on the host's VirtualAlloc reservations. Boot completion remains pending at display/D3D service boundaries, then renderer shader lookup.

### Threads

GTA creates its threads through 0x12c930 / 0x138370: CreateThread suspended (flags 4) with the wrapper 0x138660 and
a block {routine, parameter, ...}, then SetThreadPriority, the group affinity and ResumeThread. The wrapper stores
GetCurrentThreadId at TLS +0x598, turns on flush-to-zero (0x1c47840) and calls the routine (`call r14`). WinMain
then waits for its main thread (0x138780). CPhysics init needs them running: its material manager loads
`common:/data/materials/rumbleprofiles.meta` through the parser's async load (0xac6b30), which queues a read on
the streamer (0x12759a0 -> 0x12757e0 -> 0x1279130) into the request ring [0x4681bd0] (+0xc8c head, +0xc90 slots).
Only the thread routine 0x127a6b0 that the streaming init 0x1276b90 starts sets that ring (and the flag
0x4681bf0), and it serves the requests the semaphore [0x4681bc8] counts (0x12fce0 is ReleaseSemaphore).

The engine runs the threads one at a time (engine/src/boot/boot.cpp), each on a host thread of its own: the running
one keeps running until it waits on an object that is not signaled (WaitForSingleObject, GTA's semaphore wait
0x138150), on a critical section someone else holds, sleeps (Sleep) or spins (`pause`, lift.py `--pause`); then the
next ready thread in creation order runs. Sleep and timed waits count on the boot's own millisecond clock, which moves
on to the earliest wake only when no thread is ready; QueryPerformanceCounter and timeGetTime stay at the loop's frame
0 until the boot ends. A created or resumed thread runs at once, before its creator goes on (on
Windows it starts in parallel; the main thread's first use of the streamer comes long after). The host thread that
calls boot() runs the process's first thread and then GTA's main thread; the first thread's next step, the wait in
0x138780, never ends. Critical sections are kept as Wine keeps them (LockCount -1 free, +1 per enter and per waiter,
DebugInfo -1, so the wrappers 0x1388f0 / 0x138920, which skip a section whose DebugInfo is 0, enter them; measured
with engine/tools/boot/wine_probe.c). Thread ids are 4 (the first thread), 8 (the main thread), 12, ... in creation
order.

The startup's last step before the game loop, 0x12c8e0, starts the hang watchdog 0x12c4c0: it sleeps 1000 ms at a
time and, when the heartbeat 0x2e1d4f0 (QueryPerformanceCounter, written by 0xcf03f0 each frame) has not changed for
[0x286b710] = 60 wakes, calls the hook [0x2e1d4f8] and writes to address 0. It ends when bit 0 of 0x2e1d4e8 is set.

### 2026-10-03 frontier

Fragment completion now runs after correcting overwritten SetEvent/ResetEvent
imports. Streamer switch 0x12785da resolves all four targets; an index-writing
variant is rejected. Completion 0x1279830 uses portable simd::mfence/clflush.
The closure includes callbacks 0x1275780/0x1276350 and fragment XML 0xd392c0.

CPhysics rope init calls sampler creation through the RAGE device at [0x44c3950].
Native render init 0x11941eb stores the result of factory 0x1e7f910 there. The
factory selects [0x2944708] but also initializes the display singleton
(0x15b8ea0 -> 0x15b8fc0 -> 0x15b9080). Sampler vf+0x2b8 = 0x1e87a90
allocates a CPU descriptor, with no D3D12 resource call. The factory is translated;
its display calls remain explicit platform boundaries, not guessed answers.

The graphics predicate 0x12280 is an obfuscated constant true. Export init
0x146ab0 therefore copies [0x3e2ce78..0x3e2ce98] resolved by 0x781ab0 from
sl.interposer.dll; that resolver normally runs in graphics init 0x781c90, beyond
our current game-init cut. Boot runs the translated resolver before the device
factory. Its module/export metadata matches the installed PE; host services
accept both DXGI/D3D12 exports and their Streamline proxy identities. No DLL
code executes in the engine. Display initialization now uses measured adapters:
RegisterAdaptersChangedEvent 0x148464 returns E_NOTIMPL without writing its
cookie or signaling the event (DXVK vf+f0/RVA2a100; native probe matches), and
CheckFeatureSupport 0x148526 returns PRESENT_ALLOW_TEARING=true. Adapter
queries 0x148572/14860c and GetDesc3/device creation reuse the measured 1ecd390
interfaces. GetModuleFileNameA returns the same executable path as the startup W
query. Latest diagnostic stops at LoadLibraryExW, return RVA23eafb2; remaining
unsupported imports print their name and return address. Boot has not returned.

The next closure's Windows build test 0x23ebb00 uses VER_BUILDNUMBER with
VER_GREATER_EQUAL and leaves OSVERSIONINFOEXW size0. Wine ignores that size.
The native probe must carry GTA's RT_MANIFEST: without it Windows reports6.2/
9200; with it10.0/19045. All22 size0/284 threshold requests match the hosted
build query, including preserved success last-error and failure1150. The installed
ntdll VerSetConditionMask RVA3e530 chooses the highest selected type bit and ORs
(condition&7) into its three-bit slot; 524,288 native/host cases pass. Probe data
and manifest stay under data/scratch/engine-ambient; no game resource is committed.

InitOnceBeginInitialize/Complete use Wine's synchronous 0 -> 1 -> context|2
state machine, including failure reset and context output behavior: five probe
cases pass. The expanded lifter handles prefixed RET and eight REP compare/scan
forms; 800,000 native/translated cases match count, pointers and CF/PF/ZF/SF/OF,
including zero count. Evidence: data/scratch/engine-ambient/boot/{strings_check,
init_once_check,switch-check}.log (switch evidence is .txt), display-stop-gdb.log
and develop.log. Development boot binary is a diagnostic, not a shared-head
verification or gameplay result.

Driver-library loads in23eae40/23ed440 are metadata services: Wine loads msasn1,
cryptnet, wldp, cryptbase and nvapi64; drvstore/devobj fail with126 as GTA expects.
Flags0/800 load/free24 native/host requests pass. Fixed LocalAlloc/LocalFree13
requests pass, including zero-sized blocks and unchanged last-error. NVAPI's
private three IDs are absent; Initialize resolves at DLL RVA43e80. Under GTA's
Proton/display setup initialization succeeds0 (first lastError122, later preserved),
seven requests/0. Bare Wine's -6 result is excluded; outer gamescope shutdown
exits139 after complete outputs, not a successful process run. Native DLLs run
only in probes. Latest C++ diagnostic reaches SYS_GetDriverAndBranchVersion's
query at23a695b; startup still has not returned.

GDI's adapter-memory path 1ecbb80 now runs through the host's measured D3DKMT
open/query/statistics/close boundaries (24 requests, whole buffers, zero differences).
LUIDs are native 3f2/3f3; handle identities are normalized because DXGI warmup changes
native allocation numbers. Adapter CheckInterfaceSupport 146d8d uses IID248f158
and writes driver version002300000013270f. Device ARCHITECTURE/OPTIONS5 and four
RGBA8 MSAA queries 146e24..146f4b match the native probe. OPTIONS5 is output-only;
zero and poisoned buffers both become {1,0,11}. COM fixture8/0. Current diagnostic
stops on D3D12Core.dll metadata; standalone boot has not returned.

D3D12Core module/data metadata (SDK619, three requests) and process DPI context
(first -4 request succeeds, later denied5, three requests) are hosted from native
probes. Adapter/output enumeration reaches147241. Desc1 preserves padding;
output fields match one1920x1080 Wine display. DeviceName's bytes after NUL are
uninitialized DXVK local-stack residue and normalized to zero in the host, so
this descriptor has defined-field equivalence only. Display fixture10/0. Current
boot still has not returned; work-area/display-mode boundaries follow.

Output6 query aliases its parent with a retained reference (native releases1/0).
Work-area/mode-list/current-settings/remote-session contracts match61 native
requests. Six formats share31 display modes, including native partial-buffer
writes and MORE_DATA/count behavior. Settings preserve the name suffix afterNUL
and data past188. Native probe order matches device creation before outputs.
Monitor enumeration1477a9 runs translated147740, which stores at most eight
handles. Native monitor/DC/rectangle and parent result are measured; original vs
lift200k callback cases/800k checks0. Primary and nearest monitor queries return1.
QueryDisplayConfig1ecb85b returns one active72B path/two64B modes; display LUID3f2
differs from GPU3f3. Preserve source union tail36..63, capacity1 partial write/122
and capacity0 no-write/87. Six native whole-buffer contracts0. Effective DPI96/96
only writes four bytes per output, preserves guards/error. Diagnostic next enters
device vf+60 at15b916d: leaf1eccd90 sets+40 and clears+8. Boot has not returned.

Base adapter descriptor781f05 writes304B and preserves the followingFlags-sized
space. Cold Streamline support3e2cee0 returns21 for all ten queried IDs, preserving
AdapterInfo/unspecified padding/LastError (native20/0); initialized SDK behavior
is outside this pre-init contract. Blend cache118dc1a uses translated1e87b00
(80B CPU state, native/portable2.4M comparisons0). Format switch1c11e00 now allows
unrelated self-XOR before the table load; bounded-index writes remain rejected.
Native65536 dirty-upper-bit input comparisons0. Declaration-cache1190374 CPU
factory1e7a380 and packed-element conversion119055c/1e87930 pass3.8M native
comparisons0 with controlled allocation services. Next buffer placement11929ce
uses1e89450/1e88030, requiring real backend allocation/address/upload services
(the inherited fragment placement reached these too). Boot has not returned.

Buffer CPU placement11929ce now follows1e89450/1e88030 and allocator callback
1ea2a5e->1e9f460. Its128-bit compare/exchange1e9f0b3 goes through simd.h,
including RAX/RDX/ZF effects (2M native cases/8M comparisons0). Like existing
scalar translated RMWs, the portable implementation requires serialized threads.
The device global4e87af0 is still zero: native initializer1e7fc20 (RAGE device
vf+300) writes it. The factory alone does not initialize the native device.

The callback's resource boundary1e9f5e7 is ID3D12Device::CreateCommittedResource
(vf+d8), with heap properties20B, heap flags0, descriptor56B, initial state,
null clear value, IID_ID3D12Resource (696442be-a72e-4059-bc79-5b5c98040fad)
and an output resource pointer. Descriptor fields are dimension1, alignment0,
width=max(requested32-bit size,4MiB), height1, depth1, mip1, format0, sample1/0,
layout1, flags0. Padding4..7 and52..55 is untouched. Heap selection is native
CPU logic over flags/config, not a renderer guess. Production-emitted callback
vs original200k cases per native/portable SIMD passes2.8M comparisons0, including
100k custom-heap selections per path. Allocation-context query and a failing
resource creation are controlled test boundaries; resource lifetime and successful
allocation are not covered. Input size/guards, defined descriptor fields, IID,
flags, state, return and call counts are compared. Real resource creation,
Map/Unmap and GPU addresses remain engine-render services. Boot has not returned.

Graphics initialization1e7fc20 (vf+300) is now a translated entry before Physics,
with its native0/1 result checked. Workers1e7afd0 and1e813f0 are translated too.
The second worker reaches native window creation1f42dd0/message loop1f43400;
these stop explicitly pending the standalone SDL/platform-window bridge. No HWND
or surface is fabricated. Window and GPU services remain required; boot has not
returned. Metadata adapters match27 native contracts: auto-reset CreateEventExA
sets error0, NULL MonitorFromWindow returns0/1/1 for flags0/1/2 and sets1400,
Device0..6 QueryInterface/repeated create share the live object/refcount, queries
preserve LastError and creates set203. Six init exports preserve LastError;
opaque module identity is normalized, installed DLL RVAs retained. API probes
completed before gamescope shutdown139; that outer exit is not a passing test.

## Window/platform boundary (2026-10-03, ten-owner split)

`1e813f0(settings)` is the graphics-window worker, launched by `1e7fc20`.
`settings+0` is the NUL-terminated narrow title, `+94/+98` are requested client
width/height, `+b8` controls showing the window, `+b9/+ba` feed display modes.
It calls `1f42dd0(parent,width,height,title,rect*,show,mode,extraStyle)` with
`parent=G2e1db18`, initial RECT `{0,0,width,height}`, `mode=(b9||ba)`, and
extraStyle0. The HWND return is stored at **G2e1db08**; zero traps. These are
native image VAs/offsets, not SDL handles. The platform owns the real window;
boot owns translated RAGE display state and any opaque handle adaptation.

`1f42dd0` is translated whole, including native rectangle helper `1c39490`.
Do not substitute the entire function with a successful window handle: it also
updates display settings via G2708de8, computes style/exStyle through vf98/vfa8,
changes the requested client dimensions after platform constraints, and applies
show/topmost/focus policy. It returns a native-sized opaque handle or0. When a
parented creation fails, native code retries unparented with a copied rectangle
and extraStyle0; it does not retry an already unparented failure.

The remaining actual platform calls are:

| Boundary | Input/output owned by the service |
| --- | --- |
| GetWindowDpiAwarenessContext/HostingBehavior; SetThreadDpiHostingBehavior | Parent handle, awareness context and thread behavior; process DPI -4 is already measured. |
| LoadIconA/LoadCursorA/GetStockObject | Icon32512 from current module, cursor32512 from module0, stock brush4. |
| RegisterClassW | WNDCLASSW72B: style8, WndProc1f435f0, extra bytes0/0, current module, icon/cursor/brush, no menu, installed UTF16 class name. Class atom stored as u32 atG2e1db30; failure takes native fatal path. |
| AdjustWindowRectExForDpi | Mutable RECT16B, native style, menu=false, exStyle, selected output DPI. Return status is ignored by this caller; the rectangle writes are consumed. |
| GetSystemMetricsForDpi | Indices60(max height),59(max width), selected output DPI; used only when the output's +118 flag is clear and mode permits clamping. |
| CreateWindowExW | exStyle, installed UTF16 class, byte-widened title, style, RECT left/top/right-left/bottom-top, native-selected parent, menu0/module0/parameter0. Return opaque real window or0. |
| GetDpiAwarenessContextForProcess/AreDpiAwarenessContextsEqual | Process0 and comparison with -4; called in native show policy. |
| ShowWindow | Native command1,2,or3 from style bits. |
| SetWindowPos | Window, insertAfter=-1, x/y/w/h0, flags3; a second call with insertAfter=-2 when native display policy requests it. |
| UpdateWindow/SetFocus | Created window. |

`1c39490` resolves selected adapter/output through `15b8ea0`, adapter vf8;
missing adapter/index/output returns `{0,0,width,height}`. Output+40/+48 is the
monitor RECT, +f0/+f8 work RECT, +e8 DPI, +118 rectangle-adjustment policy. The
native algorithm expands by the OS border, optionally clips client dimensions
to system max tracking sizes, then centers using native integer arithmetic in
the monitor or work rectangle. Full emitted function vs native:200k cases per
native/portable SIMD,800k comparisons per path/0. Four input modes each50k:
no adapters, null adapter, null output, present output. Entire caller record,
rectangle/dimension guards, return and ordered service requests compared. OS
border/metric answers are controlled boundaries, not a Windows/SDL equivalence
claim. Fixtures: `data/scratch/engine-ambient/boot/window-rect-check*`.

The current diagnostic stops at **LoadIconA**, return1f42ec1. No game/window
was created. Message loop `1f43400` and pump `6d8220` are translated to explicit OS boundaries.
The loop first signals
G4f07728 through1388d0, then WaitMessage, increments byteG4f07598, calls WaitForSingleObject(G4f075b0,0) without using its result, calls native
message pump6d8220, decrements the byte and releases one semaphore count. It calls optional G2e1daf0 after each pump and exits on
the pump's nonzero result. Native6d8220 drains PeekMessageW(remove1),
TranslateMessage and DispatchMessageW, stopping at WM_QUIT0x12, and updates
cursor/focus/input state. A platform wake must feed translated WndProc1f435f0;
it must not execute an original-code pointer or simply skip these state writes.
Actual SDL message conversion/pump scheduling and WndProc callback closure remain open.
The emitted outer loop matches200k native cases/4,245,612 ordered boundary calls,
including optional callbacks,8-bit wrapping and full pump return values whose low
byte controls exit. Wait/pump/synchronization answers are controlled boundaries;
this does not verify the input pump itself or SDL event conversion.

### Exact committed-buffer heap selection

At1e9f5e7, the20B heap properties are fiveu32: Type, CPUPageProperty,
MemoryPoolPreference, CreationNodeMask, VisibleNodeMask. Initially
`{(flags>>12)&0x3ffff,0,0,1,1}`. If Type!=1 that is the final descriptor. Type1
becomes custom4. Let `kind=flags>>30`, `uma=selectedAdapter+1478`:

- UMA and kind2/3: CPUPageProperty3, MemoryPoolPreference1.
- UMA and kind1: CPUPageProperty3 when G4eeb545 is nonzero, otherwise2;
  MemoryPoolPreference1.
- All other Type1 cases: CPUPageProperty1. If kind!=0, pool1. Otherwise
  pool=`2-selectedByte`: flagsbit0 selects G4eeb530 when bit7 set, otherwise
  G4eeb544; absent bit0, bit1 selects G4eeb540; absent both, bit2 selects
  G4eeb53c; no bits selects G4eeb530. These are native byte values, not booleans
  coerced by the port.

Renderer consumes these emitted fields unchanged. The observed first buffer
has flags100b,size6000,state0 and grows to4MiB; its final heap tuple has not yet
been observed through successful device startup. Descriptor oracle2.8M/0 covers
all branches with controlled failing CreateCommittedResource, not GPU success.

### Retained frame dispatch

`boot::frameStack()` exposes the retained main-thread return slot only after
successful startup; it fails while boot is incomplete. `boot::runCallback(rsp,
routineVA,rcx)` dispatches through the existing translated function table, with
an aligned supplied entry stack and current boot TLS/services. This covers
physics deferred107d630 and completion callbacks without copying boot code into
the physics tree. Unknown functions keep the existing explicit failure. Calls
must remain serialized on the boot thread; the TimerHost passed to boot must
outlive subsequent frames. Startup completion is still required before the world
scheduler may consume these objects. The old end-of-boot timer-pointer clear is
removed because the same native services are used by frame callbacks.

Publishedb161c5aec callback dispatch:100k original device-ready leaf calls match
12.8M guarded object bytes. This checks the exported dispatch boundary without
claiming successful boot or initialized simulator/world objects.


### Renderer-backed COM buffers

`boot::setBufferFactory` binds the real renderer allocator before resource
creation; device lifetime must exceed every resource. The boot library stays
independent of Vulkan. `CreateCommittedResource` reads the native20B/56B
heap/descriptor layouts, excludes descriptor padding, passes named fields and
initial state unchanged, and owns the returned `GpuBuffer`. No bound backend is
an explicit stop. Unsupported backend descriptors/errors remain explicit
exceptions, not invented native success/failure results.

Device/resource vtables hold opaque dispatch tokens at image RVA8000000..8000090,
which `liftDispatch` routes to these C++ services. They are never executable
addresses. Supported resource slots are QI, AddRef, Release, GetDevice, Map,
Unmap, GetGPUVirtualAddress and GetHeapProperties. Unimplemented slots remain
explicit unknown-target failures. Resource creation retains one parent device
reference; final Release destroys storage and releases the parent.

Native `d3d_probe.c::resources` measured six heap tuples: default1,
upload2,readback3,custom4/CPU1/pool2,custom4/CPU2/pool1,custom4/CPU3/pool1;
node masks1/1 throughout. All create successfully. Map on default/customCPU1 or
subresource1 returns E_INVALIDARG without writing the output; the four
CPU-visible heaps map and nested maps return the same base pointer. A range
4097..5000 on a4096-byte buffer succeeds too: it is advisory. The adapter treats
out-of-bounds advisory ranges conservatively as a whole-resource visibility
operation for the backend. Return codes, output guards, LastError and refcounts
are checked; actual pointer/VA identity is only compared relationally. LastError
staysDEADBEEF throughout all measured resource calls. Native probe output
`data/scratch/engine-ambient/probe/resource.out` endsCOMPLETE; gamescope139 after
completion is not a passing process exit.

`tests/boot/resource.cpp` runs the same native contracts against actual Vulkan
allocations plus remap contents and translated AddRef/Release dispatch. Publishedc50240edf Linux/Windows PASS;6 heaps/222 checks0, Vulkan clean. This is a resource service test, not boot completion or a
window/render result. Graphics window services still gate integrated startup.


### Native CRT memory call effects

The installed UCRT memory helper also changes volatile GPRs/XMMs and, for
memcpy/memmove, saves RSI/RDI below its entry RSP. Vehicle replay exposed these
bytes when a later routine consumed the stale stack. `native_memory.h` (vehicle
owner's74f15deea,300k calls/10.2M comparisons0) supplies portable full effects.
The shared runtime includes it; lift.py now distinguishes normal CALL (entryRSP
current-8) from import-tail JMP (currentRSP). Boot's33 import-tail statements
are regenerated. Three production-emitted thunks2479f10/20/30 against installed
UCRT:300k calls/10.2M register/full-stack/memory comparisons0, including overlap
and source ranges containing the native stack saves. No original DLL code runs
outside the oracle. Other owners regenerate their own trees; byte-only helpers
remain in runtime.h while older generated consumers still use them. They are not
used for boot's CRT imports. Boot host buffer clears use ordinary memset because
they are host operations, not native guest calls.

### Window procedure and frame callback boundary (2026-10-03 20:59)

WndProc1f435f0, message router6d8570 and their native input/IME closure are
translated. Individual unsupported platform imports stop explicitly; no synthetic
HWND, keyboard/IME state or window result is supplied. Native window worker1e813f0
runs on a host worker thread. SDL calls must be marshalled to the platform UI
thread or operate through an adopted live window, preserving the guest waits.
The installed GTA RT_GROUP_ICON32512 exists and must supply the real icon asset.
`wine_probe --window-metadata` records72 DPI/style rectangle requests and6 metrics;
`data/scratch/engine-ambient/probe/window-metadata.out` reachedCOMPLETE (outer
headless gamescope later exited139, so not an end-to-end process pass).

`runCallback(rsp,routine,rcx,rdx,r8,r9,xmm)` dispatches the existing translated
routine and returnsRAX. `xmm` is three raw32-bit scalar inputs forXMM0..2; remaining
lanes/registers start zero. The guest entry stack and current TLS remain caller
owned. This supports physics submission1053e30 and its frame dt boundaries without
copying their already-translated bodies. It does not make an incomplete boot usable.

### Installed window icon (2026-10-03 21:18)

`window_resources.cpp` reads mapped PE resources14/32512,3/selected ID,language0409
from the user's install. Native user32 exact-size selection16/24/32/48/64 chooses
32-bit DIB4/8/12/16/20. Bottom-up BGRA becomes top-down RGBA, including source alpha;
32px output matches native GetIconInfo/GetDIBits all4096 bytes. Other encodings and
unmeasured sizes fail explicitly. LoadIconA retains that actual asset's identity;
platform icon() copies it when a real window is created. Native probe reachedCOMPLETE
before outergamescope139; no gameplay window/render or boot-return claim.

### Native upload command schema (2026-10-03 21:53)

The renderer's `gpu_queue.h` owns actual GPU recording/submission/completion;
boot decodes these CPU/COM layouts. Disassembly evidence is
`scratch/engine-ambient/boot/gpu-command-sites.json` (33 consumed methods,
original .pdata boundaries, not a linear scan through padding).

`1e81720` creates allocator/list arrays. At `1e817a6`, Device+48 is
CreateCommandAllocator(type=original function EDX, IID at2717320,
out=array element). At `1e8186e`, Device+60 is CreateCommandList(nodeMask1,
same type, allocator selected from the first array, initial pipeline=null,
IID at2717330, out=second array element). It immediately closes each new list
at `1e81880` (List+48). Allocator Reset is +40; List Reset is +50 with the
allocator and null initial pipeline. Upload `1e8897a/1e88990` resets the
64-slot allocator/list ring after its matching fence/event wait.

| Consumer | Registers at the call; stack offsets refer to CALL-site RSP |
| --- | --- |
| `1e88e31`, `1e88ec2` List+`d0` ResourceBarrier | RCX list, EDX1, R8 points to one32B record: type0/flags0 at+0/+4, resource qword+8, subresourceFFFFFFFF at+10, before u32+14, after u32+18. First transitions original state to COPY_DEST400, second COPY_DEST400 back to original. Tail+1c is padding. |
| `1e88e76` List+`78` CopyBufferRegion | RCX list, RDX destination resource, R8 destination offset (native sign-bit selection from index flags), R9 upload source resource, stack+20 source offset, stack+28 byte count. These are full64B-size values; no resource-address substitution. |
| `1e88ed6` / `1e7ef0c` List+`48` Close | RCX list; HRESULT consumed by other callers and must reflect real backend status. |
| `1e88efa` / `1e7ef21` Queue+`50` ExecuteCommandLists | RCX queue G4e87b28, EDX1, R8 points to one list identity. |
| `1e88f28` / `1e7ef46` Queue+`70` Signal | RCX queue G4e87b28, RDX fence, R8 incremented native context counter. Upload context fence+10/counter+50; other context fence+1a8/counter+1c0. |
| `1e88951` Fence+`48` SetEventOnCompletion | RCX upload-context fence+10, RDX requested ring counter, R8 native event+18; immediately waits INFINITE at1e8895d. |
| `1e7d25b` / `1e7d2e8` Fence+`40` GetCompletedValue | RCX fence. UINT64_MAX invokes device-loss path, not success. |
| `1e7d2b5` Fence+`48` SetEventOnCompletion | RCX fence, RDX required value, R8 context event+1a0. Native loop waits50ms then rechecks actual completion. |

Device-init `1e806f7` creates DIRECT queue descriptor2717070={0,0,0,1}
into G4e87b28. `1e807bc` creates COMPUTE2717094={2,0,0,1}, then releases
that temporary at1e807d4. `1e8072b` creates fence(initial0,flags0) into
G4e89998. Required IIDs: queue0ec870a6-5d7e-4c22-8cfc-5baae07616ed,
fence0a753dcf-c4d8-4b91-adf6-be5a60d95a76. These raw structures are
already in the user's mapped image. Pending event registrations remain
boot-owned and can publish `hostSetEvent` only on serialized guest turns;
a GPU completion thread must not mutate guest scheduler objects directly.
Buffer transition barriers are a required backend extension before treating
the native upload path as complete; this schema is not a boot-return claim.

### Actual command COM hosting (2026-10-03 22:32)

`setCommandFactories` binds queues, command lists and timeline fences from the same actual
GraphicsDevice as `setBufferFactory`. Device virtuals+40/+48/+60/+120 create their
native objects. Allocator IID at2717320 is6102dee4-af59-4b09-b999-b44d73f09b24;
base graphics-list IID2717330 is5b160d0f-ac1b-4185-8ba8-b3ae42a5a455. Native
entry/CALL-site stack adjustment is shared with the existing resource adapter.

The allocator tracks native recording generations; its backend command storage is
owned by each real command list. Open allocator/list Reset and repeated Close return
native E_FAIL. Unsafe reset before actual GPU completion stops explicitly. Queue
submission retains pending lists/allocator state after client Release. Fence event
registrations retain actual timeline storage; only the serialized guest scheduler
polls completion and signals its Win32 event. Finite waits expire against the boot
clock while real completion waits advance it by elapsed wall time. The shared
resource/command/callback suite3/3 passes, including64 uploads/262144 byte comparisons0.
This hosts the consumed upload boundary; other COM virtuals still stop and full boot
has not returned.

### Window creation callback boundary (2026-10-03 22:47)

Actual startup with bound GPU/UI services first reaches native device-window vf98
`1c393b0` at1f42f71. This pure style selector reads object bytes54/55/61 plus
globals2e1db18 (parent window) and4f07578. Its vfA8 companion1c39410 emits
extended style100 only when the native global and low-byte mode are nonzero.
Both are translated bodies, not constant answers. The selector's16 combinations
of base4ca0000,visible10000000,frame1000000,sysmenu40000 and min/max10000 are
now included in native rectangle probes.

CreateWindowExW at1f4311e supplies exStyleRCX,classUTF16RDX,titleUTF16R8,
styleR9; CALL-site stack+20x,+28y,+30width,+38height,+40parent,+48menu,
+50module,+58parameter. Parent is null or the existing native window; menu/
parameter are null, module is the owned executable module. Creation requires
real PlatformWindow ownership on the UI executor and guest WndProc1f435f0
delivery on the requesting serialized guest thread. Merely returning an SDL
pointer omits required native callbacks: WM_CREATE reads CREATESTRUCTW style+30
and extendedStyle+48 into the translated window manager (width+24,height+20). UI callbacks must not dispatch
guest code while holding the UI executor/guest scheduler locks.

Reference protocol probe records visible overlapped/popup classes and57 synchronous
messages across create/position/update/focus/destroy. Pointer values are normalized
by identity, not reusable handles. Window DPI context18 differs from process34;
hosting behavior0. These are inputs to the remaining platform adapter, not a
boot completion claim.

### Guest TEB ownership

`engine/include/tse/native_teb.h` supplies `tse::nativeTeb()` and `NativeTebScope` for actual caller-owned Windows TEB storage. The scope borrows its pointer, preserves its TLS slots and restores the preceding scope on return or exception. Boot's default `gTeb`, slot array and `.tls` block belong to each host thread. Boot guests still take serialized turns; the host import/scheduler state does not become concurrent through this change. `useTls` initializes/restores the default guest block as before.

The lifter routes `--gs gTeb` through the accessor when regenerating a translation. Other explicit GS expressions retain their own APIs. Owners must regenerate their own trees before relying on an actual-TEB scope; older generated `gTeb` expressions use only the thread-local default. Never bind one mutable TEB to guests that execute concurrently. The caller's TEB and TLS must outlive the complete worker call, including nested boot callbacks. UI requests do not run translated callbacks.

### Window construction adapter stage

The original `wine_probe --window-geometry` measures eight hidden real windows
(overlapped/popup, positive/negative origins, even/odd dimensions) and56
`WM_WINDOWPOSCHANGED` default-handler calls. The default handler tests the
NOCLIENTMOVE1000/NOCLIENTSIZE800 bits, independently of SWP_NOMOVE2/NOSIZE1;
it sends Move then Size using actual client bounds/origin, ignoring the proposed
WINDOWPOS dimensions. Popup creation sends Size then Move before showing it.
MAKELONG widens through signed LONG: negative Y sign-extends LPARAM to64bits.
The adapter queries actual PlatformWindow geometry on the UI executor and
delivers guest callbacks on the requesting guest/TLS. Minimized/maximized
geometry cases remain required, as does the complete Show/focus/paint protocol.
On published7db7656a0 the canonical window_create test compares the original
probe notifications and passes12 actual creations/2 device paints/56 geometry
routes/1034 guarded contracts0. Source output is
data/scratch/engine-ambient/probe/window-geometry.out (COMPLETE,outer139 separate),
shared result boot/window-geometry-shared.log. This is no boot-return claim.

Native `--window-create` additionally checks `CREATESTRUCTW`: style+0x30 retains the requested style, exStyle+0x48 is normalized (overlapped10cf0000→ex100; popup90000000→ex0), width+0x24/height+0x20 are640/360 and xy40/50. Live `GWL_STYLE` includes CLIPSIBLINGS04000000. Window DPI context18, default hosting0 and EnableNonClientDpiScaling0/error120 come from the installed user32. Callback rejection at either WM_NCCREATE or WM_CREATE destroys the nonclient state and returnsnull/error1400. Success LastError varies with internal native focus/callback history; callers must inspect it only on failure.

The adapter owns the actual PlatformWindow and decoded installed icon. Construction queries/callbacks operate while its identity is registered. SDL operations marshal to the UI executor; translated WndProc runs on the requesting guest/TLS. Initial construction messages are generated from the request and actual geometry, never replayed from the57-message probe. Unsupported default messages, child/default-size creation, focus/position and event queue remain explicit gaps at this stage.

`wine_probe --keyboard-layout` measures the reference user32 keyboard metadata: current/default thread returnsHKL08090809 (hostLANGen_GB); GetKeyboardLayoutList has one entry. Count-only query clearsLastError0; positive capacities1..8 write exactlyone8-byte entry and preserve the error/output guards. Startup queries onlythis default thread identity in WM_CREATE6d8cdc. This metadata does not supply physical key events or symbols. SDL key state/delivery and layout changes remain the actual platform input boundary; other-thread/layout activation requests are explicit gaps.

### Window visibility boundary

Native virtual `1c39a90` (called at1f431c4) checks current TLS638/590, calls
ShowWindow on G2e1db08 with3 for nonzeroBL or9 forzero, then writes object54=BL
and56=BLxor1. The translated body retains those guard calls and current TEB.
Reference `--window-show` measures52 requests over hidden/visible framed/popup
windows plus13 invalid handles. Visible-normal commands1/9 emit no messages,
preserveLastError and leave actual bounds unchanged; this is the currently
hosted edge, additionally gated by actual platform keyboard focus. Invalid
handles return0/error1400. Maximize/minimize/hide/activation transitions still
stop: they require actual platform geometry and generated guest callbacks.
The captured reference geometry is evidence, never a runtime size answer.

Native SetWindowPos at1f43235 and1f4327b uses after-1/-2, all coordinates0,
flags3 (NOMOVE|NOSIZE). EntryRCX=window,RDX=after,R8d=x,R9d=y; CALL-site
stack20=width,28=height,30=flags. WINDOWPOS definedfields are HWND0,after8,
xy10/14,wh18/1c,flags20; trailing4bytes are undefined padding. Native46 callback
carries requested fields;47 is emitted onlywhen topmost membership changes,
with actualouterxy/wh andflags1803. Repeatedsameorder omits47. Hosted-1/-2
uses actualPlatformWindow::topmost onUI and livebounds after callback rewriting;
unsupported shape/order rewrites stop. SuccessLastError varies in the reference
and is not used by these native call sites. Otherposition/focus transitions
remain required before claiming a complete window/message boundary.

### Pending native paint and focus

UpdateWindow at1f43289 sends the first pending WM_PAINT(0xf,0,0) synchronously;
reference DefWindowProc validates it so the second call sends nothing. Boot
retains that pending-region state. `WindowPaint`, supplied as the optional third
`setWindowServices` argument, receives the actual PlatformWindow and COLORREF0
from the installed black class brush. It runs onUI; no caller window/painter
resource may outlive the synchronous call without an explicit release contract.
Absent painter stops, and the region clears onlyafter actual painting succeeds.
Renderer owns the device clear/present implementation. Later expose/invalidations
must update the region through the real platform event stream.

SetFocus at1f43295 currentlyhosts onlythe alreadyfocused livewindow edge: actual
platform focus mustequal itsidentity, returnssamehandle/preservesLastError and
emitsnomessages. Changingfocus remains explicit. These APIs do not prove boot
return: actualcc09 startupstops within topmost's WndProc at1f443e4→1e97440.
That CPUquery uses swapchainG4e87ac0 vf58GetFullscreenState(BOOL*out,nulltarget),
or nativefallback byteG44c3a2e ifno swapchain exists. The root is translated;
nonnullswapchain remains an actualdevice/window service boundary, not a guessed
fullscreen result. All guard/TLS/error branches retain the original code.

## Native XInput import provider

Installed GTA imports XINPUT1_4 ordinal2/3 at IAT5121f9c/5121fa4. They call the shared nativeXInputGetState/nativeXInputSetState adapter through boot::setXInputServices(NativeXInputServices*); ordinal5 is not a GTA import and is not manufactured here. Bind the actual device provider before guest workers start, keep it alive through every callback, and remove it only after workers stop. A query retains its binding without holding the registry mutex across the provider; replacement/removal during an active import throws logic_error. An unbound import throws rather than supplying an absent-controller guess.

The thunk masks user to the native32-bit DWORD and zero-extends the returned status; state/vibration pointers refer to the guest's actual allocation. The adapter owns the installed16-byte state/4-byte motor ABI and Guide/focus/packet gates. Snapshot returns the already sampled raw device state and report revision without pumping SDL, incrementing packet from a query or changing control/task history. inputAllowed is actual focus/input suppression, separate from polling suspend/resume. The runtime owner performs real motor/lifecycle IO and retains its device. No executable code runs in this boundary; the controlled original DLL oracle is test-only.

## Native window message wait frontier (2026-10-04 01:18)

Published28c3a3017 originalCPU callback oracle passes1.6M calls with surroundingflag/object/stack guards0. ActualGPU/UIstartup now reaches nativewindowworker WaitMessage (return1f43426). Startup has not returned; this is the current required platform/guest-scheduling boundary, not a window-loop skip. Initialpaint output was buffered before the diagnosticabort, so thatlog alone proves no actualpaintcount.

Originaluser32 --window-messages probe in the installed GE-Proton prefix confirms: WaitMessage on newly posted WM_APP+17 returns1/preserves DEAD LastError; PeekMessageW(nullptr HWND,unfiltered,PM_NOREMOVE) returns1,sets1400 andwrites the complete48B MSG withpadding0. The old message stays queued, but its newness clears. A second WaitMessage blocks until the real delayed WM_APP+18 post (measured60ms),then returns1/preserves LastError. Two PM_REMOVE calls return the original then new message; the third returns0/preserves LastError and all48 outputbytes. No synthetic wake or queue-clock advancement is permitted. Message struct layout: HWND+0(8),UINT+8(4),pad+c(4),WPARAM+10(8),LPARAM+18(8),DWORDtime+20(4),POINT+24(8),tail+2c(4). Message time/coordinates are actual posted-event data, not guessedframevalues. ProbeCOMPLETE followed outergamescope139 separately.

SDL UI operations must collect actualevents while guestmessage state changes and WndProc execute only on the serialized owningguest turn/TLS. The window worker must park when nonewmessage exists, allowing othernativeworkers tocontinue. Eventqueue readiness cannot be replaced with a successful return, sleep tick, or old queuedmessage. Keyboard/gamepad report observers retain their physical event/update ownership; snapshot reads must not pump a new frame.

### Posted-message CPU/scheduler boundary

`boot::setMessageSource(MessageSource)` binds the required serialized source. It receives0 for a nonblockingpoll or at most50 for a boundedwait and returns `vector<PostedMessage>`: eachentry has its actualguestowner threadID and the complete48-byte `WindowMessage` from the realposted event source. All UI collection mustmarshal toUI; providers do notdispatchguestcallbacks. Message time/cursorpoint are required actualsource inputs, not values synthesized from a game frame. Retain the source and its owners through parkedworkers. Replacement/removal rejects while a source callback or nativewindowwait is active. Missing source and unknownowner thread reject explicitly. This is a posted-message contract; synchronous lifecycle/sent callbacks remain a separate required adapter.

`WaitMessage` first polls the actualsource. Withnewqueuebits it returns1 without consuming the message/newness. Otherwise the owningguest parks and otherready nativeworkers continue. A parkedworker resumes onlyonnewposted messages; no elapsed-time wake or unconditionalsuccess exists. When allguests wait indefinitely, bounded actualsource waits can publish events on the serialized turn. `PeekMessageW` currentlysupports onlynativeboot's unfiltered HWND0/PM_REMOVE1 and measuredPM_NOREMOVE0; unsupportedfilters/flags reject. It clearsnewness, preserves all48bytes onempty, or copies/removes the nextnativeMSG. Nativeposted-thread messages leave LastError1400 on success; window-message validation/error semantics remain an explicit required boundary and reject beforequeue removal/outputwrites. Runtime SDL/native-message producer is not implemented by the controlledprobe provider. No completeevent-loop/input/boot-return claim.

Posted-messageCPU boundary publicationefa75021d passes61 production/native-capture guards0. Originalvalidwindow WM_APP23 probe adds livewindowvalidation:successfulPeek preservesLastError (nullthreadpeek sets1400); thecomplete48-byte nativeMSG hasDWORD+c=1 in that capture and0 for thread messages. Later key-message captures vary0/5555 on the sameUnicodewindow: +c is indeterminatepadding, not aUnicode tag. Preserve capturedbytes; do not inferpaddingzero generally. Nativecustom-messageTranslate returns0/preserveserror. Dispatchpassesfull64-bitWPARAM/LPARAM toitsprocedure andretains64-bitLRESULT,withouttouchingmessage bytes. Nullthreadcustom dispatchreturns0/preserveserror; destroyedwindowcustom dispatchreturns0/error1400withoutprocedurecall. Same-threadlivewindow validation and theseWM_APP edges arehosted; system/key/timer/paint dispatch stillrejects untilitsowncontract isimplemented. The actualSDL/nativeposted-message producer isstillrequired; thecontrolledprobe sourceis test-only.

### Window geometry and message-clock continuation (2026-10-04 03:09)

The expanded geometry source has16 hidden/visible framed/popup windows,112
position-default routes,273 guarded DPI-point calls and48 live monitor calls.
DPI96 conversion does not change the POINT; inclusive actual outer bounds decide
BOOL. Other DPI scales remain required. MonitorFromWindow returns the opaque
identity bound to the sole actual SDL display; multiple displays remain required.
Native rectangle-store1c39340 and its monitor-change tail are translated whole.
Shared callback checks1.7M original object/global/stack cases0; monitor-null is
the checked early tail edge, not full monitor-manager initialization proof.
Shared5810a111b actual window check20creations/2GPUpaints/2497contracts0.
Startup paints then stops at the required posted source, never returns.

Original --window-key-messages checks controlled PostMessage+SetKeyboardState,
not physical input. Translate(WM_CHAR102) returns1/preserves the whole input and
error; key translation queues a new CHAR timestamp/point. MSG+c is undefined
padding, not Unicode metadata. Shared139fe8f41 messages66 guardedchecks0.
Renderer retains actual X11 keyboard event time/rootpoint with explicit clock
provenance; native clock conversion remains open. Initial native Show/focus/
nonclient paint/erase callbacks remain required before physical SDL events can
be folded into the posted queue. No recorded lifecycle replay or empty provider
may replace those callbacks.

### Required current platform clock

TimeGetTime now reads the actual PlatformVideo native millisecond clock on the
UI executor, even before window creation. The fixed one-hour plus frame-counter
uptime is removed. Bind video/executor before startup; retain both through all
clock reads and guest workers. Missing or unsupported clock domains stop. This
is separate from the deterministic QPC/frame TimerHost. Current X11 clock
samples and keyboard metadata share the explicit X11ServerMilliseconds domain.
Native Win32 posted-key time conversion remains unproven: the physical Wine
fixture deactivates and receives no key MSGs. It supplies no conversion proof
and does not authorize a fixed offset or later cursor query. Actual posted
producer and full activation/erase lifecycle remain required.

### Startup debug queue CPU boundary (2026-10-04 09:27)

Native phase156e00 calls12f8e0. Its6 instructions drain12f6e0 on the global
2e1d398 then tail-call12f930 on2e1dc60. Drain processes the32-entry ring at
2e1de80 under its native semaphore2e1e0b8 and optional critical section2e1e080.
It preserves intrusive callback traversal frames and reads each next link after
callbacks mutate the list. Enqueue12f620 checks count32, advances/wraps the tail,
copies the message qword and releases the semaphore. The barrier retains native
enable flags+1f1/+1f2, atomic task references, currentTLS+638/+180/+140, QPC
and callback/wait/release order. Eight register-held API CALL sites preserve
original return-slot writes. No executable code is invoked by these runtime bodies.

Existing C++ initializer145760 owns the initial storage:145f1e invokes the
56-instruction constructor12e880 for2e1dc60, creating four zero-count/max0x7fff
semaphores at+28/+30/+38/+40 and clearing enable flags.145f70..14600f fills the
32 ring slots and initializes its critical section/semaphore/count/head/tail.
Do not manufacture barrier+10/+18/+20 objects or enable flags: actual registration
and worker lifecycle must produce them.12eb00 dispatches/control-flips this
manager; it is not its constructor. Canonical initializer/constructor bodies
are retained rather than duplicated or replay-seeded.

Shared076a84c88:12,000 original drain/barrier/wrapper calls/442,486 complete
CPU-stack-state-order-handle checks0; enqueue30,000 retained calls/150,0000.
The oracle supplies controlled native API/task boundaries and ready fixture
objects; runtime uses registered boot handles and existing services. This proves
CPU code under those boundaries, not actual worker startup, contention or boot return.

### Native file line service

The canonical boot tree now includes the complete49-instruction4f92a0 wrapper.
Call it through `boot::runCallback` with RCX=the actual open buffered file,
RDX=the caller's output buffer and R8D=its capacity. It calls existing103bd0
with capacity minus1; that reader includes LF in its returned bytes and writes
a terminator. The wrapper replaces CR/LF with zero, stops scanning at an embedded
NUL and retains native partial-AL return semantics. A zero-length read calls
103ad0 and101460: signed32-bit current position versus device size determines
whether an empty line is still available. Read errors retain the original branch.

The required file is the existing device-owned object, not a replacement stream:
device pointer+0, device handle+8, buffer+10, absolute buffer base+18, signed32
buffer position+20, buffered length+24 and refill capacity+28. Existing1037e0
uses device vf+30 read, vf+128 write and vf+80 flush;101460 tail-calls vf+70 size.
Optional read observer2bc4d48 still receives the actual handle/request size.
The existing opener4f8450 and closer4f85d0 remain canonical. Population schedule
parsing supplies these services through the same fullCPU dispatch; it must use
the boot-created installed-data device and retain actual file/allocator lifecycle.

Shared d710b4ddc passes 54,000 retained original roots and 486,000 complete
CPU/stack/file/buffer/data/output/device/order checks with zero differences.
The fixture includes 143 output aliases, 64,600 EOF reads, 1,930 device errors
and 1,042 buffered write/flush calls across both sides. Device leaves are
controlled services; the original readers and native UCRT memcpy remain intact.
The five callback/startup/collector/file tests pass in 13.74 seconds. This does
not prove installed schedule consumption or successful startup.


### Same-packet mouse state (2026-10-04 10:12)

`WindowNativeEvent::pointer` retains the original X11 effective modifier mask,
button bits (buttonN at bitN-1), and known-button bits. Core packets know only
buttons1..5. XI2 copies the actual cookie's modifier/button fields while the
cookie is live, with known bits limited to its available mask bytes. Unknown
higher bits must not be treated as released. These are native packet fields;
Win32 WPARAM construction, button remapping and input/activation ordering still
require their own contracts. No later SDL/current-state query is substituted.

Shared736611831 and restored601562b56 pass88 real X11 events/528 independent
RECORD timestamp/root/clock/modifier/button/coverage checks, with25ms queue delay,
later Shift/Control/middle-button releases and two pointer moves. Eight synthetic
SDL events and actual relative motion retain unavailable metadata. The attempted
higher-button observer was removed: libXtst1.2.5 splits events into32-byte callback
pieces, and the follow-up did not obtain a correlated complete XI2 state prefix.
No higher-bit differential claim follows. Runtime/header/observer blobs on the
restored head exactly match736611831; failed follow-up logs remain in scratch.
Actual native posted-MSG construction, first-clock ordering and lifecycle remain
required before successful startup.


### Physical mouse to native MSG (2026-10-04 10:22)

The isolated installed user32 popup probe `wine_probe --window-mouse-clock`
uses physical XTest actions and independent core RECORD packets, with ordinary
native activation and DefWindowProc. It never posts mouse messages or injects
keyboard state. One run completes55 actual mouse MSGs and71 server packets/
actions (including physical modifiers and wheel releases). Seven fields per
MSG match385 checks exactly: message kind, full64-bit WPARAM/LPARAM, global MSG
point, actual window, preserved LastError and GetMessageTime. Client origin is
independently40,50. Button-down includes its new MK bit; button-up clears it.
Shift/Control become MK4/MK8. Wheel LPARAM contains the screen point; other
mouse LPARAM contains the client point. Wheel4/5 press gives signed120/-120
in the high16 bits, while release creates no wheel message. Buttons8/9 produce
XBUTTON1/2 and their MK bits. This is a measured controlled-action corpus,
not proof for button remapping, high-button packet state or all desktop inputs.

All55 MSG times differ from their original server packet by the same5264ms
in this specific prefix/display run. The first native conversion may precede
probe readiness; this does not identify its initialization event. Never put that
observed offset in production or substitute raw X11 time for Win32 MSG time.
The already checked native converter still needs actual uptime and first-event
ordering. Evidence: data/scratch/engine-ambient/probe/{window-mouse-clock.out,
mouse-clock-observer.out,mouse-clock-correspondence.json}. Both processes exit0
with COMPLETE. No GTA/MSM2 recording, hooks or runtime clock changes.

### Protected population-cycle entry and required clocks (2026-10-04)

The ordinary `d8c8d0` entry is a controller continuation, not a replacement for
`d8c8c0`. The actual entry goes through `3c36f6` and nested `17ca536`; the
source-audited guards rewrite return slots to `5906b63`, whose prologue selects
`d8c911`/`d8c8d0`. The new `boot::populationCycleEntry` retains the guards, full
CPU state, native stale stack writes and image self-writes. Its source audit
covers 1,350 cold/retained instructions across both entry alignments; unseen
instructions stop explicitly. The selected controller is a required callback,
owned by world-population, rather than an invented mode initializer. Shared7c944d915 native/portable each256 actual entries(192 retained),1,539
whole-CPU/16KiB-stack/whole-image/clock/continuation checks,zero differences.
Actual guard code is unpatched; only hardware reads are controlled. The original
self-decrypted54fac four-byte RDTSC slot needs a checked decoder-only overlay;
runtime validates either observed native layout. No startup bypass/boot return.

`ProtectionServices` requires two physical clock readers and the actual
controller. `timestampCounter` supplies the original RDTSC value; `systemTimeLow`
supplies the cached DWORD read at `7ffe0014` by `533d316`. Both the guard and
boot now use physical counter sources; the 3GHz/+100-read model is removed. The installed
OS SDK probe `wine_probe --shared-system-time` made512 page reads: both high
words and preserved LastError matched on512;34 actual shared-time changes.
Shared time lagged the fresh FILETIME API by355..160497 hundred-nanosecond units;
updates were160280..161120 units apart in this run. It is cached wall-clock time,
not WinMM uptime or X11 event time. Fresh FILETIME is not an exact substitute.
The native probe body reached COMPLETE; its GUI launcher timed out with124
following completion, so a clean launcher exit is not claimed. Actual shared
page cadence and a portable timestamp-counter provider remain required.
Evidence: probe/{shared-system-time.out,shared-time-audit.json},
boot/{cycle-guard-taken,cycle-guard-union}.json.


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


### Shared-time writer and actual sources (2026-10-04 11:44)

`boot/shared_time` ports the complete installed wineserver set_current_time
2af40 (536B) and monotonic_counter58370 (117B). Required services preserve the
separate gettimeofday, raw/fallback clock_gettime, time, gmtime, localtime and
mutating mktime calls. Signed arithmetic, the year/bias/DST cache and exact
high2/low/high1 page-write order are retained. Cold .data sentinels are bias65535
and year−1; other fields start at their native BSS zeros. The native main_loop
sets server_start_time only after its initial update. It refreshes after actual
epoll/poll returns; no fixed16ms timer follows from the measured cache lag.

Published898c63063 passes20,000 original writer/counter calls with15,000 retained
states and80,001 whole-ELF/page/service-call/write-order checks0, including4,000
no-page,6,667 raw,6,667 monotonic fallback,6,666 wall fallback,6,211 timezone and
3,801 DST branches. All178,633 page stores are observed at their original
instructions; original code and monotonic_counter are intact. Updatedea63d7ae3
also checks actual cold sentinels:80,002 checks0,1/1PASS1.10s. The shared ELF
oracle mapper replaces the prior duplicate in clock.cpp; existing500,000
conversion calls/1M checks0 remain exact. These tests control OS leaves and do
not supply runtime scheduling. Evidence: boot/shared-time-{shared,cold-shared}.log.

The actual-source binding is queued separately: ProtectionTimeSource borrows
PlatformVideo and the synchronous UI executor, retains the checked cache, and
uses actual wall/raw/fallback monotonic/calendar services plus the physical
simd RDTSC boundary. No cache read refreshes itself. Startup/refresh-before-init
and unavailable-service guards remain explicit. Published4d2c990c4 passes64 independent wall/raw/monotonic brackets,64 retained
cache waits/refreshes and1024 physical reads/1670 checks0 through138 actualUI
calls. All5 clock/guard tests pass11.50s; old guard1539 each,shared writer80,002
and conversion1M checks remain exact. Runtime scheduling is still required;
full startup has never returned and first native posted input,
window lifecycle, protected-zone PEB and domain initialization remain required.


Published e195f8412 also removes the legacy boot::host::rdtsc QPC-derived model.
The actual source test adds1024 independent physical boot-counter brackets
without any Game/QPC initialization:2694 checks0,1/1PASS3.35s. The bounded
shared-library startup probe reaches native black paint, then its window worker
aborts at the required unbound posted-message source (rc134). Startup does not
return; no gameplay/render acceptance follows. Evidence:
boot/physical-rdtsc-shared.log,physical-clock-boot.log. The next input work reads
the installed X11 converter's adjustment during actual native window events,
rather than using a measured clock offset as a production constant.

### First physical input clock anchor (2026-10-04 15:45)

Installed winex11.so EVENT_x11_time_to_win32_time calls ntdll.so NtGetTickCount
5c410, which reads the retained shared-page dword+320. GetTickCount64 also reads
that cache through its high1/low/high2 consistency loop. WinMM timeGetTime is a
separate fresh QPC/frequency calculation; sharing an epoch does not make these
samples interchangeable. ProtectionTimeSource::tickCountLow exposes the actual
checked cache without querying UI or refreshing it. Published a42322d2d passes
2824 actual-source/cache/physical-counter checks0,1/1PASS3.31s.

The isolated --window-clock-anchor SDK reads the installed adjustment symbol
without writing it or hooking code. Its independent X11 RECORD observer starts
before native window creation. The actual live process is identified by an SDK
memory marker within the owned launch tree, then the installed ELF mapping and
symbol table supply the read address. Explicit readiness flushing is required:
MSVCRT did not publish the line before the previous gate waits expired.

Before window creation and the first PeekMessage the adjustment is0. The first
original EnterNotify becomes WM_MOUSEMOVE with the independently sampled cached
tick352948775 and root512,384. Its adjustment becomes5368; later original events
move it to5369 and5370. These are observations, never runtime constants. The
converter's first output equals the pre-Peek cached read; its internal read is
bracketed, not intercepted. All12 delivered crossing/key/mouse packets match
native message time/root/type/parameters.1692 read-only snapshots and8 Translate
calls give5188 field/clock checks0,SDK/observer both COMPLETE/rc0. Full48-byte
Translate input preservation is checked; message padding is not inferred.
Evidence: probe/clock-anchor.out,clock-anchor-audit.json,clock-anchor-observer.out.
Runtime input delivery, actual refresh scheduling, keyboard layout and sent
window lifecycle remain required. Full startup has never returned.

### Required process/thread context boundaries (2026-10-04)

The installed KernelBase `GetCurrentThread` at83e40 returns pseudo-handle−2.
`GetThreadContext` at311c0 calls `NtGetContextThread`; exact NTSTATUS0 succeeds
and retains LastError, while every nonzero status calls the actual status mapper
and writes LastError. Positive and warning statuses also return BOOL0.
`ThreadContextServices` retains both required leaves across each import, rejects
incomplete bindings and replacement during a call, and leaves CONTEXT writes to
the actual thread-state provider. Ordinary IAT5121404/5122974 routes use this
boundary. Regeneration retained9517 complete CPU bodies byte-for-byte; only the
import dispatcher changed.

Shared720d6ccaa Linux/Windows and3/3 tests pass in0.41s. The intact installed
KernelBase parents have100k retained context calls and1,200,005 complete-buffer,
error, order, import-register and lifetime checks with zero differences under
controlled NT services. Existing CRT13,985,522 and TEB4,803,325 checks remain
positive. These are wrapper/provider contracts, not a complete native kernel
register proof. The isolated SDK separately has60 actual calls/74,395 checks0:
current/duplicate24 successes preserve error; null/process/closed36 failures
return error6 and preserve all1232 context bytes. Flags100010 select Dr slots
72..119. The observed zero debug registers and PEB byte2 belong only to that
SDK process and never provide standalone defaults.

The guard's resolved `ntdll!NtQueryInformationProcess` export has native RVAed20;
its corrected slow request is class31/length4 with process pseudo-handle−1,
from IAT51213f4. The earlier source probe missed that import and incorrectly
reported−2. The native SDK's separate thread-handle edge returns
`STATUS_OBJECT_TYPE_MISMATCH` (c0000024) while writing the output DWORD0,
then returnLength4, and preserving LastError. The first audit incorrectly assumed
failure left the output untouched; all16 output bytes are now checked. Across
five handle kinds/four lengths/three pointer combinations/two retained calls,
120 actual calls/2705 checks pass. Current/duplicate process handles succeed;
null/closed handles fail c0000008. Wrong lengths fail c0000004; null output at
length4 fails c0000005. This evidence does not authorize a constant query result
or a process debugger state copied from the SDK.

The class31 CPU port follows the complete installed Unix branch3aa30→3aee2 and
its native return paths. Required get_process_debug_info request10 receives the
actual server handle, with non-sign-extended LONG handles mapped tofffffff0.
The returned flags DWORD is stored even on failure. Success closes the returned
sign-extended debug object before the return-length store, discarding close
status; c0000353 normalizes to success without closing. Other classes reject.
`ProcessDebugServices` must supply live process/debug-object state and release.
`runExportCallback` validates the resolved identity, consumes normal Windows
entry RSP (mod16=8) and the fifth argument at+28, and retains the supplied CPU
registers except its RAX result/RSP entry. It executes no installed library.
Sharedf493f3b8e Linux/Windows and3/3 tests pass in1.49s. Native and portable
original NT parent tests each have100k retained roots/600,012 whole-image,
buffer, order, export-register and lifetime checks0;39,561 server queries/4947
closes/2,413,221 request-field checks0. NT server/close leaves are controlled.
The first tests aborted at the deliberate invalid identity gate; the new public
API now rejects that identity before register mutation, while the NT CPU port
and existing internal fatal policy remain unchanged. Actual PEB,
guest initial processor flags, thread-context provider, posted-message producer
and lifecycle remain required. Full boot has never returned.


### Native mouse event CPU path (2026-10-04 17:10)

`boot/mouse_input.{h,cpp}` ports installed GE-Proton11-3 winex11.so
`send_mouse_input2a980`, `map_event_coords2d0e0`, Motion2e500, Enter2e650,
ButtonPress2e2b0 and ButtonRelease2e3e0. The code writes native INPUT40 fields,
retains both padding words and extra-information edges, and uses the existing
checked WindowMessageClock with required cached NtGetTickCount. Enter updates
the driver record's mouse-window field before its same-window early return;
Motion/Enter filter the pending serial with the original wrapped CMP/JS sign
test. Press preserves native window user-time/release ordering. Wheel release
returns before clock conversion, and buttons outside the native valid table
range stop explicitly where the source would index outside its array.

Coordinate mapping consumes the actual root window, clip origin and window
driver record whole/client origins. It wraps each coordinate as native DWORD
addition and preserves the no-write capture edges. sendMouseInput first sets
type0 even when the window/capture rejects delivery. On the uncovered-mouse
window branch it sends server requestA6 [x,y,x+1,y+1] before the hardware call.
The hardware service corresponds to NtUserCallHwndParam code1a with descriptor
type2/INPUT pointer/extra0. Actual window lookup/release, thread driver state,
root-to-virtual geometry, user-time, cursor-server and hardware-input services
remain required. No MSGs are synthesized or guessed from these CPU results.

Shared865e68d9b send native/portable each100k original parent calls/400013 whole
input-thread-order-guard checks0:70000 deliveries,1661 cursor rectangles,30000
drops and74745 initialized-request field checks0. Shared66afcb14f retains all
four original event parents, map/send helpers and clock converter unchanged;
only required window/server/hardware/tick leaves are bound. Each native/portable
100k event roots/800005 whole input-thread-window-clock-order checks0,65193
cached-tick calls,35232 deliveries and490860 initialized-request fields0. The
fixture seeds caller-owned input stack bytes independently and compares all40
bytes without padding/output masks. Existing clock1M0/send800k0 remain positive;
Linux/Windows headcheck and5/5 tests PASS0.10s. Evidence boot/mouse-{input,events}
-shared.log, full installed sources probe/native-mouse-*-source.asm. Runtime
posted-input/server delivery and full startup return remain open.


### Hardware delivery and native message storage (2026-10-04 17:38)

The same mouse CPU module now ports installed win32u.so
send_hardware_message dbbf0's INPUT_MOUSE branch and NtUserCallHwndParam
15ccc0 case1a. The latter sign-extends the NTSTATUS result. The send parent
preserves clip-before-field-copy, point-rectangle DPI conversion, complete
initialized68-byte request7A, saved status/wait gates, and driver cursor then
wait/reply ordering. Keyboard/HID branches remain explicit unsupported edges.
The reply service receives only the original initialized context fields: type7,
window, zero packed buffer and zero reply-buffer size. Uninitialized native
message/parameter/padding fields are not supplied as fabricated zeros.

MouseHardwareServices requires the actual fullscreen-clip, thread DPI, raw/
virtual rectangle conversion, hardware-server, driver cursor and reply wait/
retrieval operations. Server reply wait+8, oldXY+c/+10 and newXY+14/+18 are
required outputs. No queued MSG, desktop state or server reply is synthesized.
Shared6db4979bb retains original wrapper and send parent intact, binding only
these declared leaves. Each native/portable100k retained roots/500011 complete
input-packet-order-error-status checks0;6.8M initialized wire bytes,37418 clips,
25057 DPI paths,7114 cursor calls,66666 waits. Linux/Windows+7/7PASS0.12s,
prior mouse-event/send/clock results retained. Evidence mouse-hardware-shared.log.

boot/hardware_message.{h,cpp} ports installed wineserver
alloc_hardware_message444f0 and update_key_state451c0. The allocator requires
actual mem_alloc/free storage/error lifecycle, initializes the native88-byte
message and48+extra payload in original order, and rolls back only the first
allocation on second failure. Requested size widens extra before adding48;
stored payload size has native DWORD wrap. Shared47be68bb4 each native/portable
100k parents/400004 whole-arena-order-guard checks0,26667 successes,33333
first-allocation failures,40000 rollbacks,9091 aliases and20000 wide lengths.

The key-state helper updates a caller-owned live256-byte table. Down toggles
bit0 only from released state; asynchronous mode setsC0, synchronous80; up
clears80 only. Modifier side keys recompute their generic Shift/Control/Alt
state. X-button dispatch compares the entire64-bit wParam>>16 to1/2. Double
click/wheel/no-op edges preserve native table bytes. Shared6d1665475 each
native/portable800k original calls/800001 whole320-byte table+guard checks0,
138963 writes and640k warm calls; allocator results unchanged. Linux/Windows
+4/4PASS0.14s. No captured/default keyboard state, real server/queue or successful
startup claim. Evidence hardware-{message,keys}-shared.log.

Renderer owns retention of original event serial, native window/root XIDs,
local XY, native core/XI2 event kind and button detail (ACK17:30), supplementing
existing packet clock/root/modifier/button fields. The runtime bridge must
consume that proof before calling event CPU code; later SDL/current-state
queries cannot reconstruct a missing packet. Desktop/thread registration,
hardware queue construction, actual posted-input and lifecycle remain open.

### Native server queue and fresh counter (2026-10-04 18:16)

`boot/hardware_queue.cpp` ports the installed server parent `45700` plus shared
key writers `454b0`/`44b70` and target finder `44cf0`. Message/list storage remains
server-owned. Desktop `+150` points to the live shared state; its sequence is at
`-10`, asynchronous keys at `+20`, and generation at `+128`. Thread input `+188`
points to shared capture/focus/active and synchronous keys `+34`, lock count
`+134`. Messages keep their native 88-byte layout; hardware list sentinel is
input `+58`. No window/thread records are manufactured by these CPU functions.

The parent preserves cursor-history padding and ring arithmetic, hotkey
conversion, native target/registration suppression, wheel signed accumulation,
coalescing/list splice, result cancellation, heap release and queue wake order.
Native key locking is gated by wake bits `&5` (key or mouse button), independently
of high wake bits. The first parent check caught the wrong gate, then the corrected
shared pin passed. `HardwareQueueState` borrows actual cached server time, last
input time and cursor history; used external operations require their services.

Shared `b2e06c85d`: native/portable original finder→queue chains each100k/600001
whole-record/global/order checks0,1004 hotkeys and48488 queued. Previous100k
controlled-target parent inputs, key writers, allocation and coalescing tests
retained:10/10PASS2.41s, Linux/Windows. This proves CPU composition against the
original parents, not live registration or a posted message reaching GTA.

`sampleMonotonicCounter` is the sole `58370` implementation, now shared between
the cached writer and fresh input samples. RAW→MONOTONIC→retained wall/start
fallback is unchanged; no clock/cache writes occur during sampling.
`ProtectionTimeSource::monotonicCounter()` uses required actual UI/OS providers;
`cachedMonotonicTime()` only reads retained state. Shared `5b065f305`: each
native/portable20k direct counter roots/80000 whole-image/state/order0 plus
old writer80002 unchanged; actual fresh brackets/cache preservation3018/0.
Five checks pass5.63s, Linux/Windows. Actual desktop/thread/window/raw-input/hook
registration, message dequeue, NT state and full boot return remain required.

### Current runnable startup gate (2026-10-04 18:39)

The full translated boot diagnostic on shared `8bac3bf3e` and the sole RTX5090
still stops at `boot.cpp:335`: the actual posted-window-message source is not
bound. It reaches native worker `1f43400`/WaitMessage after real window creation
and paint. `boot()` does not return and `frameStack()` remains unavailable.
The reproduction, complete argv/pin and output are in
`data/scratch/engine-ambient/boot/delivery-boot.{json,log}`; `probe-shared.py`
links only that shared build. The diagnostic TimerHost now uses the canonical
actual OS100ns sample at10MHz, replacing its former zero-counter placeholder.
No unchanged startup retry or empty event source is appropriate.

The server mouse request root `4b380` and input/queue constructors `44600`/
`44840` are checked CPU stages in `hardware_server.cpp`/`hardware_creation.cpp`.
The corrected input store is QWORD1 at `input+50`, not `+150`. Constructor
original/portable40000 retained roots each/160001 whole-state-order checks0;
server original/portable20000 intact request→allocator→queue→finder roots each/
80001 checks0. Actual object/shared allocation, desktop/thread/window/ref/sync,
raw input, hook and hardware dequeue/client processing providers remain required.
These controlled compositions do not supply the live posted-message bridge.

Under `swarm/DELIVERY.md`, lead is wiring the first real Peter Actor walk/jump/
land session. Full GTA startup remains the world/frame/driving readiness gate;
remaining helper work must be tied to the observed runnable failure or an agreed
narrow first-session transfer. Current logs prove no successful full boot.

### Original packet bridge and reached Expose (2026-10-04 19:56)

The optional `WindowNativeEvents` UI owner records original Xlib packets even
when SDL reduces or suppresses a notification. It preserves the SDL queue;
Expose/Focus/Map/Configure have no native timestamp, while PropertyNotify
retains its real atom/state/time. Independent RECORD checks2property+4lifecycle
packets; original96pointer/576field checks remain positive. Shared714988a3d,
Linux/Windows+one X11 checkPASS3.16s. Backend hunks returned to renderer.

Exact same full boot with the original feed now identifies own-window
XdndAware/_NET_WM_ICON changes and then full-window Expose12. It still exits134
after11.5s and produces no MSG/boot return. These two properties take19c00's
unhandled return; they do not authorize a dummy wake. The source/pin/argv/hashes
are in `data/scratch/engine-ambient/boot/delivery-property-source.json`. Current
probe source is `probe-property-source.cpp`; earlier unbound reproduction needs
`probe-shared.py PIN --source probe-unbound-source.cpp`.

`handleWindowExpose` in `window_events.cpp` ports original1dcb0: borrow driver
data, clear emulated fullscreen padding, map whole/client rectangle, serverA6,
release, HwndParam1c DPI then1b redraw. Shared892e6ac7e original+portable each
20k/100001 whole-event/driver/root/order checks0;new2+retained2PASS0.15s. Only
required external leaves are bound in the oracle. Actual world/window registry
and backend surface/redraw providers are required to run this path in startup.
WholeXID+58 and attached clientXID+60 remain distinct native producers.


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


### Cold kernel resources before native input registration (2026-10-04 21:48)

input_kernel ports complete sync/handle/FD construction and native device/support
policy, event creation/destruction and poll registration. Original allocator
parents are retained in differential comparisons. Published bb54ba311 six checks
pass; changed support/lifetime/registration pairs pass on14219691e/8eaf2bb6f/
b9ee982417, retaining earlier inputs. The physical backend is PlatformFile;
input_platform binds actual environment/parse/errno and IO. Its b7c3629fab
probe creates a real ntsync event through canonical object/type construction,
then stops at required free_kernel_objects26a10. This is a real partial resource
composition, not successful full startup. Native object named/kernel cleanup,
cold token/Desktop/driver/window/redraw still gate the first Expose and boot
return. Full details and evidence are in docs/log/engine-ambient.md.
