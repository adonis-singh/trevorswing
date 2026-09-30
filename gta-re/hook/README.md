# TrevorSwingRE.asi: GTA V Enhanced oracle recorder

Hook DLL for `GTA5_Enhanced.exe` 1.0.1158.13, same design and recording format as the MSM2 hook
(`harness/hook/`, `harness/RECORDING_FORMAT.md`, reader `tests/common/recording.h`). Built with mingw and
MinHook (vendored in `harness/hook/third_party/minhook`, used read-only).

    make -C gta-re/hook                 # build/gta-re/TrevorSwingRE.asi
    gta-re/session.py start [--menu]    # gta5 lock, install .asi + .ini into ~/Games/GTAV, boot (or landing page only)
    gta-re/ctl.py <command ...>         # control server 127.0.0.1:27160
    gta-re/session.py stop              # stop GTA, remove the .asi and .ini, release the lock

## Loading

The Enhanced ASI loader (Alexander Blade's `xinput1_4.dll` proxy in the game folder, log `~/Games/GTAV/asiloader.log`)
loads every `*.asi` in the game folder at startup. `session.py` copies `TrevorSwingRE.asi` and `TrevorSwingRE.ini`
there only for gta-re sessions and removes them afterwards, so other workstreams' games never load it.

`TrevorSwingRE.ini` (written by `make install`): `repo=<Windows path of the repo>`, `port=27160`.
Log: `data/gta-re/hook.log`. Any error (bad spec line, hook failure) calls `fatal`, which logs and ends the game.

At load the DLL only hooks `XInputGetState` in `C:\windows\system32\xinput1_4.dll` (pass-through until `pad on`)
and starts the control server. Hooks in the game's code are installed later with `load <spec>`: the exe's code
sections are encrypted on disk and decrypted at startup (`docs/re-gta/protection.md`).

## Spec format

The MSM2 format (`harness/hook/README.md`), RVAs relative to the runtime base of `GTA5_Enhanced.exe`, plus:

    watch <label> <expr> <size>      <size> bytes at <expr>, read at every frame tick without any code hook

All `watch` lines form one pseudo-hook named `frame` (RVA 0, frame flag set). Each frame tick writes the FRAME
record, then one CALL record of `frame` with the watch dumps (phase pre), then the PAD record. In the C++ reader:
`rec.calls("frame")[i].pre_dump("<label>")`. Watches cannot be added while recording.

Recordings go to `data/recordings/gta/<session>/rec.bin`.

## Control commands

MSM2 commands (`ping frame qpc pad live script wait_script wait_frames rec_start rec_stop load probe stats calls`)
plus:

| command | reply |
|---|---|
| `base` | `ok <image base> <image size>` |
| `dump <path>` | writes the mapped image (`TSDUMP01` header: magic, u64 base, u64 size, then the image); `gta-re/dump2pe.py` turns it into a PE for static analysis |
| `natives <rva> <hash file> <out file>` | calls `InitNativeTables` at `<rva>` with a fake `rage::scrProgram` holding the hashes (one hex per line); writes `hash handler_rva in_image` lines |
| `crc <rva> <size>` | FNV-1a 64 of the mapped bytes (detects code that changes after startup) |
| `peek <expr> <size>` | `ok <address> <hex>`; expression syntax as in specs, without spaces |
| `polls` | `XInputGetState` calls per pad index, the polling thread, and the game call sites (return addresses in the image) |
