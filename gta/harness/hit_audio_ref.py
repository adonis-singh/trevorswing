#!/usr/bin/env python3
"""MSM2's sounds and motors around each melee impact of fight takes (harness/fight.py with re/specs/enemyreact/hit_effects.spec, or
hit_audio.spec for the RTPCs): the reference tests/host/hit_audio_host.cpp checks the host against (docs/log/claude-audio-combat.md).

  hit_audio_ref.py <take dir> [<take dir> ...] [--clip SUBSTRING] [--frames A B]
      per hero clip class and kind of impact (hit / kill / block / nosound): every Wwise post and switch within 30 frames of the impact with the
      frames from it (count over the impacts, median, range), the object (HERO, or VICTIM for any other object within 8 m), "(Conduit)" where
      the Conduit Sound response 0x29cc9a0 posted it (else a clip SoundEvent or code), and the two motors of the first three impacts.
      --frames prints the timeline of one take between two frames instead.

Hooks read: cond_sound, ak_post_event, ak_set_switch, rumble_motor (0x31c12f0: r8 the motor, xmm3 the level before the pad's clamp), imp_vib (a
confirmed impact, 0xaf6f70), sam_solve (the hero clip's class, mgr +0x4c +0x3c, and time, +0x4c +0x330), nav_hero, jf_failed (AttackFailedEvent),
ak_set_rtpc when the take has it. The hero's objects are the emitters that stay within 2 m of the hero's root. Run through tools/capped.sh.
"""
import argparse
import collections
import re
import statistics
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "harness"))
sys.path.insert(0, str(ROOT / "assets"))
import recording as R  # noqa: E402
from msm2lib.core import crc32_name  # noqa: E402

HOOKS = {"cond_sound", "ak_post_event", "ak_set_switch", "ak_set_rtpc", "rumble_motor", "imp_vib", "nav_hero", "sam_solve", "jf_failed"}
FAILED = ["kImmune", "kTanked", "kBlocked", "kDodged", "kMissed", "kNoReaction"]  # enum 0x826a264
# Footsteps, cloth and the per-frame material switches: not a hit's.
NOISE = ("_fs", "fs_", "cloth", "3887b416", "c6775cf6", "GROUND_MATERIAL", "BlockType", "Footstep")


def names():
    with open(ROOT / "data/msm2/wwise_names.tsv") as f:
        next(f)
        return {int(i, 16): n for i, n, _ in (line.rstrip("\n").split("\t") for line in f)}


def classes():
    """crc32 -> name for every identifier in Peter's WAM graph snapshot (the anim class names are among its strings)."""
    blob = (ROOT / "data/gta/tuning/wam_peter.twam").read_bytes()
    return {crc32_name(m.group().decode()): m.group().decode() for m in re.finditer(rb"[A-Za-z_][A-Za-z0-9_]{2,63}", blob)}


def timeline(take, nm, cls_name):
    """{frame: ([(kind, text)], {motor: level})}, kinds: CLIP, IMPACT, FAILED, cond, post, switch, rtpc."""
    it = R.stream(take, HOOKS)
    rec = next(it)
    ev = collections.defaultdict(list)
    motors = collections.defaultdict(dict)
    hero, cls, sounds = {}, {}, []
    for r in it:
        if not isinstance(r, R.Call) or r.phase not in (0, 1):
            continue
        h = rec.hooks[r.hook]
        lab = {d.id: d.label for d in h.dumps}
        d = {lab[x.id]: bytes(x.data) for x in r.dumps if x.ok}
        n = h.name
        if n == "sam_solve":
            if r.phase == 1 and "mgr" in d:
                cls[r.frame] = struct.unpack_from("<I", d["mgr"], 0x4c + 0x3c)[0]
            continue
        if r.phase != 0:
            continue
        if n == "nav_hero" and "xf" in d:
            hero[r.frame] = np.frombuffer(d["xf"], np.float32).reshape(4, 4)[3, :3].astype(float)
        elif n == "ak_post_event":
            e, o = struct.unpack("<QQ", d["args"])
            sounds.append((r.frame, "post", nm(e & 0xffffffff), o, d.get("objpos")))
        elif n == "ak_set_switch":
            g, s, o = struct.unpack("<QQQ", d["args"])
            sounds.append((r.frame, "switch", f"{nm(g & 0xffffffff)}={nm(s & 0xffffffff)}", o, d.get("objpos")))
        elif n == "ak_set_rtpc":
            p, v, o = struct.unpack("<Qf12xQ", d["args"])
            sounds.append((r.frame, "rtpc", f"{nm(p & 0xffffffff)}={v:g}", o, None))
        elif n == "cond_sound":
            ev[r.frame].append(("cond", d.get("name", b"?").split(b"\0")[0].decode(errors="replace")))
        elif n == "rumble_motor":
            _, motor, level = struct.unpack_from("<QQf", d["args"])
            motors[r.frame][motor & 0xff] = level
        elif n == "imp_vib":
            ev[r.frame].append(("IMPACT", ""))
        elif n == "jf_failed" and "msg" in d:
            ev[r.frame].append(("FAILED", FAILED[min(struct.unpack_from("<I", d["msg"], 0x138)[0], 5)]))
    frames = np.array(sorted(hero))

    def dist(f, pos):
        if pos is None or not len(frames):
            return None
        return float(np.linalg.norm(np.frombuffer(pos, np.float32) - hero[frames[max(np.searchsorted(frames, f, "right") - 1, 0)]]))

    by_obj = collections.defaultdict(list)
    for f, _, _, o, pos in sounds:
        if (x := dist(f, pos)) is not None:
            by_obj[o].append(x)
    heroes = {o for o, v in by_obj.items() if len(v) >= 3 and statistics.median(v) <= 2.0 and max(v) < 6.0}
    for f, kind, text, o, pos in sounds:
        x = dist(f, pos)
        who = "HERO" if o in heroes else "VICTIM" if x is not None and x < 8.0 else "ALL" if o == 0xffffffffffffffff else "FAR"
        ev[f].append((kind, f"{text} -> {who}"))
    last = None
    for f in sorted(cls):
        if cls[f] != last:
            ev[f].append(("CLIP", cls_name.get(cls[f], f"{cls[f]:08x}")))
        last = cls[f]
    return ev, motors


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("takes", nargs="+")
    ap.add_argument("--clip", default="")
    ap.add_argument("--frames", nargs=2, type=int)
    a = ap.parse_args()
    wn, cn = names(), classes()
    nm = lambda i: wn.get(i, f"{i:08x}")  # noqa: E731
    agg = collections.defaultdict(lambda: collections.defaultdict(list))
    count, shown = collections.Counter(), collections.defaultdict(list)
    for take in a.takes:
        ev, motors = timeline(Path(take), nm, cn)
        quiet = lambda k, x: k in ("cond", "post", "switch", "rtpc") and (any(z in x for z in NOISE) or x.endswith("FAR"))  # noqa: E731
        if a.frames:
            for f in range(a.frames[0], a.frames[1] + 1):
                rest = [f"{k}:{x}" if x else k for k, x in ev.get(f, []) if not quiet(k, x)]
                m = motors.get(f, {})
                if rest or max(m.values(), default=0) > 0.02:
                    print(f"{f:6d} L {m.get(0, 0):.2f} R {m.get(1, 0):.2f}  " + " | ".join(rest))
            continue
        clip, start, at = None, None, {}
        for f in sorted(ev):
            for k, x in ev[f]:
                if k == "CLIP":
                    clip, start = x, f
            at[f] = (clip, start)
        for f in sorted(ev):
            if not any(k == "IMPACT" for k, _ in ev[f]):
                continue
            conds = [x for k, x in ev[f] if k == "cond"]
            kind = ("kill" if any("killing_impact" in x for x in conds) else "block" if any("lock" in x for x in conds)
                    else "hit" if any("elee_" in x and "mpact" in x for x in conds) else "nosound")
            key = f"{at[f][0]} [{kind}]"
            if a.clip not in key:
                continue
            count[key] += 1
            seen = set()
            for g in range(f - 30, f + 31):
                if g < f and at.get(g, (None, None))[1] != at[f][1]:
                    continue  # another clip's
                conduit = {x for k, x in ev.get(g, []) if k == "cond"}
                for k, x in ev.get(g, []):
                    if k == "cond" or quiet(k, x) or (k, x, g) in seen:
                        continue
                    seen.add((k, x, g))
                    tag = "  (Conduit)" if k == "post" and x.split(" -> ")[0] in conduit else ""
                    agg[key][f"{k}:{x}{tag}" if x else k].append(g - f)
            if len(shown[key]) < 3:
                shown[key].append((take, f, [(motors.get(g, {}).get(0, 0), motors.get(g, {}).get(1, 0)) for g in range(f, f + 26)]))
    for key in sorted(count, key=lambda k: -count[k]):
        n = count[key]
        print(f"\n=== {key}: {n} impacts")
        for x, offs in sorted(agg[key].items(), key=lambda kv: statistics.median(kv[1])):
            so = sorted(offs)
            if len(offs) < max(1, n * 0.15) or (n >= 4 and so[int(len(so) * 0.9) - (len(so) > 9)] - so[int(len(so) * 0.1)] > 5):
                continue  # not tied to the impact: its frames from it spread
            print(f"   {len(offs):4d}/{n:<4d} median {statistics.median(offs):+4.0f} [{min(offs):+d} .. {max(offs):+d}]  {x}")
        for take, f, m in shown[key]:
            print(f"   motors {take} {f}: L " + " ".join(f"{l:.2f}" for l, _ in m))
            print(" " * (len(f"   motors {take} {f}: ")) + "R " + " ".join(f"{r:.2f}" for _, r in m))


if __name__ == "__main__":
    main()
