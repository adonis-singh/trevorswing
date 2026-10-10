#!/usr/bin/env python3
"""A live-driven MSM2 take against enemies: walks Peter to the nearest WAM target and plays a plan of presses, with
the pad set from the recording as it is written (closed loop, so the take does not depend on where the enemies stand).

  MSM2_OWNER=<you> fight.py dev/<name> --plan STEP,STEP,... [--save peter_motorpool] --spec F [--spec F ...]

Steps (each first walks to within its reach of the nearest target, facing it):
  x@G*N        N taps of X, G seconds apart (reach 1.6 m)       mash*N     N taps of X 0.1 s apart
  xhold        X held 0.5 s (the launcher)                      y / yhold  Y tap (web strike) / held 0.6 s (yank), 8 m
  rb*N         N taps of RB 0.3 s apart (8 m)                   rbhold     RB held 0.9 s (the charged shot), 8 m
  finisher     Y+B (reach 3 m)                                   b          B tap           wait:S   S seconds, pad idle
The spec must hold the nav hooks of re/specs/enemyreact/fight.spec (nav_hero, nav_cam, wt_upd); they are added when
missing. Writes data/recordings/<session>/{rec.bin, union.spec, session.json, fight.log, shots/}.
"""
import argparse
import json
import math
import struct
import sys
import time
from pathlib import Path

import msm2
from ctl import Ctl, winpath

B = msm2.BUTTONS
NAV = msm2.REPO / "re/specs/enemyreact/fight.spec"
NAV_HOOKS = ("nav_hero", "nav_cam", "wt_upd")


class Tail:
    """The newest dumps of chosen hooks from a rec.bin that is still being written (harness/RECORDING_FORMAT.md)."""

    def __init__(self, path: Path):
        self.f = open(path, "rb")
        assert self.f.read(8) == b"TSREC001"
        self.f.seek(32)
        self.names, self.labels = {}, {}
        self.hero = self.cam = None
        self.targets = {}  # WAMTarget component address -> (frame, xyz)
        self.frame = 0

    def poll(self) -> None:
        while True:
            at = self.f.tell()
            head = self.f.read(8)
            if len(head) < 8:
                self.f.seek(at)
                return
            kind, size = struct.unpack("<II", head)
            body = self.f.read(size)
            if len(body) < size:
                self.f.seek(at)
                return
            if kind == 1:
                hid, = struct.unpack_from("<I", body, 0)
                n, = struct.unpack_from("<H", body, 13)
                name = body[15:15 + n].decode()
                self.names[hid] = name
                o = 15 + n
                nd, = struct.unpack_from("<H", body, o)
                o += 2
                for _ in range(nd):
                    did, = struct.unpack_from("<H", body, o)
                    o += 8
                    ln, = struct.unpack_from("<H", body, o)
                    label = body[o + 2:o + 2 + ln].decode()
                    o += 2 + ln
                    le, = struct.unpack_from("<H", body, o)
                    o += 2 + le
                    self.labels[did] = label
            elif kind == 3:
                hid, phase = struct.unpack_from("<IB", body, 0)
                name = self.names.get(hid)
                if name not in NAV_HOOKS or phase != 0:
                    continue
                self.frame, = struct.unpack_from("<Q", body, 20)
                nd, = struct.unpack_from("<H", body, 36)
                o, got = 38, {}
                for _ in range(nd):
                    did, ok, _k, ln, addr = struct.unpack_from("<HBBIQ", body, o)
                    o += 16
                    if ok:
                        got[self.labels[did]] = (addr, body[o:o + ln])
                    o += ln
                if name == "nav_hero" and "xf" in got:
                    self.hero = struct.unpack_from("<16f", got["xf"][1])
                elif name == "nav_cam" and "cam" in got:
                    self.cam = struct.unpack_from("<16f", got["cam"][1])
                elif name == "wt_upd" and "xf" in got and "c" in got:
                    m = struct.unpack_from("<16f", got["xf"][1])
                    self.targets[got["c"][0]] = (self.frame, m[12:15])


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--plan", required=True)
    ap.add_argument("--save", default="peter_motorpool")
    ap.add_argument("--spec", action="append", default=[])
    a = ap.parse_args()
    out = msm2.RECORDINGS / a.session
    assert not out.exists(), f"{out} exists"
    (out / "shots").mkdir(parents=True)
    specs = [Path(s).resolve() for s in a.spec]
    # The nav hooks alone from fight.spec (the caller's specs may hold them too: merge_specs joins equal hooks).
    keep, nav = False, []
    for line in NAV.read_text().splitlines():
        if line.startswith("hook "):
            keep = line.split()[1] in NAV_HOOKS
        if keep:
            nav.append(line)
    (out / "nav.spec").write_text("\n".join(nav) + "\n")
    union = msm2.merge_specs(specs + [out / "nav.spec"])
    (out / "union.spec").write_text(union)
    log = open(out / "fight.log", "w", buffering=1)

    def say(*w) -> None:
        print(*w, flush=True)
        print(*w, file=log)

    t0 = time.time()
    msm2.boot(a.save)
    boot_s = time.time() - t0
    c = Ctl(timeout=60)
    say("load", c.cmd(f"load {winpath(out / 'union.spec')}"))
    c.cmd("rec_start " + a.session.replace("/", "\\"))
    tail = Tail(out / "rec.bin")
    shots = 0

    def live(buttons=0, lt=0, rt=0, lx=0, ly=0) -> None:
        c.cmd(f"live {buttons:#x} {lt} {rt} {int(lx)} {int(ly)} 0 0")

    def shot(tag: str) -> None:
        nonlocal shots
        try:
            msm2.shot(out / "shots" / f"{shots:03d}_{tag}.png")
            shots += 1
        except Exception as e:  # a screenshot is not worth the take
            say("shot failed", e)

    def nearest():
        tail.poll()
        if not tail.hero:
            return None
        hx, hy, hz = tail.hero[12:15]
        best = None
        for frame, (x, y, z) in tail.targets.values():
            if tail.frame - frame > 30:
                continue  # not updated lately: gone
            d = math.hypot(x - hx, z - hz)
            if d < 0.3 or abs(y - hy) > 4 or d > 60:
                continue  # the hero's own target component, another floor, too far
            if best is None or d < best[0]:
                best = (d, x - hx, z - hz)
        return best

    def approach(reach: float, timeout: float = 12.0) -> bool:
        end = time.time() + timeout
        while time.time() < end:
            n = nearest()
            if not n or not tail.cam:
                time.sleep(0.05)
                continue
            d, dx, dz = n
            rx_, rz_ = tail.cam[0], tail.cam[2]     # camera right (row 0), xz
            fx_, fz_ = tail.cam[8], tail.cam[10]    # camera forward (row 2), xz
            lx, ly = dx * rx_ + dz * rz_, dx * fx_ + dz * fz_
            k = 32000 / max(math.hypot(lx, ly), 1e-6) * (1.0 if d > reach + 1 else 0.45)
            if d <= reach:
                live(lx=lx * k * 0.3, ly=ly * k * 0.3)  # a touch of stick: face it
                time.sleep(0.12)
                live()
                return True
            live(lx=lx * k, ly=ly * k)
            time.sleep(0.03)
        live()
        return False

    def tap(buttons: int, hold: float = 0.06, rt: int = 0) -> None:
        live(buttons=buttons, rt=rt)
        time.sleep(hold)
        live()

    try:
        time.sleep(2.0)
        for step in a.plan.split(","):
            name, _, count = step.partition("*")
            name, _, arg = name.partition("@")
            n = int(count or 1)
            if name.startswith("wait:"):
                time.sleep(float(name[5:]))
                continue
            reach = {"x": 1.6, "mash": 1.6, "xhold": 1.6, "finisher": 3.0, "b": 3.0}.get(name, 8.0)
            ok = approach(reach)
            tail.poll()
            say(f"step {step} frame {tail.frame} reached={ok} nearest={nearest()}")
            shot(step.replace("@", "_").replace("*", "x") + "_a")
            for _ in range(n):
                if name == "x":
                    tap(B["X"]); time.sleep(max(float(arg) - 0.06, 0.0))
                elif name == "mash":
                    tap(B["X"]); time.sleep(0.04)
                elif name == "xhold":
                    tap(B["X"], 0.5)
                elif name == "y":
                    tap(B["Y"])
                elif name == "yhold":
                    tap(B["Y"], 0.6)
                elif name == "rb":
                    tap(B["RB"]); time.sleep(0.24)
                elif name == "rbhold":
                    tap(B["RB"], 0.9)
                elif name == "finisher":
                    tap(B["Y"] | B["B"], 0.15)
                elif name == "b":
                    tap(B["B"])
                else:
                    raise SystemExit(f"unknown step {step}")
            time.sleep(1.2)
            shot(step.replace("@", "_").replace("*", "x") + "_b")
        time.sleep(2.0)
    finally:
        live()
        frames = int(c.cmd("rec_stop").split()[1])
        msm2.stop()
        head = open(out / "rec.bin", "rb").read(32)
        meta = {"session": a.session, "save": a.save, "hero": "peter", "pad": f"live (harness/fight.py --plan {a.plan})",
                "specs": [str(s.relative_to(msm2.REPO)) if s.is_relative_to(msm2.REPO) else str(s) for s in specs],
                "image_base": f"{int.from_bytes(head[8:16], 'little'):#x}", "frames": frames,
                "boot_s": round(boot_s, 1), "recorded_at": time.strftime("%Y-%m-%d %H:%M:%S")}
        (out / "session.json").write_text(json.dumps(meta, indent=1) + "\n")
        say("frames", frames)


if __name__ == "__main__":
    main()
