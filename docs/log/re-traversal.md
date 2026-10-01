# re-traversal / port-abilities workstream log (GOAL step 7: full traversal set)

Workstream `re-traversal` (static RE, done 19:55), continued as `port-abilities` (porting) from 21:25.
Owns `docs/re/abilities/`, `re/specs/abilities/`, `re/statedump.py`, `port/abilities/`,
`port/include/msm2/abilities*.h`, `tests/abilities/`, `harness/hook/specs/testset/abilities*.spec`,
`harness/testset/abilities_*.json`, `harness/pads/abilities/`, this log. Appends to `re/names.tsv` and
`docs/re/functions.md`. Binary `~/Games/MSM2/Spider-Man2.exe` v1.131.0.0, RVAs.

## Handoff

- abilities (swarm agent, 2026-10-01 03:00):
  - Test set (18 sessions): swing corner, charge jump, dive, slingshot pass with 0 mismatches. Slingshot's
    recorded-query path needs the re-record with `abilities_slingshot.spec` (in_down callers 13129f0-1312bdf).
  - Web wings: `port/abilities/web_wings.cpp` ports the frame update 0x143fbe0 (gravity, timers, sub-step
    loop, camera heading tail 0x143f4b0, 0x143f3b0 timer) and the sub-steps dive boost, deploy drag, aero,
    updraft (no volume), steering, pitch. `abilities_web_wings` on `dev/port-abilities-wings1` (list
    `data/scratch/port-abilities/wings.list`): 11644 checks, 0 mismatches, including 284 whole frames.
  - Not ported yet (behind `WingsFrameEnv::Run`): pre-steps collider 0x146d3b0, input 0x1440cd0, updraft
    push 0x1442b80, impact 0x143a340, view basis 0x1442590; post-steps 0x14387d0, 0x143ed00, 0x1442920,
    0x143e620, 0x143c3a0, 0x14414f0, 0x1441160, 0x1440a10, 0x1440430, 0x143f9c0; entry/exit 0x1138ee0,
    0x1120960, 0x14370c0, 0x14378d0, 0x1437f10. Uncovered branches: steering camera alignment (stick
    released > 0.33 s), 0x830 bit 2, drag perk.
  - The web wings driver never calls the mover; the host applies velocity 0x530 like the swing port.

- port-abilities (2026-09-30 23:55):
  - Verified, 0 mismatches (see the 23:55 entry): swing corner entry 0x111a870 / update / enter / exits,
    slingshot, charge jump update / ready / launch 0x1135770, swing-fail dive, player dive except its
    diving branch. Sessions: dev/port-abilities-tsground2 and tsground3 (list files `ts2.list`, `ts3.list`
    in `data/scratch/port-abilities/`).
  - Queued (background job started 22:58, log `data/scratch/port-abilities/rec6.log`): `dives1`
    (dives.pad) with the four abilities specs + input_probe + ground_entry + pole_swing.
  - Next: run all four tests on dives1, fix, add
    `harness/testset/abilities_dives.json` if the player dive occurs; charged path tracker calls after
    the request in 0x110f620 belong to port-state (documented in `charge-jump.md`).
  - Web wings: `docs/re/abilities/web-wings.md` now documents 0x143fbe0 and every sub-step (annotated
    decompiles in `data/scratch/port-abilities/ww/`, annotator `data/scratch/port-abilities/annotate.py`).
  - Dev recording: `python3 tests/abilities/devrec.py record <name> <pad> <spec>... [--save S] [--video]`
    waits in the MSM2 lock queue, records `data/recordings/dev/port-abilities-<name>`, stops the game and
    unlocks. Run it as a background tool command (a `&` job dies with its shell). Pads:
    `harness/pads/abilities/make_pads.py` (explore.pad: charge jump, slingshot, corner and dive attempts).
  - Build: `cmake -S . -B data/build-abilities -G Ninja -DCMAKE_CXX_COMPILER=clang++ && cmake --build
    data/build-abilities --target abilities_swing_corner`; run `data/build-abilities/tests/abilities/
    abilities_swing_corner data/recordings <list file>`.
  - Lock: if `data/locks/msm2/owner` says port-abilities and no game runs, the run was interrupted:
    `MSM2_OWNER=port-abilities python3 harness/msm2.py stop; ... unlock`.
- re-traversal: static pass complete 2026-09-30 19:55 (first commit 19:22).
- Done: 14 ability docs in `docs/re/abilities/` (index with per-ability table: `README.md`), 11 recorder
  specs in `re/specs/abilities/` (merge cleanly with the test-set specs: 156 hooks), names appended to
  `re/names.tsv` and `docs/re/functions.md`. Tools: `re/statedump.py` (htm, state, into, scopes, tree,
  slotcallers, ability, size), `re/hashname.py` (name-hash lookup, `-f <rva>` lists named immediates).
- Open: pole-swing requester (record with `ground_entry.spec` + `pole_swing.spec`); swing kick hand-off
  (combat); C++ defaults of HeroSwingCornerConfig / ChargeJump MinCharge /
  SwingFailDiveData.FailTime (read them from the config dumps in the specs).
- For port-swing / port-state: swing `+0x674` is set from TransitionData flag 0x200 (SwingLoopPerk loop),
  not a pole-swing flag as `docs/re/swing-physics.md` names it. No ground state calls TransitionSwing;
  the GTA entry should go through HeroStateJump/Fall (`abilities/ground-entry.md`).

## 2026-09-30 19:22 — Tooling

- `re/statedump.py htm`: HeroTransitionManager vtable (0x542ebe0, 264 slots) -> function, profiler-string
  name where present (9 slots), HeroState ClassInfos referenced. Written to `data/re/htm_slots.tsv`.
- `re/statedump.py state <HeroStateX>`: for X, XLocal, XRemote: ClassInfo, batch updaters and the instance
  functions they call, vtable slots overridden relative to the parent class, per-function ClassInfo/string
  references, HTM virtual calls, RequestTransition targets, and a direct-call closure size.

## 2026-09-30 19:30 — Skill tree, perks, swing corner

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

## 2026-09-30 19:55 — Ability docs and recorder specs

- New `statedump.py` modes: `slotcallers <off>` (all callers of an HTM slot: byte pattern `FF 9x disp32`
  confirmed by register tracking, 3 s over .text), `ability <classes/rvas> [-x ...]` (union closure minus
  code reachable from the -x set). `hashname.py -f` now handles leaf functions without .pdata.
- Findings with evidence:
  - `slotcallers 3b8`: TransitionSwing is called only from air states (shared 0x12e8950), SwingCorner,
    WingsuitGlide and a few others, never from Idle/Run; HeroStateSwingIntroJump is never requested
    (`into` finds only registration). Ground → Jump via slot 85 0x110f620 (`kJump`), → Fall via slot 22.
  - Player dive: `kFallDive` (0xce39bb4c) only in FallLocal vf45 0x12d3750, which sets jump type 0xc;
    0x12e8950 passes `p+0x32 = (type == 0xc)` to TransitionSwing (loop perk condition).
  - Loop flag: swing OnEnter 0x132f260 at 0x132f56f copies TransitionData bit 9 (0x200) into `+0x674`;
    `Swing_ModeAndDamping` 0x1332c90 clears it and sets `+0x675`.
  - HeroStateAirDive is the swing-fail dive (SwingFailDiveData FailTime / MinGroundHeight 40).
  - Charge jump: tracker 0xf34cb0 builds `+0x2fc` in Idle/Run/Roll/BeamBase/SprintMount/VaultDismount;
    0xf30f00 compares with ChargeJump*.MinCharge (+0x1cf4 / +0x1d94); launch in 0x110f620
    (`HeroChargeJumpTriggered`).
  - Air trick input: `kTrickMode` 0xf73d4998 in HTM input update 0x113d250 → `+0xb02` after 0.07 s.
  - Web wings input 0x1138ee0 (`kSwing` + `kWingsuit`, height > 12 m / 24 m); glide integrator 0x143fbe0
    runs 4 unrolled sub-steps (disassembly 0x1440022..0x14401ea).
  - Wall run entry 0x1127070: engage config by context, `ImmediateWallRunAttachTest` 3 m,
    `WallRunHorizontalLane` markup optional, requests WallRunMove or WallCrawlToWallRun.
  - Pole swing: no requester found (no HTM slot, no code or data reference to the ClassInfo, no name-hash
    use). Marked partial.
  - Swing kick: combat (WAM graph, `MeleeSwingPointHunter::IssueSwingKickAsync` 0xf3de10,
    `HeroMeleeConfig.SwingKickMeleeRange`). Marked partial.
  - `skill_perk_swingloop` also lists `CornerTetherPerkPrius` in PerkLevels[0].
- Specs: `python3 -c "import msm2; msm2.merge_specs(testset + re/specs/abilities/*)"` → 156 hooks, no
  conflicts. Config reads go through pointer chains (`[[[[cache+0x80]+0x48]+off]`), not by hooking the
  12-byte getters.
- Files: `docs/re/abilities/{README,swing-corner,slingshot,loop-de-loop,dive,charge-jump,ground-entry,
  air-tricks,web-wings,wall-run,wall-crawl,pole-swing,swing-kick,skill-tree}.md`,
  `re/specs/abilities/*.spec` (11), `re/statedump.py`, `re/hashname.py`, appends to `re/names.tsv`,
  `docs/re/functions.md`.

## 2026-09-30 22:15 — port-abilities: swing corner, slingshot, charge jump ported and verified on dev sessions

- Swing corner (`port/abilities/swing_corner.cpp`, header `abilities_swing_corner.h`): OnEnter 0x1384bb0,
  update 0x1385fa0 (speed 0x1385d50, target speed 0x1385530, SwingCornerCollision path queries 0x10062e0 /
  0x10060f0 / 0x10057f0 / 0x1005fc0 / 0x10058e0 replayed), motion 0x1386420, CheckTransitions 0x1384e80 with
  the exit jump (RequestTransition HeroStateJump). Driver compared byte for byte except the four fields
  written by unported effect/anim/audio/timescale code. Entry TM 0x111a870 not ported.
- Slingshot (`slingshot.cpp`): charge 0x13129f0 (perk modifier 0x1585840 ported), CheckTransitions 0x1311540,
  launch 0x1311f20 (calls port-zip's `zip::LaunchVelocity` for 0x1396590). Buttons: 0x1056910 answered from a
  dump of the input object (slot records at +0xa40, stride 0x78, action hash at +0x30; web zip slot 0, aim
  slot 28); checked against the hooked 0x1056910 results in dev recordings (`re/specs/abilities/input_probe.spec`).
- Charge jump (`charge_jump.cpp`): tracker charge update 0xf34cb0 (TM input bits, IsA on the current state's
  ClassInfo, timers, ramp, events, HUD bits) and IsChargeReady 0xf30f00. Launch (TransitionGroundJump
  0x110f620) not ported yet.
- Tests (`tests/abilities/`, shared replay helper `kids.h`), all 0 mismatches:

  | session | swing corner | slingshot | charge jump |
  |---|---|---|---|
  | dev/port-abilities-explore1 | 128 checks (1 corner) | – | – |
  | dev/port-abilities-ground1 | 1610 (10 corners, 9 exits) | 3000 (354 charge frames, 4 launches) | – |
  | dev/port-abilities-tsground1 (test-set pad) | 1139 (8 corners) | 2786 (266 frames, 3 launches) | 25425 (5013 updates, 180 charging, 360 ready) |

- Test set: specs `harness/hook/specs/testset/abilities_{swing_corner,slingshot,charge_jump}.spec` and
  session `harness/testset/abilities_ground.json` (pad `harness/pads/abilities/abilities_ground.pad`, 4950
  frames) committed 22:14. Each merges with every other test-set spec; the committed union itself does not
  merge at the moment (anim.spec `anim_tolocal` vs launch.spec `ent_to_local` on 0x3535fd0).
- Pads: `harness/pads/abilities/make_pads.py`. Swing corner needs a wall 4-20 m ahead along the velocity:
  holding B with the stick sideways while swinging along a street hits it on most cycles; the midtown
  rooftop start (a perch) does not work for ground abilities, the street does.

## 2026-09-30 23:55 — port-abilities: swing corner entry, charged launch, dive, web wings, pole swing

- Swing corner entry TransitionSwingCorner 0x111a870 (`swing_corner.cpp`): gates, Roll input, speed and
  stick tests, targeting path, 5-ray fan (0x2c00950 casts from pos + (0,1,0), rotation 0x3129720 ported
  locally as `RotateInv`), request via SSM_RequestState 0x3676d30. The Roll queries 0x1056910 / 0x1056430
  are recorded (hooks `in_down` / `in_held` with `callers 111a870-111affe`): in tsground2 Roll's own slot
  had flags 0 while the game answered true, because several actions share slots through heap bindings
  that the input-object dump cannot resolve. Component probe guard no longer requires image base
  0x140000000 (tsground2 loaded at 0x6fffe2fa0000; the home slot is the same for any 64 KB-aligned base).
- Charged launch 0x1135770 (`ChargeJumpLaunch`), replayed with the SwingJumpData bytes after the call.
  Post-request tracker calls of 0x110f620 documented in `charge-jump.md` for port-state.
- Dive: specs and test request via SSM_RequestState (the WIP used 0x119fac0, which the TM path never calls).
- Tests, all 0 mismatches:

  | session | swing corner | slingshot | charge jump | dive |
  |---|---|---|---|---|
  | dev/port-abilities-tsground2 | (hit-position dump wrong, fixed) | 2796 (3 launches) | 25311 (2 launches) | 15547 (590 fall updates, 1 air dive, 1 OnEnter, 1 exit) |
  | dev/port-abilities-tsground3 | 9112 (1631 entry calls, 77 with casts, 347 casts, 11 entered; 188 updates, 11 OnEnter, 10 exits) | 2786 (3 launches) | 25411 (2 launches) | 16143 (589 fall updates, 1258 TransitionAirDive) |

  The player-dive branch of 0x12d3750 (diving = 1) has not occurred in any recording yet; session dives1
  (`harness/pads/abilities/dives.pad`, LS during falls) is queued.
- Pole swing: not entered in tsground3 (ps_enter 0; 106 state requests over 23 classes, none for
  0xb238be0) or in any of the 63 readable recordings (`data/scratch/port-abilities/polescan.py`).
- Web wings: `docs/re/abilities/web-wings.md` documents the integrator 0x143fbe0 (4 sub-steps of dt/4) and
  each sub-step with its config fields.

## 2026-10-01 03:00 — abilities (swarm): slingshot test-set fix, web wings frame update

- Slingshot on the test set: the test treated every `in_down` hook as the charge's queries, but the
  test-set `in_down` only covers the swing-corner callers. `ab::hook_covers` (kids.h) reads the session's
  `spec.spec`; `abilities_slingshot.spec` now adds `in_down` callers 13129f0-1312bdf. 0 mismatches.
- Dev session `dev/port-abilities-wings1`: `harness/pads/testset/peter_zip_wings.pad`, save peter_tower,
  hero peter, all test-set specs + `re/specs/abilities/web_wings.spec`; 4145 frames, 284 glide updates in
  3 glides, perks owned: dive boost, lift, steer.
- `port/abilities/web_wings.cpp` (`msm2/abilities_web_wings.h`): WingsAeroDragScale 0x143f7d0,
  WingsDiveBoost 0x143a690, WingsDeployDrag 0x1439110, WingsAero 0x14395e0, WingsUpdraft 0x143b1f0 (no
  volume: a volume, a live handle or updraft state != 0 traps), WingsSteer 0x1441c70, WingsPitch
  0x143a9e0, WingsUpdate 0x143fbe0 with the tail 0x143f4b0 and 0x143f3b0. Unported steps and effects go
  through `WingsFrameEnv`.
- `abilities_web_wings`: each sub-step call replayed from its recorded input (1136 calls each; aero,
  steering changed the driver on every call, dive boost 318, deploy drag 867, pitch 1109 with stick
  forward 772 / back 312 / neutral 52), plus 284 whole frames where every unported step's recorded input
  must equal the replayed driver before its recorded output is applied (15 per frame) and the end state
  must equal the update's output. 11644 checks, 0 mismatches.
- RE corrections (web-wings.md): both deploy-drag transfers use the same clamped percent; the bias is
  powf(t, H+0xb8); the aero value is [[[drv+0x128]+0x250]+0x398]; steering's alignment after 0.33 s
  without stick uses the camera forward (HeroCameraManager vf16 0x1059030 row 2), or in an updraft the
  sub-step start velocity 0x524; 0x524..0x52c is the whole velocity, copied before each sub-step.
- Spec additions for the next recording: `cam_matrix` callers 1441c70-1442589, `ww_highalt` 0x34c9f50.

## 2026-10-01 04:05 — abilities (swarm): web wings entry, exit, transitions, glide start, GTA host

- Ported and replayed on dev wings4 + wings6 (`abilities_web_wings` 189,167 checks, 0 mismatches): OnEnter
  0x14370c0 (5 entries), OnExit 0x1437f10 (5), CheckTransitions 0x14378d0 with the landing 0x143d9d0 (874
  checks, 5 taken: 3 landings), the probe issue 0x146ca60 and the collider read 0x146d3b0 (874 frames
  whole). Test fix: callee stack arguments are at the caller's `[rsp+X]` + 8 (jump_38 at 0x40, wall_run_f at
  0x28; wall_run_f mismatched on all 874 checks before).
- Glide start ported: TransitionWingsuitGlide 0x1120960, input test 0x1138ee0, deploy velocity 0x1135b90
  (web-wings.md "Input and entry"). Spec hooks added (ww_setting, ww_btntap, ww_btnheld, ww_findcomp/2,
  ww_timein, ww_nearground, ww_ssmreq and dumps on ww_intest/ww_transition); replay waits for dev wings7.
- Pole swing: the only HTM caller of the pole-type LedgePath query 0xf9e500 (0x113ed30) requests
  FlyToPerch/BeamIdle. Treated as unused (pole-swing.md).
- GTA host: `gta/plugin/src/msm2host/wings.{h,cpp}` HostWings, `gta/plugin/tools/wings_tuning.py`
  (data/gta/tuning/wings.twt), chained offline check `tests/abilities/wings_host_test.cpp`
  (`abilities_wings_host`). Frame order from wings6: transition → OnEnter → update → move → probe issue in
  the start frame; check → update → move → issue afterwards; the issue uses the moved transform. The
  recorded env answers moved to `tests/abilities/web_wings_rec.h` for both tests.

## 2026-10-01 04:30 (abilities): web wings in the ported host

- b394ab4: `Ported` implements `WingsHost`; glide start from the air and swing CheckTransitions, glide
  frames (check, update, move, issue), exits to swing (`AirDriver::transitionSwing`), zip, fall (FallRequest
  through `AirDriver::enterFall`) and land. `Move::Glide`, `ZipState::Glide`, tse_traversal builds wings.cpp.
- The input test's "air time" is the air processor's landing prediction (+0x3a4/+0x3a8, 0x1455380), not an air
  timer; the host has no predictor, so it answers the ballistic time to the probed ground.
- Offline tse_game `data/scratch/abilities/tsegame/run6`: glide f33..330 (13 -> 39 m/s horizontal, -6 -> -31
  m/s vertical, close to MSM2's neutral glide in wings6), RT swing out at f331. rt_forward and zip_test runs
  unchanged; air_host 54112 / 0.

## 2026-10-01 abilities: HTM input update, wings host on wings7

- HTM input update 0x113d250 ported (`port/state/tm_input.cpp`, `msm2/tm_input.h`); `abilities_tm_input` on
  dev wings7 + buttons1: 4,428 calls, 254,347 checks, 0 mismatches (whole TM 0xbc0 after each call, callee
  arguments). HTM `+0xa0` (named stateTime) is written by this update every frame: 0, or the sprint toggle time
  (setting 0x59, off in the recordings).
- Bindings from dev buttons1 (`harness/pads/abilities/buttons.pad`): RT kSwing 0xcd07a28 / kWallRun 0x74465ea1 /
  kSprint 0x83646ce7, LT kAim 0x514d1888, A kJump 0xd69724b0; kTrickMode is blocked on the ground.
- `abilities_web_wings` on wings7: 138,629 checks, 0 mismatches; `abilities_wings_host` on wings7: 84,206 checks,
  0 mismatches (c3f4f90). Findings in `docs/re/abilities/web-wings.md` (Host): per-glide driver allocation, anim
  graph clip variants, update dt clock +0x8 vs check dt +0x20, WallGrasp/WallRun exits.

