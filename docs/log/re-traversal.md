# re-traversal workstream log (GOAL step 7: full traversal set, static RE)

Owns `docs/re/abilities/`, `re/specs/abilities/`, `re/statedump.py`, this log. Appends to `re/names.tsv` and
`docs/re/functions.md`. Binary `~/Games/MSM2/Spider-Man2.exe` v1.131.0.0, RVAs.

## Handoff

- State: started 2026-09-30 19:20. No game lock held (static work only).
- Done: `re/statedump.py` (HTM slot table `data/re/htm_slots.tsv`, per-state survey, closure size).
- Next: per-ability docs in `docs/re/abilities/`, recorder specs in `re/specs/abilities/`.

## 2026-09-30 19:40 — Tooling

- `re/statedump.py htm`: HeroTransitionManager vtable (0x542ebe0, 264 slots) -> function, profiler-string
  name where present (9 slots), HeroState ClassInfos referenced. Written to `data/re/htm_slots.tsv`.
- `re/statedump.py state <HeroStateX>`: for X, XLocal, XRemote: ClassInfo, batch updaters and the instance
  functions they call, vtable slots overridden relative to the parent class, per-function ClassInfo/string
  references, HTM virtual calls, RequestTransition targets, and a direct-call closure size.
