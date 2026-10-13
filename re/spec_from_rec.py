#!/usr/bin/env python3
"""Writes a hook spec from the hook definitions a recording carries (rec.bin's HOOKDEF records: name, RVA, frame
flag, each dump's phase, kind, size, label and address expression), for takes whose spec files are gone.

  spec_from_rec.py <recording dir> [<recording dir> ...] > out.spec

Hooks of the same name are written once (the first recording's). Not in a recording, so not in the output: `callers`
ranges, `max_calls_per_frame`, `keep` / `when` / `within` filters, and the registers of a listed-register dump (written
as a comment). The boot spec's hooks (frame source, frame dt) are the harness's own and are left out.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "harness"))
import recording  # noqa: E402


def main() -> None:
    seen = set()
    for d in sys.argv[1:]:
        rec = recording.load(d, {"-"})  # no CALL records, the definitions only
        print(f"# from {d}")
        for h in sorted(rec.hooks.values(), key=lambda h: h.id):
            if h.name in seen or h.frame:
                continue
            seen.add(h.name)
            print(f"hook {h.name} {h.rva:x}")
            for dump in h.dumps:
                phase = "pre " if dump.phase == 0 else "post"
                if dump.kind == 1:
                    print(f"  {phase} regs")
                elif dump.kind == 2:
                    print(f"  # {phase} {dump.label} reg:<registers not recorded> {dump.size:#x}")
                else:
                    print(f"  {phase} {dump.label:<6} {dump.expr} {dump.size:#x}")


if __name__ == "__main__":
    main()
