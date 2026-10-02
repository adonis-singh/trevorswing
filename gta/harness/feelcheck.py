"""The user's failure checks on a plugin log (board 10-02 01:50) and the contact sheet every RESULT shows.

On traversal frames a clip plays (anim_playing, read on frame + 1: it reports one tick late, anim-blend 14:59) on at
least 90% and the root bone turns at most 60 deg per frame; a fall line (voice *FALL* while speech_any or pain) starts
only in a fall (host_fall: the host's fall-task flag the voice uses, bc9d8faa; or GTA's own) and is not playing once
Trevor is on the ground. From the user's 13:05 rule: for LANDING_S after a hand-back GTA's ped neither falls nor
ragdolls and its root bone stays upright.
"""
import csv
import math
import subprocess
from pathlib import Path

ANIM_PLAYING_MIN = 0.9
ROOT_STEP_MAX = 60.0
LANDING_S = 2.0
UPRIGHT_MIN = 0.5  # root bone z axis . world up; crouch landing >= 0.85, lying after it <= 0.1 (demo30 4124: -0.13)

Mat = tuple[tuple[float, float, float], ...]


def euler_matrix(rx: float, ry: float, rz: float) -> Mat:
    """GET_ENTITY_BONE_ROTATION's degrees as a matrix, Rz Rx Ry (GTA rotation order 2). Its rz alone is no yaw: near
    rx +-90 it flips by 180 while the bone barely turns (demo21-20261002-034536: 7 'jumps' > 60, true steps <= 59.8)."""
    (cx, sx), (cy, sy), (cz, sz) = [(math.cos(math.radians(a)), math.sin(math.radians(a))) for a in (rx, ry, rz)]
    return ((cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy),
            (sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy),
            (-cx * sy, sx, cx * cy))


def turn_deg(a: Mat, b: Mat) -> float:
    """Angle of the rotation from a to b."""
    tr = sum(a[i][j] * b[i][j] for i in range(3) for j in range(3))
    return math.degrees(math.acos(max(-1.0, min(1.0, (tr - 1) / 2))))


def load(log: Path, f0: int = 0) -> tuple[dict[int, dict], dict[int, Mat]]:
    """<log>.csv rows and <log>_bones.csv root bone rotation, both by plugin frame - f0."""
    rows = {int(r["frame"]) - f0: r for r in csv.DictReader(open(log.with_suffix(".csv")))}
    root = {int(r["frame"]) - f0: euler_matrix(float(r["b0_rx"]), float(r["b0_ry"]), float(r["b0_rz"]))
            for r in csv.DictReader(open(log.parent / f"{log.name}_bones.csv"))}
    return rows, root


def checks(rows: dict[int, dict], root: dict[int, Mat], frames: list[int]) -> dict:
    trav = [s for s in frames if rows[s]["host"] != "gta" and s + 1 in rows]
    playing = sum(rows[s + 1]["anim_playing"] == "1" for s in trav)
    steps = [(turn_deg(root[s], root[s + 1]), s) for s in trav]
    # voice keeps the last line's name after it ends (sbs-20261002-101652: SUPER_HIGH_FALL with speech_any 0)
    fall_line = lambda r: "FALL" in r["voice"] and "1" in (r["speech_any"], r["pain"])  # noqa: E731
    in_fall = lambda r: r["host_fall"] == "1" or (r["host"] == "gta" and r["falling"] == "1")  # noqa: E731
    bad_start = [s for s in frames if s - 1 in rows and fall_line(rows[s]) and not fall_line(rows[s - 1])
                 and not in_fall(rows[s])]
    landed = [s for s in frames if fall_line(rows[s]) and rows[s]["host"] == "gta" and rows[s]["in_air"] == "0"]
    worst = max(steps, default=(0.0, None))
    ms = lambda s: int(rows[s]["game_ms"])  # noqa: E731
    backs = [s for s in frames if s - 1 in rows and rows[s]["host"] == "gta" and rows[s - 1]["host"] != "gta"]
    landing, short = [], []
    for b in backs:
        after = [s for s in frames if s >= b]
        win = [s for s in after if ms(s) - ms(b) <= LANDING_S * 1000]
        if ms(after[-1]) - ms(b) < LANDING_S * 1000:
            short.append(b)
        # the hand-back frame still has GTA's falling flag from the hosted fall (demo30 4078, 5896: 1, then 0)
        fell = [s for s in win[1:] if "1" in (rows[s]["ragdoll"], rows[s]["falling"]) or root[s][2][2] < UPRIGHT_MIN]
        if fell:
            landing.append([b, fell[0]])
    c = {"anim_playing": f"{playing}/{len(trav)}", "root_step_max": [round(worst[0], 1), worst[1]],
         "fall_line_starts_outside_fall": bad_start, "fall_line_on_ground": landed[:1] + landed[-1:],
         "landing_falls": landing, "landing_window_short": short}
    c["pass"] = (playing >= ANIM_PLAYING_MIN * len(trav) and worst[0] <= ROOT_STEP_MAX and not bad_start
                 and not landed and not landing and not short)
    return c


def contact_sheet(video: Path, n_frames: int, out: Path) -> None:
    """9 frames evenly across the video, 3 x 3."""
    picks = "+".join(f"eq(n\\,{int(i * (n_frames - 1) / 8)})" for i in range(9))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(video), "-vf",
                    f"select='{picks}',scale=640:-2,tile=3x3", "-frames:v", "1", "-fps_mode", "passthrough", str(out)],
                   check=True)
