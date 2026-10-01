"""Sources of two SwingPointHunter inputs the GTA host supplies (docs/re/attach-points.md section 2.1).

  host_inputs_check.py <session dir> [...]

Camera turn: UpdateInputState 0xf41830 writes ring entry `stick_x > 0.01 ? |turn_vx * dt| : 0` from
HeroCameraManager vf20 0x10595b0 (FollowCameraMover +0x284) and vf18 0x1059250 (+0x2d4). Checked against the
follow mover recorded in the same frame (camera.spec): stick_x after mover_input, turn_vx after
mover_integrate (which can change it), else after mover_turn, else after mover_input.
Dive: fbc8 = HeroStateFallLocal +0x3a8; counts the hero states (state.spec) in which it is set.
Floor: fb74 starts at MoverStandard +0x1b8 when +0x24c (ground found) and only rises after that. The hunter
reads the mover after its update, which the next frame's Jump/Swing CheckTransitions mover dump shows; counts
frames with fb74 below / equal to / above that ground.
"""
import bisect
import collections
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "harness"))
import recording  # noqa: E402
import states  # noqa: E402

B = 0xf960
FOLLOW_VT = 0x537ff18
MOVER_HOOKS = ("mover_input", "mover_turn", "mover_integrate")
STATE_HOOKS = ("HeroStateJumpLocal_CheckTransitions", "HeroStateSwingLocal_CheckTransitions")


def f32(d, o):
    return np.frombuffer(d[o:o + 4], np.float32)[0]


for s in sys.argv[1:]:
    rec = recording.load(s, {"sph_input", *MOVER_HOOKS, *STATE_HOOKS, "hero_update", "state_enter"})
    name = {h.id: h.name for h in rec.hooks.values()}
    label = {d.id: d.label for h in rec.hooks.values() for d in h.dumps}
    seq = [(f, c) for f, c in states.hero_states(rec) if "Local" not in c and "Remote" not in c]
    seq_frames = [f for f, _ in seq]
    mover = collections.defaultdict(dict)
    standard = {}
    rows = []
    pre = None
    for c in rec.calls:
        hn = name[c.hook]
        if hn in STATE_HOOKS:
            d = next((x for x in c.dumps if label[x.id] == "mover"), None)
            if c.phase == 0 and d is not None and d.ok and len(d.data) >= 0x6e0 and c.frame not in standard:
                standard[c.frame] = d.data
        elif hn in MOVER_HOOKS:
            d = c.dumps[0].data
            if c.phase == 1 and struct.unpack_from("<Q", d, 0)[0] - rec.image_base == FOLLOW_VT:
                mover[c.frame][hn] = d
        elif hn == "sph_input":
            if c.phase == 0:
                pre = c
                continue
            regs = recording.regs(next(x for x in pre.dumps if x.kind == 1).data)
            st_pre = next(x for x in pre.dumps if x.kind == 0).data
            st = c.dumps[0].data
            idx = struct.unpack_from("<I", st_pre, 0xfa74 - B)[0]
            got = struct.unpack_from("<I", st, 0xf984 - B + 4 * idx)[0]
            rows.append((c.frame, got, np.frombuffer(regs["xmm"][1][:4], np.float32)[0], st[0xfbc8 - B],
                         f32(st, 0xfb74 - B)))
    ok = nonzero = active = 0
    bad = []
    dive = collections.Counter()
    floor = collections.Counter()
    for frame, got, dt, fbc8, fb74 in rows:
        m = standard.get(frame + 1)
        if m is not None and m[0x24c]:
            g = f32(m, 0x1b8)
            floor["below" if fb74 < g else "equal" if fb74 == g else "above"] += 1
        m = mover[frame]
        a = m.get("mover_input")
        b = m.get("mover_integrate", m.get("mover_turn", a))
        exp = 0
        if a is not None and f32(a, 0x284) > np.float32(0.01):
            active += 1
            exp = int(np.abs(np.float32(f32(b, 0x2d4) * dt)).view(np.uint32))
        nonzero += got != 0
        if got == exp:
            ok += 1
        else:
            bad.append(frame)
        if fbc8:
            i = bisect.bisect_right(seq_frames, frame) - 1
            dive[seq[i][1].removeprefix("Hero::") if i >= 0 else "?"] += 1
    print(f"{Path(s).name}: camera turn {ok}/{len(rows)} frames exact ({active} active, {nonzero} nonzero entries)"
          f"{' mismatch frames ' + str(bad[:8]) if bad else ''}; fbc8 set {sum(dive.values())} frames {dict(dive)}; "
          f"floor vs mover ground {dict(floor)}", flush=True)
