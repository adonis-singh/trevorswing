# claude-animgraph log

Workstream: animgraph (tests/animgraph/graph_test.cpp) to 0 mismatches on the whole test set: the retained-tree
phase shift (0x28d4560 flags 4), fall-mode event timing and entity-joint divergence. Scratch:
data/scratch/claude-animgraph (runall.sh per-session runner, dbg.py/dbg2.py debug-variant patches of graph_test).

## 2026-10-05 05:10 — Retained phase shift replayed

0x28cb1f0 calls 0x28d4560 with flags 0x3c (4|8|0x10|0x20, no 1/2) on worker threads: 0x28d463b..0x28d4826 shift
the resident buffer (graph+0x408) in place (0x28dbb30 phase, 0x291f4a0 subtree), then 0x28d38b0 finishes it,
0x2938e10 delivers its events (0x10) and 0x28b3fc0 evaluates the pose (0x20). Graph::AdvanceRetained already ports
the shift (graph_query_oracle "recorded retained" + pose_oracle command time). graph_test now keeps the resident
buffer of the last emitting advance and runs AdvanceRetained, Finish, pose and events on flags 4; any other flag
combination without 1 fails the run. The old "unsupported" counter and verify_sessions.py's matching regex are gone.
Every 0x3c call in the set before an emitting advance shifts the buffer the native emitted before the recording
(peter_swing_launch 28, fall_rt170 11, ...): the graph state shifts exactly, pose and events of that buffer are not
in the recording; joint reads that would need such a pose are counted ("reads without an evaluated pose": 0 in
every session). Mid-session shifts now replay too (swing_hang 1337, swing_dive 198, falls_landings 44).
