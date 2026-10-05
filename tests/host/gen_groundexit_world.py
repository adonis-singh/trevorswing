"""groundexit_host's data directory: tuning/ links every file of data/gta/tuning (makePorted reads its files next to the
.tst) and ledgepaths/gta_ledgepaths.tslp holds the box world's ledges instead of LS's, as volumes/gen_ledgepaths.py
writes them (roof_edge 0.1 m inside the edge, on the top). MSM2 space, offset by groundexit_host's kOrigin.
  region x 0: the 7 m block, roof edge of the face z = 0, x -10..10, top y = 7
  region x 400: the 1.5 m block, roof edge of the face z = 0, x 390..410, top y = 1.5
  region x 800: a roof_perch along the top of a 0.6 m beam, x 795..805, z 0
Usage: python tests/host/gen_groundexit_world.py <out dir> <data/gta/tuning> (installed volumes dependencies required)"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "volumes"))
import numpy as np  # noqa: E402

import gen_ledgepaths as gl  # noqa: E402
import lpformat as lf  # noqa: E402

ORIGIN = np.array([8000.0, 0.0, 8000.0])  # groundexit_host.cpp kOrigin
out, tuning = Path(sys.argv[1]), Path(sys.argv[2]).resolve()
(out / "tuning").mkdir(parents=True, exist_ok=True)
(out / "ledgepaths").mkdir(exist_ok=True)
for f in tuning.iterdir():
    link = out / "tuning" / f.name
    if link.is_symlink() or link.exists():
        link.unlink()
    os.symlink(f, link)
paths = []
for i, (label, a, b) in enumerate((("roof_edge", (-10.0, 7.0, 0.1), (10.0, 7.0, 0.1)),
                                   ("roof_edge", (390.0, 1.5, 0.1), (410.0, 1.5, 0.1)),
                                   ("roof_perch", (795.0, 0.6, 0.0), (805.0, 0.6, 0.0)))):
    P = np.array([a, b]) + ORIGIN
    paths.append({"label": label, "msm2": P, "looping": False, "actor_id": i + 1,
                  "length": float(np.linalg.norm(P[1] - P[0]))})
print(gl.write_tslp(out / "ledgepaths" / "gta_ledgepaths.tslp", paths, lf.dat1(gl.records(paths))))
