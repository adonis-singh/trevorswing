# re-traversal / port-abilities workstream log (GOAL step 7: full traversal set)

Workstream `re-traversal` (static RE, done 19:55), continued as `port-abilities` (porting) from 21:25.
Owns `docs/re/abilities/`, `re/specs/abilities/`, `re/statedump.py`, `port/abilities/`,
`port/include/msm2/abilities*.h`, `tests/abilities/`, `harness/hook/specs/testset/abilities*.spec`,
`harness/testset/abilities_*.json`, `harness/pads/abilities/`, this log. Appends to `re/names.tsv` and
`docs/re/functions.md`. Binary `~/Games/MSM2/Spider-Man2.exe` v1.131.0.0, RVAs.

## Handoff

- port-abilities (2026-09-30 23:00):
  - Verified with 0 mismatches (dev sessions tsground1/2, ground1): swing corner update/enter/exits
    (`swing_corner.cpp`), slingshot charge/launch (`slingshot.cpp`), charge jump update/ready and launch
    0x1135770 (`charge_jump.cpp`, 2 launches in tsground2), dive (`dive.cpp`: player dive 0x12d3750 /
    0x12d3290, swing-fail dive TransitionAirDive 0x111c4e0, AirDive OnEnter 0x12bd2e0, CheckTransitions
    0x12bd530; tsground2 15547 checks, 1 air dive taken). Session dive1 predates the SSM_RequestState hook
    and tsground1 the dv_fall dumps; both are not replayable by the dive test.
  - Half done: TransitionSwingCorner 0x111a870 port (`swing_corner.cpp`) replays up to the ray casts;
    tsground2 had a wrong hit-position dump (`[rax]`, fixed to `rax` in e27da9a). Roll queries are now
    recorded (callers 0x111a870) because action bindings alias slots (the input model cannot resolve them).
    Needs dev session tsground3.
  - Queued at 22:58 (one background job): `tsground3` (abilities_ground.pad), then `dives1` (dives.pad),
    both with the four abilities specs + input_probe + ground_entry + pole_swing (logs
    `data/scratch/port-abilities/rec7.log`, `rec6.log`). pole_swing.spec hooks SSM_RequestState with the
    return address: a request with rdx = image + 0xb238be0 names the pole-swing requester.
  - Next: run all four tests on tsground3/dives1 (list files in `data/scratch/port-abilities/`), fix, add
    `harness/testset/abilities_dives.json` if the player dive occurs; charged path tracker calls after
    the request in 0x110f620 (0xf33110, 0xf332d0, 0xf32890, 0xf32d20, event 0x3ec7a17) are not ported.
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
