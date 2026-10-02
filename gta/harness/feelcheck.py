"""The user's failure checks on a plugin log (board 10-02 01:50) and the contact sheet every RESULT shows.

On traversal frames a clip plays (anim_playing, read on frame + 1: it reports one tick late, anim-blend 14:59) on at
least 90% and the root bone's yaw steps at most 60 deg per frame; a fall line (voice *FALL*) starts only in a fall
(host_fall: the host's fall-task flag the voice uses, bc9d8faa; or GTA's own) and is not playing once Trevor is on the ground.
"""
import csv
import subprocess
from pathlib import Path

ANIM_PLAYING_MIN = 0.9
ROOT_YAW_STEP_MAX = 60.0


def load(log: Path) -> tuple[dict[int, dict], dict[int, float]]:
    """<log>.csv rows and <log>_bones.csv root yaw (b0_rz), both by plugin frame."""
    rows = {int(r["frame"]): r for r in csv.DictReader(open(log.with_suffix(".csv")))}
    yaw = {int(r["frame"]): float(r["b0_rz"]) for r in csv.DictReader(open(log.parent / f"{log.name}_bones.csv"))}
    return rows, yaw


def checks(rows: dict[int, dict], yaw: dict[int, float], frames: list[int]) -> dict:
    trav = [s for s in frames if rows[s]["host"] != "gta" and s + 1 in rows]
    playing = sum(rows[s + 1]["anim_playing"] == "1" for s in trav)
    steps = [(abs((yaw[s + 1] - yaw[s] + 180) % 360 - 180), s) for s in trav]
    fall_line = lambda r: "FALL" in r["voice"]  # noqa: E731
    in_fall = lambda r: r["host_fall"] == "1" or (r["host"] == "gta" and r["falling"] == "1")  # noqa: E731
    bad_start = [s for s in frames if s - 1 in rows and fall_line(rows[s]) and not fall_line(rows[s - 1])
                 and not in_fall(rows[s])]
    landed = [s for s in frames if fall_line(rows[s]) and rows[s]["host"] == "gta" and rows[s]["in_air"] == "0"]
    worst = max(steps, default=(0.0, None))
    c = {"anim_playing": f"{playing}/{len(trav)}", "root_yaw_step_max": [round(worst[0], 1), worst[1]],
         "fall_line_starts_outside_fall": bad_start, "fall_line_on_ground": landed[:1] + landed[-1:]}
    c["pass"] = (playing >= ANIM_PLAYING_MIN * len(trav) and worst[0] <= ROOT_YAW_STEP_MAX and not bad_start
                 and not landed)
    return c


def contact_sheet(video: Path, n_frames: int, out: Path) -> None:
    """9 frames evenly across the video, 3 x 3."""
    picks = "+".join(f"eq(n\\,{int(i * (n_frames - 1) / 8)})" for i in range(9))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(video), "-vf",
                    f"select='{picks}',scale=640:-2,tile=3x3", "-frames:v", "1", "-fps_mode", "passthrough", str(out)],
                   check=True)
