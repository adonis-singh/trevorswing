"""The roof edge of wallrun_host's box (face z = 0, top y = 30, x -20..20) as a one-path .tslp, a roof_edge record
as volumes/gen_ledgepaths.py writes them (0.1 m inside the edge, on the roof). MSM2 space.
Usage: volumes/.venv/bin/python tests/wallrun/gen_box_ledge.py data/test/wallrun_box.tslp"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "volumes"))
import numpy as np  # noqa: E402

import gen_ledgepaths as gl  # noqa: E402
import lpformat as lf  # noqa: E402

P = np.array([[-20.0, 30.0, 0.1], [20.0, 30.0, 0.1]])
path = {"label": "roof_edge", "msm2": P, "looping": False, "actor_id": 1, "length": 40.0}
out = Path(sys.argv[1])
out.parent.mkdir(parents=True, exist_ok=True)
print(gl.write_tslp(out, [path], lf.dat1(gl.records([path]))))
