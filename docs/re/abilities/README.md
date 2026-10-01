# Traversal abilities beyond core swing (GOAL step 7)

One file per ability. Static RE of Spider-Man2.exe v1.131.0.0. "Verified" rows are ported in
`port/abilities/` and pass their difftests in `tests/abilities/` with 0 mismatches on the dev sessions named
in `docs/log/re-traversal.md`. Recorder specs: `re/specs/abilities/*.spec` (combine with the test-set specs; hook names are
prefixed per ability). Sizes are own code reachable from the ability's state classes and entry functions
(`python3 re/statedump.py ability ...`), not counting shared engine functions with 25 or more callers.

Common terms: HTM = HeroTransitionManager (vtable 0x542ebe0, 264 slots, table in `data/re/htm_slots.tsv`,
`statedump.py htm`); "driver" = the `...Local` state class; configs are in
`data/msm2/configs/core/*.txt`; HeroTraversalConfig is
`configs/herotraversalconfigsunsetoverdrive/herotraversalconfigsunsetoverdrive.config`.

| Ability | File | Status | Entry (HTM slot, RVA) | Per-frame | Config | Los Santos needs | Size |
|---|---|---|---|---|---|---|---|
| Swing corner = corner tether | `swing-corner.md` | verified (entry, update, enter, exits) | 121 +0x3c8 0x111a870 | 0x1385fa0, motion 0x1386420 | hero_swingcornerconfig | building collision for rays | 33 fn, 19.9 KB |
| Slingshot | `slingshot.md` | verified (charge, launch) | 125 +0x3e8 0x111bd60 | 0x13129f0, launch 0x1311f20 | hero_slingshotconfig_standard | ground only | 42 fn, 20.1 KB |
| Loop-de-loop | `loop-de-loop.md` | located | inside TransitionSwing 0x1119d70 (flag 0x200) | swing physics (port-swing) | skill_perk_swingloop | nothing extra | ~40 instructions |
| Dive (player) | `dive.md` | ported; verified except the diving branch (not yet recorded) | FallLocal 0x12d3750 (jump type 0xc) | Jump/Fall motion | HeroTraversalConfig fall, DiveImpact | ground height | 3 fn, 0.8 KB |
| Swing-fail dive | `dive.md` | verified (entry, OnEnter, exits; 1 recorded dive) | 126 +0x3f0 0x111c4e0 | – | SwingFailDiveData | ground height | 12 fn, 2.8 KB |
| Charged jump | `charge-jump.md` | verified (charge, ready, launch 0x1135770) | 13 +0x68 0x1103080, 85 +0x2a8 0x110f620 | tracker 0xf34cb0 | ChargeJumpStandard/Indoors | ground | 21 fn, 8.2 KB |
| Ground states into swing | `ground-entry.md` | located | 85 / 22 / 38 → Jump/Fall → 0x12e8950 → 119 | 0x12f0380 | HeroTraversalConfig, mover, UniqueHero | ground height, velocity | core 17 fn, 10.9 KB |
| Air tricks | `air-tricks.md` | located | 257 +0x808 0x1133780 | Jump motion + 0x12c3750 | hero_trickconfig_peter/miles | nothing | 32 fn, 10.6 KB |
| Web wings | `web-wings.md` | located, integrator and sub-steps decompiled | 141 +0x468 0x1120960 | 0x143fbe0 (4 sub-steps) | hero_wingsuitconfig, wingsuitsetupstandard | ground height, look-ahead collision | 190 fn, 87 KB |
| Wind tunnels / slipstreams / updrafts | `web-wings.md` | located | 145 +0x488 0x1120f70, 138 +0x450 | slipstream generator | wingsuitslipstreamsetup_* | authored splines/volumes (none in GTA) | 42 fn, 17 KB + actors |
| Wall run | `wall-run.md` | located (summary) | 185 +0x5c8 0x1127070 | 0x1428000 | hero_wallrun* (7 assets) | vertical wall collision, edge probes | 215 fn, 131 KB |
| Wall crawl | `wall-crawl.md` | located (summary) | 160 +0x500 0x1122ad0 | 0x13eb1f0 + engine mover | HeroTraversalConfig WallClimb, HeroMoverConfig | continuous wall/ceiling collision | 247 fn, 138 KB + mover |
| Perch (PerchEnter, BeamIdle, BeamMove) | `perch.md` | BeamIdle CheckTransitions ported | 218 +0x6d0 0x112e110 | BeamIdle processor 0x1209580 | HeroTraversalConfig BeamWalkConfig | perch entities (mode, side flag) | not estimated |
| Pole swing | `pole-swing.md` | partial (entry unknown) | not found statically | 0x121acb0 | PoleSwingConfig | pole markup (LedgePath) | 19 fn, 8.8 KB |
| Swing kick | `swing-kick.md` | partial (combat system) | WAM graph, 0xf3de10 target sweep | melee states | HeroMeleeConfig | GTA peds as targets | not estimated |
| Skill tree | `skill-tree.md` | located | – | – | system_progression, skill_perk_* | – | constants only |
