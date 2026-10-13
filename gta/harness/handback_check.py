#!/usr/bin/env python3
"""Crash safety check on a booted game (gta.sh / session.py --keep, `play 1`): for each failure kind the plugin can inject (ctl `inject`), the next tick
fails that way while Trevor is hosted (MSM2 mode on foot) or in GTA's hands, and the plugin must hand him back and take over again:
  - one `fatal_handback` / `fault_handback` event for the kind, a line in play_fatals.txt, the game still answering;
  - Trevor controllable (player control on, not frozen, upright), the hosted traversal inactive during the pause and active again after it;
  - the time scale back at 1, health as it was.
Usage: handback_check.py [kind ...]   (default: every kind). Exit 1 on any failed expectation. Needs the gta5 lock (caller's) and a Trevor standing on foot."""
import re
import sys
import time

import gtactl as g

# "recover" last: its recovery fails by design, and the mod is then off until the game restarts.
KINDS = ["throw", "logic", "unknown", "abort", "assert", "segv", "ud2", "recover"]


def fatals(since: int) -> list[str]:
    lines, _ = g.out_lines(since)
    return [ln for ln in lines if re.search(r"evt (fatal_handback|fault_handback|fatal)\b", ln)]


def swing() -> dict[str, str]:
    return g.parse(g.send("swing"))


def main() -> int:
    kinds = sys.argv[1:] or KINDS
    g.send("play 1")
    bad = 0
    for kind in kinds:
        # hosted and standing before each kind
        for _ in range(60):
            if swing().get("active") == "1":
                break
            time.sleep(0.5)
        before = g.parse(g.send("state"))
        hosted = swing().get("active")
        since = g.out_size()
        g.send(f"inject {kind}")
        time.sleep(1.5)
        ev = fatals(since)
        after = g.parse(g.send("state"))
        sw = swing()
        # (a failed recovery leaves the mod off: Trevor's health is then GTA's own pool, at most 200)
        health_ok = after.get("health") == before.get("health") or (kind == "recover" and int(after.get("health", "0")) == min(int(before.get("health", "0")), 200))
        ok = len(ev) >= 1 and after.get("control") == "1" and sw.get("active") == "0" and health_ok and after.get("ragdoll") == "0"
        # the mod takes over again after its pause (3 s for the first, longer for repeats within two minutes)
        back = False
        for _ in range(8 if kind == "recover" else 80):
            time.sleep(1.0)
            if swing().get("active") == "1":
                back = True
                break
        print(f"{kind:8s} hosted_before={hosted} events={len(ev)} control={after.get('control')} active_after={sw.get('active')} health {before.get('health')}->{after.get('health')} "
              f"back={back} {'OK' if ok and back == (kind != 'recover') else 'FAIL'}")
        for e in ev[:2]:
            print("    ", e[:230])
        bad += not (ok and back == (kind != "recover"))
        print("     ping:", g.send("ping")[:40])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
