# Hit pause: what MSM2 freezes at a melee impact, who asks for it, and for how long

MSM2 1.131.0.0, recon of 2026-10-12 (claude-hitpause, round one). Tags: **[exe]** read in the disassembly / Hex-Rays (RVAs), **[install]** read in the
install's data, **[take]** seen in a recording, **[inferred]** concluded, not seen. Nothing here was run live; no take was recorded.

## 1. The component and its system **[exe]**

`HitPause` is a component (ClassInfo 0xc219b00, 0x70 bytes, registered by 0x2cccb0, vtable 0x83bcbf8) and `HitPauseSystem` its system (0xc219be8, table
0xc219c00 from 0x342a560). Fields: `+0x10` owner actor, `+0x4c..+0x54` vec3 (shake direction), `+0x58` handle of the actor's `AnimControllerComponent`
(0xba9e3a0), `+0x5c` handle of its `PostOffsets` (0xc20a440), `+0x60` remaining seconds, `+0x64` total (1e-4 when idle), `+0x68` state byte
(0 idle, 1 apply deferred, 2 end deferred), `+0x69` the "freeze whole actor" flag. The handles are resolved by vf7 0x3429f10.

| fn | meaning |
|---|---|
| 0x342a450 `Apply(out id, actor, dur(xmm2), vec3*, freeze)` | find or add the actor's HitPause (0x28a42c0); unless the global byte 0xc279cf1 (DisableHitPause, the config "Disables hit pause for all damage") is set: vec = *vec3; `+0x64 = max(+0x64, dur)`, `+0x60 = max(+0x60, dur)`, `+0x69 = freeze`; if the byte 0xa17e880 is set the effect starts now (`+0x68 = 0`; freeze: 0x28a4d40 clears the actor's flag 0x2000, else 0x28a4e20 sets it and the AnimController's `+0x48 |= 4`), otherwise `+0x68 = 1`; returns the component's id; dur <= 0 or no actor: id 0, nothing |
| 0x342a3a0 `Reapply(comp, dur, vec3*, freeze)` | the same on an existing component |
| 0x342a0e0 `Cancel(actor)` (hook ai_unpause) | finds the component and ends it (0x342a070) |
| 0x342a180 `IsPaused(actor)` (hook mc_paused) | `+0x60 > 0` |
| 0x342a070 `End(comp)` | zeroes vec, remaining, total = 1e-4; PostOffsets reset (0x33b27c0); with 0xa17e880: state 0, 0x28a4e20, destroy (0x29ba570); else state 2 |
| 0x342a220 `Tick(comp, dt)` | state 1: do the deferred apply; state 2: do the deferred end; `+0x60 <= dt` ends it (0x342a070), else `+0x60 -= dt`, and while the actor is active (flag 0x2000) the AnimController's `+0x48 |= 4` again; a non-zero vec drives the PostOffsets (`+0xb8..+0xc0 = vec * clamp(2 * remaining / total, 0, 1)`) and is negated, so the actor shakes with alternating sign |
| 0x342a8a0 (system slot +8) | `dt = (f64 0xc10e6e8) / (f32)(f64 0xc10e6a0)` (the sim dt over the global scale, i.e. **the real, unscaled frame time**; 0 when the scale is 0 or the system's `+0x10` byte is 0), then Tick for every HitPause |
| 0x342a760 (slot +0x20) | the same dt: shake offsets (0x342a1d0 -> 0x33b2b10) and the HitFlash component (0xc219a00, 0x3429dc0) |

So the **clock is real time** (the pause counts down on the unscaled frame time, whatever the global time scale is) and the **global time scale system is not
involved**: no channel, no request (0x2db0130), nothing in `ts_update`'s `glob`. The effect is on the actors: the actor is kept active but its anim controller
is flagged each frame (bit 4 of `+0x48`; what 0x28fc5c0 / 0x28ff400 do with it is read only in outline: they test it beside the driver update flag 2), or, with
`freeze`, the actor's whole update is switched off (flag 0x2000; **every caller of Apply in this image passes freeze = 0**). The camera is not touched here.
What the rest of the code does with it: the melee states ask `IsPaused` (HeroStateMeleeAir's check 0x1244950 hooks it) and the melee manager reads the hero's
`+0x60` to pass it on (section 3). **How exactly the AnimController stops the clip's time under flag 4 is not proven** (section 5).

## 2. Where the duration comes from **[exe]**

a. **The hero's own hit** (AnimImpactEventManager, ClassInfo 0xae905c0): 0xaf64e0(mgr, impact i, target actor):
   `d = 0x16eded0(record i)`; `dur = d.+0x38` (the payload's `HitPauseDuration`) when `d` exists and is >= 0, else `mgr +0x1174` (= the move's
   WAMDamageProperties `HitPauseDuration`, def `+0x2bc` / move `+0x18c`, copied at Init 0xaf44e0); `dur <= 0` ends it. With a target: the move's
   WAMDamageProperties (0xfbe2c0 of `mgr +0x1160`; the move's own copy `+0x138` when `+0x1b8` bit 2, else `[def +0x90] + 0x268`) are consulted: `+0x58`
   **SkipHitPauseOnNonBots**: the target must own the component 0xad6ec60 (a bot), else **no pause at all**; `+0x59` **SkipHitPauseOnNonTargets**: the target's handle
   must be in the manager's target list (`+0x1154`, count `+0x115c`). Then `Apply(hero, dur, (0,0,0), freeze 0)`; and unless the target owns a
   BreakableComponent (0xc1fdb30) or DestructibleComponent (0xbae9a10) and fewer than 8 are pending, its handle and the frame counter (0xc10e6f4) go on the
   manager's pending list (`+0x118c` count, `+0x1190` handles, `+0x11b0` stamps).
b. **A synced finisher impact**: Fire 0xaf8cb0 only does Apply itself for an impact **without** a sync index (`+0x138 == 0`: duration as in a, no target check,
   0xaf8ec6). A synced impact (every finisher) goes through the damage request to the target; the target answers with an event the manager listens to
   (handler 0xaf7a10, registered at 0xaf49f5 for the message type 0xba86f28, the one `AttackFailedEvent` kind 4 also uses; and handler 0xaf7bd0 for 0xc26b838), which
   finds the impact nearest the graph's time (0xaf7280) and runs the same effect chain 0xaf64e0 / 0xaf6870 / 0xaf6f70 / 0xaf6ac0 / 0xaf5510 / 0xaf50d0
   (0xaf6710 / 0xaf67c0 are the same chains for a direct call). If the message's byte `+0x150` is set (and kind is not 3 or 4), the **target** is also paused: `Apply(target, dur, 0, 0)`
   with the same `dur` rule.
c. **The target of a hit that did not come through b**: 0xaf5e60 / 0xaf6010(mgr, target handle) find the target in the pending list and `Apply` it the **hero's
   remaining pause** (`HitPause +0x60` of the hero, 0 without the component), replaced by the HeroTargetHitPauseModifier's value (component 0xb1f32e0, ClassInfo
   "HeroTargetHitPauseModifier", selector pairs `{Selector, HitPauseDuration}`, first match on the current WAM move: 0xf29fe0(comp, `mgr +0x1160`)) when it matches; the entry is
   removed. 0xaf6010 is called by the bots' reaction states (BotStateFlung vf2 0x8341b0, BotStateSlamToGround vf2 0x871a20, BotStateBlock vf30 0x816430, and
   0x81be00 / 0x8238a0 / 0x843fe0 / 0x8484f0 / 0x888980): the bot asks the hero's manager for its share when its reaction starts.
d. **Damage events** (generic): 0x3425430(damage system, target) applies `Apply(target, property 4 of the event, direction * factor, freeze 0)` when the target is a
   0xbae9a10 ... (the property is the request's `HitPauseTime` 0xa0fb18ac: ShotDamageData +0x38, webshooters' 0.1, AOEData/ShockwaveSpawnData `HitPauseTime`).
e. Other callers of Apply (hero states 0x1231c00, 0x12621c0, 0x1282770, 0x12859c0, 0x1285cb0 (the web strike / whip family), 0x11d44a0, bot states 0x754xxx .. 0x9788a0,
   0x32d0110 .. 0x3328370, 0xb7d8c0, 0xb9a2a0 .. 0xb9ccb0): not read one by one. The whip's message with two flag bytes at `+0x58` / `+0x59` is the same
   pair as WAMDamageProperties `SkipHitPauseOnNonBots` / `SkipHitPauseOnNonTargets` ([inferred] from the offsets; the floats at `+0x48` / `+0x4c` were not decoded).
f. **Clip events**: `AnimHitPauseEvent` (0xd1e5a170, `Duration` at `+0x138`) and `HitPauseUpdateEvent` (0x538e3489) exist; the hero's finisher / combat clips carry none
   (two `kill_symbiote_*_miles` clips a HitPauseUpdateEvent, section 3 of finisher-feel.md). Their handlers were not read.

The separate "job pause" (`CombatJobPauseTimes`: MeleePause, FinisherPause, KillingBlowPause, WebStrikePause, YankPause, ... durations that pause the combat
director's attack jobs) is another system and is **not** the hit pause.

## 3. The numbers of the install **[install]**

- Peter's WAM moves: all 82 `WAMActionNodeDef` of data/gta/tuning/wam_peter.twam (the baked graph asset with the class defaults) have `HitPauseDuration = 0`,
  `SkipHitPauseOnNonBots = 0`, `SkipHitPauseOnNonTargets = 0` (def `+0x2bc` / `+0x2c0` / `+0x2c1`). **So `mgr +0x1174` is 0 for every move: the duration comes from
  the clip's impact payload alone.**
- The `SyncedAnimImpactDataHero` payload `HitPauseDuration` (`+0x38`) in Peter's 503 combat clips with impact events (3,780 clips scanned,
  data/scratch/claude-hitpause/impact_scan.py, 1.3 s): 303 impacts do not name it (the class default, taken as <= 0: no pause), 69 name 0, 37 name -1, and 200 clips
  carry a positive value: 0.01 .. 0.1 s, mostly 0.03 / 0.033 / 0.04 / 0.05 / 0.06 / 0.067 / 0.068 / 0.09 / 0.1 s (2 to 6 frames at 60 fps). Examples: combo
  finishers `aggro_melee_combof4_*` 0.09 (kImpact_Heavy), `aggro_melee_combof4_spinkick` 0.068, `aggro_melee_airattack_part4_var01` 0.04 (Light), swing kick
  0.033, `accurate_dodge_contextual_double_kick_attack_long` 0.03 + 0.01.
- **The finishers' impacts have no pause**: `kill_v23` -1, `aggro_kill_hit_webface_headslam` 0, `aggro_kill_v20 / v22 / v24 / v25 / v28`, `airtoground_kill_v2`,
  `kill_symbiote_heavy_*`, `stealth_kill_*` absent, `aggro_kill_multikill_*` 0 or absent (a few multikill kicks 0.1). Combo hits and the dodge-attack /
  uppercut / spin kick moves do pause; a finisher's feel is its slow motion (finisher-feel.md 16 to 18), not a hit pause.
- The class default of an absent field (`SyncedAnimImpactDataHero.HitPauseDuration`) is not read from the exe (the host assumes -1: [inferred]); with
  `mgr +0x1174 == 0` any default <= 0 gives the same result.

## 4. What the takes show **[take]** (no hit pause hook exists in any take)

No spec hooks Apply (0x342a450: `ai_pause` of re/specs/abilities/anim_impact.spec, never reached in dev/animimpact-1..4, which hit nothing), the countdown or the
AnimController flag. The only observable is the hero's world matrix (`nav_hero`) per frame, the sim dt (Frame.dt, f64) and `ts_update`'s `glob`:

- `glob` is 1.000 at every candidate below (the finisher-feel takes; feedback-1 has no `ts_update` hook): the pause is **not** in the global scale.
- Frame.dt does not change with the pause (15.6 .. 20 ms around them, the usual jitter): the sim keeps running.
- The hero's actor position stands **exactly** still (0.00 cm, bitwise equal matrices) for 1 to 5 frames right after a lunge / impact in all six takes, flanked by
  motion of >= 0.3 cm on both sides (data/scratch/claude-hitpause/freeze_scan.py): feedback-1 4573..4575 (3 frames, after a 24.7 cm hero step, before 5.7 cm; the
  pair.py print shows the nearest enemies keep moving 5 to 6 cm/frame, one shows a 0.00 cm frame at 4572 and 4574), 5556..5567 (12), 6014..6025 (12); finisher-feel-1 4484..4487
  (4, after 22 cm), 5358..5361 (4), 5388..5390 (3), 6626..6630 (5); finisher-feel-2 4300..4303 (4), 4996..4999 (4, after 28.9 cm), 5059..5061 (3); finisher-feel-3
  3934..3936, 7330..7332 (3), 7358..7361, 9056..9059 (4); finisher-feel-4 6584..6588 (5, glob 0.934), 8770..8772, 8796..8798 (3); whip-4 6341..6344 (4).
  At 60 fps (16.7 ms) 3 to 4 frames are 0.05 to 0.067 s, the values the combo clips name (section 3).
- **Not proven**: which clip, which impact and which `HitPauseDuration` each stand-still belongs to (no hook logs the played clip per frame in these takes), and
  whether the target stood still with the hero (`wt_upd` gives every WAMTarget's matrix; the nearest ones kept moving in feedback-1 4572..4576, so the target pause
  is not seen). The longer runs (10 to 12 frames) are probably idle or move ends, not pauses. The video (feedback-1, 60 fps) is too blurred (radial blur, the
  camera moves) for a frame-difference check: mean pixel difference 17..26 on every frame around 4573.
- The finisher takes show no stand-still at their single impact (kill_v26 etc. have -1 / absent): consistent with section 3.

## 5. Not read, and the take that settles it

1. How the AnimController stops the clip under `+0x48` bit 4 (0x28fc5c0 is its update; 0x28ff400 the bit-4 branch; the per-driver 0x28fefd0 under bit 2): whether the
   clip time stands still or only the pose is held. 2. The class default of an absent `HitPauseDuration`. 3. 0xa17e880 (the "apply now" byte) and the system's `+0x10`
   byte at run time. 4. The remaining callers of Apply (section 2e) and the handlers of AnimHitPauseEvent / HitPauseUpdateEvent. 5. Whether the camera shows it.
   A take that settles 1 to 3: hooks on 0x342a450 (pre regs; `pre v r9 12`, xmm2 is the duration), 0x342a3a0, 0x342a220 (pre `c rcx 0x70`, xmm1 dt), 0x28fc5c0 (pre
   `c rcx 0x120`, xmm1 dt) with the dumps `b rbx+0x58 ..`; `rdx` of 0x28ff400; the byte 0xa17e880 as `img+0xa17e880 1`; fight.py plan `x@0.4*4,wait:3` on a thug
   (the combo punches that carry 0.05 .. 0.09 s) and the same with the hero's AnimController clip time dumped (the `anim-blend` specs' graph reads).
