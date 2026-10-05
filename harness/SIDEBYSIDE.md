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

Frame sync: `video_map.csv` estimates the recording frame for each captured video frame
(`harness/video.py`, capture arrival time minus calibrated display latency). `session.json` retains
the latency, mapping method and missing script rows inside the mapped span. Async capture can skip
a game-frame interval; this mapping is not a native present-frame identifier. The right panel draws the recording frame of the left one.

Present-mapped references: `video_present_map.json` (harness/presentation.py, preferred by sbs_host) maps every
script row to the encoded image of that frame's own Present, measured, not estimated. Record such a take with

    MSM2_OWNER=<you> python3 harness/present_reference.py record dev/<name> <session json> [--seconds S] [--window N] [--like <earlier take>]

(lock, identity-observing gamescope, producer clock, NVAPI marker trace, specs `hook/specs/present_reference/*` +
`testset/perch.spec` + `testset/input.spec` + `testset/camera.spec`; it fails unless every script row has its image). `present_reference.py
map <session> --out DIR` re-derives a map without touching the recording.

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

## Fall handover comparison (free fall into swing, GOAL.md)

Test set sessions `fall_rt100`, `fall_rt130`, `fall_rt170` (Miles, save `midtown`): the same rooftop drop
(jump off at script frame 13, ledge at y ~89.5, step off at script frame 84, free fall towards the street at
y ~21), then RT held from script frame 100 / 130 / 170, when the vertical velocity is about -8.2 / -22.5 /
-42.5 m/s, a 3 s swing, release and landing. The opening is reproducible between runs to ~1 cm.

    python3 harness/sidebyside.py --seed testset/fall_rt130      # RT frame, hero p/v/state on it and the next 2 frames
    python3 harness/sidebyside.py --export testset/fall_rt130 data/scratch/fall_rt130_game.csv

To compare the host build (GTA ped handed over to the port while falling): seed the handover with the
position and velocity of the `--seed` row, press RT on that frame, and write the host trajectory in the CSV
format above with `frame` = MSM2 RT frame + (host frame - host RT frame), so that both tracks share the RT
frame. Positions differ by the offset between the two worlds; subtract the seed position from the host
track and add the MSM2 one if the host does not run at the MSM2 coordinates. Then

    python3 harness/sidebyside.py testset/fall_rt130 host_fall_rt130.csv --from <rt frame - 60> --to <rt frame + 300>

shows the MSM2 video on the left and both trajectories on the right; the strip chart shows |dp| per frame.
