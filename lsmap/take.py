"""Live take on the Maze Bank Tower (lsmap/build.py) in MSM2, recorded with the hook (rec.bin) and captured to video.

  MSM2_ENV=MSM2_GAME_DIR=$HOME/Games/MSM2-lsmap harness/msm2.py boot peter_tower   (lock held)
  take.py <session>     -> data/recordings/<session>/{rec.bin, spec.spec, steps.json, video.mp4, video_frames.csv}

The steps are live pad states held for wall-clock milliseconds (the route found by hand, docs/log/claude-lsmap.md):
from the spawn perch jump to the tower's lower neighbour, wall-run along the tower, turn into the wall and run up to
the roof, stand there, run off the edge and swing.
"""
import json
import signal
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / 'harness'))
import msm2  # noqa: E402
from ctl import Ctl, winpath  # noqa: E402

SPECS = ['frame', 'swing', 'state']
F = 32767
# (ms, buttons, lt, rt, lx, ly, rx, ry)
STEPS = [(1500, '-', 0, 0, 0, 0, 0, 0),
         (240, '-', 0, 0, 0, 0, -F, 0),     # camera to the middle of the tower's south face (north-north-east)
         (300, '-', 0, 0, 0, 0, 0, 0),
         (150, 'A', 0, 0, 0, F, 0, 0),      # jump off the perch
         (3000, '-', 0, 0, 0, F, 0, 0),     # onto the roof beside the tower
         (14500, '-', 0, 255, 0, F, 0, 0),  # parkour into the south face and run up 200 m to the roof (~13.3 s)
         (3000, '-', 0, 0, 0, 0, 0, 0),     # stand on the roof
         (4500, '-', 0, 0, 0, F, 0, 0),     # run across the roof and off its north edge (no RT: on the roof it means parkour)
         (400, '-', 0, 0, 0, F, 0, 0),      # off the edge
         (7000, '-', 0, 255, 0, F, 0, 0),   # a fresh RT press in the air: swing from the tower
         (1500, '-', 0, 0, 0, 0, 0, 0)]


def main(session):
    out = REPO / 'data' / 'recordings' / session
    out.mkdir(parents=True)
    spec = out / 'spec.spec'
    spec.write_text(msm2.merge_specs([REPO / 'harness/hook/specs/testset' / f'{s}.spec' for s in SPECS]))
    (out / 'steps.json').write_text(json.dumps(STEPS))
    c = Ctl()
    c.cmd(f'load {winpath(spec)}')
    cap = subprocess.Popen([sys.executable, str(REPO / 'harness/capture.py'), str(msm2.gamescope_pid()),
                            str(out / 'video.mkv'), str(out / 'video_frames.csv')], stdout=subprocess.PIPE, text=True)
    assert cap.stdout.readline().strip() == 'capturing'
    c.cmd('rec_start ' + session)
    try:
        for ms, b, lt, rt, lx, ly, rx, ry in STEPS:
            mask = 0 if b == '-' else sum(msm2.BUTTONS[x] for x in b.split('+'))
            c.cmd(f'live {mask:#x} {lt} {rt} {lx} {ly} {rx} {ry}')
            time.sleep(ms / 1000)
    finally:
        c.cmd('live 0 0 0 0 0 0 0')
        c.cmd('rec_stop')
        cap.send_signal(signal.SIGINT)
        cap.wait(60)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(out / 'video.mkv'), '-c', 'copy', str(out / 'video.mp4')],
                   check=True)
    (out / 'video.mkv').unlink()
    print('recorded', out)


if __name__ == '__main__':
    main(sys.argv[1])
