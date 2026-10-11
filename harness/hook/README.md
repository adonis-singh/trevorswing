# trevorswing hook DLL (`version.dll` proxy)

Built with `x86_64-w64-mingw32-g++` and vendored MinHook (`third_party/minhook`):

    make -C harness/hook install      # builds build/hook/version.dll, copies it next to Spider-Man2.exe

`harness/run-msm2.sh` sets `WINEDLLOVERRIDES=version=n,b`, so Wine loads this DLL instead of its
builtin. All real `version.dll` exports are forwarded to `kernelbase` (`src/version.def`); the
`VerInstallFile*` pair is stubbed. Initialisation only runs inside `Spider-Man2.exe` (the crash
reporter in the same folder also imports version.dll).

`make -C harness/hook check` tests the production parser, MinHook stubs, shadow stack and recorder under
Wine on output-pointer slots overwritten by the callee, recursive pointer chains and two hooks sharing
an address. Scratch stays in `data/scratch/msm2-harness/post-address`; it uses its own Wine prefix under
`~/Games/prefixes/msm2-harness-tests` (or `WINEPREFIX` if set), without a game instance.

Range, expression and frame-dt reads use checked `ReadProcessMemory` copies. Fresh `VirtualQuery` checks
exclude committed protected/guarded pages; host-mapped vkd3d buffers reported as `MEM_FREE` are copied only
when the checked API returns the complete range. The strict `readable` permission query stays unchanged.
For the optional GPU regression, run `build/hook/post_address.exe <scratch Windows path> upload` under
Proton and a display, with the same scratch path above, then run
`python3 harness/hook/tests/post_address.py --upload`. It checks all 4096 mapped bytes, frame dt and return73.

Environment (set by `run-msm2.sh`):

| Variable | Meaning |
|---|---|
| `TS_REPO` | Windows path of the repo (`Z:\home\...\trevorswing`); log and recordings go under `data\` |
| `TS_SPEC` | hook spec loaded at attach (default `harness\hook\specs\boot.spec`) |
| `TS_PAD` | `on`: the hook owns XInput pad 0; `off`: pass through to Wine's XInput |
| `TS_CTL_PORT` | control server port on 127.0.0.1 (27150) |

Log: `<TS_HOOK_DIR>/hook.log` (load, image base, hooks installed, every control command); `data/hook/hook.log` for
the msm2 instance, `data/hook/msm2b/hook.log` for msm2b (harness/run-msm2.sh).
Any error (bad spec line, hook failure, unwritable file) calls `fatal`, which logs and exits the game.

## Spec format

One directive per line, `#` starts a comment. Specs can be loaded at attach (`TS_SPEC`) or at runtime
(`python3 harness/ctl.py load <spec>`), so new recording targets need no rebuild. Hooks cannot be
removed, and a name can only be hooked once per process. Up to 64 hooks with different names can share
an RVA: the first one installs the detour, the others are chained behind it and keep their own dumps,
call counters, `max_calls_per_frame` and `callers` (at most one of them may be a `frame` hook).
For one call, the hooks sharing its address write their pre records in load order and then, at the return,
their post records in the same order (not nested): readers that pair posts with pres last-in-first-out
must treat the hooks of one address as one group.

    frame_source xinput              frames tick on XInputGetState(0) polls (once per frame)
    frame_dt <expr> <size>           bytes read at each xinput tick, stored in FRAME records (size <= 64)
    hook <name> <rva-hex> [frame]    hook image_base + rva; with 'frame', each entry is a frame tick
      pre  regs                      full register context at entry
      post regs                      full register context at return
      pre  <label> <expr> <size>     <size> bytes at <expr> at entry
      post <label> <expr> <size>     <size> bytes at <expr> at return
      post <label> entry:<expr> <size> resolve <expr> at entry, read <size> bytes at that saved address at return
      pre  <label> reg:<r>,<r>.. <size>  the listed registers' values (rcx 8 bytes, xmm1 16; size = their sum),
                                     e.g. arguments: `pre args reg:rcx,rdx,r8 24`; also as post
      dt   <expr> <size>             (frame hooks only) dt bytes for the FRAME record
      max_calls_per_frame <n>        record only the first n calls per frame (1..65535), for
                                     high-frequency hooks such as leaf math functions
      keep <owner> <expr> <budget>   save a nonzero identity from a recorded call; reset its budget
                                     (1..65535). A later keeper replaces that identity.
      when <expr> in <owner>         record only matching nonzero identities while the owner budget
                                     remains; matches on any thread consume it. rec_start clears owners.
      within <parent>               record only inside a recorded <parent> call on the same thread;
                                     parent must have post dumps and a different RVA. Keeps every nested
                                     helper of selected/capped parent calls; excludes unselected parents
                                     and other threads. Call counters still count all matching callers.
      callers <lo>-<hi> ...          count and record only calls whose return address (at entry) has an
                                     RVA in one of the half-open hex ranges; for shared functions (collision
                                     queries, math) of which a test needs only some callers. Not allowed on
                                     frame hooks. A return address inside another hook's trampoline (a
                                     call relocated by a mid-function hook) is mapped back to the
                                     original call site, here and in recorded return addresses.
      watch <expr> <len 1|2|4|8>     hardware write watchpoint (DR0, one per game): at the hook's first
                                     call (that passes `callers`) <expr> is evaluated; then every write to
                                     it on any thread is recorded with the address of the instruction
                                     AFTER the write, 4 callers, frame and new value. ctl `watch` reports
                                     the writing sites (msm2.py record stores them as session.json
                                     "watch") and logs each value change with its frame to hook.log.

      copy <dst expr> <src expr> <size>  at every call's entry (that passes `callers`), recording or not, copy
                                     <size> bytes (1..64) inside the game from src to dst. The one way a
                                     spec changes the game: for a state a take cannot reach by playing
                                     (a full focus bar). Name it in the take's notes.

Address expressions: `atom (('+'|'-') number)*` where an atom is a register (`rcx`, `r8`, ...), `@reg`
(the register's value at function entry, for post dumps), `img` (runtime image base), or `[expr]`
(read a u64 at expr). `b[expr]`, `w[expr]`, `d[expr]` read 1, 2, 4 bytes; `eax` through `r15d`
mask registers to their low 32 bits. Numbers are C literals (`0x404`, `16`). Examples: `rcx+0x598`, `@rdx`,
`[[rcx+0x10]]` (hero world matrix via the actor pointer), `img+0xc10e6e8`.

`entry:<expr>` on a post dump preserves the whole evaluated address, including dereferences. Use it when
the callee overwrites an output-pointer stack slot or changes a pointer chain; `[@rsp+0x30]` preserves rsp
but still reads the stack slot at return. Saved addresses belong to each pending call, including nested
calls and multiple hooks at one address. The pointed bytes are always read at return, not copied at entry.

Memory dumps can add `count:<expr>:<stride>` or `bytes:<expr>` before the final size,
plus optional `capacity:<expr>` (capacity in bytes). The final size is the hard maximum;
the CALL payload records the actual length, preserving TSREC001. Zero length is readable
and empty. An unreadable extent, overflow, used size above capacity, or size above the
maximum marks the dump absent; keep the source header/registers to report the reason.
For example, `pre entries r8 count:r9d:16 0x300` and
`post commands [@rdx+0x10] bytes:w[@rdx+4] capacity:w[@rdx+6] 0x2000`.

Post dumps work by rewriting the return address to a stub and keeping the real one on a per-thread
shadow stack (`src/stubs.S`, `src/hooks.cpp`). xmm registers are only available through `regs` dumps.

Several spec files can be combined with `msm2.merge_specs` (used by `msm2.py record --spec a --spec b`
and the test set): hooks with the same name are merged into one, their dump lines are combined and exact
duplicates dropped, and their `callers` ranges are combined (if any file hooks the function without
`callers`, the merged hook records every call). Different dumps with the same phase and label, a name used
with two RVAs, or different `frame`/`max_calls_per_frame` settings for one hook are errors. Different
names at one RVA stay separate hooks (chained in the DLL).

Recording size: every session's `session.json` lists per-hook `calls` and `bytes`, and the test set's
`summary.json` the per-hook totals. With all specs committed on 2026-09-30 19:50 a session is ~165 KB per
frame (~600 MB for 3500 frames); the largest are the attach hooks (sph_query ~49 KB/frame, sph_gather ~42)
and cam_update (~11). Keep dumps to what a test reads; use `max_calls_per_frame` for hooks called many
times per frame (`state_proc` ~27 calls per frame).

Specs in `specs/`:
- `testset/*.spec`: the differential test set specs (union recorded by `harness/record_testset.py`).
  `frame.spec` (frame source and dt), `swing.spec` (hero update, swing motion and physics inputs),
  `state.spec` (hero state entries, reader `harness/states.py`). Other workstreams add their own file.
- `boot.spec`: xinput frame source and the simulation dt global (`img+0xc10e6e8`).

## Controller input

The game loads `xinput1_4.dll` itself and calls `XInputGetState` through `GetProcAddress` pointers
(`nx::Input::GamepadXInput`); it polls pad 0 once per frame on the main thread. The DLL hooks the
export and, with `TS_PAD=on`, answers for pad 0 from either a running script or the live state.

Hook pad script: the line `ms`, then one line per step, held for `<ms>` of game time:

    <ms> <buttons> <lt> <rt> <lx> <ly> <rx> <ry>

`buttons` is `-`, a hex mask, or names joined by `+` (`UP DOWN LEFT RIGHT START BACK LS RS LB RB A B X Y`).
A script starts on the frame after `script` is received. Each frame plays the line its start time falls in: the
sum of the `frame_dt` values (f64 seconds, required) of the script's earlier frames. So the inputs keep their game
time whatever the frame rate (MSM2's time step follows it: 18-52 ms in the test set). A frame never skips a
line, so a line shorter than a frame still gets one frame. Pad records carry `1 + line index`.
`msm2.py record` writes this script (`script.pad` in the recording) from a session's pad file
(`harness/pads/**/*.pad`, `<frames> ...` per line, also read by tse_game and the GTA plugin) and its `pad_ms`
(`harness/pad_ms.py`). Swing controls: A jump, RT (255) swing, left stick move.

## Control server (127.0.0.1:27150, one line per command)

    ping | frame | stats | probe
    qpc                          QueryPerformanceCounter now (video clock sync, harness/video.py)
    calls                        ok <hook>=<calls since install> ... (per-session call counts)
    pad on|off
    live <buttons> <lt> <rt> <lx> <ly> <rx> <ry>
    script <windows path>        -> ok <lines> <start frame>
    script_state                 -> running|done <frame>
    wait_script | wait_frames <n>
    rec_start <session> | rec_stop
    load <windows path to spec>
    stall <period> <ms,ms,...>   frame hitches: sleep in the game thread on every frame index that is a
                                 multiple of period, cycling through the durations; 'stall 0' stops
    scan_dt <frames> [stall_ms]  dt candidate scan -> <TS_HOOK_DIR>/scan_dt.bin (see src/scan.cpp)

`harness/ctl.py` converts Linux paths for `script` and `load`.
