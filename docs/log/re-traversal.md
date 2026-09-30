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

## 2026-09-30 20:10 — Skill tree, perks, swing corner

- `statedump.py` additions: HTM calls found by register tracking (`[x+0x110]`/`[x+0xb8]` -> TM, `[tm]` -> vtable),
  so low slots (Fall +0xb0, Jump +0xe0) are caught. Check: `state HeroStateSwing` reproduces the 17-step exit
  table of `docs/re/swing-state-machine.md` in order. `scopes <regex>` (profiler-string -> function),
  `tree <rva>` (own-code call tree), `into <Class>` (HTM slots and functions referencing a ClassInfo).
- Survey outputs for 57 states in `data/re/statedump/*.txt` (regenerate with the loop in the ability docs).
- Skill tree = `configs/system/system_progression.config` `SkillSections` (shared / Peter / Miles); traversal
  upgrades also in `StatTracks` (HERO_STATS_TRAVERSAL_TITLE) and `system_progression_rewards`. Dump:
  `data/re/skilltree.txt`, perk parameters `data/re/traversal_perks.txt`.
- English localization span extracted to `data/msm2/loc/loc_en.bin` (span 0 of `localization_all.localization`)
  for control descriptions.
- Swing corner: `TransitionSwingCorner` 0x111a870 requires `CornerTetherPerk` (ClassInfo 0xb6b0be0) unless the
  debug byte 0xb223c44 is set; 0x107dd20 = GetHeroSwingCornerConfig (fields +0x38..+0xc8 match reflection).
