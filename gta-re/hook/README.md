# TrevorSwingRE.asi: GTA V Enhanced oracle recorder

Hook DLL for `GTA5_Enhanced.exe` 1.0.1158.13, same design and recording format as the MSM2 hook
(`harness/hook/`, `harness/RECORDING_FORMAT.md`, reader `tests/common/recording.h`). Built with mingw and
MinHook (vendored in `harness/hook/third_party/minhook`, used read-only).

    make -C gta-re/hook                 # build/gta-re/TrevorSwingRE.asi
    gta-re/session.py start [--menu]    # lock, install .asi + .ini into the game folder, boot (or landing page only)
    gta-re/session.py reset             # teleport Trevor back to Legion Square (gta plugin's tp)
    gta-re/ctl.py <command ...>         # control channel (files in <dir>/ctl)
    gta-re/session.py stop              # stop GTA, remove the .asi and .ini, release the lock

## Loading

The Enhanced ASI loader (Alexander Blade's `xinput1_4.dll` proxy in the game folder, log `~/Games/GTAV/asiloader.log`)
loads every `*.asi` in the game folder at startup. `session.py` copies `TrevorSwingRE.asi` and `TrevorSwingRE.ini`
there only for gta-re sessions and removes them afterwards, so other workstreams' games never load it.

GTA_INSTANCE (`gta/harness/gtalock.py`, default gta5) picks the game folder and `<dir>`: data/gta-re for gta5,
data/gta-re/gta5b for gta5b. `TrevorSwingRE.ini` (written by `make install`): `repo=<Windows path of the repo>`,
`dir=<Windows path of <dir>>`.
Log: `<dir>/hook.log`. Any error (bad spec line, hook failure) calls `fatal`, which logs and ends the game.

At load the DLL only hooks `XInputGetState` in `C:\windows\system32\xinput1_4.dll` and starts the control thread.
Pad injection is on from the start (GTA stops polling a pad index that was not connected at startup); every poll of
pad 0 is one frame tick (once per game frame in free roam, from RVA 0x6d9844 on the game update thread).

Control channel: GTA closes the process's Winsock sockets after startup, so control goes through files.
`gta-re/ctl.py` appends `<id> <command>` lines to `<dir>/ctl/in.txt`; the DLL polls it every 5 ms and appends
`<id> <reply>` to `out.txt`. Both files are truncated when the DLL loads. `CTL_TIMEOUT` (s) sets the client timeout;
quote bracket expressions in zsh. Hooks in the game's code are installed later with `load <spec>`: the exe's code
sections are encrypted on disk and decrypted at startup (`docs/re-gta/protection.md`).

## Spec format

The MSM2 format (`harness/hook/README.md`), RVAs relative to the runtime base of `GTA5_Enhanced.exe`, including
`callers <lo>-<hi> ...` (only calls whose return address RVA is in one of the ranges are counted and recorded), but
one hook per address. Plus:

    <n>*w[<expr>] in an expression   adds n times the u16 at <expr> (an array index read at run time; <n>*b[<expr>]
                                     the u8, <n>*q[<expr>] the u64), e.g.
                                     `[[img+0x44696b8]+0x50]+0x30*w[[rcx+0x30]+0x18]`: the ped's physics level entry
    crt in an expression             the calling thread's ucrtbase thread data (Wine's struct __thread_data, rand
                                     seed at +0x1c), e.g. `pre crt crt 0x40`
    teb in an expression             the calling thread's TEB, e.g. its slot of the game's TLS index 0x2e97518:
                                     `pre tls [[teb+0x58]+8*w[img+0x2e97518]] 0x1000`
    al, dl, r8b, ... / a number      a register's low byte (a bool argument whose upper bits are left over) / a
                                     constant, e.g. `when dl == 1`
    when <expr> == <expr>            only calls where both expressions evaluate at entry and are equal are counted
                                     and recorded (e.g. `when rcx == [[img+0x434a958]+8]`: the player ped); with
                                     several when lines, calls where any of them holds
    when <expr> != <expr>            unequal readable expressions; unreadable operands do not match
    d[<expr>] / eax..r15d            zero-extended u32 memory / low32 register (@reg retains entry value)
    when <expr> in <set>             ... or where the expression is a value kept in <set>
    keep <set> <expr>                each call that passes the filters adds the expression's value at entry to
                                     <set> (the last 64 distinct values; one set per name across all specs)
    keep_post <set> <expr>           the same at the call's return (`@reg` is the register at entry), e.g. the
                                     player's new network players in mvparams.spec mv_create
    drop <set> <expr>                each call that passes the filters removes the value at entry from <set>
                                     (mvparams.spec mv_np_free, the network player destructor)


    watch <label> <expr> <size>      <size> bytes at <expr>, read at every frame tick without any code hook

    sample <n>                       record only every n-th counted call of the hook
    graph_sample <n>                 record the hook's graph dumps only in calls whose seq is a multiple of n

    graph <label> <expr> <size> <depth> <max_pages>
                                     pre dump of the 4 KB pages of [expr, expr+size) and of every page reachable
                                     from them through 8-byte values pointing into readable heap or the image's
                                     writable sections (that page and the next), breadth first, at most <depth>
                                     hops and <max_pages> pages; one kind-0 dump entry per page under <label>

All `watch` lines form one pseudo-hook named `frame` (RVA 0, frame flag set). Each frame tick writes the FRAME
record, then one CALL record of `frame` with the watch dumps (phase pre), then the PAD record. In the C++ reader:
`rec.calls("frame")[i].pre_dump("<label>")`. Watches cannot be added while recording.

Recordings go to `data/recordings/gta/<session>/rec.bin`.

## Control commands

MSM2 commands (`ping frame qpc pad live script wait_script wait_frames rec_start rec_stop load probe stats calls`)
plus:

| command | reply |
|---|---|
| `script_at_game_frame <path> <N>` | `ok <expanded rows> <N>`; requires pad injection, `frame_source xinput` and a readable 4-byte `frame_count` watch. Starts at future native `GET_FRAME_COUNT N`, indexes rows by native frame minus N, and keeps the same pad during repeated polls. Rejects past starts and wrapping/empty windows. Counter unreadability, regression or disabled injection aborts with an error from `wait_script`; outside the window the configured live pad applies. |
| `base` | `ok <image base> <image size>` |
| `dump <path>` | writes the mapped image (`TSDUMP01` header: magic, u64 base, u64 size, then the image); `gta-re/dump2pe.py` turns it into a PE for static analysis |
| `dump_memory <path>` | writes every committed readable private region and the game image (`TSMEM001`, u64 image base, u64 image size, then {u64 address, u64 size, bytes} per chunk of at most 1 MB), with every other thread suspended for the dump (one moment of the whole process); replies `ok <chunks> <bytes> <skipped bytes> <ms> <threads suspended>`; `engine/tools/gta_memory.py` reads pages from it |
| `natives <rva> <hash file> <out file>` | calls `InitNativeTables` at `<rva>` with a fake `rage::scrProgram` holding the hashes (one hex per line); writes `hash handler_rva in_image` lines |
| `crc <rva> <size>` | FNV-1a 64 of the mapped bytes (detects code that changes after startup) |
| `peek <expr> <size>` | `ok <address> <hex>`; expression syntax as in specs, without spaces |
| `watchw <expr> <len> <ms>` / `watchrw ...` | hardware data watchpoint (DR0, len 1/2/4/8) on every thread for `<ms>`; reply `ok addr=<a> threads=<n> hits=<rip>:<count>:t<tid>:<8 bytes after>:<caller1<caller2<caller3<caller4>,...` (RIP is the instruction after the access; callers unwound from the exception context) |
| `peek_pages <in> <out> <depth> <max>` | `ok <pages> <unreadable>`: the pages `<in>` lists (`w <page>` to read, `h <page>` already read) to `<out>` as `{u64 page, u64 unreadable, 4096 bytes}`, then `<depth>` levels of the heap pages they point to (8-byte aligned values outside the image), at most `<max>` records |
| `polls` | `XInputGetState` calls per pad index, the polling thread, and the game call sites (return addresses in the image) |
| `hold <hook>[,<hook>...] [memory path] [if <expr>]` | `ok <seq> <hook>` once the next recorded call (the next call when no recording runs) of any of the hooks (up to 8) waits in its entry, after its pre dumps; its thread stays there until `release`, so the memory that thread writes is fixed while `peek` fetches pages. A `hold` while a call is held lets that call go and holds the next one; a call held at its return (and the frozen threads) goes on only once the new hold is set, so consecutive calls can be held. GTA stops answering 40-70 s after its main thread stops (hold_test on gta5b), so hold the main thread for at most ~20 s at a time and step with `hold`. With a path, the held thread first writes `dump_memory <path>` at the call's entry (every other thread suspended, so the dump is the memory the call starts from) and the reply adds dump_memory's: `ok <seq> <hook> ok <chunks> ...`. With `if`, only a call where the expression evaluates at its entry to a nonzero value is held (e.g. `if [[[rcx+0x10a0]+0x370]+0x30]`: a ped whose event response task tree is set) |
| `hold_return` | `ok <seq>` once the call held in its entry has run to its return and waits there, after its post dumps (the memory the call wrote, for a held-call capture: `engine/tools/gta_held_step.py`) |
| `freeze` | `ok <n>` while a call is held (in its entry or at its return): the process's n other threads (all but the held one and the control thread) are suspended until `release`, so nothing else writes or allocates between a held capture's last page reads and the call's return |
| `thaw` | `ok <n>`: the n frozen threads run again; the call stays held (`freeze` again before the next reads) |
| `release` | `ok`; the frozen threads resume and the held call continues |
