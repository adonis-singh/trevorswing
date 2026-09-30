# Pending — map of the whole project (both phases)

Status values: **not started**, **located** (addresses known and documented in `docs/re/`), **ported**
(C++ compiles and runs), **verified** (differential tests pass bit-exact on every session in
`tests/testset.txt`). For non-port items: **not started**, **in progress**, **done** (with evidence).
A row's status must match the evidence in `docs/`.

## Phase 1 — MSM2 traversal ported, GTA V as host

### Step 1–2: harness and reverse engineering

| Item | Status | Evidence / notes |
|---|---|---|
| MSM2 headless harness (boot to free roam ~52 s, consistent start) | done | `docs/log/msm2-harness.md`, `harness/msm2.py` |
| MSM2 hook DLL (`version.dll` proxy, spec-driven hooks, pad injection) | done | `harness/hook/`, `harness/RECORDING_FORMAT.md` |
| Per-frame recorder + one-shot `record`, MSM2 lock | done | `msm2.py record`, `data/locks/msm2` |
| Differential test set (9 sessions defined) | in progress | `harness/testset/*.json`; 4 of 9 recorded in `testset.new`, not yet swapped in |
| C++ recording reader + CMake/CTest skeleton | done | `tests/common/recording.h`; `smoke_dt` 1236/1236 on `swing_from_midtown_save` |
| MSM2 static RE tooling (RTTI, xrefs, Ghidra decompile, reflection) | done | `re/`, `docs/log/re.md` |
| Float codegen (AVX scalar, no FMA in traversal, FTZ/DAZ) | done | `docs/re/codegen.md` |
| Traversal tuning data (configs dumped, field map) | done | `data/msm2/configs/core/`, `docs/re/config.md` |

### Step 3: core traversal port (current priority)

| System | Status | Notes |
|---|---|---|
| Shared math: engine acos/atan2/sin/cos/sincos, vector idioms, Wine ucrtbase CRT math | not started | `port/math/`; listed in `docs/re/swing-physics.md` §1 |
| Swing physics (`Swing_Physics` 0x1334640, 4 sub-steps, UpdateMotion 0x133b2b0) | located | `docs/re/swing-physics.md` |
| Swing input/config + facing (0x1333910, 0x1334140) | located | `docs/re/swing-physics.md` §3 |
| Swing state machine (start conditions 0x1119d70, CheckTransitions 0x1330070, OnEnter/OnExit) | located | `docs/re/swing-state-machine.md` |
| Swing release / swing jump (0x1338830 → `HeroStateSwingJump`) | located | `docs/re/swing-release.md` |
| Attach-point query and scoring (`SwingPointHunter` 0xf43170 / 0xf46860 / 0xf4a540) | located | `docs/re/attach-points.md` |
| Web-zip | located | `docs/re/webzip-pointlaunch.md` |
| Point launch | located | `docs/re/webzip-pointlaunch.md` |
| Swing camera | located | `docs/re/swing-camera.md` |
| Ground → swing entry handover (MSM2 ground states into swing) | not started | GOAL "Mode switch" |

### Step 4: GTA side

| Item | Status | Evidence / notes |
|---|---|---|
| GTA headless harness (boot to Trevor downtown ~74 s) | done | `docs/log/gta.md`, `gta/harness/` |
| ScriptHookV plugin (hot reload, control channel, raycasts, ped driving) | done | `gta/plugin/`, `gta/README.md` |
| GTA lock + one-shot scripted sessions | done | `gta/harness/gtalock.py`, `gta/harness/session.py` (sessions in `data/gta/sessions/`) |
| Port library linked into plugin; mode switch (RT hands ped to port, grounded → GTA) | in progress | RT → ported Jump/Fall CheckTransitions → swing, grounded handback, free fall into swing (`docs/log/gta.md`, voice7); motion still the stand-in until swing-host lands the ported swing |
| Attach queries on generated volumes + GTA raycasts (incl. vehicles, helis) | in progress | `msm2host/world.cpp`: `.tsvol` query = brute force (demo_host attachdb), analytic vehicle boxes (traffic 10/10 host hits) |
| GTA collision extraction (downtown) | done | `volumes/run.sh`, landmark check |
| Attach volumes from GTA collision | in progress | v0 done; v1 draft, calibration to MSM2 conventions, runtime `.tsvol` |

### Step 5: animation

| Item | Status | Evidence / notes |
|---|---|---|
| MSM2 skeleton + swing clips extracted (glb, root motion) | done | `docs/log/assets.md`, `data/msm2/anim/` |
| Animset driver classes → clips (config aliases resolved) | done | `data/msm2/anim/config_anim_names.tsv` |
| Custom clip playback route in GTA Enhanced (ycd) | in progress | `gta/ycdtool/`, `gta/NOTES.md` |
| Retarget MSM2 clips onto GTA ped skeleton | not started | |
| Drive clips from ported state (blend spaces / driver classes) | not started | |

### Step 6: cross-game interactions

| Item | Status | Notes |
|---|---|---|
| `docs/cross-game.md` rule table | done | 7 rows with evidence |
| Swing into car → GTA vehicle impulse | calibrated | peak rocking 0.68-1.20 m/s against GTA ragdoll impact 0.73-1.02 (cal11, cross11; `docs/cross-game.md`) |
| Land on moving truck → ride on GTA physics | shown in game | `cross3-20260930-204121` (no host code) |
| Zip to helicopter → GTA heli physics | shown in game | `host2-20260930-203427` (attach/detach) |
| Peds panic / ragdoll / film | in progress | ragdoll on impact and watching shown (host2, cross5); film/flee: gta-host claim |
| Wanted system keeps working | shown in game | `host2-20260930-203427/cross_wanted.png` |

### Step 7: full traversal set (each ported and verified like the core)

| Ability | Status | Notes |
|---|---|---|
| Swing corner (`HeroStateSwingCorner`, `SwingCornerCollision`) | located (partially) | TM 0x111a870 |
| Pole swing (`HeroStatePoleSwing`) | not started | |
| Slingshot / web line launch (charged catapult) | not started | |
| Wall crawl | not started | |
| Wall run | not started | TM 0x1127070 |
| Web wings (wind tunnels: document handling) | not started | |
| Air tricks | not started | |
| Corner tether | not started | |
| Loop-de-loop (`SwingLoopPerk`) | not started | |
| Swing kick | not started | |
| Dive | not started | |
| Charged jump | not started | |
| Skill-tree upgrades (tuning differences, selectable) | not started | |

### Step 8: demo

| Item | Status | Notes |
|---|---|---|
| Side-by-side videos (original vs port) per visual system | not started | |
| Headless demo video: Trevor swinging downtown (swing, zip, point launch, traffic landing) | not started | |

## Phase 2 — standalone engine (`engine/`)

| Part | Status | Notes |
|---|---|---|
| GTA oracle recorder (plugin + hook DLL, frame-by-frame GTA systems) | not started | reuse `harness/` design |
| 1. World: load downtown from player's RPFs (ymap/ytyp, ydr/ydd/yft/ytd, ybn, timecycle) | not started | CodeWalker.Core (already used in `volumes/`) |
| 2. Renderer: lighting, timecycle, shadows, fog, sky; screenshot diffs with tolerance | not started | oracle screenshots from Phase 1 plugin |
| 3. Player locomotion + ycd playback/blending | not started | |
| 4. Vehicles (handling.meta physics), rendering, traffic AI | not started | |
| 5. Pedestrians, reactions, ragdoll (Euphoria: document approximations) | not started | |
| 6. Police/wanted, weather cycle, day-night, ambient audio | not started | |
| MSM2 traversal hosted in engine (unchanged port) | not started | |
| Exit: side-by-side video of same scripted session, real GTA vs engine | not started | |

## Active workstreams (2026-09-30 19:40)

Logs with handoff sections in `docs/log/<name>.md`; ownership details in each agent's brief.

| Workstream | Owns | Game lock used |
|---|---|---|
| math | `port/math`, `port/include/msm2/math.h`, `tests/math` | msm2 (short) |
| port-swing | `port/swing`, `tests/swing` | msm2 (dev recordings) |
| port-state | `port/state`, `tests/state` | msm2 |
| port-attach | `port/attach`, `tests/attach` | msm2 |
| port-zip | `port/zip`, `tests/zip` | msm2 |
| port-launch | `port/launch`, `tests/launch` | msm2 |
| port-camera | `port/camera`, `tests/camera` | msm2 |
| msm2-harness | `harness/`, `tests/testset.txt` (test set, video, side-by-side) | msm2 |
| gta | `gta/plugin`, `gta/harness`, `docs/cross-game.md` | gta5 |
| anim | `anim/`, `gta/ycdtool` | gta5 |
| volumes | `volumes/` | none |
| re-traversal | `docs/re/abilities/` | none |
| engine-world | `engine/`, `docs/engine/` | none |
| gta-re | `gta-re/`, `docs/re-gta/` | gta5 |
