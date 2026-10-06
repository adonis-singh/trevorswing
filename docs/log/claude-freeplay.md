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
| swing anim: air_sling / air_sling_lh has no baked variant (gta5b, 2 sessions) | swing_anim_graph.cpp | yes | claude-variants (8c71fb6fc, ed61d548b) |
| swing anim: no layer-0 instance pushed a pose (layer 0: f5b6c18d flags 00180200) (gta5b 6001_mazebank_plaza, twice) | swing_anim_graph.cpp GraphSwingAnim::layer, state wall_run: RT held running into a wall at the Maze Bank plaza | yes | anim owner; tse_game does not run this path, only GTA finds it |
| GTA hang watchdog crash: GTA5_Enhanced.exe+0x12c6eb writes 0 after 60 missed main-thread heartbeats (watchdog 0x12c4c0, docs/re-gta/boot.md) | gta5b twice: during fuzz pad 5000_legion (22:14) and with the game idle at Legion Square, no input sent, after 15 min (22:57). Older dumps on both instances (gta5 and gta5b CrashLogs) show the same address | not input | open: the dumps keep 0x200 bytes of stack per thread, no plugin frame on them; a >8 s stall caught with gdb had no plugin frame either |

Counts (offline, tse_game, 2400-frame scripts, seeds 2000-2599): before (main 6929a36d1 + predecessor's air dodge
fix) 19 of 600 scripts threw; after (main ff95ca760, claude-variants included) 0 of 600; seeds 3000-3899 on the fixed
tree 0 of 900. The anim-layer fatals only show in GTA (tse_game does not build GTA clip plays).

## 2026-10-06: fuzz rerun with hang detection, part-8 hand-back review, claude-bones review

### Hang detection (freeplay_fuzz.py)

- A hang is a hosted state other than REST (gta, beam_idle, wall_crawl) that holds the ped within 5 cm of one point,
  with no state change, for more than 3 s while the pad is idle (no button, trigger or left stick). Offline from
  tse_game's frames.csv (60 Hz), in GTA from the plugin's `log fuzz_<seed>` csv (game_ms). Scripts now let go of the
  pad for 3.5-5.5 s at random (6 % of moves) so every state gets the chance to end on its own.
- Check: the pole-top pivot pad (claude-pivot pj_40 rows 0-59, then 6 s idle, --ground 1) on build 77008982c (before
  the pivot fix): `hang: pivot_dismount holds the ped still for 6.0 s`; on ddd087aa7: no pivot hang.

### Counts (offline tse_game, 2400-frame scripts)

| seeds | before (main ddd087aa7) | after (327cbc4ce) |
|---|---|---|
| 2000-2599 | 1 throw, 0 hangs | 0 throws, 0 hangs |
| 3000-3599 | 2 throws, 0 hangs | 1 throw, 0 hangs |

GTA (gta5b, `play 1`, seeds 7000-7013, 1800 frames): before (main d594b220a) 0 findings in 14 scripts; after
(6bdb82423) 1: 7001 mazebank_plaza frame 1780, `swing anim: no layer-0 instance pushed a pose (layer 0: f5b6c18d
flags 00180200)` in wall_run (Wall_Run_Intro_R not pushed yet; the anim-layer fatal of the table above, third sighting,
GTA runs are not deterministic: the same pad passed in the before run). 0 hangs in both.

| finding | fix |
|---|---|
| `glide air state query in jump_land` / `jump_land_idle` (seeds 2052, 3450): TmUpdateInput runs the glide input test every frame the glide input is down; the host's AirState threw in ground states | the ground states answer 0 (none): Idle, Run, Roll and their children (JumpLand under Run, JumpLandIdle and IdleChargeJump under Idle, data/re/statedump) are not HeroStateJump 0xb245e90 |
| `air: no snapshot for jump type 23` (seed 3118, air_low_strawberry frame 2261): wall_run (graph WallRun_Corner_Glance_Release) -> jump with Jump type 0x17 | open: AirTuning has no kind 0x17. HeroStateJumpLocal_OnEnter calls with type 0x17 exist in data/recordings/dev/air-crest-1, dev/air_dodge, airtuning/swing_jump_chain_0256 (seq 57) and others (data/scratch/claude-freeplay/t17/scan.log); needs the airtuning.py kind, TSAIR018 and whatever 0xf3c0d0 / 0xf3c610 read for the type |
| `HostSprintMount: no clip playing on layer 0 at entry` (claude-handoff's handoff1-20261005-201946 air_tricks GTA frame 8955: a mount from GTA's ground 46 frames after a hand-back from hosted Run) | groundRunLayer requests the Run class on GTA's ground also when the last hosted state was Idle/Run (move_ Ground); the layer had emptied while GTA ran |

### Part-8 hand-back (claude-handoff's three commits, cherry-picked here: they were not on main)

- Ped collision off while hosted (feb967bd3 part): reverted. Switching GTA's collision off at any point in
  an episode made the grounded hand-back's held clip vanish: Trevor stood up in one frame (corners_turns_perch 397,
  slingshot 730). Experiments expcoll/expcoll2/expcoll3-20261006 (corners_turns_perch): collision given back at the
  exit, at the held clip's release, at the landing, 0.35 s after the release (the ped sank 0.25 m), or with
  SET_ENTITY_COMPLETELY_DISABLE_COLLISION: hand_back_snap spine 1205-1369 (limit 343), upright in one frame. Never off:
  no snap, the landing pose rises over ~8 frames. Kept: vehicle impulses from the mover's pushes, perch start freeze.
- Hand back only on the ground (59e614549 contact time) was not enough for air_tricks: its mount ends in Run on a
  parapet top that the traversal's world has and GTA's does not (GTA height above ground 17.95 m). With collision on
  GTA ran Trevor off it into its own fall for 80 rows (part8c 249-328). Now the hand-back also needs GTA's ground
  under the feet (Observed::hostGround = GET_ENTITY_HEIGHT_ABOVE_GROUND - 1 m, under 0.3 m).
- Held clip blends out once GTA plays it (6852ccfa4): kept.

### Part-8 review renders (diagnostic; copied to the Mac ~/Desktop/trevorswing-videos/handback-part8/ with notes)

Sessions part8e-20261006-030533 (corners_turns, air_tricks, fall_landing) and part8d-20261006-030145 (slingshot,
web_wings, jump_zips), build 0d1fbef50 (main + the handoff commits + the fixes above).

- corners_turns: hand_back_snap lint empty (was spine 1025-1369 with collision off); the landing crouch rises over ~8
  frames at 397. GTA then made him stumble and fall in this run (397-415), not in part8c (same hand-back code).
- air_tricks: frame 249 the mount ends in Run on the parapet and stays hosted (run, jump at 250): no GTA fall. Frame 430
  he leaves the covered area mid-fall (y > 100) and GTA takes him (coverage guard). The path differs from Peter's from
  227 (Peter jumps out of JumpLand, Trevor mounts). V1: the overlay's X / Lean on the mount and vault classes are
  Vault_Distance / Vault_Height in metres (2.35 / 1.08 here), not 0..1 grid values.
- fall_landing_perch: diverges at 225 (wall run where Peter swings); no hand-back in the window.
- slingshot: still snaps at the hand-back (730, lint neck 2856): the land roll (fastfall_land_roll, Trevor sitting at
  the ledge edge) ends at 729 and the graph puts Idle in at full weight on 730, which the hand-back holds. Peter lands
  standing. Not fixed.
- web_wings: zips 528-581 without a visible jump; no hand-back in the window.
- jump_zips: the crouched get-up at ~4.8 m/s (486-536) is the clip's: Peter does the same at the same speed; the
  hand-back at 541 is in a running pose and carries into GTA's run.

### claude-bones review: not merged

- Code: MinHook on GTA's motion-tree finish 0x22dd7c0, BoneOverride applies the crawl IK's end-joint turn/shift to
  Trevor's composed skeleton and solves on trevor.tsik; plus a finger contact rule. The hook and the solve are written
  carefully (locals rebuilt from solved objects, junk lanes kept, per-compose application).
- Data from its own GTA run with a crawl (bones-20261005-195155, 189 rows with IK, 175 applications): the contact rule's
  finger target is 0.21 m behind the wall plane on one arm (median finger height -0.213 m) and garbage on the other
  (4.4e35); the solve moved that arm's lowest finger from 0.018 m to 0.133 m into the wall. Its two TEMP commits debug
  exactly these contacts and rays (no log was written).
- Frames: aligned captures against the accepted crawl (crawl-20261005-190018): the hands leave the glass (right hand
  pulled to the face) where the accepted crawl has them on it. ~/Desktop/trevorswing-videos/crawl-hands/
  bones-vs-accepted.png.
- No current config reaches the crawl in GTA: gta/harness/sbs/peter_wallcrawl_perch.json (dev/peter_wallcrawl_ref_1005)
  goes zip, swing jump, fall, land; the accepted config's recording testset.1004-0159 was deleted, and the 1005 test set's
  peter_wallcrawl has other frame times (the same pad gives another path).
- Branch claude-bones left as it was (f4b9da9ff).
