# claude-freeplay: live play with a controller (2026-10-05)

## Coverage guard (host.cpp, world.cpp)

- `GtaWorld::covers(x, y)`: the xy box of the engine cache's in-region entities (`fmt::EntInRegion`, the import's
  region plus its 60 m entity margin) shrunk by `kCoverMargin` 60 m. Today's cache gives -1100,-1500 .. 700,100,
  which is `region_xy` of import_report.json; entity collision continues 60 m past every edge of it. `swing` status
  prints it as `cover=`.
- Outside it: no ground jump check, no air RT entry, `forceEnter` throws, and none of GTA's controls are disabled
  (A, LT, RT, melee are GTA's), nor is GTA's fall ragdoll held. Inside a traversal that leaves it: `exit("uncovered")`,
  GTA gets the ped with his velocity (on foot or in its fall), notice on screen.
- gta5b check: A + air RT at Sandy Shores 1700,3600: enters stays 0; same pad at Legion Square enters. Swinging east
  from 670,-620,110: `last_exit=uncovered` at x=709, Trevor lands upright on the freeway (GTA landing), notice shown.

## Play-build fatal hand-back (main.cpp core_tick, Host::recover)

- play.sh exports TREVORSWING_PLAY=1 (`play [0|1]` sets it in a running game). An exception out of the tick then:
  `evt fatal_handback frame= state= <what>`, a line in `<ctl>/play_fatals.txt`, Host::recover (exit("fatal") if
  active, rebuild as restart(), own entries off 3 s), and the message on screen for 12 s. Without it: hard fatal.
- gtactl treats only `evt fatal ` as fatal, so harness clients keep running over a hand-back.
- gta5b: `air_sling has no baked variant` in swing_jump (fuzz pad 5000_legion) handed back; Trevor upright, game ran on.
- Runtime `std::abort()`s on input paths became throws (recoverable in play): airtrick StateValue clock, HostMover
  unhosted paths, crawl curves, WallProbeWorld shape/platform.

## Free-play fuzzer (gta/harness/freeplay_fuzz.py)

- `offline <tse_game>`: random plausible pad scripts (A taps/charge, RT swings and releases, swing jumps, LT, LT+RT
  point zip + A launch, B, X/Y melee, LS, Back/D-pad/chords, mashing, stick-only runs) from 7 downtown starts (street,
  plaza, Maze Bank roof, four mid-air); tse_game prints `throw frame= host= state= what=`.
- `gta <out>`: the same scripts in a booted gta5b with `play 1`; each `fatal_handback` is a finding.

| fatal | where | live input | fix |
|---|---|---|---|
| air: not hosted: Dodge actor/component binding (21/28 scripts, fuzz0) | air.cpp TransitionJump, B in the air | yes | no-op without dodge states (predecessor) |
| HeroStateDodgeToWall: HeroStateJumpDodge not hosted (3/600) | dodgewall.cpp WallJump, A on a wall after a dodge | yes | no-op |
| wall grasp exit 2 (10/600), swing wall grasp exit (1/600) | ported.cpp wallGrasp (air, swing, swing kick): grasp whose first crawl step took a fall | yes | grasp declined, hero stays in his air state |
| unordered_map::at (5/600) | port/animgraph Graph::RefreshBindings: a clone's Insert ran UpdateBlends and dropped an emptied layer still in `order` | yes | skip the dropped layer (native slot count 0) |
| swing anim: air_sling has no baked variant | swing_anim_graph.cpp | yes | claude-variants (rebake) |

- After the fixes all 19 fuzzB findings replay clean (tse_game_B).
