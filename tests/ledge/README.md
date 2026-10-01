# LedgePath runtime tests

The difftests read the hooks of `harness/hook/specs/testset/ledge.spec` (sampled with
`max_calls_per_frame`; every record carries its own inputs) on every session of the test set file given
as the second argument (`tests/testset.txt` under ctest). `dev.txt` lists the dev session the spec was
validated on:

    MSM2_OWNER=<name> harness/msm2.py record dev/ledge-5 --save midtown --hero miles \
        --pad harness/pads/testset/point_launch.pad \
        --spec harness/hook/specs/testset/frame.spec --spec harness/hook/specs/testset/ledge.spec
    .agent/build/tests/ledge/ledge_fill data/recordings tests/ledge/dev.txt

| Test | Covers |
|---|---|
| `ledge_build` | loader curve init 0x29e7c90 (0x3110b20 runtime curve, 0x2cf5bd0 header, 0x3116f10 matrix class) from the baked record |
| `ledge_curve` | closest point 0x29e7400 / 0x29e7250 / 0x29e75a0 (and the curve functions below them), tangent 0x310f410 |
| `ledge_fill` | LedgePathHunter filler 0xfa1bb0: bounds precheck against the game's branch; accept decision, entry bytes (side 0xfa5e20 included) and list slot against the entry write 0xfaa110 |
| `ledge_update` | LedgePathHunter::Update 0xfa24f0: list 3 range in the list config, the nine query spheres 0x30f01e0 (list 3 along the camera's forward row) |
| `ledge_ref` | LedgeRef refresh 0xfa9d80: whole entry after the call (point at t through the transform 0x394bc0, extra, joint offset read inside the call, tangent with flip, side) |
| `ledge_points_oracle` | exe oracle (not recorded): Curve::SetFromPoints 0x29e86d0 on 3 and 4 points in the shapes of ScaledAnimToLedge's camera curve and random ones; transform header, curve, coefficients, segment lengths and samples byte for byte |
| `ledge_world` | not a difftest: `volumes/runtime/ledgeworld.h` on the LS `.tslp` (curve objects vs the file's points, `HunterFrame` entries on their paths and inside their list's height band) |

`slice_rec.py` copies a subset of frames of a recording too large to load.
