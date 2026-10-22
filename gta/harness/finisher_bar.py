#!/usr/bin/env python3
"""One finisher's host run against its MSM2 recording, on the user's bars (docs/log/claude-finbatch.md; the bars are
the lead's reading of docs/feedback/2026-10-13-play-session.md).

  finisher_bar.py extract <take>                      cache the MSM2 take's moves (data/scratch/claude-finbatch/cache/<take>.json)
  finisher_bar.py moves <take>                        list the take's synced moves: index, hero class, frames
  finisher_bar.py check <gta session dir> --takes T1,T2,... [--host-move N] [--json OUT]
                                                      one line per bar, PASS / FAIL / UNKNOWN with the numbers; exit 1 on a FAIL

The MSM2 side comes from a take recorded with harness/fight.py and the specs hit_audio.spec, finisher_feel.spec,
finisher_bar.spec, focus.spec, health.spec, testset/state.spec (the nav hooks are added by fight.py): hero and target
transforms (nav_hero, wt_upd), time scale (ts_update), the shown camera (cam_cm), the Wwise posts (ak_post_event), the
move's variety (wam_mkmove).  The host side is a combat_check.py session (combat.csv).
"""
import argparse
import csv
import json
import math
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "harness"))
CACHE = ROOT / "data/scratch/claude-fincam/cache"
FPS = 60.0
WEB_DEAF = 0.11  # seconds: the finishers' web line manager hears no StartWebLineEvent before this clip time (HostMeleeWebLines::kDeaf)
HOOKS = {"nav_hero", "wt_upd", "state_enter", "hero_update", "ts_update", "cam_cm", "ak_post_event", "wam_mkmove",
         "wam_start", "cc_pick", "imp_vib", "cc_mupd", "cc_animstate", "cc_pickclip", "cc_syncanchor", "cc_vf13"}


# ----------------------------------------------------------------------------------------------------------------------
# the MSM2 take

def take_dir(take: str) -> Path:
    return Path(take) if Path(take).is_dir() else ROOT / "data/recordings/dev" / take


def _dump(rec, c):
    ids = {q.id: (q.label, q.phase) for q in rec.hooks[c.hook].dumps}
    return {ids[x.id][0]: x for x in c.dumps if ids[x.id][1] == c.phase and x.ok}


def extract(take: str) -> dict:
    """The take's per-frame data, whole recording: {frames: {frame: qpc}, hero: {frame: [16 floats]}, targets: {addr:
    {frame: [16 floats]}}, scale: {frame: global time scale}, cam: {frame: [16 floats]}, states: [(frame, class)],
    posts: [(frame, event, obj, [x, y, z])], var: {frame: (hero class, react class)}, starts: [frame], pick: {frame: key},
    camclip: {frame: [camera clip basenames]} (the camera clip whose start pose the camera actor's clip state shows, see camera_index),
    sync: {frame: [16 floats]} (the manager's sync anchor 0x36a0340, the mover's X), lens: {frame: rad} (the mover's +0x294),
    camraw: {frame: [16 floats]} (the camera actor's pose after base vf13 0x99be40, before vf14's wall pull: what the clip, the anchor and the lens give without the world)}."""
    import recording
    from states import class_names

    names = class_names()
    it = recording.stream(take_dir(take), HOOKS)
    rec = next(it)
    out = dict(take=take, frames={}, hero={}, targets={}, scale={}, cam={}, states=[], posts=[], var={}, starts=[], pick={}, impacts=[], animcam={}, camclip={}, sync={}, lens={}, camraw={})
    index = camera_index()
    heroact = None
    for r in it:
        if isinstance(r, recording.Frame):
            out["frames"][r.index] = r.qpc
            continue
        if not isinstance(r, recording.Call):
            continue
        h = rec.hooks[r.hook].name
        d = _dump(rec, r)
        if h == "hero_update" and "actor" in d:
            heroact = struct.unpack("<Q", bytes(d["actor"].data))[0]
        elif h == "nav_hero" and "xf" in d:
            out["hero"][r.frame] = list(struct.unpack("<16f", bytes(d["xf"].data)))
        elif h == "wt_upd" and "xf" in d:
            out["targets"].setdefault(d["c"].addr, {})[r.frame] = list(struct.unpack("<16f", bytes(d["xf"].data)))
        elif h == "ts_update" and r.phase == 1 and "glob" in d:
            out["scale"][r.frame] = struct.unpack("<f", bytes(d["glob"].data)[:4])[0]
        elif h == "cam_cm" and r.phase == 1 and "cm" in d:
            out["cam"][r.frame] = list(struct.unpack_from("<16f", bytes(d["cm"].data), 0x1c0))
        elif h == "state_enter" and "vt" in d and struct.unpack("<Q", bytes(d["actor"].data))[0] == heroact:
            vt = struct.unpack("<Q", bytes(d["vt"].data))[0] - rec.image_base
            out["states"].append((r.frame, names.get(vt, f"vt_{vt:x}")))
        elif h == "ak_post_event" and "args" in d:
            ev, obj = struct.unpack("<QQ", bytes(d["args"].data))
            pos = list(struct.unpack("<3f", bytes(d["objpos"].data))) if "objpos" in d else None
            out["posts"].append((r.frame, ev & 0xffffffff, obj, pos))
        elif h == "wam_mkmove" and r.phase == 1 and "var" in d:
            v = bytes(d["var"].data)
            out["var"][r.frame] = struct.unpack_from("<II", v, 4)[0], struct.unpack_from("<I", v, 0x14)[0]
        elif h == "imp_vib":
            out["impacts"].append(r.frame)
        elif h == "cc_mupd" and r.phase == 1 and "xf" in d:
            out["animcam"][r.frame] = list(struct.unpack("<16f", bytes(d["xf"].data)))
            if "self" in d:
                out["lens"][r.frame] = struct.unpack_from("<f", bytes(d["self"].data), 0x294)[0]
        elif h == "cc_animstate" and r.phase == 1 and "st" in d:
            st = bytes(d["st"].data)
            hit = match_camera_clip(index, struct.unpack_from("<4f", st, 0x24), struct.unpack_from("<3f", st, 0x34))
            if hit:
                out["camclip"].setdefault(r.frame, [])
                out["camclip"][r.frame] = sorted(set(out["camclip"][r.frame]) | set(hit))
        elif h == "cc_vf13" and r.phase == 1 and "xf" in d:
            out["camraw"][r.frame] = list(struct.unpack("<16f", bytes(d["xf"].data)))
        elif h == "cc_syncanchor" and r.phase == 1 and "m" in d:
            out["sync"][r.frame] = list(struct.unpack("<16f", bytes(d["m"].data)))
        elif h == "wam_start" and r.phase == 0:
            out["starts"].append(r.frame)
        elif h == "cc_pick" and r.phase == 1 and "def" in d:
            out["pick"][r.frame] = 1
    return out


def camera_index() -> dict:
    """The install's camera clips: {basename: (quat xyzw, translation)} of the clip's start pose, the header of its motion section 0xE08AA35F (quat at +4, translation
    at +0x24: what the camera actor's clip state shows as its second transform, docs/re/finisher-feel.md section 12). Cached in the scratch cache."""
    p = CACHE / "camera_index.json"
    if p.exists():
        return json.load(open(p))
    sys.path[:0] = [str(ROOT / "assets"), str(ROOT / "anim")]
    from msm2lib import animclip
    from msm2lib.core import extract_by_name, read_dat1_sections
    out = {}
    for line in open(ROOT / "data/msm2/asset_list.txt"):
        f = line.split("\t")
        if len(f) < 2 or f[1] != "animclip" or not re.search(r"(aggro|kill|melee|stealth|takedown)", f[0], re.I):
            continue
        base = f[0].split("\\")[-1]
        if not re.search(r"cam(era)?\d*(_export)?\.animclip$", base, re.I):
            continue
        asset = extract_by_name(f[0])
        _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
        body = asset[8 + pairs * 8 + extra:]
        d = body[:struct.unpack_from("<I", body, 8)[0]]
        secs = read_dat1_sections(d)[1]
        if animclip.S_MOTION in secs:
            o = secs[animclip.S_MOTION][0]
            out[base[:-9]] = (struct.unpack_from("<4f", d, o + 4), struct.unpack_from("<3f", d, o + 0x24))
    CACHE.mkdir(parents=True, exist_ok=True)
    json.dump(out, open(p, "w"))
    return out


def match_camera_clip(index: dict, q, t, tol: float = 1e-5) -> list:
    """The camera clips whose start pose is (q, t): the camera actor's clip state shows it bit for bit (error 0 in every recorded case), the other clip states
    the hook sees (hero and enemy clips) match none."""
    return [n for n, (cq, ct) in index.items() if sum(abs(a - b) for a, b in zip(q, cq)) + sum(abs(a - b) for a, b in zip(t, ct)) < tol]


def cached(take: str) -> dict:
    p = CACHE / (Path(take).name + ".v4.json")
    if not p.exists():
        CACHE.mkdir(parents=True, exist_ok=True)
        e = extract(take)
        for k in ("frames", "hero", "scale", "cam", "var", "pick", "animcam", "camclip", "sync", "lens", "camraw"):
            e[k] = {str(a): b for a, b in e[k].items()}
        e["targets"] = {str(a): {str(f): m for f, m in t.items()} for a, t in e["targets"].items()}
        p.write_text(json.dumps(e))
    e = json.loads(p.read_text())
    for k in ("frames", "hero", "scale", "cam", "var", "pick", "animcam", "camclip", "sync", "lens", "camraw"):
        e[k] = {int(a): b for a, b in e[k].items()}
    e["targets"] = {a: {int(f): m for f, m in t.items()} for a, t in e["targets"].items()}
    return e


def class_ids() -> dict:
    """hero class id -> name (data/anim/graph/peter_classes.tsv)."""
    out = {}
    for line in open(ROOT / "data/anim/graph/peter_classes.tsv"):
        i, n = line.split()[:2]
        out[int(i, 16)] = n
    return out


# Takes recorded before finisher_bar.spec: the moves' names from docs/re/finisher-feel.md section "the chain" (the cc_pick keys of finisher-feel-3).
KNOWN = {"finisher-feel-3": {4396: "WAM_NonKill_1", 5111: "Kill_Heavy_v1", 6789: "Kill_v25", 7718: "Kill_v13", 8483: "Kill_Air_To_Ground_v1", 9410: "Kill_v23"}}


# The camera clips' stems of each variety (the install's names, read from the camera clip each take move played): the move's name when the variety hook is stale.
# Kill_Heavy_v1 is not made by the picker's wam_mkmove at all (finb-5 move 10 reads Kill_v14 while the camera clip is aggro_kill_hit_webface_headslam_cam2, 5.7 s).
CAMERA_STEMS = {"kill_beast_v1_cam": "Kill_Beast_v1", "aggro_kill_v25_camera": "Kill_v25", "aggro_kill_flyingknee_camera": "Kill_v17", "aggro_kill_kick_flip_webpull_camera": "Kill_v14",
                "aggro_kill_launch_slam_cam": "Kill_v13", "aggro_kill_popup_spinkick_camera": "Kill_v11", "aggro_melee_killhit_webkick_cam": "Kill_Air_To_Ground_v1",
                "aggro_kill_backflip_necktoss_camera": "Kill_v16", "aggro_kill_v20_camera": "Kill_v20", "aggro_kill_hit_webwhip_cam": "Kill_v6",
                "aggro_kill_triangle_combo_camera": "Kill_v15", "aggro_kill_v28_camera": "Kill_v28", "aggro_finisher_26_camera": "Kill_v26",
                "aggro_kill_hit_webface_headslam_cam": "Kill_Heavy_v1", "aggro_kill_hit_webslam02_spiderman_camera": "Kill_Heavy_v2",
                "kill_v23_spiderman_cam": "Kill_v23", "aggro_kill_v24_camera": "Kill_v24"}


def variety_of_camera(clip: str) -> str:
    """The variety a camera clip belongs to ('' for none or several)."""
    names = {v for c in clip.split("|") for k, v in CAMERA_STEMS.items() if c.startswith(k)}
    return names.pop() if len(names) == 1 else ""


# The camera clips of finisher-feel-3's moves (recorded before cc_animstate was in the spec; docs/re/finisher-feel.md section 12, the take's cc_pick / cc_mupd).
KNOWN_CAMERA = {"finisher-feel-3": {5111: "aggro_kill_hit_webface_headslam_cam2", 6789: "aggro_kill_v25_camera2", 7718: "aggro_kill_launch_slam_cam01",
                                    8483: "aggro_melee_killhit_webkick_cam1", 9410: "kill_v23_spiderman_cam3"}}


def take_moves(e: dict) -> list:
    """The hero's HeroStateMeleeSynced stays: [{start, end, hero_class, name}]; the variety is the newest wam_mkmove
    in the 40 frames before the state's entry."""
    ids, st, out = class_ids(), e["states"], []
    for i, (f, c) in enumerate(st):
        if c != "Hero::HeroStateMeleeSynced":
            continue
        end = next((g for g, _ in st[i + 1:]), max(e["hero"]))
        before = [k for k in e["var"] if f - 40 <= k <= f]
        cls = e["var"][max(before)][0] if before else 0
        m = dict(start=f, end=end, hero_class=cls, name=KNOWN.get(Path(e["take"]).name, {}).get(f) or ids.get(cls, f"{cls:08x}"))
        m["camera_clip"] = KNOWN_CAMERA.get(Path(e["take"]).name, {}).get(f) or take_camera_clip(e, m)
        m["name"] = variety_of_camera(m["camera_clip"]) or m["name"]  # the picker's per-frame variety is stale when the move comes by another route
        out.append(m)
    return out


def take_camera_clip(e: dict, tm: dict) -> str:
    """The camera clip a take move played, by its start pose (camera_index): the basename, 'a|b' when several clips share the pose, '' when the move has no
    anim camera. The camera clip starts with the move and the match is exact, so the frames from 5 before the move to its end are enough."""
    names = sorted({n for f, ns in e["camclip"].items() if tm["start"] - 5 <= f < tm["end"] for n in ns})
    idx = camera_index()
    specific = [n for n in names if sum(1 for v in idx.values() if v == idx[n]) < 3]  # the identity pose (18 clips) is also what other clip states show
    return "|".join(specific)


# ----------------------------------------------------------------------------------------------------------------------
# geometry (MSM2 world: y up; matrix rows left / up / forward / position, as docs/coords.h says)

def pos(m): return (m[12], m[13], m[14])
def fwd(m): return (m[8], m[9], m[10])
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def dist(a, b): return math.dist(a, b)


def local(origin, f, p):
    """p in the frame of origin facing f (horizontal): (right, up, ahead)."""
    d = sub(p, origin)
    n = math.hypot(f[0], f[2]) or 1.0
    fx, fz = f[0] / n, f[2] / n
    return (d[0] * (-fz) + d[2] * fx, d[1], d[0] * fx + d[2] * fz)


def yaw(f): return math.degrees(math.atan2(f[0], f[2]))
def dang(a, b): return abs((a - b + 180) % 360 - 180)
def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(p / 100 * len(v)))] if v else float("nan")



# ----------------------------------------------------------------------------------------------------------------------
# the host session (combat_check.py: combat.csv, ctl_out.txt)

class Host:
    """combat.csv rows of one run, with the hero in MSM2 axes (x, gz - off, -gy) and forward (-sin h, 0, -cos h)."""

    def __init__(self, sdir: Path):
        self.dir = sdir
        self.rows = list(csv.DictReader(open(sdir / "combat.csv")))
        self.t = [int(r["qpc_us"]) / 1e6 for r in self.rows]
        self.enemy = [self._enemy(r["enemy"]) for r in self.rows]
        self.yaw = [self._yaw(r.get("enemy_yaw", "-")) for r in self.rows]
        self.off = 1.0

    @staticmethod
    def _enemy(cell: str) -> dict:
        out = {}
        if cell == "-":
            return out
        for b in cell.split(";"):
            p = b.split(":")
            xyz = lambda q: tuple(float(v) for v in q.split("/"))  # noqa: E731
            sent, gta = (float(v) for v in p[-1].split("/"))
            out[int(p[0])] = dict(phase=int(p[1]), clip=p[2], bot=xyz(p[3]), ped=xyz(p[4]), sent=sent, gta=gta)
        return out

    @staticmethod
    def _yaw(cell: str) -> dict:
        if cell == "-":
            return {}
        return {int(b.split(":")[0]): tuple(float(v) for v in b.split(":")[1].split("/")) for b in cell.split(";")}

    def moves(self) -> list:
        out, i, n = [], 0, len(self.rows)
        while i < n:
            if self.rows[i]["host"] == "melee_synced":
                j = i
                while j < n and self.rows[j]["host"] == "melee_synced":
                    j += 1
                out.append((i, j))
                i = j
            else:
                i += 1
        return out

    def hero(self, i: int) -> tuple:
        r = self.rows[i]
        return (float(r["x"]), float(r["z"]) - self.off, -float(r["y"]))

    def hero_fwd(self, i: int) -> tuple:
        h = math.radians(float(self.rows[i]["heading"]))
        return (-math.sin(h), 0.0, -math.cos(h))

    def cam(self, i: int) -> tuple:
        """position (MSM2 axes), forward (MSM2 axes), vertical fov (deg)."""
        r = self.rows[i]
        p, ro, ya = (math.radians(float(r["cam_rx"])), math.radians(float(r["cam_ry"])), math.radians(float(r["cam_rz"])))
        f = (-math.sin(ya) * math.cos(p), math.cos(ya) * math.cos(p), math.sin(p))  # GTA axes
        return (float(r["cam_x"]), float(r["cam_z"]), -float(r["cam_y"])), (f[0], f[2], -f[1]), float(r["cam_fov"])

    def guest(self, a: int, b: int):
        n = {}
        for i in range(a, b):
            for k, v in self.enemy[i].items():
                if v["phase"] != 0:
                    n[k] = n.get(k, 0) + 1
        return max(n, key=n.get) if n else None

    def events(self) -> list:
        p = self.dir / "ctl_out.txt"
        return [l.rstrip("\n") for l in open(p, errors="replace") if " evt " in l] if p.exists() else []


def ts_windows(scale: list, lo: float = 0.8, min_len: int = 3) -> list:
    """Runs of at least min_len frames below lo: [(start index, frames, lowest)]. The host reads the scale from its frame time
    (GET_FRAME_TIME is scaled), which jitters by about 5 %, so lo is 0.8 for both sides."""
    out, cur = [], None
    for i, k in enumerate(scale):
        if k < lo:
            cur = [i, i, k] if cur is None else [cur[0], i, min(cur[2], k)]
        elif cur:
            out.append((cur[0], cur[1] - cur[0] + 1, cur[2]))
            cur = None
    if cur:
        out.append((cur[0], cur[1] - cur[0] + 1, cur[2]))
    return [w for w in out if w[1] >= min_len]


# ----------------------------------------------------------------------------------------------------------------------
# the bars. Tolerances: fitted on the two accepted finishers (Kill_v23, Kill_v11), see docs/log/claude-finbatch.md.

TOL = dict(
    clip_gap=0.05,          # bar 1: largest |phase sent - GTA's clip time| (a frame's step is ~0.007 .. 0.02)
    clip_lost=3,            # bar 1: frames in a row GTA reports the clip not playing (the start's latency)
    place_p95=1.0,          # bar 2: 95th percentile of the enemy's place relative to the hero against the take (m)
    yaw_p95=45.0,           # bar 2: 95th percentile of the enemy-minus-hero yaw against the take (deg)
    contact_pos=0.6,        # bar 3: the hero's place relative to the enemy at a contact against the take (m)
    contact_dt=0.15,        # bar 3: contact time against the take's (s)
    ts_start=4.0 / FPS,     # bar 4: a slow-motion window's start (s)
    ts_len=3.0 / FPS,       # bar 4: its length (s)
    ts_low=0.03,            # bar 4: its lowest scale
    cam_pos_p95=0.5,        # bar 5: the camera's place against the take's, same clip (m) [FIT: see CAM_FIT in docs/log/claude-fincam.md]
    cam_dir_p95=15.0,       # bar 5: its direction against the take's (deg)
    cam_share_margin=0.1,   # bar 5: the host's share of frames with hero and enemy in the picture may be this far below the take's own on the same frames
    audio_match=0.6,        # bar 6: share of the take's posts near the pair that the host posted too
    audio_dt=0.15,          # bar 6: time window (s)
    step=0.3,               # bar 7: largest one-frame step of hero or enemy (m)
    web_start=0.15,         # bar 9: a strand's first drawn frame against its event's time (s; a strand folded into the hand is drawn from a frame or two later)
)
CAM_SETTLE = 0.45        # s: the blend in from the follow camera (0.35 s; 0.25 s for Kill_Heavy_v1) is over
CAM_PULL = 0.05          # m: a frame whose camera actor the take's wall avoidance (vf14) moved by more than this is left out of the position comparison
CAM_BLEND_BACK = 1.02    # s: the follow camera's blend back (BlendToGameplayTime) ends where the camera mover is released
PASS, FAIL, UNKNOWN = "PASS", "FAIL", "UNKNOWN"


def sample(times: list, t: float) -> int:
    """Index of the time nearest to t (times ascending)."""
    import bisect
    k = bisect.bisect_left(times, t)
    return min((j for j in (k - 1, k) if 0 <= j < len(times)), key=lambda j: abs(times[j] - t))


class Pair:
    """A host move and a take move on a common axis: seconds since each move's first frame."""

    def __init__(self, host: Host, hm: tuple, take: dict, tm: dict):
        self.h, self.take, self.tm = host, take, tm
        self.a, self.b = hm
        self.off_note = ""
        self.ht = [host.t[i] - host.t[self.a] for i in range(self.a, self.b)]
        f0 = tm["start"]
        self.frames = [f for f in range(f0, tm["end"]) if f in take["frames"] and f in take["hero"]]
        self.tt = [(take["frames"][f] - take["frames"][f0]) / 1e7 for f in self.frames]
        self.gid = host.guest(self.a, self.b)
        # the take's target: the one that stays nearest the hero through the first 2 s of the move
        span = [f for f in range(f0 + 15, min(f0 + 135, tm["end"])) if f in take["hero"]]
        cand = []
        for a, t in take["targets"].items():
            ds = [dist(pos(take["hero"][f]), pos(t[f])) for f in span if f in t]
            if len(ds) >= len(span) * 0.8 and span:
                cand.append((sum(ds) / len(ds), a))
        self.addr = min(cand)[1] if cand else None
        # the host's hero height origin: its ground, as the guest's bot stood on it before the join
        g0 = host.enemy[self.a].get(self.gid) if self.gid else None
        if g0:
            host.off = float(host.rows[self.a]["z"]) - g0["bot"][1]
        self.join = next((i for i in range(self.a, self.b) if self.gid in host.enemy[i] and host.enemy[i][self.gid]["phase"] != 0), None)

    def take_rel(self, f: int):
        h, e = self.take["hero"].get(f), self.take["targets"][self.addr].get(f)
        return (h, e) if h and e else (None, None)

    def host_enemy_pos(self, i: int):
        """The bot's MSM2 actor (what the take's WAMTarget transform is); the GTA ped follows it by the clip's own root."""
        e = self.h.enemy[i].get(self.gid)
        return e["bot"] if e else None


def bar_clip(P: Pair):
    rows = [P.h.enemy[i][P.gid] for i in range(P.a, P.b) if P.gid in P.h.enemy[i] and P.h.enemy[i][P.gid]["phase"] != 0]
    if not rows:
        return FAIL, "the guest never joined the move"
    lost, run, worst = 0, 0, 0
    gap = 0.0
    for e in rows:
        if e["gta"] < 0:
            run += 1
            lost += 1
            worst = max(worst, run)
        else:
            run = 0
            gap = max(gap, abs(e["sent"] - e["gta"]))
    cover = len(rows) / (P.b - P.a)
    ok = worst <= TOL["clip_lost"] and gap <= TOL["clip_gap"]
    return (PASS if ok else FAIL), (f"joined {len(rows)} of {P.b - P.a} move frames ({(P.join - P.a) / FPS:.2f} s in), GTA reports no clip on {lost} "
                                    f"(longest {worst}), largest |sent - GTA| {gap:.3f}, last phase sent {rows[-1]['sent']:.2f}; "
                                    f"limits {TOL['clip_lost']} / {TOL['clip_gap']}")


def _series(P: Pair):
    """Per take frame after the join: ((right, up, ahead) of the enemy in the hero's frame, enemy yaw - hero yaw) for take and host."""
    out = []
    t_join = (P.h.t[P.join] - P.h.t[P.a]) + 0.1 if P.join is not None else 0.0
    end = min(P.ht[-1], P.tt[-1])
    for f, tt in zip(P.frames, P.tt):
        if tt < t_join or tt > end:
            continue
        h, e = P.take_rel(f)
        if not h:
            continue
        i = P.a + sample(P.ht, tt)
        ep = P.host_enemy_pos(i)
        if not ep:
            continue
        hy = P.h.yaw[i].get(P.gid)
        tk = local(pos(h), fwd(h), pos(e))
        ho = local(P.h.hero(i), P.h.hero_fwd(i), ep)
        hyaw = dang(hy[0], yaw(P.h.hero_fwd(i))) if hy else None
        upright = abs(fwd(e)[1]) < 0.5  # a lying ped's forward is vertical, its yaw means nothing
        out.append((tt, tk, ho, dang(yaw(fwd(e)), yaw(fwd(h))), hyaw if upright else None, i))
    return out


def bar_place(P: Pair):
    if P.addr is None or P.join is None:
        return UNKNOWN, "no target found in the take" if P.addr is None else "the guest never joined"
    s = _series(P)
    if not s:
        return UNKNOWN, "no common frames"
    err = [dist(a[1], a[2]) for a in s]
    yerr = [dang(a[3], a[4]) for a in s if a[4] is not None]
    ok = pct(err, 95) <= TOL["place_p95"] and (not yerr or pct(yerr, 95) <= TOL["yaw_p95"])
    return (PASS if ok else FAIL), (f"{len(s)} frames from the join: enemy place against the take p50 {pct(err, 50):.2f} p95 {pct(err, 95):.2f} max {max(err):.2f} m "
                                    f"(limit {TOL['place_p95']}); facing p95 {pct(yerr, 95):.0f} deg (limit {TOL['yaw_p95']:.0f})")


ENEMY_AUDIO = re.compile(r"CHR_ENM_|_Beast_|Hunter|Kraven|krvn|FHU|ENM_NV|_ENM_", re.I)  # [ours] an MSM2 enemy's own foley / voice: the GTA ped has none of it
# [ours] the sounds of MSM2's street, not of the move: props and bodies landing on the street's materials (PHYS_Material_*, *OBJ_*); GTA's world plays its own on its own props.
# Kill_v20's take has 39 of 71 such posts near the pair (a crowd and crates around it), the host 0.
SCENE_AUDIO = re.compile(r"^PHYS_Material_|OBJ_", re.I)
# The body's landing after the move (the ragdoll's contact with the ground): physics in MSM2, not an authored moment. Its own takes of one variety differ by up to
# 0.5 s in it (Kill_v6 1.9 / 2.4 s, v14 3.0 / 3.3 s, v15 3.2 / 3.5 s: docs/log/claude-finsound.md), and the host posts it at the reaction clip's AnimRagdollEvent
# ([ours] stand-in), where the GTA ped already lies. So it is no contact moment of bar 3; bar 6 still counts whether it is posted.
LANDING = re.compile(r"^CHR_gbl_BodyImpact_ObjectMaterial", re.I)
IMPACT = re.compile(r"impact", re.I)


def _take_posts(P: Pair) -> list:
    """The take's Wwise posts of the move whose object is within 6 m of the hero or the target: [(t since the move start, event id)]."""
    t0 = P.take["frames"][P.tm["start"]]
    out = []
    for f, ev, obj, pp in P.take["posts"]:
        if not (P.tm["start"] <= f < P.tm["end"]):
            continue
        h, e = P.take["hero"].get(f), (P.take["targets"][P.addr].get(f) if P.addr else None)
        if pp and h and (dist(pp, pos(h)) < 6 or (e and dist(pp, pos(e)) < 6)):
            out.append(((P.take["frames"].get(f, t0) - t0) / 1e7, ev))
    return out


def _host_posts(P: Pair) -> list:
    out = []
    for i in range(P.a, P.b):
        for x in P.h.rows[i]["audio_posts"].split(";"):
            if x:
                out.append((P.ht[i - P.a], int(x, 16)))
    return out


def bar_contact(P: Pair):
    """The contact moments are the move's impact sounds (the take's imp_vib frames are not a host signal: the host's rumble is its own): for each of
    the take's impact events that the host posts too, the time difference and the pair's place at that time."""
    if P.addr is None:
        return UNKNOWN, "no target found in the take"
    names = _wwise()
    tp = [(t, ev) for t, ev in _take_posts(P) if IMPACT.search(names.get(ev, "")) and not ENEMY_AUDIO.search(names.get(ev, "")) and not SCENE_AUDIO.search(names.get(ev, ""))
          and not LANDING.search(names.get(ev, ""))]
    hp = _host_posts(P)
    if not tp:
        return UNKNOWN, "the take has no impact sound near the pair (recorded without hit_audio.spec?)"
    f0 = P.tm["start"]
    parts, bad, n = [], 0, 0
    for t, ev in tp:
        cand = [(abs(u - t), u) for u, v in hp if v == ev]
        if not cand or min(cand)[0] > 0.5:
            continue
        u = min(cand)[1]
        dt = u - t
        i = P.a + sample(P.ht, u)
        fr = min(P.frames, key=lambda f: abs(P.tt[P.frames.index(f)] - t)) if P.frames else None
        h, e = P.take_rel(fr) if fr else (None, None)
        ep = P.host_enemy_pos(i)
        d = dist(local(pos(h), fwd(h), pos(e)), local(P.h.hero(i), P.h.hero_fwd(i), ep)) if h and e and ep and P.join is not None and u >= P.h.t[P.join] - P.h.t[P.a] else None
        n += 1
        bad += abs(dt) > TOL["contact_dt"] or (d is not None and d > TOL["contact_pos"])
        parts.append(f"{names.get(ev, hex(ev))[:28]} t={t:.2f} dt={dt:+.2f}" + (f" d={d:.2f}" if d is not None else " (no pose)"))
    if not n:
        return UNKNOWN, f"the take has {len(tp)} impact sounds, the host posted none of them"
    return (PASS if not bad else FAIL), f"{n} of the take's {len(tp)} impact sounds are in the host: " + "; ".join(parts) + f"; limits {TOL['contact_dt']} s / {TOL['contact_pos']} m"


def bar_timescale(P: Pair):
    base = sorted(float(r["dt"]) for r in P.h.rows[max(0, P.a - 30):P.a])
    if not base:
        return UNKNOWN, "no frames before the move to take the unscaled frame time from"
    base = base[len(base) // 2]
    hs = [float(P.h.rows[i]["dt"]) / base for i in range(P.a, P.b)]
    # in seconds on each side's own clock: the takes run at 30 .. 60 frames a second (finb-2 at 31 fps), so a frame count is not a time
    hw = [(P.ht[a], (P.ht[a + n] if a + n < len(P.ht) else P.ht[-1]) - P.ht[a], k) for a, n, k in ts_windows(hs)]
    ts = [P.take["scale"].get(f, 1.0) for f in P.frames]
    tw = [(P.tt[a], (P.tt[a + n] if a + n < len(P.tt) else P.tt[-1]) - P.tt[a], k) for a, n, k in ts_windows(ts)]
    if not tw and not hw:
        return PASS, "no slow motion in the take and none in the host"
    if len(tw) != len(hw):
        return FAIL, f"windows: take {[(round(a, 2), round(n, 2), round(k, 2)) for a, n, k in tw]}, host {[(round(a, 2), round(n, 2), round(k, 2)) for a, n, k in hw]}"
    bad = [(a, b) for a, b in zip(tw, hw) if abs(a[0] - b[0]) > TOL["ts_start"] or abs(a[1] - b[1]) > TOL["ts_len"] or abs(a[2] - b[2]) > TOL["ts_low"]]
    txt = "; ".join(f"take (+{a[0]:.2f} s, {a[1]:.2f} s, {a[2]:.2f}) host (+{b[0]:.2f} s, {b[1]:.2f} s, {b[2]:.2f})" for a, b in zip(tw, hw))
    return (PASS if not bad else FAIL), txt + f"; limits {TOL['ts_start']:.3f} s / {TOL['ts_len']:.3f} s / {TOL['ts_low']}"


def _in_view(cpos, cf, fov, p, aspect=16 / 9) -> bool:
    """p inside a 16:9 view of vertical fov (deg) looking along cf (no roll)."""
    n = math.hypot(cf[0], cf[2]) or 1e-9
    right = (cf[2] / n, 0.0, -cf[0] / n)
    up = (-cf[0] * cf[1] / n, n, -cf[2] * cf[1] / n)
    d = sub(p, cpos)
    z = sum(a * b for a, b in zip(d, cf))
    if z < 0.1:
        return False
    th = math.tan(math.radians(fov) / 2)
    return abs(sum(a * b for a, b in zip(d, right)) / z) <= th * aspect and abs(sum(a * b for a, b in zip(d, up)) / z) <= th


def host_camera_clip(P: Pair):
    """The finisher camera clip the host played in the move, from combat.csv's fin_cam ("name/clip time/lens deg/own|forced"): (name, how, first time, last time) in seconds
    since the move's first row, or None."""
    rows = [(P.ht[i - P.a], P.h.rows[i].get("fin_cam", "-").split("/")) for i in range(P.a, P.b)]
    rows = [(t, f) for t, f in rows if f[0] != "-"]
    return (rows[0][1][0], rows[0][1][-1], rows[0][0], rows[-1][0]) if rows else None


def _dir_in_hero_frame(hero_fwd, f):
    n = math.hypot(hero_fwd[0], hero_fwd[2]) or 1.0
    fx, fz = hero_fwd[0] / n, hero_fwd[2] / n
    return (f[0] * (-fz) + f[2] * fx, f[1], f[0] * fx + f[2] * fz)


def camera_series(P: Pair):
    """The finisher camera on both sides over the take's anim camera frames, time-aligned: [(t since the move start, take place in the hero's frame, host place, direction
    angle between them in degrees, take view (position, forward, vertical fov deg), host view, take frame, host row, the take's wall pull in m)]. The take's camera is the
    camera actor of the anim camera before the wall pull (cc_vf13's pose; its lens is the mover's +0x294, horizontal radians); the host's is GTA's final rendered camera."""
    out = []
    for f in sorted(f for f in P.take["animcam"] if P.tm["start"] <= f < P.tm["end"] + 80):
        h = P.take["hero"].get(f)
        if not h:
            continue
        t = (P.take["frames"][f] - P.take["frames"][P.tm["start"]]) / 1e7
        if t > P.ht[-1]:
            break
        m = P.take["camraw"].get(f) or P.take["animcam"][f]  # the pose before vf14's wall pull: the host's world has other walls than the take's street
        pull = dist(pos(m), pos(P.take["animcam"][f]))
        i = P.a + sample(P.ht, t)
        cp, cf, fov = P.h.cam(i)
        tp = local(pos(h), fwd(h), pos(m))
        hp = local(P.h.hero(i), P.h.hero_fwd(i), cp)
        dk, dh = _dir_in_hero_frame(fwd(h), fwd(m)), _dir_in_hero_frame(P.h.hero_fwd(i), cf)
        ang = math.degrees(math.acos(max(-1.0, min(1.0, sum(a * b for a, b in zip(dk, dh))))))
        lens = P.take["lens"].get(f, 75.0 * math.pi / 180)
        tfov = math.degrees(2 * math.atan(math.tan(lens / 2) / (16 / 9)))
        out.append((t, tp, hp, ang, (pos(m), fwd(m), tfov), (cp, cf, fov), f, i, pull))
    return out


def _both_in_view(view, hero, enemy) -> bool:
    cp, cf, fov = view
    return bool(enemy) and _in_view(cp, cf, fov, (hero[0], hero[1] + 1.0, hero[2])) and _in_view(cp, cf, fov, (enemy[0], enemy[1] + 1.0, enemy[2]))


def bar_camera(P: Pair):
    ac = {f: m for f, m in P.take["animcam"].items() if P.tm["start"] <= f < P.tm["end"]}
    wr = [i for i in range(P.a, P.b) if P.h.rows[i]["camera_written"] == "1"]
    if not ac:
        return (PASS if not wr else UNKNOWN), ("the take has no anim camera in this move; the host wrote its camera on %d frames" % len(wr))
    if not wr:
        return FAIL, f"the take has an anim camera for {len(ac)} frames, the host wrote none"
    hc, tc = host_camera_clip(P), P.tm["camera_clip"]
    if not hc:
        return FAIL, "the host wrote a camera but no finisher camera clip is logged (fin_cam)"
    if hc[0] not in tc.split("|"):
        return UNKNOWN, (f"the host played the camera clip {hc[0]} ({hc[1]}), the take {tc or 'one the start pose does not name'}: positions are comparable on one clip only; rerun the host "
                         f"with combat_check.py --camera-clip <the take's clip>")
    # the blend back to the follow camera: MSM2's follow camera takes over BlendToGameplayTime (1.02 s) before the camera mover is released (docs/re/finisher-feel.md section 15)
    cs = camera_series(P)
    end = min(hc[3], max(x[0] for x in cs) - CAM_BLEND_BACK)
    s = [x for x in cs if CAM_SETTLE <= x[0] <= end and x[8] <= CAM_PULL]  # a frame the take's own street pulled in (a wall) says nothing of the host's camera
    if len(s) < 10:
        return UNKNOWN, f"only {len(s)} common frames between {CAM_SETTLE} s and {end:.2f} s"
    perr = [dist(x[1], x[2]) for x in s]
    aerr = [x[3] for x in s]
    tin = sum(_both_in_view(x[4], pos(P.take["hero"][x[6]]), pos(P.take_rel(x[6])[1]) if P.take_rel(x[6])[1] else None) for x in s) / len(s)
    hin = sum(_both_in_view(x[5], P.h.hero(x[7]), P.host_enemy_pos(x[7])) for x in s) / len(s)
    ok = pct(perr, 95) <= TOL["cam_pos_p95"] and pct(aerr, 95) <= TOL["cam_dir_p95"] and hin >= tin - TOL["cam_share_margin"]
    return (PASS if ok else FAIL), (f"camera clip {hc[0]} ({hc[1]}) on both sides; {len(s)} frames {CAM_SETTLE} .. {end:.2f} s (the take's wall pull above {CAM_PULL} m left out: {sum(CAM_SETTLE <= x[0] <= end for x in cs) - len(s)} frames): place against the take p50 {pct(perr, 50):.2f} p95 {pct(perr, 95):.2f} "
                                    f"max {max(perr):.2f} m (limit {TOL['cam_pos_p95']}), direction p95 {pct(aerr, 95):.1f} deg (limit {TOL['cam_dir_p95']}); hero and enemy in the picture on "
                                    f"{hin:.0%} of them, the take's own {tin:.0%} (margin {TOL['cam_share_margin']:.0%})")


def bar_audio(P: Pair):
    if not P.take["posts"] or not any(P.tm["start"] <= p[0] < P.tm["end"] for p in P.take["posts"]):
        return UNKNOWN, "the take has no Wwise posts (recorded without hit_audio.spec)"
    names = _wwise()
    near = [(t, ev) for t, ev in _take_posts(P) if not ENEMY_AUDIO.search(names.get(ev, "")) and not SCENE_AUDIO.search(names.get(ev, ""))]
    hostp = _host_posts(P)
    if not near:
        return UNKNOWN, "no take post near the pair"
    used, hit, miss = set(), 0, []
    for t, ev in near:
        k = next((j for j, (u, v) in enumerate(hostp) if j not in used and v == ev and abs(u - t) <= TOL["audio_dt"]), None)
        if k is None:
            miss.append((round(t, 2), ev))
        else:
            used.add(k)
            hit += 1
    share = hit / len(near)
    ms = ", ".join(f"{t}s {names.get(ev, hex(ev))}" for t, ev in miss[:8])
    return (PASS if share >= TOL["audio_match"] else FAIL), (f"{hit} of {len(near)} take posts near the pair (an MSM2 enemy's own foley and voice and the street's props left out) have a host post of the same "
                                                            f"event within {TOL['audio_dt']} s ({share:.0%}, limit {TOL['audio_match']:.0%}); host posted {len(hostp)}; missing: {ms}")


_NAMES = None


def _wwise() -> dict:
    global _NAMES
    if _NAMES is None:
        try:
            import hero_audio
            _NAMES = hero_audio.names()
        except Exception:
            _NAMES = {}
    return _NAMES


def bar_steps(P: Pair):
    end = P.b
    while end < len(P.h.rows) and P.h.t[end] - P.h.t[P.b - 1] < 1.5:
        end += 1
    worst, who = 0.0, ""
    for i in range(P.a + 1, end):
        d = dist(P.h.hero(i), P.h.hero(i - 1))
        if d > worst:
            worst, who = d, f"hero row {i - P.a}"
        for tag, key in (("ped", "ped"), ("bot", "bot")):
            e0, e1 = P.h.enemy[i - 1].get(P.gid), P.h.enemy[i].get(P.gid)
            if e0 and e1:
                d = dist(e0[key], e1[key])
                if d > worst:
                    worst, who = d, f"{tag} row {i - P.a}"
    tk = 0.0
    for f in P.frames[1:]:
        h, e = P.take_rel(f)
        h0, e0 = P.take_rel(f - 1)
        if h and h0:
            tk = max(tk, dist(pos(h), pos(h0)))
        if e and e0:
            tk = max(tk, dist(pos(e), pos(e0)))
    lim = max(TOL["step"], 1.25 * tk)
    return (PASS if worst <= lim else FAIL), f"largest one-frame step {worst:.2f} m ({who}) over the move and 1.5 s after it; the take's {tk:.2f} m; limit {lim:.2f}"


def bar_gunman(P: Pair):
    ev = P.h.events()
    shots = [l for l in ev if " evt shot " in l and f"attacker={P.gid}" in l]
    return (FAIL if shots else PASS), (f"{len(shots)} shot events of the guest {P.gid}" + ("" if shots else "; the guest was not asked to shoot (weak evidence unless it was armed)"))


def hero_clip_stem(host: Host, hm: tuple):
    """The install's hero clip file name (no extension) of the host move: the move's camera clip (combat.csv fin_cam) names it (`..._cam3` / `..._camera2`)."""
    for i in range(hm[0], hm[1]):
        cell = host.rows[i].get("fin_cam", "-")
        if cell and cell != "-":
            stem = re.sub(r"_cam(era)?\d*$", "", cell.split("/")[0])
            return stem if stem.endswith("_spiderman") else stem + "_spiderman"
    return None


_CLIP_EVENTS = None


def install_events(stem: str):
    """(duration, events) of the hero clip's web events as the install authors them: [(time s, type, payload)]: StartWebLineEvent / StopWebLineEvent, AnimSpawnActorEvent of a
    cine web, AnimPropActionEvent of a Prop_WebLine (docs/re/melee-weblines.md). assets/clip_events.py's reader."""
    global _CLIP_EVENTS
    if _CLIP_EVENTS is None:
        sys.path[:0] = [str(ROOT / "assets"), str(ROOT / "anim")]
        src = (ROOT / "assets/clip_events.py").read_text().split("rx = [")[0]
        env = {"__name__": "clip_events"}
        old = Path.cwd()
        import os
        os.chdir(ROOT)
        try:
            exec(compile(src, "clip_events.py", "exec"), env)
        finally:
            os.chdir(old)
        _CLIP_EVENTS = env
    path = None
    for line in open(ROOT / "data/msm2/asset_list.txt"):
        p = line.split("\t")
        if len(p) > 1 and p[1] == "animclip" and p[0].split("\\")[-1] == stem + ".animclip":
            path = p[0]
            break
    if path is None:
        return None
    import os
    os.chdir(ROOT)
    fps, dur, ev = _CLIP_EVENTS["events"](path)
    out = []
    for time, kind, typ, obj in sorted(ev, key=lambda e: e[0]):
        t = time / 65535 * dur
        o = obj if isinstance(obj, dict) else {}
        if typ == "StartWebLineEvent":
            loc = (o.get("OverrideLocation") or {})
            part = ((loc.get("Obj") or {}).get("ParticipantType")) if isinstance(loc, dict) else None
            if loc.get("Type") in ("WebLineLocationLocator", "WebLineLocationDefault") and part == "kHost":
                continue  # a location on the hero himself: not hosted (melee_weblines.cpp)
            hand = o.get("HandType", "kDefault")
            for _ in range(2 if hand == "kBothHands" else 1):
                out.append((t, "line", hand))
        elif typ == "StopWebLineEvent":
            out.append((t, "stop", o.get("HandType", "kDefault")))
        elif typ == "AnimSpawnActorEvent" and "proj_web_cine" in str(o.get("Actor", "")):
            out.append((t, "cine", o.get("DriverName", "")))
        elif typ == "AnimPropActionEvent" and str(o.get("PropName", "")).startswith("Prop_WebLine") and o.get("ActionType") == "kAttachLocator":
            out.append((t, "prop", o.get("PropName")))
    return dur, out


def host_strands(host: Host, hm: tuple):
    """The web strands the host drew in the move (combat_webs.csv): kind 5 ropes (the melee web lines) and kind -1 strands (cine and prop webs), as [(kind, first s, last s)]
    on the hero clip's clock (the frame times summed from the move's first row), by their handle; a handle that is back after a gap is one strand."""
    p = host.dir / "combat_webs.csv"
    if not p.exists():
        return None
    frame_of = {int(r["frame"]): i for i, r in enumerate(host.rows)}
    # the hero's clip clock: the world's frame times summed from the move's first row (the slow motion of a finisher slows the clip, so the wall clock is not the clip's)
    cum = [0.0]
    for i in range(hm[0], len(host.rows)):
        cum.append(cum[-1] + float(host.rows[i]["dt"]))
    seen: dict = {}
    for r in csv.DictReader(open(p)):
        k = int(r["kind"])
        i = frame_of.get(int(r["frame"]))
        if k not in (5, -1) or i is None or not hm[0] <= i < hm[1] + 120:
            continue
        t = cum[i - hm[0]]
        a = seen.setdefault((k, int(r["rope"])), [t, t])
        a[1] = t
    return sorted(((k, a, b) for (k, _), (a, b) in seen.items()), key=lambda x: x[1])


def bar_webs(P: Pair):
    """9 web lines: the web strands the install's hero clip shows (its StartWebLineEvents, cine web spawns, prop web events) are drawn by the host: as many strands, each starting within
    WEB_START of its event. Where MSM2's shot was a line the host's is the same ported rope; a strand's end is not compared (MSM2's ends are the clips' and the ropes' own)."""
    stem = hero_clip_stem(P.h, (P.a, P.b))
    if stem is None:
        return UNKNOWN, "the host move has no camera clip row (fin_cam): the hero clip is unknown"
    got = install_events(stem)
    if got is None:
        return UNKNOWN, f"{stem}: not in the install's asset list"
    dur, ev = got
    # a StartWebLineEvent in the first WEB_DEAF s of the clip spawns no rope in MSM2 (Kill_v13's 0.100 s: dev/airwebs-8 and -16; docs/log/claude-airwebs.md), so the host draws none
    want = sorted(t for t, kind, _ in ev if kind != "stop" and not (kind == "line" and t < WEB_DEAF))
    strands = host_strands(P.h, (P.a, P.b))
    if strands is None:
        return UNKNOWN, "no combat_webs.csv in the session"
    kinds = " ".join(sorted(f"{kind}@{t:.2f}" for t, kind, _ in ev if kind != "stop" and not (kind == "line" and t < WEB_DEAF)))
    if not want:
        return (PASS if not strands else UNKNOWN), f"{stem}: the install shows no web strand; the host drew {len(strands)}"
    first = [a for _, a, _ in strands]
    ok = len(first) >= len(want) and all(abs(f - w) <= TOL["web_start"] for f, w in zip(sorted(first), want))
    late = [round(f - w, 2) for f, w in zip(sorted(first), want)]
    return (PASS if ok else FAIL), f"{stem}: the install shows {len(want)} strands ({kinds}); the host drew {len(strands)}, first frames minus the events' times {late} s (limit {TOL['web_start']} s)"


BARS = [("1 enemy plays his clip", bar_clip), ("2 pair placed as MSM2's", bar_place), ("3 contact moments", bar_contact),
        ("4 slow motion", bar_timescale), ("5 finisher camera", bar_camera), ("6 sounds", bar_audio), ("7 no teleport", bar_steps),
        ("8 gunman silent", bar_gunman), ("9 web lines", bar_webs)]


def run_bars(P: Pair) -> list:
    res = []
    for name, fn in BARS:
        try:
            st, txt = fn(P)
        except Exception as ex:  # a bar that cannot be computed is UNKNOWN, never PASS
            st, txt = UNKNOWN, f"{type(ex).__name__}: {ex}"
        res.append((name, st, txt))
    return res


def host_variety(host: Host, hm: tuple) -> str:
    return host.rows[hm[0] + 5]["anim_clip"].split("@")[-1].lower()


def references(host: Host, hm: tuple, takes: list) -> list:
    """The takes' moves of the host move's variety: [(take, index, move)]."""
    v = host_variety(host, hm)
    return [(t, k, m) for t in takes for k, m in enumerate(take_moves(cached(t))) if m["name"].lower() == v]


def check(sdir: Path, takes: list, host_move: int = 0, js: Path = None) -> int:
    """Every take move of the host move's variety is a reference (the finisher's camera clip is picked by MSM2 from the
    positions and differs between takes); the one with the fewest FAILs, then the fewest UNKNOWNs, then the smallest enemy-place error, is reported."""
    host = Host(sdir)
    hm = host.moves()[host_move]
    refs = references(host, hm, takes)
    if not refs:
        print(f"{sdir.name}: no take move of {host_variety(host, hm)} in {takes}")
        return 2
    best = None
    for t, k, tm in refs:
        P = Pair(host, hm, cached(t), tm)
        res = run_bars(P)
        try:
            ser = _series(P)
            near = pct([dist(a[1], a[2]) for a in ser], 95) if ser else 1e9
        except Exception:
            near = 1e9
        hc = host_camera_clip(P)
        other = bool(hc) and bool(tm["camera_clip"]) and hc[0] not in tm["camera_clip"].split("|")
        # a take that played the host's camera clip first (the camera is comparable on one clip only), then the fewest FAILs and UNKNOWNs, then the take whose pair geometry
        # is the host's (the camera hangs on the pair's anchor)
        key = (other, sum(r[1] == FAIL for r in res), sum(r[1] == UNKNOWN for r in res), near)
        if best is None or key < best[0]:
            best = (key, t, k, tm, P, res)
    _, t, k, tm, P, res = best
    print(f"{sdir.name}  host move {host_move} rows {hm[0]}..{hm[1]} ({P.ht[-1]:.2f} s)  vs  {t} move {k} {tm['name']} frames {tm['start']}..{tm['end']} ({P.tt[-1]:.2f} s)"
          f"  [best of {len(refs)} references: {', '.join(f'{a}#{b}' for a, b, _ in refs)}]  guest {P.gid}  hero ground offset {host.off:.2f}")
    for name, st, txt in res:
        print(f"{st:8s} {name}: {txt}")
    if js:
        js.write_text(json.dumps(dict(session=str(sdir), take=t, move=k, bars=res), indent=1))
    return 1 if any(r[1] == FAIL for r in res) else 0


def main() -> None:
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    for n in ("extract", "moves"):
        sp.add_parser(n).add_argument("take")
    c = sp.add_parser("check")
    c.add_argument("session", type=Path)
    c.add_argument("--takes", required=True, help="comma separated takes under data/recordings/dev")
    c.add_argument("--host-move", type=int, default=0)
    c.add_argument("--json", type=Path)
    a = ap.parse_args()
    if a.cmd == "check":
        sys.exit(check(a.session, a.takes.split(","), a.host_move, a.json))
    e = cached(a.take)
    for i, m in enumerate(take_moves(e)):
        print(i, m["name"], f"{m['hero_class']:08x}", "frames", m["start"], m["end"], f"({(e['frames'][m['end']] - e['frames'][m['start']]) / 1e7:.1f} s)", "camera clip", m["camera_clip"] or "-")


if __name__ == "__main__":
    main()
