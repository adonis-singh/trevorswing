# MSM2 hooks for the per-frame recorder

Binary: `Spider-Man2.exe` v1.131.0.0, image base 0x140000000. All addresses are RVAs (add the
runtime image base). Evidence and derivations are in `docs/re/functions.md` and `docs/log/re.md`.

All functions are MSVC x64: `rcx`, `rdx`, `r8`, `r9` hold the first four integer/pointer arguments,
and `xmm0`-`xmm3` hold float arguments **by position** (a float that is the 2nd argument is in `xmm1`,
the 3rd in `xmm2`). `this` is always `rcx`. The harness spec language cannot read xmm registers, so
frame dt is taken from the global below, or from a `pre regs` dump.

Confidence: **high** = read in disassembly and consistent across several callers;
**medium** = inferred from decompilation, not cross-checked; **low** = guess.

## Globals

| RVA | Type | Meaning | Conf |
|---|---|---|---|
| 0xc10e6e8 | double | frame delta time in seconds (436 reader functions; hero timers add it each frame) | high |
| 0xc10e6e0 | double | current game time | medium |
| 0xc10e708 | int32 | frame counter (periodic code tests `& 0x7f`); a direct frame index for records | medium |

Per-component dt = `global dt * component+0x18 (float time scale)`. Every batch updater passes
`dt * inst->timeScale` to the instance function.

## Object graph

Every engine component: `+0x10` = owning Actor*, `+0x18` float time scale, `+0x25` flags byte
(the batch updaters only call instances with `(flags & 3) == 1`, i.e. enabled and not suspended).

Actor: `+0x00` = pointer to its world transform, a row-major 4x4 float matrix (64 bytes):
rows at +0x00, +0x10, +0x20 are the X, Y, Z basis vectors (Y is up), and +0x30 is the translation.
So a component's world position is `[[comp+0x10]]+0x30` (12 bytes). This is what
`0x29ba760 State::GetPosition` returns.

`HeroPointerCache` (ClassInfo 0xb1f26d0, looked up by `0xf230a0 GetHeroPointerCache(actor)`) holds
pointers to the hero's components. Each component writes itself in at creation (found by scanning
every caller of 0xf230a0):

| Offset | Component | Conf |
|---|---|---|
| +0x50 | Hero::HeroCharacter | high |
| +0x68 | Hero::HeroButtonCache (0x2808 bytes, controller state) | high |
| +0xa0 | Hero::HeroLocal | high |
| +0xa8 | Hero::HeroMacroState | high |
| +0xb8 | Hero::HeroTransitionManager | high |
| +0xe8 | DropoffHunter | high |
| +0xf0 | Hero::HeroMoverManager | high |
| +0xf8 | MoverStandard (character mover, see below) | high |
| +0x108 | Hero::HeroCameraManager | high |
| +0x250 | Hero::HeroTraversalTracker (SwingPointHunter config at +0x418) | high |
| +0x280 | SwingPointHunter (read by TransitionSwing 0x1119d70) | high |
| +0x2e8 | Hero::HeroRopeManager | high |
| +0x2f8 | Hero::HeroEnvironmentManager | high |

Hero states cache it: `HeroStateBase` (processors, e.g. HeroStateSwing) at `this+0xf0`, set in
0x119deb0. `HeroStateBaseLocal` (drivers, e.g. HeroStateSwingLocal) at `this+0x128`, set in
0x119f2a0, which also copies `+0x110 = cache->HeroTransitionManager`, `+0x118 = cache+0x108`,
`+0x120 = cache+0x50`, `+0x130 = cache+0xa0`.

### MoverStandard (hero velocity)

| Offset | Meaning | Conf |
|---|---|---|
| +0x2d4 | Vec3 current mover position | high |
| +0x3c4 | Vec3 previous-frame mover position | high |
| +0x304 | Vec3 moving-platform displacement this frame | high |
| +0x44c | float dt of the last move | high |

`vf16` (vtable slot +0x80) 0x350f0e0 `Vec3* GetVelocity(this, Vec3* out, bool excludePlatform)`
returns `(pos - prevPos [- platformDelta]) / dt` (0 if dt <= 0). `vf15` 0x350f090 returns
`platformDelta / dt`. The recorder should dump the raw fields and compute velocity offline.

## 1. Per-frame hero update

| RVA | Signature | Notes | Conf |
|---|---|---|---|
| 0xf013a0 | `void HeroLocal_BatchUpdateA(Component** list, int n, float dt /*xmm2*/)` | ClassInfo 0xb1eff90 +0x00. Called once per frame with the list of HeroLocal instances. | high |
| 0xf02130 | `void HeroLocal::UpdateA(HeroLocal* this, float dt /*xmm1*/)` | the per-instance function called by 0xf013a0. Good **frame** hook: one call per frame for the player. | high |
| 0xf01410 / 0xf02480 | batch / `HeroLocal::UpdateB(this, float dt, bool)` | second hero phase (ClassInfo +0x18) | high |

Recommended frame hook: 0xf02130, `rcx` = HeroLocal. Position = `[[rcx+0x10]]+0x30`, orientation =
`[[rcx+0x10]]+0x00` (48 bytes).

## 2. Swing state

The swing is two components on the hero actor: the driver `Hero::HeroStateSwingLocal` (computes
motion) and the processor `Hero::HeroStateSwing` (receives the result as a message and applies
effects). Hook the driver.

| RVA | Signature | Notes | Conf |
|---|---|---|---|
| 0x133b2b0 | `void HeroStateSwingLocal::UpdateMotion(this, float dt /*xmm1*/)` | ClassInfo 0xb24b850 +0x00 via batch 0x13310f0. Whole swing tick: attach transform, collider, physics, message send. | high |
| 0x1334640 | `void HeroStateSwingLocal::Physics(this, Vec3* outDisplacement /*rdx*/, float dt /*xmm2*/)` | 4 sub-steps of dt/4. On return `*rdx` = world displacement this frame. | high |
| 0x133bf70 | `void HeroStateSwingLocal::Update(this, float dt /*xmm1*/)` | ClassInfo +0x18 via 0x1331160. Bookkeeping, SwingCollider line test, HeroStateSwingUpdate message. | high |
| 0x1330070 | `bool HeroStateSwingLocal::CheckTransitions(this)` | vf12. Asks HeroTransitionManager for exits (release, jump, corner, wall). | high |
| 0x132f260 | `void HeroStateSwingLocal::OnEnter(this, TransitionData* rdx)` | vf11 | high |
| 0x1330b80 | `void HeroStateSwingLocal::OnExit(this, ClassInfo* next /*rdx*/, void* data /*r8*/)` | vf13 | high |
| 0x1328600 / 0x1328fd0 | processor `HeroStateSwing::OnEnter` / `OnExit` | vf11 / vf13; OnEnter reads the hero velocity into processor +0x26c | high |

HeroStateSwingLocal fields (this = `rcx`), sizes in bytes:

| Offset | Size | Meaning | Conf |
|---|---|---|---|
| +0x10 | 8 | Actor* (hero) | high |
| +0x110 | 8 | HeroTransitionManager* | high |
| +0x128 | 8 | HeroPointerCache* | high |
| +0x140 | - | embedded SwingCollider | high |
| +0x398, +0x3a0, +0x3b0, +0x3b8 | 8 each | SwingMotion Turn / Speed / Gravity / AutoBreak params (HeroTraversalTracker +0x4a8/+0x480/+0x4e8/+0x548; `config.md`) | high |
| +0x3a8 | 8 | active SwingDragItem (tracker +0x708) | high |
| +0x46c | 4 | signed input strength (< 0 = pulling back) | medium |
| +0x488 | 4 | engage blend 0..1 | high |
| +0x404 | 12 | Vec3 hero position used by the swing sim (physics output = newPos - this) | high |
| +0x490 | 48 | 3x4 transform of the object the web is attached to (moving attach points) | medium |
| +0x4d0 | 48 | inverse of that rotation | medium |
| +0x4f8, +0x504 | 12 each | attach point(s) in attach-object local space | medium |
| +0x510 | 12 | attach point in world space | medium |
| +0x51c | 12 | swing pivot, world (pivot shift) | high |
| +0x528 | 12 | swing pivot, attach-object local | high |
| +0x590 | 4 | nominal line length (read by physics; writer not found) | medium |
| +0x598 | 12 | Vec3 velocity (written at end of Physics) | high |
| +0x5a4 | 12 | Vec3 previous-frame velocity | high |
| +0x5bc | 12 | unit arc-tangent direction (direction of travel along the arc, not the line) | high |
| +0x5c8 | 12 | tangential velocity `|V·t|·t` | high |
| +0x5f8 | 4 | blend weight used after physics | medium |
| +0x634 | 4 | value sent as message field 0x5becae87 | medium |
| +0x604, +0x608 | 4 each | horizontal speed cap, cap at full stick | medium |
| +0x64c, +0x654 | 4 each | arc angle, tilt angle (degrees) | medium |
| +0x698 | 4 | swing mode: 0 downswing, 1 upswing, 2 pole loop, 3 past apex (meanings low, transitions medium) | medium |
| +0x618 | 4 | release angle in degrees (written by ComputeRelease 0x1338830) | medium |
| +0x624 | 4 | release jump gravity | medium |
| +0x628 | 12 | release velocity handed to HeroStateSwingJump | medium |
| +0x60c, +0x610 | 4 each | release blend times | medium |

Differential tests of the physics need its full input state: `re/specs/swing-physics-inputs.spec`
dumps the driver (0x730 bytes), the tracker config block, both `HeroSwingConfig` candidates
(`[[[[cache+0x80]+0x48]+0x5f8]]`, or `+0x618` when byte `img+0xb220200` is set), MoverStandard,
the clock, and the three external calls Physics makes (floor point 0xf0baa0, ground height 0x145eda0,
HeroCameraManager vf20 0x10595b0).

Release: hook `0x111a4b0 TransitionSwingJump(tm, Vec3* vel /*rdx*/, ReleaseData* /*r8*/, ...)` and
dump `@rdx 12` pre; it runs once per release.

Suggested spec (harness format):

```
hook swing_motion 133b2b0
pre  pos    rcx+0x404 12
pre  vel    rcx+0x598 12
pre  pivot  rcx+0x51c 12
pre  attach rcx+0x510 12
pre  len    rcx+0x590 4
pre  tan    rcx+0x5bc 12
pre  xform  [[rcx+0x10]] 64
post pos    @rcx+0x404 12
post vel    @rcx+0x598 12
post pivot  @rcx+0x51c 12
post len    @rcx+0x590 4
post tan    @rcx+0x5bc 12
post mode   @rcx+0x698 4
post arc    @rcx+0x64c 4
hook swing_physics 1334640
post disp   @rdx 12
post vel    @rcx+0x598 12
```

## 3. Every state transition

| RVA | Signature | Notes | Conf |
|---|---|---|---|
| 0x3673ab0 | `void State::OnEnter(State* this, TransitionData* rdx)` | 18-byte leaf with 136 direct call sites (`re/rawcalls.py 3673ab0`); every state's OnEnter chain reaches it (checked for HeroStateSwing, HeroStateSwingLocal and HeroStateWebZipLocal). Sets `this+0xe8 |= 4`, `this+0xe9 = data+0x21`. | high |

Record `pre vt [rcx] 8` and `pre actor rcx+0x10 8`. Map the vtable RVA to a class with
`python3 re/rtti.py` (`data/re/vtables.tsv`, slot 0 rows). Filter to the hero's actor. The
processor and driver of the same state both enter, so each state change produces two records.
Hero-state vtables: HeroStateSwing 0x545b170, HeroStateSwingLocal 0x545b290,
HeroStateWebZipLocal 0x5461f78, HeroStateSwingJumpLocal (see `rtti.py vt`).

The active state is the hero state component whose flags byte `+0x25` has `(flags & 3) == 1`; the
batch updaters use exactly this test.

## 4. Attach-point selection (SwingPointHunter)

`SwingPointHunter` is a hero component (0x10278 bytes, ClassInfo 0xb1f45b0). Each frame:

| RVA | Signature | Notes | Conf |
|---|---|---|---|
| 0xf40900 | `void SwingPointHunter_BatchPre(Component** list, int n, float dt /*xmm2*/)` | ClassInfo +0x10: clears candidates, calls UpdateInputs and ideal-parameter update | high |
| 0xf41830 | `void SwingPointHunter::UpdateInputs(this, float dt /*xmm1*/)` | camera matrix -> +0xfac8 (64), stick direction -> +0xfb14 (12) | high |
| 0xf44c60 | background job; runs 0xf423e0 (gather volumes), 0xf43170 (generate + score), 0xf49a60 (issue line tests) | medium |
| 0xf43170 | `void SwingPointHunter::GenerateCandidates(this)` | per volume face: ideal-ray/plane point and closest point, filters, scoring, keeps the best 16 | high |
| 0xf46860 | `float SwingPointHunter::ScoreCandidate(this, Candidate* rdx, bool topFace /*r8b*/)` | sum of five terms; returns -1 for rejected | high |
| 0xf4a540 | `void SwingPointHunter::SelectBest(this)` | ClassInfo +0x00 via 0xf40890. Zeroes +0xfbcc, then copies in the queued candidate with the highest score > 0 whose line test came back clear and whose flag +0x62 is clear | high |
| 0xf4a1f0 | `void SwingPointHunter::Hunt(this, Mat4* rdx)` | synchronous query used by HeroTransitionManager when starting a swing (0x113f010, 0x113f490) | medium |
| 0xf4a070 | `void SwingPointHunter::Commit(this)` | records the chosen point in history (called from the same transition code) | medium |

SwingPointHunter fields:

| Offset | Size | Meaning | Conf |
|---|---|---|---|
| +0x10 | 8 | Actor* | high |
| +0x48 | 8 | config pointer = HeroTraversalTracker+0x418 | high |
| +0x50 | 8 | HeroPointerCache* | high |
| +0x60 | 0xb4 * n | gathered swing volumes, count at +0x5a58 | high |
| +0x9ab8 | 0x5c * n | all scored candidates (debug), count at +0xc8b8 (max 127); per record +0x00 point, +0x0c three Vec3 normals (zero = unused), +0x30 volume data, +0x3c..+0x4c the five score terms, +0x50 total, +0x58 accepted flag | high |
| +0xfac8 | 64 | camera matrix this frame | high |
| +0xfb08 | 12 | flattened camera forward | medium |
| +0xfb14 | 12 | stick direction in world space | high |
| +0xfb20 | 12 | ideal swing direction | high |
| +0xfb5c | 12 | hero velocity | medium |
| +0xfb74 | 4 | floor height | medium |
| +0xfb78 | 4 | height above floor | medium |
| +0xfbb0 | 4 | ideal line length | high |
| +0xfbb4 | 4 | ideal slope | high |
| +0xfbcc | 100 | **selected attach candidate**, a copy of one +0xfc30 record: point at +0xfbf4, normal at +0xfc00, score at +0xfc28, valid byte at +0xfc2c | high |
| +0xfc30 | 100 * n | top candidates queued for line tests, count at +0x10270 (max 16); record +0x28 attach point, +0x34 normal, +0x40 volume data, +0x5c score, +0x60 line test clear, +0x62 rejected | high |

Suggested spec:

```
hook swing_select f4a540
post chosen @rcx+0xfbcc 100
post nqueued @rcx+0x10270 4
post queued @rcx+0xfc30 1600
hook swing_score f43170
post ncand @rcx+0xc8b8 4
post cands @rcx+0x9ab8 11684
post inputs @rcx+0xfac8 244
```

Note that 0xf43170 runs on a job thread; record it with the frame counter the harness keeps.

## 5. Controller input

Located so far (medium confidence): `HeroButtonCache` (cache +0x68, 0x2808 bytes) holds the hero's
button state, and `0x144e060(Vec3* out, Actor*, ...)` returns the move-stick direction in world
space through the `MoveInputLock` component (52 callers, including SwingPointHunter::UpdateInputs).
`0x144da50(actor, 0, hashA, hashB, 0)` queries an input value by hash (HeroLocal uses
0x5404c1eb/0x2303f17d). Neither `HeroInputDriver` nor `HeroButtonCache` registers a per-frame
update, so the writer of the button cache is not yet found. Until it is, record input at the
XInput level (the harness already does).

## 6. Other traversal systems

Full tables are in the system notes; the main hook points:

| System | Hook | What to read | Notes file |
|---|---|---|---|
| Swing camera | 0xf74650 post (`rcx` = module, HeroCameraManager+0xc98) | FOV +0x1d4, pitch +0x2f4, offsets +0x124..+0x12c, +0x2b4/+0x25c/+0x218/+0x1fc, roll target +0x2c0, result block `*(m+0x30)` (13 floats) | swing-camera.md |
| Final camera pose | 0x105a760 post | HeroCameraManager+0x1c0, row-major 4x4 | swing-camera.md |
| Point launch | 0x13a5ae0 post (returns true on launch) | driver +0x318 exit dir, +0x324 stick, +0x328 power | webzip-pointlaunch.md |
| Zip flight | 0x13a4b10 post | processor +0x424 speed, +0x428 drag, +0x480 phase | webzip-pointlaunch.md |
| Web-zip motion | 0x1391b30 post | processor +0x188 velocity, +0x194 gravity | webzip-pointlaunch.md |
| Web-zip exit | 0x1395cd0 post | `rdx` exit velocity, `r8` rise gravity, `r9` fall gravity | webzip-pointlaunch.md |
| Any mover step | 0x35145b0 pre | `rdx` displacement, `r8` facing | webzip-pointlaunch.md |
| Swing tuning values | once, any swing hook | HeroTraversalTracker (cache+0x250) +0x370..+0x738 (0x3c8 bytes): all swing config in one block | config.md |
