#!/usr/bin/env python3
"""Swing kick (HeroStateMeleeTweakSync) snapshot for the GTA host (HostSwingKick, msm2host/swingkick.h), from MSM2
recordings made with re/specs/abilities/swing_kick.spec and the kick clip in the game files. Run with data/venv.

  swingkick_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/swing_kick.tssk dev/swingkick-3 dev/swingkick-4

File (little endian), "TSSK0001":
  state template   0x5c8 bytes: the first recorded state at vf27 entry (after the melee OnEnter)
  fresh mask       0x5c8 bytes: 1 where every recorded vf27 entry state holds the template's byte (what OnEnter and
                   the move set); 0 where the bytes differ between kicks (leftovers of the previous kick, the heading)
  move             u32 move +0xd0 (0xfbe2c0), u32 AnimTag(0x7e41973b) answer, f32 windup damp .data 0x99e8044,
                   u8 rate lock .data 0xb216100, 3 pad, u32 band count, 4 x 0x40 RateBand (count 0: never requested)
  clip             u32 frame count n, f32 fps, f32 duration, f32 allow-transition time (the last
                   AllowHeroTransitionEvent), f32 damage start (AnimDamageEvent), f32 damage end
                   (AnimDamageClearEvent), n x 3 f32 root translation, n x 4 f32 root rotation (xyzw), n x 3 f32
                   'sync' joint position (clip space)
The kick clip is characters\\hero\\hero_spiderman\\animations\\combat\\aggro_melee_swingkick_far_spiderman.animclip, the
clip every recorded no-target kick plays (its whole-clip root translation is the recorded motion warp ClipTrans).
"""
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
sys.path.insert(0, str(ROOT / "assets"))
sys.path.insert(0, str(ROOT / "anim"))
import recording  # noqa: E402
from graph_data import S_EVENT_DATA, S_EVENT_HEAD  # noqa: E402
from msm2lib import animclip  # noqa: E402
from msm2lib.core import extract_by_name, read_dat1_sections  # noqa: E402
from msm2lib.model import Skeleton, local_matrix  # noqa: E402

CLIP = r"characters\hero\hero_spiderman\animations\combat\aggro_melee_swingkick_far_spiderman.animclip"
MODEL = r"characters\hero\hero_spiderman\hero_spiderman_body.model"
HOOKS = {"tws_update", "sk_move", "sk_tag", "sk_bands"}
ALLOW_TRANSITION, DAMAGE, DAMAGE_CLEAR = 0xAD5D536A, 0x949CD751, 0x77789033
STATE = 0x5C8


def calls(path):
    rec = recording.load(path, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        d = {}
        for x in c.dumps:
            if x.ok:
                phase, label = labels[(c.hook, x.id)]
                d[("post " if phase else "pre ") + label] = x.data
        yield names[c.hook], c.phase, d


def clip_block():
    asset = extract_by_name(CLIP)
    c = animclip.AnimClip(asset)
    rot, trans, _ = c.root_motion()
    n = len(trans)
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    body = asset[8 + pairs * 8 + extra:]
    d = body[:struct.unpack_from("<I", body, 8)[0]]
    _, secs = read_dat1_sections(d)
    _, fps, dur = struct.unpack_from("<Iff", d, secs[animclip.S_BUILT][0] + 8)
    ng, ne, toff = struct.unpack_from("<HHI", d, secs[S_EVENT_HEAD][0])
    o, _ = secs[S_EVENT_DATA]
    times = {}
    for i in range(ne):
        _, _, _, t, pl = struct.unpack_from("<IIHHI", d, o + 8 * ng + toff + 16 * i)
        typ = struct.unpack_from("<I", d, o + pl * 4 + 4)[0]
        times.setdefault(typ, []).append(t * dur / 65535.0)
    sk = Skeleton(extract_by_name(MODEL))
    jm = np.array([{int(h): i for i, h in enumerate(sk.hashes)}.get(int(h), -1) for h in c.joint_hashes])
    s, q, t = c.local_transforms()
    sync = sk.names.index("sync")
    chain = []
    j = sync
    while j >= 0:
        chain.append(j)
        j = sk.parents[j]
    pos = np.zeros((n, 3))
    ok = jm >= 0
    for f in range(n):
        sc, rt, tr = sk.scale.copy(), sk.rot.copy(), sk.trans.copy()
        sc[jm[ok]], rt[jm[ok]], tr[jm[ok]] = s[f, ok], q[f, ok], t[f, ok]
        m = np.eye(4)
        for j in chain:
            m = m @ local_matrix(sc[j], rt[j], tr[j])
        pos[f] = m[3, :3]
    assert len(s) == n, (len(s), n)
    head = struct.pack("<Iff", n, fps, dur)
    head += struct.pack("<fff", max(times[ALLOW_TRANSITION]), times[DAMAGE][0], times[DAMAGE_CLEAR][0])
    return head + trans.astype("<f4").tobytes() + rot.astype("<f4").tobytes() + pos.astype("<f4").tobytes()


def main():
    out = Path(sys.argv[1])
    entries, found = [], {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, d in calls(src):
            if name == "tws_update" and phase == 0:
                entries.append(d["pre this"])
                found.setdefault("damp", d["pre damp"][:4])
                found.setdefault("lock", d["pre glob"][:1])
            elif name == "sk_move" and phase == 1:
                found.setdefault("move", d["post m"][:4])
            elif name == "sk_tag" and phase == 1:
                found.setdefault("tag", struct.pack("<I", recording.regs(d["post regs"])["rax"] & 0xFFFFFFFF))
            elif name == "sk_bands" and phase == 1:
                found.setdefault("bands", d["pre cnt"][:4] + d["post b"][:0x100])
    missing = [k for k in ("damp", "lock", "move", "tag") if k not in found]
    if not entries or missing:
        raise SystemExit(f"not in the sessions: {missing or ['tws_update']}")
    tmpl = entries[0]
    mask = bytes(int(all(e[i] == tmpl[i] for e in entries)) for i in range(STATE))
    bands = found.get("bands", bytes(4 + 0x100))
    b = bytearray(b"TSSK0001") + tmpl + mask
    b += found["move"] + found["tag"] + found["damp"] + found["lock"] + bytes(3) + bands
    b += clip_block()
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"wrote {out}: {len(b)} bytes, {len(entries)} kicks, {STATE - sum(mask)} leftover bytes, "
          f"band count {struct.unpack_from('<I', bands)[0]}")


if __name__ == "__main__":
    main()
