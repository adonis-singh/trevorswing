# Hook recording format (`rec.bin`, version `TSREC001`)

Written by the hook DLL (`harness/hook/src/recorder.cpp`) to `data/recordings/<session>/rec.bin`
between `rec_start <session>` and `rec_stop` on the control socket. Reader: `harness/recording.py`
(`summary`, `frames`, `calls`; `recording.load()` returns dataclasses).

All integers are little-endian. Strings are `u16 length` + bytes (no terminator).

## Header (32 bytes)

| Offset | Type | Field |
|---|---|---|
| 0 | char[8] | `TSREC001` |
| 8 | u64 | runtime image base of `Spider-Man2.exe` (changes between runs under Wine, e.g. 0x6fffe3720000, 0x6fffe3450000, 0x6ffff0d40000). VA = image base + RVA. |
| 16 | u64 | QueryPerformanceFrequency (10,000,000 under Wine) |
| 24 | u64 | QPC at recording start |

## Records

Each record is `u32 type`, `u32 payload length`, then the payload. A reader stops at a truncated
tail (the file is flushed after every FRAME record, so a recording still being written is readable).

### 1 HOOKDEF: one per installed hook, written at start and whenever a spec is loaded while recording

| Type | Field |
|---|---|
| u32 | hook id (referenced by CALL records) |
| u64 | RVA |
| u8 | 1 if this hook's entry starts a new frame (`frame` flag in the spec) |
| str | hook name |
| u16 | number of dumps |
| per dump: u16 | dump id (unique across all hooks in the process) |
| u8 | phase: 0 pre (at entry), 1 post (at return) |
| u8 | kind: 0 memory range, 1 full register context, 2 listed registers |
| u32 | fixed size or dynamic memory dump's hard maximum, in bytes |
| str | label |
| str | address expression as written in the spec (empty for `regs`) |

### 2 FRAME: one per frame tick, before that frame's CALL and PAD records

| Type | Field |
|---|---|
| u64 | frame index (process-wide counter, starts at DLL load, so it differs between runs) |
| u64 | QPC at the tick |
| u32 | dt length (0 if the dt expression was unreadable or none is configured) |
| bytes | dt bytes: with `boot.spec`, an f64 read from `img+0xc10e6e8` (the simulation dt in seconds) |

With `frame_source xinput` (the default in `boot.spec`) a tick happens when the game calls
`XInputGetState(0)`, which it does exactly once per frame on the main thread, at the start of the frame
before the hero update. The f64 at `img+0xc10e6e8` has already been updated for the current frame at
that point: `HeroLocal::UpdateA` (RVA 0xf02130) receives `(float)` of it in xmm1 on the same frame index
(1236/1236 frames in `data/recordings/swing_from_midtown_save`).

### 3 CALL: one per hooked call and phase

| Type | Field |
|---|---|
| u32 | hook id |
| u8 | phase: 0 pre, 1 post |
| u8, u16 | reserved (0) |
| u32 | Windows thread id |
| u64 | call sequence number for this hook (the pre and post records of one call share it) |
| u64 | frame index current when the call happened |
| u64 | QPC |
| u16 | number of dumps that follow (the hook's dumps of this phase) |
| per dump: u16 | dump id |
| u8 | ok: 1 if address/extent evaluated and the requested bytes were readable |
| u8 | kind (as in HOOKDEF) |
| u32 | actual data length (0 when not ok; also 0 for a readable empty dynamic dump) |
| u64 | address the bytes were read from (0 for register dumps) |
| bytes | data |

Only calls made while recording are written. A hook with `max_calls_per_frame <n>` in its spec writes
only its first n calls of each frame (by frame index at entry); later calls in that frame are not
recorded (neither phase). Skipped calls still consume sequence numbers, so a gap in `seq` within a frame
means calls were skipped. The spec actually loaded is stored next to the recording as `spec.spec`.

A hook with `callers <lo>-<hi> ...` sees only calls whose return address at entry, minus the image base,
lies in one of the half-open ranges. Other calls are invisible to that hook: they are not recorded, not
counted in `calls` (ctl `calls`, `session.json` `hooks.<name>.calls`) and do not consume sequence numbers.
A call reached by a tail jump from another hooked function with post dumps has the stub `ts_exit` as its
return address (also in its `rsp` dumps); the filter then uses the return address saved for that function
(the one the call would have without the outer hook), so results do not depend on which other functions
are hooked. Recordings made before 2026-10-01 02:25 dropped such calls instead. Several hooks (different names) can share an RVA; each has
its own HOOKDEF, id, sequence numbers and CALL records, so one call can produce CALL records for each of
them.

Dynamic memory extents (`count:<expr>:<stride>` or `bytes:<expr>`, optionally
`capacity:<expr>`) keep this binary layout. HOOKDEF stores the maximum and the
annotated expression; CALL stores the actual length. Unreadable or oversized
extents are absent (`ok=0`), with no truncated payload presented as complete.

MSM2 `keep <owner> <expr> <budget>` and `when <expr> in <owner>` select a nonzero
identity across threads. Each keeper resets the matching-call budget; a new
recording clears it. Foreign identities and exhausted budgets omit both phases
but still consume sequence numbers. The loaded spec preserves selection rules;
HOOKDEF/CALL have no new fields.

A register dump (kind 1) is 400 bytes, the context at that phase:
`xmm0..xmm15` (16 x 16 bytes, offset 0), `rax rcx rdx rbx rsp rbp rsi rdi r8..r15` (16 x u64, offset
256), `rflags` (u64, offset 384), 8 bytes padding. For a post dump, `rax`/`xmm0` hold the return
value; `rsp` is the value after return. Post expressions can use `@reg` to address memory through the
entry value of a register (e.g. `@rcx+0x404`).

A listed-register dump (kind 2, spec expression `reg:rcx,rdx,xmm1`) is the listed registers' values in list
order at that phase, 8 bytes per general register and 16 per xmm register; its address field is 0.

### 4 PAD: one per frame tick, after that frame's FRAME record

| Type | Field |
|---|---|
| u64 | frame index |
| u32 | source: 1 + pad script line index, 0 live state |
| u16 | buttons (XINPUT_GAMEPAD bits) |
| u8, u8 | left trigger, right trigger |
| i16 x 4 | lx, ly, rx, ry |
| u32 | XInputGetState(0) polls during the previous frame (always 1 in practice) |

This is the pad state the hook returns to the game for that frame.

## Session directory

`harness/msm2.py record` (and `harness/record_testset.py`) write, per session:

| File | Content |
|---|---|
| `rec.bin` | the recording |
| `spec.spec` | the merged spec loaded for this recording (union of the `--spec` files, `msm2.merge_specs`) |
| `script.pad` | the hook pad script played (`ms`, then `<ms> <buttons> ...` per line: the session pad's lines with its `pad_ms`) |
| `session.json` | `save`, `hero`, `pad`, `pad_ms` (game ms of each pad line), `script_start_frame` (frame index where the pad script began), `specs`, `stall`, `git_commit`, `harness_dirty`, `image_base`, `frames`, `boot_s`, `recorded_at`, `rec_bytes`, `hooks` (per hook: `calls` made during the recording, `records_pre`, `records_post`, `bytes` in rec.bin, `unreadable` dump counts by "phase label"), `uncalled_hooks`, `video` (with `--video`: `clock_sync`, `frames`, `fps`, `bytes`, `latency_ms`); test set sessions add `spec_blobs` (git blobs of the committed spec files), `covers` and `hero_states` (how often each hero state was entered) |
| `shots/NNN_f<frame>.jpg` | 960x540 screenshots every ~3 s, named by frame offset from the script start |
| `video.mp4`, `video_frames.csv`, `video_map.csv` | with `--video`: the screen (H.264 1280x720, ~60 fps), each video frame's capture time, and the recording frame each video frame shows (`harness/video.py`) |

The test set directory (`data/recordings/testset/`) also has `union.spec` (the merged spec every session
used) and `summary.json` (per-session frames/bytes/video fps, per-hook totals, `problems`: hooks never
called in any session and dumps never readable).

The pad script starts on frame `script_start_frame`; frames before it are the few frames between
`rec_start` and the script (live pad state, all zero).
