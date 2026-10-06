#!/usr/bin/env python3
"""Input snapshot for the GTA host (HostTmInput, msm2host/tminput.h), taken from an MSM2 recording made with
re/specs/abilities/buttons.spec and the HTM input update hooks (abilities_web_wings.spec): the HeroButtonCache after
the session's first slot update 0x10573b0 (after its rebind) with every slot's press state cleared (+0x40..+0x63
and the flags +0x68: never pressed) and the cache's last press +0x27dc/+0x27e0 cleared; the setting bytes 0xbb50cf8
(Consume's shared rule) and 0xbb50cf9 (radial stick dead zone); the game settings 0x113d250 reads; the input clock
f64 0xc10e6f8 at that update (MSM2's slots start as never pressed at time 0 with this clock past every press window,
so the host's input clock starts there).

  buttons_tuning.py <out> <session> [<settings session>...]
      e.g. data/gta/tuning/buttons.tbc dev/port-abilities-buttons2 dev/dodge_setting
  A settings session adds the game settings its hook `dodge_setting` (0x3603cd0 from TransitionJump's held-B queue
  0x11382a0, re/specs/abilities/dodge_setting.spec) read: 0x6a.

File (little endian): "TSBTN002", f64 input clock, the cache 0x2808, u8 0xbb50cf8, u8 0xbb50cf9, pad[2], u32 n + n x {id u32,
value u8, pad[3]} game settings (0x3603cd0).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

CACHE = 0x2808


def recorded_settings(session, hook):
    """{id: value} of every call of `hook` (0x3603cd0: pre id, post regs) in a session; one value per id."""
    rec = recording.load(ROOT / "data/recordings" / session, {hook})
    hooks = {h.id: h for h in rec.hooks.values()}
    labels = {(h.id, d.id): d.label for h in rec.hooks.values() for d in h.dumps}
    out, sid = {}, None
    for c in rec.calls:
        if hooks[c.hook].name != hook:
            continue
        d = {labels[(c.hook, x.id)]: x.data for x in c.dumps}
        if c.phase == 0:
            sid = struct.unpack("<I", d["id"])[0]
        else:
            v = recording.regs(d["regs"])["rax"] & 0xFF
            assert out.setdefault(sid, v) == v, (hex(sid), v)
    assert out, f"{session}: no {hook} calls"
    return out


def main():
    out, session, extra = Path(sys.argv[1]), sys.argv[2], sys.argv[3:]
    rec = recording.load(ROOT / "data/recordings" / session, {"bc_update", "ti_update", "ww_setting"})
    hooks = {h.id: h for h in rec.hooks.values()}
    labels = {(h.id, d.id): d.label for h in rec.hooks.values() for d in h.dumps}

    def dump(c, label):
        return next(d.data for d in c.dumps if labels[(c.hook, d.id)] == label)

    cache = flags = clock = None
    settings = {}
    in_ti = False
    setting_id = None
    for c in rec.calls:
        name = hooks[c.hook].name
        if name == "bc_update" and cache is None:
            if c.phase == 0:
                flags = dump(c, "g50cfa")
                clock = struct.unpack_from("<d", dump(c, "clock"), 0x18)[0]
            else:
                cache = bytearray(dump(c, "cache"))
        elif name == "ti_update":
            in_ti = c.phase == 0
        elif name == "ww_setting" and in_ti:
            if c.phase == 0:
                setting_id = struct.unpack("<I", dump(c, "id"))[0]
            else:
                v = recording.regs(dump(c, "regs"))["rax"] & 0xFF
                assert settings.setdefault(setting_id, v) == v, (hex(setting_id), v)
    assert cache is not None and len(cache) == CACHE and flags[2] == 0
    for s in extra:
        for k, v in recorded_settings(s, "dodge_setting").items():
            assert settings.setdefault(k, v) == v, (hex(k), v)
    n = struct.unpack_from("<I", cache, 0x27E8)[0]
    for i in range(n):
        s = 0x9D8 + i * 0x78
        cache[s + 0x40:s + 0x64] = bytes(0x24)
        cache[s + 0x68:s + 0x6C] = bytes(4)
    cache[0x27DC:0x27E8] = bytes(12)
    assert cache[0x2801] == 0
    blob = b"TSBTN002" + struct.pack("<d", clock) + bytes(cache) + bytes([flags[0], flags[1], 0, 0])
    blob += struct.pack("<I", len(settings))
    for k in sorted(settings):
        blob += struct.pack("<IB3x", k, settings[k])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    print(f"{out}: input clock {clock:.4f}, {n} slots, settings {{{', '.join(f'{k:#x}: {v}' for k, v in sorted(settings.items()))}}}, "
          f"0xbb50cf8 {flags[0]}, 0xbb50cf9 {flags[1]}")


if __name__ == "__main__":
    main()
