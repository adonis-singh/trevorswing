#!/usr/bin/env python3
"""Decode speech/pain requests and the player's fall in a recording made with frame, loco and speech specs.

  gta-re/speech_rec.py data/recordings/gta/<session> [--frames]

Prints every say/pain call (frame, caller RVA, context hash with its name when known, pain type) and, per frame
with --frames, height, vertical speed and two flags: speech sound slots in use ([ped+0x10e0]+0x200/+0x230/
+0x238 non-null, as IsAmbientSpeechPlaying 0x97a590) and pain sound slots in use (+0x240..+0x270 non-null).
Context names come from the community speech list data/gta-re/community/speeches.json (DurtyFree
gta-v-data-dumps). Summary: fall start (first frame with vz < -1 m/s), landing (first frame after that within 0.3 m of the final
height), height fallen, airtime and events relative to them.
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "harness"))
import recording  # noqa: E402

SPEECHES = Path(__file__).resolve().parents[1] / "data/gta-re/community/speeches.json"


def atstringhash(s):
    h = 0
    for ch in s.lower().replace("\\", "/"):
        h = (h + ord(ch)) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


def partial_hash(s):
    """atPartialStringHash: the speech system's context hash (atStringHash without the final mixing)."""
    h = 0
    for ch in s.lower().replace("\\", "/"):
        h = (h + ord(ch)) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    return h


def _names():
    d = json.load(open(SPEECHES))
    names = {v["Name"] for v in d} | {s["Name"] for v in d for s in v["Speeches"]}
    return {partial_hash(n): n for n in names} | {atstringhash(n): n for n in names}


NAMES = _names()
# Player pain line names by index (table img+0x3f7c8c0, dumped live); 0x9e4780 plays indexes 0x1e..0x30.
PAIN_LINES = {0x1e: "PAIN_GARGLE", 0x1f: "DEATH_HIGH_MEDIUM", 0x20: "DEATH_HIGH_LONG", 0x21: "COUGH", 0x22: "ON_FIRE",
              0x23: "HIGH_FALL", 0x24: "SUPER_HIGH_FALL", 0x25: "SCREAM_PANIC", 0x26: "SCREAM_PANIC_SHORT",
              0x27: "SCREAM_SCARED", 0x28: "SCREAM_TERROR_WEAK", 0x29: "SCREAM_TERROR", 0x2a: "SCREAM_TERROR_TOUGH",
              0x2b: "PAIN_TAZER", 0x2c: "DEATH_UNDERWATER", 0x2d: "COWER", 0x2e: "WHIMPER", 0x2f: "DYING_MOAN",
              0x30: "PAIN_RAPIDS"}


def load(path):
    rec = recording.load(path)
    hooks = {h.id: h for h in rec.hooks.values()}
    frame_hook = next(h for h in hooks.values() if h.name == "frame")
    label = {d.id: d.label for h in hooks.values() for d in h.dumps}
    frames, events = [], []
    for c in rec.calls:
        d = {label[x.id]: x for x in c.dumps}
        if c.hook == frame_hook.id:
            m = struct.unpack("<16f", d["ped_matrix"].data)
            v = struct.unpack("<4f", d["ped_velocity"].data[:16])
            se = d["speech_entity"]
            speech = se.ok and any(struct.unpack_from("<Q", se.data, o)[0] for o in (0x200, 0x230, 0x238))
            pain = se.ok and any(struct.unpack_from("<Q", se.data, o)[0] for o in (0x240, 0x248, 0x250, 0x258, 0x270))
            frames.append((c.frame, m[14], v[2], speech, pain))
        elif c.phase == 0 and hooks[c.hook].name in ("say_core", "say_hash", "say_str", "pain"):
            name = hooks[c.hook].name
            r = recording.regs(d["regs"].data)
            ret = struct.unpack("<Q", d["ret"].data)[0] - rec.image_base
            ev = dict(frame=c.frame, hook=name, ret=ret, entity=r["rcx"])
            if name in ("say_core", "say_hash"):
                h = r["rdx"] & 0xffffffff
                ev["context"] = f"{h:08x} {NAMES.get(h, '?')}"
            if name == "say_str":
                ev["context"] = d["context"].data.split(b"\0")[0].decode(errors="replace")
            if name == "pain":
                info = d["info"].data
                ev["pain_type"] = struct.unpack_from("<I", info, 0x10)[0]
                ev["pain_f32"] = struct.unpack_from("<f", info, 8)[0]
            events.append(ev)
        elif c.phase == 0 and hooks[c.hook].name == "pain_reason":
            r = recording.regs(d["regs"].data)
            ret = struct.unpack("<Q", d["ret"].data)[0] - rec.image_base
            events.append(dict(frame=c.frame, hook="pain_reason", ret=ret, entity=r["rcx"],
                               context=f"reason {r['rdx'] & 0xffffffff} xmm3 {struct.unpack_from('<f', r['xmm'][3])[0]:.3f}"))
        elif c.phase == 0 and hooks[c.hook].name == "pain_line":
            r = recording.regs(d["regs"].data)
            i = r["rdx"] & 0xffffffff
            events.append(dict(frame=c.frame, hook="pain_line", ret=0, entity=r["rcx"],
                               context=f"line {i:#x} {PAIN_LINES[i]}"))
        elif c.phase == 1 and hooks[c.hook].name in ("high_fall_check", "player_fall_height"):
            r = recording.regs(d["regs"].data)
            val = (r["rax"] & 0xff) if hooks[c.hook].name == "high_fall_check" else \
                round(struct.unpack_from("<f", r["xmm"][0])[0], 3)
            prev = next((e for e in reversed(events) if e["hook"] == hooks[c.hook].name), None)
            if prev is None or prev["value"] != val:
                events.append(dict(frame=c.frame, hook=hooks[c.hook].name, ret=0, entity=0, value=val,
                                   context=f"-> {val}"))
    return rec, frames, events


def summarize(frames):
    start = next(i for i, f in enumerate(frames) if f[2] < -1.0)
    zf = frames[-1][1]
    land = next(i for i in range(start, len(frames)) if frames[i][1] - zf < 0.3)
    return start, land


def main():
    rec, frames, events = load(sys.argv[1])
    player_entity = None
    start, land = summarize(frames)
    f0, fl = frames[start][0], frames[land][0]
    zmax = max(f[1] for f in frames[:land + 1])
    print(f"fall start frame {f0} z {frames[start][1]:.2f}; landed frame {fl} z {frames[land][1]:.2f}; "
          f"height {zmax - frames[land][1]:.2f} m; airtime {fl - f0} frames; min vz {min(f[2] for f in frames):.2f}")
    byframe = {f[0]: f for f in frames}
    for ev in events:
        f = byframe.get(ev["frame"])
        rel = f"t{ev['frame'] - f0:+d}/land{ev['frame'] - fl:+d}"
        state = f"z {f[1]:.2f} vz {f[2]:.2f}" if f else ""
        extra = ev.get("context", "") or ""
        if "pain_type" in ev:
            extra = f"pain {ev['pain_type']} f {ev['pain_f32']:.3f}"
        print(f"  {ev['frame']} {rel} {ev['hook']} ret {ev['ret']:#x} ent {ev['entity']:x} {extra} {state}")
    for k, what in ((3, "speech sound"), (4, "pain sound")):
        runs, cur = [], None
        for f in frames:
            if f[k] and cur is None:
                cur = f[0]
            if not f[k] and cur is not None:
                runs.append((cur, f[0]))
                cur = None
        if cur is not None:
            runs.append((cur, frames[-1][0]))
        print(f"  {what} slots in use:", [(a - f0, b - f0) for a, b in runs], "(frames relative to fall start)")
    if "--frames" in sys.argv:
        for fr, z, vz, sp, pn in frames:
            print(fr, f"{z:.3f} {vz:.3f} {int(sp)} {int(pn)}")


if __name__ == "__main__":
    main()
