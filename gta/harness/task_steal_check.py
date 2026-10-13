#!/usr/bin/env python3
"""combat_check.py (session.py [--attach] --owner X task_steal_check.py <combat_check args>) with GTA's AI taking the finisher guests' clip task from them mid-move (CLEAR_PED_TASKS_IMMEDIATELY and TASK_STAND_STILL on the peds around Trevor
1.2 s after an enemy joined a move): the bot host must play the clip again (HostEnemies, ClipSink::lost; user 2026-10-13: "the ped just stays standing"). Writes steal.txt to the session; read the
`enemy` column of combat.csv: sent / GTA clip time, GTA -1 = not playing. Args are combat_check's."""
import os, subprocess, sys, time, re
from pathlib import Path
HARNESS = Path(__file__).resolve().parent
sys.path.insert(0, str(HARNESS))
import gtactl as g
d = Path(os.environ["TS_SESSION_DIR"])
p = subprocess.Popen([sys.executable, str(HARNESS / "combat_check.py")] + sys.argv[1:])
joins, due, log = 0, [], open(d / "steal.txt", "a")
while p.poll() is None:
    time.sleep(0.2)
    try:
        st = g.send("swing", 5)
    except Exception as e:
        log.write(repr(e) + "\n"); continue
    m = re.search(r"enemy_joins=(\d+)", st)
    n = int(m.group(1)) if m else joins
    if n > joins:
        due.append(time.time() + 1.2)
        joins = n
    while due and time.time() >= due[0]:
        due.pop(0)
        for e in g.send("peds 6", 5).split(";"):
            if e:
                ped = e.split(":")[0]
                g.send(f"native CLEAR_PED_TASKS_IMMEDIATELY v i:{ped}", 5)
                g.send(f"native TASK_STAND_STILL v i:{ped} i:30000", 5)
                log.write(f"stole {ped} at {time.time():.1f}\n")
sys.exit(p.returncode)
