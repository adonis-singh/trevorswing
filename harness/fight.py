#!/usr/bin/env python3
"""A live-driven MSM2 take against enemies: walks Peter to the nearest WAM target and plays a plan of presses, with
the pad set from the recording as it is written (closed loop, so the take does not depend on where the enemies stand).

  MSM2_OWNER=<you> fight.py dev/<name> --plan STEP,STEP,... [--save peter_motorpool] --spec F [--spec F ...]

Steps (each first walks to within its reach of the nearest target, facing it):
  x@G*N        N taps of X, G seconds apart (reach 1.6 m)       mash*N     N taps of X 0.1 s apart
  xalt@G*N     as x@G, the stick held toward the nearest and the second nearest target in turn (a new target per hit)
  sneak@S      walk round behind the nearest target that has not noticed the hero, tap X (the stealth takedown), wait S seconds (6)
  launch@S*N   X held S (1.2) s (the launcher, held to follow the enemy up), then at once N-1 taps of X 0.3 s apart (the air combo)
  airlaunch@S/D*N  X held S (1.2) s (the launcher); A tapped D (0.5) s into the hold and every 0.2 s after it (X still held to S)
               until the hero is 0.6 m up or 1.6 s have passed (HeroStateJumpToAirTarget: jump during the launcher); then,
               0.3 s later, N-1 taps of X 0.3 s apart (the air combo)
  xhold@S      X held S (0.5) s (the launcher)                  y / yhold  Y tap (web strike) / held 1.5 s (yank), 8 m
  rb*N         N taps of RB 0.3 s apart (8 m)                   rbhold@S   RB held S (0.9) s (the charged shot), 8 m
  jumprb@K*N   N times: a jump (A), then K (2) taps of RB 0.3 s apart in the air (the air shot), 8 m
  fight:S      S seconds of combos: walk to the nearest target (4 s at most), four X 0.4 s apart, again (fills the
               focus bar for a finisher)
  whip         Y held 1.6 s with RB pressed 0.9 s in (the Web Whip's weapon yank, on an armed enemy), 8 m
  finisher     Y+B (reach 3 m)                                   b          B tap           wait:S   S seconds, pad idle
  leave:S      S seconds away from the nearest target with RT held and a jump every 1.2 s (so that a fight ends)
  walk:S       S seconds away from the nearest target on foot (no RT, no jump)
  goto:X/Y/Z   to the world point with RT held and jumps (40 s at most; slashes, since commas separate steps)
The spec must hold the nav hooks of re/specs/enemyreact/fight.spec (nav_hero, nav_cam2, wt_upd); they are added when
missing. Writes data/recordings/<session>/{rec.bin, union.spec, session.json, fight.log, shots/}; --video adds video.mkv
(harness/capture.py) and the seconds into it of each step in fight.log.
"""
import argparse
import json
import math
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path

import msm2
from ctl import Ctl, winpath

B = msm2.BUTTONS
NAV = msm2.REPO / "re/specs/enemyreact/fight.spec"
NAV_HOOKS = ("nav_hero", "nav_cam2", "wt_upd")


class Tail:
    """The newest dumps of chosen hooks from a rec.bin that is still being written (harness/RECORDING_FORMAT.md)."""

    def __init__(self, path: Path):
        for _ in range(200):  # the hook writes the header with the first flush
            if path.exists() and path.stat().st_size >= 32:
                break
            time.sleep(0.05)
        self.f = open(path, "rb")
        assert self.f.read(8) == b"TSREC001", f"{path}: no recording header"
        self.f.seek(32)
        self.names, self.labels = {}, {}
        self.hero = self.cam = None
        # WAMTarget component address -> (frame, xyz, the actor's up y; 0 for a target that is neither kOnGround nor
        # kNearGround (+0x108 | +0x10c & 0x3000): the yard's mounted guns, which no attack takes)
        self.targets = {}
        # the same key -> (the actor's forward x, z; whether the target is aware of the hero: kAwareOfHero, bit 21 of the same flag words)
        self.facing = {}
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
                if name not in NAV_HOOKS or phase != (1 if name == "nav_cam2" else 0):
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
                elif name == "nav_cam2" and "cam" in got:
                    # The follow camera after its update 0x999a50: rows X, Y, Z (forward), position.
                    self.cam = struct.unpack_from("<16f", got["cam"][1])
                elif name == "wt_upd" and "xf" in got and "c" in got:
                    m = struct.unpack_from("<16f", got["xf"][1])
                    c = got["c"][1]
                    ground = (struct.unpack_from("<I", c, 0x108)[0] | struct.unpack_from("<I", c, 0x10c)[0]) & 0x3000
                    self.targets[got["c"][0]] = (self.frame, m[12:15], m[5] if ground else 0.0)
                    flags = struct.unpack_from("<I", c, 0x108)[0] | struct.unpack_from("<I", c, 0x10c)[0]
                    self.facing[got["c"][0]] = (m[8], m[10], bool(flags & 0x200000))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--plan", required=True)
    ap.add_argument("--save", default="peter_motorpool")
    ap.add_argument("--spec", action="append", default=[])
    ap.add_argument("--video", action="store_true", help="capture the game's video to video.mkv; each step line gets its video time")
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
    cap, cap_t0, aud = None, 0.0, None
    if a.video:
        cap = subprocess.Popen([sys.executable, str(msm2.REPO / "harness/capture.py"), str(msm2.gamescope_pid()),
                                str(out / "video.mkv"), str(out / "video_frames.csv")], stdout=subprocess.PIPE, text=True)
        assert cap.stdout.readline().strip() == "capturing", "video capture did not start"
        cap_t0 = time.time()
        # the game's sound beside the video, as msm2.record takes it (audio.wav with its clock sidecar): what MSM2 itself plays
        import game_audio
        aud = game_audio.Recorder(out / "audio.wav", msm2.PREFIX).start()
    c.cmd("rec_start " + a.session.replace("/", "\\"))
    shots = 0
    tail = None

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
        """(distance, dx, dz) of the nearest standing target: the horizontal distance, plus 1000 m when it is not on
        the hero's level (2.5 m), so no reach is met from a roof above it or through the floor. A target whose actor is not upright is down
        (defeated enemies keep their WAMTarget and its flags) and is skipped, as are the mounted guns (Tail)."""
        tail.poll()
        if not tail.hero:
            return None
        hx, hy, hz = tail.hero[12:15]
        best = None
        for frame, (x, y, z), up in tail.targets.values():
            if tail.frame - frame > 30 or up < 0.8:
                continue  # not updated lately: gone; lying down
            d = math.hypot(x - hx, z - hz)
            if d < 0.3 and abs(y - hy) < 1 or d > 150:
                continue  # the hero's own target component, too far
            score = d + 2 * abs(y - hy)
            if best is None or score < best[0]:
                best = (score, d if abs(y - hy) <= 2.5 else d + 1000, x - hx, z - hz)
        return best and best[1:]

    def toward(rank: int):
        """The stick (lx, ly) that points at the rank-th nearest target on the hero's level, or None."""
        tail.poll()
        if not tail.hero or not tail.cam:
            return None
        hx, hy, hz = tail.hero[12:15]
        near = sorted((math.hypot(x - hx, z - hz), x - hx, z - hz) for frame, (x, y, z), up in tail.targets.values()
                      if tail.frame - frame <= 30 and up >= 0.8 and abs(y - hy) <= 4 and math.hypot(x - hx, z - hz) >= 0.3)
        if len(near) <= rank:
            return None
        _, dx, dz = near[rank]
        lx = -(dx * tail.cam[0] + dz * tail.cam[2])
        ly = dx * tail.cam[8] + dz * tail.cam[10]
        k = 32000 / max(math.hypot(lx, ly), 1e-6)
        return lx * k, ly * k

    def approach(reach: float, timeout: float = 60.0) -> bool:
        end = time.time() + timeout
        best, since = 1e9, time.time()
        while time.time() < end:
            n = nearest()
            if not n or not tail.cam:
                time.sleep(0.05)
                continue
            d, dx, dz = n
            # Stick to world, measured on dev/combo-cadence-1 (mean cosine 0.85 between the hero's motion and
            # -lx * row 0 + ly * row 2 of the follow camera).
            lx = -(dx * tail.cam[0] + dz * tail.cam[2])
            ly = dx * tail.cam[8] + dz * tail.cam[10]
            k = 32000 / max(math.hypot(lx, ly), 1e-6) * (1.0 if d > reach + 1 else 0.45)
            if d <= reach:
                live(lx=lx * k * 0.3, ly=ly * k * 0.3)  # a touch of stick: face it
                time.sleep(0.12)
                live()
                return True
            if tail.hero[5] < 0.5:
                # on a wall (the actor's up is not the world's): run up it, the yard is behind it
                live(ly=32000, rt=255)
                time.sleep(0.03)
                best, since = d, time.time()
                continue
            if d < best - 0.3:
                best, since = d, time.time()
            elif time.time() - since > 1.5:
                # not getting closer (a fence, a wall, a perch, a kerb): a second of parkour at it (RT vaults and runs
                # up walls), then a jump toward it
                live(rt=255, lx=lx * k, ly=ly * k)
                time.sleep(1.0)
                live(buttons=B["A"], lx=lx * k, ly=ly * k)
                time.sleep(0.1)
                best, since = d, time.time()
            live(lx=lx * k, ly=ly * k)
            time.sleep(0.03)
        live()
        return False

    def sneak(timeout: float = 70.0):
        """Walk to 1.8 m behind the nearest standing target that is not aware of the hero and face it (the ground stealth takedown's place:
        within 3.1 m, behind, docs/re/takedown.md). From the target's front the way goes round its side first. Returns the distance, or None."""
        end, pick = time.time() + timeout, None
        best, since = 1e9, time.time()
        while time.time() < end:
            tail.poll()
            if not tail.hero or not tail.cam:
                time.sleep(0.05)
                continue
            hx, hy, hz = tail.hero[12:15]
            calm = {k: (x, z, tail.facing[k][0], tail.facing[k][1], y) for k, (frame, (x, y, z), up) in tail.targets.items()
                    if k in tail.facing and not tail.facing[k][2] and tail.frame - frame <= 30 and up >= 0.8
                    and 0.3 <= math.hypot(x - hx, z - hz) <= 150}
            if not calm:
                live()
                time.sleep(0.1)
                continue
            level = {k: v for k, v in calm.items() if abs(v[4] - hy) <= 2.0}  # on the hero's level: no ledge between them
            if level and pick not in level:
                pick = min(level, key=lambda k: math.hypot(level[k][0] - hx, level[k][1] - hz))
            elif pick not in calm:
                pick = min(calm, key=lambda k: math.hypot(calm[k][0] - hx, calm[k][1] - hz) + 4 * abs(calm[k][4] - hy))
            x, z, fx, fz, y = calm[pick]
            n = math.hypot(fx, fz) or 1.0
            fx, fz = fx / n, fz / n
            rx, rz = hx - x, hz - z  # the hero from the target
            ahead, side = rx * fx + rz * fz, rx * -fz + rz * fx
            if ahead > 0.0:  # in front of it: to a point 4 m off its side, the hero's side
                k = 4.0 if side >= 0 else -4.0
                gx, gz = x - fz * k - fx * 1.0, z + fx * k - fz * 1.0
            elif abs(side) > 1.0 or -ahead > 3.5:  # behind, not lined up
                gx, gz = x - fx * 2.8, z - fz * 2.8
            else:
                gx, gz = x - fx * 1.8, z - fz * 1.8
            dx, dz = gx - hx, gz - hz
            if ahead <= 0.0 and abs(side) <= 1.0 and math.hypot(dx, dz) < 0.45 and abs(y - hy) <= 1.5:
                tx, tz = x - hx, z - hz
                lx, ly = -(tx * tail.cam[0] + tz * tail.cam[2]), tx * tail.cam[8] + tz * tail.cam[10]
                k = 32000 / max(math.hypot(lx, ly), 1e-6) * 0.3
                live(lx=lx * k, ly=ly * k)  # a touch of stick: face it
                time.sleep(0.12)
                live()
                return math.hypot(tx, tz)
            lx, ly = -(dx * tail.cam[0] + dz * tail.cam[2]), dx * tail.cam[8] + dz * tail.cam[10]
            d = math.hypot(dx, dz)
            k = 32000 / max(math.hypot(lx, ly), 1e-6) * (1.0 if d > 10.0 else 0.9 if d > 3.0 else 0.5)
            if tail.hero[5] < 0.5:  # on a wall: run up it, as approach() does
                live(ly=32000, rt=255)
                time.sleep(0.03)
                best, since = d, time.time()
                continue
            if d < best - 0.3:
                best, since = d, time.time()
            elif time.time() - since > 1.5 and d > 3.0:
                # not getting closer (the start perch, a fence, a kerb): a second of parkour at it, then a jump, as approach() does
                live(rt=255, lx=lx * k, ly=ly * k)
                time.sleep(1.0)
                live(buttons=B["A"], lx=lx * k, ly=ly * k)
                time.sleep(0.1)
                best, since = d, time.time()
            live(lx=lx * k, ly=ly * k)
            time.sleep(0.03)
        live()
        return None

    def tap(buttons: int, hold: float = 0.06, rt: int = 0) -> None:
        live(buttons=buttons, rt=rt)
        time.sleep(hold)
        live()

    try:
        tail = Tail(out / "rec.bin")
        f0 = int(c.cmd("frame"))
        time.sleep(2.0)
        fps = (int(c.cmd("frame")) - f0) / 2.0
        say(f"game at {fps:.0f} fps with the hooks")
        if fps < 30:
            raise SystemExit("the hooks stall the game: a hook on a hot function without its `callers` filter")
        for step in a.plan.split(","):
            name, _, count = step.partition("*")
            name, _, arg = name.partition("@")
            n = int(count or 1)
            if name.startswith("wait:"):
                time.sleep(float(name[5:]))
                continue
            if name.startswith("fight:"):
                end, rounds = time.time() + float(name[6:]), 0
                while time.time() < end:
                    approach(1.6, 4.0)
                    for _ in range(4):
                        tap(B["X"])
                        time.sleep(0.34)
                    rounds += 1
                tail.poll()
                say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} rounds={rounds}")
                shot(f"fight{rounds}")
                continue
            if name.startswith("goto:"):
                # to a world point x/y/z (MSM2 space) with RT held and a jump every 1.2 s, 40 s at most: out of a fight to a known spot
                gx, gy, gz = (float(v) for v in name[5:].split("/"))
                end, hop = time.time() + 40.0, 0.0
                while time.time() < end:
                    tail.poll()
                    if not tail.hero or not tail.cam:
                        time.sleep(0.05)
                        continue
                    dx, dz = gx - tail.hero[12], gz - tail.hero[14]
                    if math.hypot(dx, dz) < 4.0 and abs(gy - tail.hero[13]) < 6.0:
                        break
                    lx, ly = -(dx * tail.cam[0] + dz * tail.cam[2]), dx * tail.cam[8] + dz * tail.cam[10]
                    k = 32000 / max(math.hypot(lx, ly), 1e-6)
                    press = B["A"] if time.time() - hop > 1.2 else 0
                    if press:
                        hop = time.time()
                    live(buttons=press, rt=255, lx=lx * k, ly=ly * k)
                    time.sleep(0.08 if press else 0.03)
                live()
                tail.poll()
                at = tail.hero[12:15] if tail.hero else None
                say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} hero={at}")
                shot("goto")
                continue
            if name.startswith("walk:"):
                # away from the nearest target on foot (no RT, no jump), so that a fight ends with the hero on the ground
                end = time.time() + float(name[5:])
                while time.time() < end:
                    n_ = nearest()
                    lx, ly = 0.0, 32000.0
                    if n_ and tail.cam:
                        _, dx, dz = n_
                        lx, ly = dx * tail.cam[0] + dz * tail.cam[2], -(dx * tail.cam[8] + dz * tail.cam[10])
                        k = 32000 / max(math.hypot(lx, ly), 1e-6)
                        lx, ly = lx * k, ly * k
                    live(lx=lx, ly=ly)
                    time.sleep(0.03)
                live()
                tail.poll()
                say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} nearest={nearest()}")
                shot("walk")
                continue
            if name.startswith("leave:"):
                # out of the fight: the stick away from the nearest target with RT held (run, vault, swing) and a jump every 1.2 s, so that combat can end
                end, hop = time.time() + float(name[6:]), 0.0
                while time.time() < end:
                    n_ = nearest()
                    lx = ly = 0.0
                    if n_ and tail.cam:
                        _, dx, dz = n_
                        lx, ly = dx * tail.cam[0] + dz * tail.cam[2], -(dx * tail.cam[8] + dz * tail.cam[10])
                        k = 32000 / max(math.hypot(lx, ly), 1e-6)
                        lx, ly = lx * k, ly * k
                    else:
                        ly = 32000.0
                    press = B["A"] if time.time() - hop > 1.2 else 0
                    if press:
                        hop = time.time()
                    live(buttons=press, rt=255, lx=lx, ly=ly)
                    time.sleep(0.08 if press else 0.03)
                live()
                tail.poll()
                say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} nearest={nearest()}")
                shot("leave")
                continue
            if name == "sneak":
                # the ground stealth takedown: X from behind a target that has not noticed the hero; arg: seconds to let the move play
                d = sneak()
                tail.poll()
                say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} behind={d}")
                shot("sneak_a")
                if d is not None:
                    tap(B["X"])
                time.sleep(float(arg or 6.0))
                shot("sneak_b")
                continue
            reach = {"x": 1.6, "xalt": 1.6, "mash": 1.6, "xhold": 1.6, "launch": 1.6, "airlaunch": 1.6, "finisher": 3.0, "b": 3.0}.get(name, 8.0)
            ok = approach(reach)
            tail.poll()
            say(f"step {step} frame {tail.frame} video={time.time() - cap_t0:.2f} reached={ok} nearest={nearest()}")
            shot(step.replace("@", "_").replace("*", "x") + "_a")
            for i in range(n):
                if name == "xalt":
                    st = toward(i % 2) or (0, 0)
                    live(buttons=B["X"], lx=st[0], ly=st[1])
                    time.sleep(0.06)
                    live(lx=st[0], ly=st[1])
                    time.sleep(max(float(arg) - 0.06, 0.0))
                elif name == "x":
                    tap(B["X"]); time.sleep(max(float(arg) - 0.06, 0.0))
                elif name == "launch":
                    if i == 0:
                        tap(B["X"], float(arg or 1.2))
                    else:
                        time.sleep(0.24); tap(B["X"])
                elif name == "airlaunch":
                    if i == 0:
                        hold, _, first = (arg or "").partition("/")
                        hold, first = float(hold or 1.2), float(first or 0.5)
                        tail.poll()
                        y0, t0 = tail.hero[13], time.time()
                        live(buttons=B["X"]); time.sleep(first)
                        taps = 0
                        while time.time() - t0 < first + 1.6:
                            x = B["X"] if time.time() - t0 < hold else 0
                            live(buttons=x | B["A"]); time.sleep(0.08)
                            live(buttons=x); time.sleep(0.12)
                            taps += 1
                            tail.poll()
                            if tail.hero[13] - y0 > 0.6:
                                break
                        if time.time() - t0 < hold:
                            time.sleep(hold - (time.time() - t0))
                        live()
                        tail.poll()
                        say(f"airlaunch: {taps} taps of A, hero {tail.hero[13] - y0:+.2f} m, frame {tail.frame}")
                        time.sleep(0.3)
                    else:
                        tap(B["X"]); time.sleep(0.24)
                elif name == "mash":
                    tap(B["X"]); time.sleep(0.04)
                elif name == "xhold":
                    tap(B["X"], float(arg or 0.5))
                elif name == "y":
                    tap(B["Y"])
                elif name == "yhold":
                    tap(B["Y"], 1.5)
                elif name == "rb":
                    tap(B["RB"]); time.sleep(0.24)
                elif name == "jumprb":
                    # the air shot: a jump, then RB taps while Peter is off the ground (HeroStateAirFire)
                    tap(B["A"], 0.12); time.sleep(0.3)
                    for _ in range(int(arg or 2)):
                        tap(B["RB"]); time.sleep(0.24)
                    time.sleep(1.2)
                elif name == "whip":
                    # the Web Whip: Y held through the line fire, RB pressed while the line is out (the yank's
                    # directional pick 0x1460790 reads RB since the line fire began)
                    live(buttons=B["Y"]); time.sleep(0.9)
                    live(buttons=B["Y"] | B["RB"]); time.sleep(0.4)
                    live(buttons=B["Y"]); time.sleep(0.3)
                    live()
                elif name == "rbhold":
                    tap(B["RB"], float(arg or 0.9))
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
        if aud:
            aud.stop()
        if cap and cap.poll() is None:
            cap.send_signal(signal.SIGINT)
            cap.wait(60)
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
