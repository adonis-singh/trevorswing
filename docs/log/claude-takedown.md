# claude-takedown log

Worker claude-takedown (Claude Sonnet 5.5), worktree data/worktrees/claude-takedown, branch claude-takedown, scratch data/scratch/claude-takedown.
Scope: stealth takedowns for Phase 1 ("finishers and takedowns", AGENTS.md). Result document: docs/re/takedown.md.

## Round one: recon (2026-10-12, static, light compute: no game, no take, no build, no oracle)

Wall-clock about 3 h: graph decoding 40 min, decompilation reading 1.5 h, hosts / takes search 40 min, writing 30 min. Ghidra: one run of 13
functions (4 s each); an overlong all-recordings byte scan was killed (not needed).

### What was read
- Peter's WAM graph (wam_peter.twam) with a new reader, gta/plugin/tools/wam_graph_dump.py (decoded defs, plug values, chains); react_hunter.twam
  for the guest side; hero / hunter class tables and clip lengths; hero_meleeconfig.bin (BehindTargetHalfAngle 95); the character list config
  (Peter: StealthAttack, TraversalStrike, WebStrike abilities on).
- Decompiled (new, under data/re/decomp): 0xfde4b0 (WAMTarget update: the aware bit), 0x10f79f0 / 0x10f7700 (stealth POI finder / resolver),
  0x10f83c0 (takedown end), 0x1121d50 / 0x11221d0 / 0x11222d0 (HTM slots 152 / 154 / 155), 0x112d740, 0x10ae140, 0x10fa990, 0x10fc750,
  0x12658f0, 0xa47830, 0x288a490. Read from the existing set: 0xfd8450, 0xfd8390, 0xfc97e0, 0xfc9460, 0x69a2d0, 0x10f87d0, 0x1121ef0, 0x1108c30,
  0x1122670, 0x11225d0, 0xfc9430.

### Findings (details and tags in the doc)
- Takedown actions: StealthKill (nodes 96 normal / 105 restricted space / 98 Miles), StealthKillFront (86, invisible hero only),
  StealthKillPerchToPerch (71, dead branch, no hunter guest class), TraversalStrike Perch / Ground / Air (91, 102, 94, 95: the web strike).
  Nine ground hero / guest class pairs and both TraversalStrike pairs are already baked.
- Ground route = X tap on the same WAM graph as the combo: hero on ground, stealthable target (not aware, behind >= 85 degrees, hit-react
  present), not prone, XZ distance < 3.1 m. No state of its own: HeroStateMeleeSynced via the default case, with a null HeroStateType (as the
  finishers; unexplained in MSM2, hook ready).
- "Unaware": WAMTarget flag 21, written only by 0xfde4b0 from the combat-mode global 0xc1e5a60 (1 all aware, 3 none), the awareness component's per-player
  mask (+0x150) or the bot's awareness byte (3 / 4 = aware). Its AI-side writers are unknown.
- Other routes: HTM slots 152-155 (stealth POI manager, X buffered, five HeroStateStealth* states), the web-strike takedown (Y, HeroStateTraversalStrikeFlight),
  the double takedown (skill WebLineDoubleTakedown, a perch two-target case).
- Corrected from docs/re/finisher.md: the "alert level 0x1069280 == 4" of 0xfd8450 is the hero's character kind, not the target's alert level.

### Unknown / not done
- What [def+0x258] holds when MSM2 starts StealthKill; the synced manager's anchor kind / mode for it; the camera clip per variant; the AI writers of
  awareness; what selects TraversalStrike over WebStrikeIntro; the POI manager's feeder. No take, no number of this recon was seen running.

### Build order (sizes in the doc, section 5)
take (lead) -> awareness stand-in (S) -> HeroStateType stand-in for 96 / 98 / 105 / 86 (S) -> takedown begin / end port (M) -> camera / feel (S-M) ->
web-strike takedown (M) -> perch / wall / ceiling pull-ups (L, defer).

### Take to record
dev/takedown-1 on peter_motorpool; specs: picks + finisher_gates + state + syncanim_host + enemyreact react hooks + re/specs/takedown/stealth_gates.spec
(new, never loaded); fight.py needs `sneak`, `sneak@wall`, `perchx` steps (design in the doc, section 6).

### Added to the repo
docs/re/takedown.md, docs/log/claude-takedown.md, re/specs/takedown/stealth_gates.spec, gta/plugin/tools/wam_graph_dump.py.
