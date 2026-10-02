# What is Miles' own (PENDING Phase 2 row 12)

MSM2 runs both heroes through the same HeroState code; what differs is data. Configs from
`data/msm2/configs` (assets/dump_configs.py), assets from `data/msm2/asset_list.txt`.

| Part | Peter | Miles |
|---|---|---|
| Body actor | `actors/HRM_BDY_firstHero/Hero_SpiderMan.actor` | `actors/hrm_bdy_firsthero/hero_milesmorales.actor` |
| Traversal animset | `spiderman_traversal`, `spiderman_base` | `miles_spiderman_traversal`, `miles_spiderman_base` |
| Graph (baked) | `data/anim/graph/peter.tsag` | `data/anim/graph/miles.tsag` |
| UniqueHeroConfig (suited) | none found (defaults) | `uniqueheroconfigboxman/hero_uniqueheroconfig_milesspiderman` |
| Tricks | `hero/hero_trickconfig_peter` | `hero/hero_trickconfig_miles` (all six chains differ) |
| Hero switch | `hero/hero_character_switch_from_peter` | `hero/hero_character_switch_from_miles` |
| Aim, WAM | `hero_wamuser` | `hero_wamuser_spidermiles`, `hero_aimmode_miles` |
| Powers | spider arms (`DefaultIronArmsModel` on 9 suits) | `hero/hero_venommode` |
| Voice | `spid_*` (docs/re/hero-audio.md) | `spim_*` |
| Suits | 45 (docs/re/suits.md) | 45 |

The civilian configs (`hero_uniqueheroconfig_peterparker`, `_basemiles`) carry `UniqueMotion` run/sprint
speeds and, for Miles, `OverrideFreeRunConfig hero_freerunconfig_basemiles` (`StandardData` and `IndoorData`
differ from `hero_freerunconfig`); whether the suited heroes read them is not yet checked.

The test set is mostly Miles (18 of 23 sessions in tests/testset.txt), so the shared HeroState ports are already
checked against Miles' recorded tuning. Still to locate: where per-hero traversal tuning (swing, zip, launch
`.tst`/`.tpl` sources) comes from, and whether any of it differs between the two heroes.
