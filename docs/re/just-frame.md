# The timed impact ("perfect hit"): Hero::HeroJustFrameTracker

What MSM2 does when the next attack is pressed right as a hit lands: `Play_FOL_Hero_Combat_PerfectHit_Swtnr`, a flash on the suit, extra meter. Round four of
claude-hitfx (docs/log/claude-hitfx.md). Tags: **[exe]** read from Spider-Man2.exe, **[oracle]** the port against the exe, **[install]**, **[take]**
dev/hitfx-1, **[host]**, **[inferred]**.

## 1. The component **[exe]**

`Hero::HeroJustFrameTracker` (vtable 0x541f5b0) is the melee manager's +0x54 component (the port's `Comp54Start` / `Comp54End` / `Comp54MoveEnd`).

| offset | |
|---|---|
| +0x48 / +0x4c / +0x50 | handles: the owner (WAMUserConfig through 0xfb9dc0), the hero's button cache, the melee manager (its +0x60 the impact component, 0x10b7370 its HeroMeleeConfig) |
| +0x58 + 0x18 b | a ring of presses per button b: u16 head, u16 capacity 8, u16 count, u32 stride 0x10, pointer; records {f64 time, i32 state: 0 not judged, 1 timed, 2 missed} at +0xa0 + 0x80 b. The constructor 0xfabb30 initialises eight ring headers; five of them land inside ring 0's records (harmless: the count is 0) |
| +0x220 | the move's handle |
| +0x228 | f64: presses count from here (the move's start; 0.25 s earlier when +0x254) |
| +0x230 | f64 the last update |
| +0x238 | f32 the window's rest, -1 closed |
| +0x23c | i32 the last fired impact seen (the impact component's +0x1184), -1 |
| +0x240 | f32 the suit flash's rest |
| +0x248 / +0x250 | the record judged in this update, its button |
| +0x254 | HeroStateWebLineFire's mark for the next start |
| +0x255 | the move allows it |

The buttons (.data 0x99c9b30): kMelee 0x2221b6d3, kRoll 0x5f911068, kJump 0xd69724b0. The clock is the input clock f64 0xc10e6f8; the window runs on the
real frame time f32(0xc10e6e8) / f32(0xc10e6a0) (0 when the scale is not above 0).

- **Start 0xfac120(tracker, move)**, from the melee manager's move start 0x10b87a0: +0x23c = -1; +0x228 = now (and the window closed), or now - 0.25 with
  +0x254; +0x255 = the move's `WAMDamageProperties.AllowJustFrame` (def +0x2cc; "this move is allowed to do extra meter generation ... when you combo into
  the next hit right as this hit impacts"), or the anim request's own flag (+0x19c) for a move started from one (+0x1b8 bit 2).
- **Update 0xfac310**, each frame: a button pressed this frame (0x1056720(cache, id, 0, 1, 1): even when consumed) pushes {now, 0} on its ring (a full ring
  drops its oldest). With a move that allows it, has exactly one target (+0x68) and an impact component: when the fired impact index rises, the window opens
  for `HeroMeleeConfig.JustFrameWindowTime` (+0x6f4) x 0.5 seconds. While it is open, per button: the presses newer than both the move's start and the
  button's last consume (now - 0x1056290: the slot's +0x40) are walked from the newest; a press older than the window **on the impact's frame**, or any press
  that is not this frame's on a later frame, is judged missed (state 2) and closes the window; otherwise the newest is judged timed (state 1) and closes it.
  Then the window counts down.
  So a timed impact is: the press came at most the window before the impact and has not started a move yet (the buffered next attack), or it comes on a frame
  inside the window after the impact.
- **Tick 0xfac790(tracker, dt)**, from the batch 0xfabf40: with a record judged timed in this frame's update: `HeroTimedImpactEvent` (0xee9870fd) to the hero;
  0xaf8410(impact component, the impact's index): its +0x1144 + index = 1 (the extra meter's mark; needs the one target to resolve); for a kWebStrike move
  (selector bit 13) judged on the melee button, 0xfc2f60(component 0xb216920, 18) on the hero and the target (0xfac250 takes it off again at the move's hit
  and end); and the **suit flash**: `WAMUserConfig.JustFrameMaterial` (+0x48) laid over the hero for `JustFrameMaterialDuration` (+0x60) (0x34f90f0), its
  parameter 0x59d203e driven from 0 to 1 by +0x240 and the overlay removed at the end (0x34fa870).
- **0xfac0a0**, the tracker's handler of `AttackFailedEvent` (FailedType +0x138, ActionHandleData +0x13c): the tracker's own move failing as kImmune,
  kDodged, kMissed or kNoReaction closes it (+0x255 = 0); kTanked and kBlocked do not. **[take]** agrees: 8 of the 18 sweeteners of dev/hitfx-1 follow a
  blocked hit (7 on a shield, 1 heavy block).

## 2. The sound **[install]**

The hero's Conduits answer `HeroTimedImpactEvent`: `hero_aud_shared` (sender kIsLocalHero) and `hero_i30_shared_combat` post
`Play_FOL_Hero_Combat_PerfectHit_Swtnr` (hero_aud_venom blocks it for Venom).

## 3. The port and the host **[oracle, host]**

`port/include/msm2/just_frame.h`, `port/melee/just_frame.cpp` on the component's own image: `Init`, `Start`, `Update`, `Tick` (the decision: timed, one
target, the impact's index, the web strike's condition), `AttackFailed`.

`tests/melee/just_frame_oracle.cpp`: 0xfac120, 0xfac310, 0xfac790 and 0xfac0a0 on random trackers (rings in any state, press times around the clock, NaN and
infinite times and timers), moves, impact components and clocks: **1,000,000 cases, 2,300,074 checks, 0 mismatches** (499,738 updates with 83,924 timed
and 51,816 missed judgements, 11,774 timed ticks). Hand mutants at 300,000 cases, all killed: the window's `age > window` as `>=` (8,959 mismatches), the
press-after-consume test `>` as `>=` (9,571), the countdown's last step at 0 skipped (616). The flash's timer +0x240 is kept at 0 in the oracle (its code
is not the port's).

The host (`HostWam`, wam.h / wam.cpp): the tracker's image, `Comp54Start` -> Start, `Comp54MoveEnd` -> its move 0, the impact component's
`SendAttackFailed` -> AttackFailed, and `justFrameUpdate()` at the end of `HostWam::update()`: Update, Tick, and for a timed impact
`sendActorEvent(HeroTimedImpactEvent)` (the hero's Conduits in hero_audio.cpp play the sweetener) and the impact's mark. The buttons are the hero's cache
(`ButtonPressed(.., 0, true, true)`, `ButtonHoldTime`), the clock the input clock, the window from the HeroMeleeConfig image the host already holds.

`tests/host/just_frame_host.cpp` (7 checks, the press rig, ComboGround1 on a ped, impact on frame 83): no press, nothing; a press 2 frames after the
impact: timed on the press's frame, one event, the impact marked; a press 2 frames before, held: timed on the impact's frame; a press 40 frames before,
held: missed; a press half a second after: nothing; a tap and a long hold from the frame after: one each.

Stand-ins and what is left out, named:
1. **The suit flash is not hosted**: it is a material laid over Spider-Man's suit (WAMUserConfig.JustFrameMaterial), which Trevor does not have.
2. The web strike's condition 18 (0xfc2f60 / 0xfc36d0 on component 0xb216920) is not hosted.
3. The impact's mark has no reader on the host (the meter: the bars are always full by the user's choice of 2026-10-12).
4. The order: the tracker updates after the impact manager's batch in `HostWam::update()`, so an impact fired this frame opens the window this frame; the
   place of 0xfac310 / 0xfabf40 in MSM2's update lists is not read. The button cache is updated before it and the states consume presses after it.
5. **Not replayed against the take**: dev/hitfx-1 has neither the pad nor the tracker. What it shows (18 sweeteners 2 to 6 frames after 49 impacts, 8 of them
   after a blocked hit) agrees with the rule but does not test it. The hooks are in re/specs/enemyreact/hit_effects.spec (jf_start, jf_update,
   jf_tick, jf_failed: the tracker's image with its rings); dev/hitfx-2 was started before they were in the file and does not have them (13 more
   sweeteners, 2 to 6 frames after their impacts, in the same shape).
6. Nothing ran in a game.
