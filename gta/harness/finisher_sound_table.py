#!/usr/bin/env python3
"""Which Wwise events a finisher's MSM2 takes post during the move (hero's, target's, global objects) against the host's posts of the same variety.

  finisher_sound_table.py <variety, e.g. kill_v13> --takes finb-3,finb-4,... [--sessions s1,s2,...]  markdown table on stdout

The take side is finisher_bar.py's cached extract (ak_post_event with the object's position); an event is classed by its object: T the target's
(within 0.35 m of its actor), H the hero's or a pooled object within 1.7 m of the hero, G a global object (no position), near within 3 m of either
(another enemy of the fight: listed only when the name is not enemy foley).  Host side: combat.csv audio_posts of the host's melee_synced rows.
Run from the repo root through tools/capped.sh.
"""
import argparse
import glob
import re
import statistics
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "gta/harness"))
import finisher_bar as fb  # noqa: E402

NOISE = re.compile(r"^(amb_|Play_AMB_|OBJ_|PHYS_|CHR_ENM_fs$|CHR_ENM_Hunter_cloth|CHR_GBL_hands_pats|CHR_krvn|chr_krvn|WPN_Hunter|WPN_Baton|WPN_Shield)", re.I)


NOISE_ROW = re.compile(r"^(CHR_ENM_fs|CHR_ENM_Hunter_cloth|PHYS_|WPN_Hunter|WPN_hunter|CHR_Hunter|Play_WPN_Baton|WPN_proj|WPN_Proj)", re.I)  # other enemies' foley and bounces of dropped weapons


def take_events(take, mv, names):
    """[(t, name, cls, obj)] of the move, all objects within 3 m of the hero or the target and the global ones."""
    e = fb.cached(take)
    tm = [m for m in fb.take_moves(e) if m["name"].lower() == mv]
    out = []
    for m in tm:
        f0 = m["start"]
        P = fb.Pair.__new__(fb.Pair)
        span = [f for f in range(f0 + 15, min(f0 + 135, m["end"])) if f in e["hero"]]
        cand = []
        for a, t in e["targets"].items():
            ds = [fb.dist(fb.pos(e["hero"][f]), fb.pos(t[f])) for f in span if f in t]
            if span and len(ds) >= len(span) * 0.8:
                cand.append((sum(ds) / len(ds), a))
        addr = min(cand)[1] if cand else None
        t0 = e["frames"][f0]
        evs = []
        for f, ev, obj, pp in e["posts"]:
            if not (f0 <= f < m["end"]):
                continue
            h, tg = e["hero"].get(f), (e["targets"][addr].get(f) if addr else None)
            nm = names.get(ev, f"{ev:08x}")
            t = (e["frames"].get(f, t0) - t0) / 1e7
            if pp is None:
                cls = "G"
            else:
                dh = fb.dist(pp, fb.pos(h)) if h else 99
                dt = fb.dist(pp, fb.pos(tg)) if tg else 99
                cls = "T" if dt < 0.35 else "H" if dh < 1.7 else "near" if min(dh, dt) < 3 else None
            if cls is None or (cls in ("near", "G") and NOISE.search(nm)):
                continue
            evs.append((t, nm, cls, obj))
        out.append((take, m["start"], evs))
    return out


def host_events(sdir, mv, names):
    host = fb.Host(Path(sdir))
    res = []
    for hm in host.moves():
        if fb.host_variety(host, hm) != mv:
            continue
        t0 = host.t[hm[0]]
        evs = []
        for i in range(hm[0], hm[1]):
            for x in host.rows[i]["audio_posts"].split(";"):
                if x:
                    evs.append((host.t[i] - t0, names.get(int(x, 16), x)))
        res.append((Path(sdir).name, hm[0], evs))
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("variety")
    ap.add_argument("--takes", required=True)
    ap.add_argument("--sessions", default="")
    a = ap.parse_args()
    names = fb._wwise()
    sess = a.sessions.split(",") if a.sessions else sorted(glob.glob(str(ROOT / f"data/gta/sessions/finb-{a.variety.split('_')[1]}[a-z]*-*")) + glob.glob(str(ROOT / f"data/gta/sessions/finb-{a.variety.split('_')[1]}-*")))
    T = [m for t in a.takes.split(",") for m in take_events(t, a.variety, names)]
    H = [m for s in sess for m in host_events(s, a.variety, names)]
    print(f"## {a.variety}: {len(T)} take moves ({', '.join(f'{t}@{f}' for t, f, _ in T)}), {len(H)} host moves ({', '.join(s for s, _, _ in H)})\n")
    tk, hk = defaultdict(list), defaultdict(list)
    cls = defaultdict(lambda: defaultdict(int))
    for _, _, evs in T:
        c = defaultdict(list)
        for t, nm, k, _o in evs:
            c[nm].append(round(t, 2))
            cls[nm][k] += 1
        for nm, ts in c.items():
            tk[nm].append(ts)
    for _, _, evs in H:
        c = defaultdict(list)
        for t, nm in evs:
            c[nm].append(round(t, 2))
        for nm, ts in c.items():
            hk[nm].append(ts)

    def cell(runs):
        if not runs:
            return "-", "-"
        return f"{statistics.median(r[0] for r in runs):.2f}", f"{statistics.median(len(r) for r in runs):g}"

    print("| event | obj | take: moves with it | first at (median s) | posts per move | host: moves with it | first at | posts per move |")
    print("|---|---|---|---|---|---|---|---|")
    for nm in sorted(tk, key=lambda n: statistics.median(x[0] for x in tk[n])):
        h = hk.get(nm, [])
        if NOISE_ROW.search(nm) and cls[nm].get("T", 0) == 0 and not h:
            continue
        k = max(cls[nm], key=cls[nm].get)
        print(f"| {nm} | {k} | {len(tk[nm])}/{len(T)} | {cell(tk[nm])[0]} | {cell(tk[nm])[1]} | {len(h)}/{len(H)} | {cell(h)[0]} | {cell(h)[1]} |")
    extra = [nm for nm in hk if nm not in tk]
    print(f"\nhost-only events (not in the takes near the pair): {', '.join(f'{n} ({len(hk[n])}/{len(H)})' for n in sorted(extra))}")


if __name__ == "__main__":
    main()
