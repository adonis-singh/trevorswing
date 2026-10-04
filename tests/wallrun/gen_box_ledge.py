"""The ledges of wallrun_host's three box worlds as one-path .tslp files, roof_edge records as volumes/gen_ledgepaths.py
writes them (0.1 m inside the edge, on the top). MSM2 space, x -20..20.
  wallrun_box.tslp       the roof edge of the face z = 0, top y = 30
  wallrun_overhang.tslp  the front edge of a slab y 30..31 standing 1.5 m out over that face (z = -1.5)
  wallrun_low.tslp       the roof edge of a low face z = 0, top y = 7
Usage: python tests/wallrun/gen_box_ledge.py <out dir> (installed volumes dependencies required)"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "volumes"))
import numpy as np  # noqa: E402

import gen_ledgepaths as gl  # noqa: E402
import lpformat as lf  # noqa: E402

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
for name, y, z in (("wallrun_box.tslp", 30.0, 0.1), ("wallrun_overhang.tslp", 31.0, -1.4), ("wallrun_low.tslp", 7.0, 0.1)):
    P = np.array([[-20.0, y, z], [20.0, y, z]])
    path = {"label": "roof_edge", "msm2": P, "looping": False, "actor_id": 1, "length": 40.0}
    print(gl.write_tslp(out / name, [path], lf.dat1(gl.records([path]))))
