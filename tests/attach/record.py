"""Runs `harness/msm2.py record` with a retry around the tmux pane PID lookup (the pane can still be
`tmux: server` for a few milliseconds after `tmux new-session`). Same arguments as `msm2.py record`;
needs the lock and MSM2_OWNER like the original.
"""
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "harness"))
import msm2  # noqa: E402

_orig = msm2.gamescope_pid


def gamescope_pid():
    for _ in range(50):
        try:
            return _orig()
        except AssertionError:
            time.sleep(0.1)
    return _orig()


msm2.gamescope_pid = gamescope_pid
sys.argv = [sys.argv[0], "record", *sys.argv[1:]]
msm2.main()
