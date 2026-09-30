# Side-by-side videos: recorded MSM2 vs the port

    python3 harness/sidebyside.py <session> <port.csv> [--out FILE] [--from F] [--to F]
    python3 harness/sidebyside.py --export <session> <game.csv>    the recording's own track in this format

`<session>` is a recording directory made with video (`msm2.py record --video`; every test set session
has one), e.g. `data/recordings/testset/high_swings` or just `testset/high_swings`. Output (default
`data/sidebyside/<session>-<csv stem>.mp4`, 1920x540, one output frame per captured video frame):

- left: the game as captured, with the recording frame index it shows burned in;
- right: a 3D view (chase camera behind the recorded hero, ground grid at the lowest recorded height) with
  the recorded game track in white and the port track in orange (last 4 s as a line, the current position
  as a dot with a drop line to the grid), attach points and web lines (game cyan, port orange), the port
  camera as a short arrow, the hero states of both, the position error, and a top-down inset of the whole
  session.

Frame sync: `video_map.csv` in the session maps every video frame to the recording frame it shows
(`harness/video.py`, measured display latency). The right panel draws the recording frame of the left one.

## Port output CSV

One header line, then one row per recording frame the port simulated (any order; frames without a row
are drawn as "port inactive"). Empty fields mean "not produced by this port" and are not drawn.

    frame,px,py,pz,vx,vy,vz,state,ax,ay,az,cx,cy,cz,fx,fy,fz

| Column | Meaning |
|---|---|
| `frame` | recording frame index: the FRAME record index in `rec.bin` (`ts::Frame::index`, `ts::Call::frame`), not an offset |
| `px py pz` | hero position in game world coordinates (metres, y up) as seen at the entry of `HeroLocal::UpdateA` (hook `hero_update`, translation of `xform`, bytes 48..59) on that frame, i.e. the position at the start of the frame's hero update. A port that computes frame N's update writes its result on row N+1 |
| `vx vy vz` | hero velocity (m/s) at the same point |
| `state` | hero state class name as in `data/re/vtables.tsv` without `Hero::` and without the `Local` suffix, e.g. `HeroStateSwing` |
| `ax ay az` | current attach (web anchor) point, empty when not attached |
| `cx cy cz` | camera position |
| `fx fy fz` | camera forward unit vector |

Floats are written with `%.9g` (round-trips a float32). Example (a C++ test can write this with `fprintf`):

    frame,px,py,pz,vx,vy,vz,state,ax,ay,az,cx,cy,cz,fx,fy,fz
    3712,204.412,13.8105,-28.4712,21.5,-3.25,0.5,HeroStateSwing,230.5,60.25,-30.0,,,,,,
    3713,204.771,13.7563,-28.4629,21.52,-3.31,0.49,HeroStateSwing,230.5,60.25,-30.0,,,,,,

The game track drawn for comparison comes from the recording: position from `hero_update` `xform`, state
from `state_enter` (hero only, `harness/states.py`), attach point from `swing_motion` `attach` (frames with
a swing tick). `--export` writes exactly that track in this CSV format (velocity as the finite difference to
the next frame over the recorded dt), which is a template for porters and a self-check of the tool: the
two tracks then coincide.
