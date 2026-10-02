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
differ from `hero_freerunconfig`). The suited heroes do not read them: in the asset DAG (assets/msm2lib dag
dependencies) `hero_spiderman.actor` references `uniqueheroconfigboxman` and `hero_milesmorales.actor`
`hero_uniqueheroconfig_milesspiderman`, neither with UniqueMotion or a free run override, and both reach the same
`hero_freerunconfig`.

Traversal tuning is shared. `configs/hero/` has one HeroSwingConfig (`hero_swingconfig`, plus a `test/` copy), and
the swing camera, swing setup, web zip, zip-to-perch, wall run, point launch and wingsuit configs come in several
copies, but split by context (indoor, sandman, accessibility, venom, test), never by Peter or Miles. Only tricks,
aim mode, the character switch, WAM and UniqueHeroConfig have per-hero files. So the host's `.tst`/`.tpl` snapshots,
taken from Miles sessions (e.g. `high_swings.tst` from testset/high_swings via gta/plugin/tools/tuning.py), hold
Peter's values too. Checked at runtime: HeroSwingConfig and the wall run configs recorded over testset.1002-1507 (8
Peter, 18 Miles sessions) are equal between the heroes except pointer fields (swing-port, 10-02 21:45 and 22:06).
The point launch and perch targeting snapshots too (launch-port, 10-02 22:50): launch_tuning.py per session on the
6 sessions with a launch (Peter high_swings, peter_swing_jump_chain; Miles point_launch, swing_dive,
swing_jump_chain) gives the same HeroPointLaunchConfig, ObstacleAdjust byte, exit data sets and momentum arrays;
perch_tuning.py on 19 sessions the same scoring priority set, range and angle data per mode (only the configs'
heap pointers differ). The driver image at the first OnEnter differs only in runtime leftovers (PathDist,
World25c/Inv25c, StartPos).
The wall crawl snapshot too (perch-issue, 10-02 23:15): the TSWC0005 items from Miles testset/zip_wall,
testset/abilities_ground and dev/swing_walls (air entry, CrawlConfig, SpeedConfig, steer mode, alternate clip byte,
speed enum) are byte-equal to Peter's dev/peter_wallcrawl, and the actor crawl config override is null for both. The ground
engage block (WallRunConfig +0x1a8) is inside the wall run config swing-port compared, and the grasp config is
HeroTraversalConfig, which both heroes take from heroconfigshared (HeroTraversalConfigSunsetOverdrive; only Mary Jane's
UniqueHeroConfig names its own). So wallcrawl.twc5 serves both heroes.
The zip snapshots too (zip-port, 10-03 00:55): zip_tuning.py's items on 7 Peter sessions (peter_zip_wings,
peter_swing_jump_chain, peter_fall_rt140, high_swings, corners_turns, web_wings, swing_launch) and 4 Miles sessions
(web_zip, zip_wall, zip_fan, zip_back): the air zip config (0x430 post, 0xf0 bytes), the re-zip fall data (0x60),
the zip sling data (0x78), the zip context's +0x22c..+0x234 and the web zip transition data type are equal except heap
pointers. The ground zip config (0x390) and the slingshot zip config occur only in Miles sessions (zip_back, zip_wall),
so they are not compared, but come from the same shared config files.
Perks may still differ; the host takes those from its perk set.

The test set is mostly Miles (the sessions without a `peter_` prefix in tests/testset.txt).
