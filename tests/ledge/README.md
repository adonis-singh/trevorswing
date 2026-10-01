# LedgePath runtime tests

The tests replay `data/recordings/dev/ledge-1s`, a slice of the dev session `dev/ledge-1`
(midtown save, Miles, `harness/pads/testset/point_launch.pad`, specs `frame.spec` + `ledge_dev.spec`).
The full session is 14 GB; the slice keeps all `lp_curve` calls and 20-frame windows every 300 frames:

    MSM2_OWNER=<name> harness/msm2.py record dev/ledge-1 --save midtown --hero miles \
        --pad harness/pads/testset/point_launch.pad \
        --spec harness/hook/specs/testset/frame.spec --spec tests/ledge/ledge_dev.spec
    python3 tests/ledge/slice_rec.py data/recordings/dev/ledge-1 data/recordings/dev/ledge-1s \
        --every 300 --window 20 --all-frames-hook lp_curve

| Test | Covers |
|---|---|
| `ledge_build` | loader curve init 0x29e7c90 (0x3110b20 runtime curve, 0x2cf5bd0 header, 0x3116f10 matrix class) from the baked record |
| `ledge_curve` | closest point 0x29e7400 / 0x29e7250 / 0x29e75a0 (and the curve functions below them), tangent 0x310f410 |
| `ledge_fill` | LedgePathHunter list filler 0xfa1bb0 per thread and job: bounds precheck, closest point + tangent + along/perpendicular/vertical tests, side 0xfa5e20, entry 0xfaa110 and its list slot |
| `ledge_update` | LedgePathHunter::Update 0xfa24f0: list 3 range in the list config, the nine query spheres 0x30f01e0 (list 3: radius only, its centre needs the camera matrix) |
