# Hit pause: what MSM2 freezes at a melee impact, who asks for it, and for how long

MSM2 1.131.0.0. Round one (2026-10-12, recon) and round two (the take dev/hitpause-1, the exe oracle, the host). Tags: **[exe]** read in the disassembly / Hex-Rays (RVAs),
**[oracle]** run against the exe, **[install]** read in the install's data, **[take]** seen in a recording, **[inferred]** concluded, not seen.

## 0. The rule in short **[take, replay]**

1. A pause is a `HitPause` component on an actor with a time left (`+0x60`). **The actor's animation does not advance while it has time left**: on every anim solve
   during the pause the manager's clip times of the hero and of his guest stand still to the bit (step 0.0000), and so does his root motion; the clip steps again at the solve
   after the tick that ends the pause. The countdown is ticked once a frame **before** the solve: `remaining -= dt`, ended when `remaining <= dt`; the frame whose tick ends it
   already steps.
2. Which solves are held: every one at which `IsPaused` (0x342a180) is true. A pause **applied before the solve** of its frame (the target answered the hit at once) holds that
   frame too, then one frame per tick that leaves time: `0.06 s` at 16.4 .. 17.9 ms holds 4 frames (3571 .. 3574), `0.068 s` 5 (4518 .. 4522). A pause **applied after the
   solve** (the synced guest's reaction answers the hit later in the frame) holds the next ticks only: `0.068 s` holds 4 frames (3980 .. 3983).
3. The target's second, shorter pause is not a share of the hero's: a bot state's own Apply (BotStateWallFlop's wall hit, 0.0334 s, section 3); the share the guests get is the
   hero's remaining time, once, at the start of the guest's synced reaction (section 2c).

## 1. The component and its system **[exe]**

`HitPause` is a component (ClassInfo 0xc219b00, 0x70 bytes, registered by 0x2cccb0, vtable 0x83bcbf8) and `HitPauseSystem` its system (0xc219be8, table
0xc219c00 from 0x342a560). Fields: `+0x10` owner actor, `+0x1c` the component's handle word, `+0x4c..+0x54` vec3 (shake direction), `+0x58` handle of the actor's
`AnimControllerComponent` (0xba9e3a0), `+0x5c` handle of its `PostOffsets` (0xc20a440), `+0x60` remaining seconds, `+0x64` total (1e-4 when idle), `+0x68` state byte
(0 idle, 1 apply deferred, 2 end deferred), `+0x69` the "freeze whole actor" flag. The handles are resolved by vf7 0x3429f10.

| fn | meaning |
|---|---|
| 0x342a450 `Apply(out id, actor, dur(xmm2), vec3*, freeze)` | no actor, or `dur <= 0` or NaN: id 0, nothing. Else find or add the actor's HitPause (0x28a42c0); unless the global byte 0xc279cf1 (DisableHitPause) is set: vec = *vec3; `+0x64 = max(+0x64, dur)`, `+0x60 = max(+0x60, dur)`, `+0x69 = freeze`; if the byte 0xa17e880 is set the effect starts now (`+0x68 = 0`; freeze: 0x28a4d40 clears the actor's flag 0x2000, else 0x28a4e20 sets it and the AnimController's `+0x48 \|= 4`), otherwise `+0x68 = 1`; **then the event post 0x342a000**; returns the component's `+0x1c` |
| 0x342a3a0 `Reapply(comp, dur(xmm1), vec3*, freeze)` | the same on an existing component, no `dur > 0` gate; never called in the take |
| 0x342a000 | posts **HitPauseUpdateEvent** (0x538e3489) to the actor with two zero floats (0x2a3eea0) |
| 0x342a0e0 `Cancel(actor)` (hook ai_unpause) | finds the component and ends it (0x342a070) |
| 0x342a180 `IsPaused(actor)` (hook mc_paused) | `+0x60 > 0` |
| 0x342a070 `End(comp)` | zeroes vec, remaining, total = 1e-4; PostOffsets reset (0x33b27c0, when the actor has them); with 0xa17e880: state 0, 0x28a4e20, destroy (0x29ba570); else state 2 |
| 0x342a220 `Tick(comp, dt)` | DisableHitPause set: End. dt not 0 and not NaN: state 1 does the deferred apply, state 2 the deferred end. `remaining > dt` (or dt < 0 or NaN) continues: `remaining -= dt`, while the actor is active (flag 0x2000) the AnimController's `+0x48 \|= 4`; a vector with a component below or above 0 (NaN counts as 0) drives the PostOffsets (`+0xb8..+0xc0 = vec * clamp(2 * remaining / total, 0, 1)`) and is negated **only when the actor has PostOffsets**; then the event post. Else the pause ends: remaining 0, End (no post) |
| 0x342a8a0 (system slot +8) | `dt = (f64 0xc10e6e8) / (f32)(f64 0xc10e6a0)` (the sim dt over the global scale, i.e. the unscaled frame time; 0 when the scale is 0 or the system's `+0x10` byte is 0), then Tick for every HitPause |
| 0x342a760 (slot +0x20) | the same dt: shake offsets (0x342a1d0 -> 0x33b2b10) and the HitFlash component (0xc219a00, 0x3429dc0) |

The global time scale system is not involved (no channel, no request 0x2db0130). **In the take the global scale is 1.0 on every frame, so it cannot show real time against
scaled time; that rests on 0x342a8a0.** The flag on the AnimController (`+0x48` bit 4) selects the post-offset pass of the controller's post update (0x28fc5c0 / 0x28ff400:
the shake), not the clip's clock; whatever holds the clock, it is behind HitPauseUpdateEvent, whose handlers were not found statically (the key occurs in code only at the post
and in the event class's functions; handlers are registered some other way). What the take shows of the effect is the rule of section 0. Every Apply in the take passes
`freeze = 0`, the vector is 0, `0xa17e880 = 1` and `0xc279cf1 = 0`.

**Oracle [oracle]**: tests/melee/hit_pause_oracle.cpp runs the exe's Apply, Reapply, Tick, End (with 0x342a000 real), 0xaf64e0 and 0xaf6010 on random component, actor and
manager images (NaN, infinities, signed zeros, equal values; 15 stubbed engine callees that log their arguments) beside the port's words: 1,000,000 cases (200,434 Apply,
99,909 Reapply, 299,802 Tick, 99,874 End, 149,823 0xaf64e0, 150,158 0xaf6010), 8,050,946 checks, 0 mismatches. Three hand mutants (the end test `dt >= 0` as `dt > 0`, the vector
negated without PostOffsets, std::max for vmaxss) were each killed at 300,000 cases (23,269 / 17,789 / 11,036 mismatches). Round one's port was wrong on four points the
oracle found: the event post, the NaN rules of the end test and the vector test, and the negation without PostOffsets.

## 2. Where the duration comes from **[exe]**

a. **The hero's own hit** (AnimImpactEventManager, ClassInfo 0xae905c0): 0xaf64e0(mgr, impact i, target actor): `d = 0x16eded0(record i)`; `dur = d.+0x38` (the payload's
   `HitPauseDuration`) when `d` exists and is >= 0, else `mgr +0x1174` (the move's WAMDamageProperties `HitPauseDuration`, copied at Init 0xaf44e0); `dur <= 0` ends it. With a
   target and a move: the move's WAMDamageProperties (0xfbe2c0 of `mgr +0x1160`; the move's own copy `+0x138` when `+0x1b8` bit 2, else `[def +0x90] + 0x268`):
   `+0x58` **SkipHitPauseOnNonBots** needs the target to own the component 0xad6ec60 (a bot), `+0x59` **SkipHitPauseOnNonTargets** needs its handle in the manager's target list
   (`+0x1154`, count `+0x115c`, an empty list refuses). Then `Apply(mgr +0x10 = the hero, dur, (0,0,0), freeze 0)`; and unless the target owns a BreakableComponent (0xc1fdb30) or
   DestructibleComponent (0xbae9a10) and 8 are not already pending, its handle and the frame counter (0xc10e6f4) go on the manager's pending list (`+0x118c` count, `+0x1190`
   handles, `+0x11b0` stamps). The list is cleared by Init (each move has its own manager) and never pruned by age.
b. **When it runs**: Fire 0xaf8cb0 only does Apply itself for an impact **without** a sync index (`+0x138 == 0`, 0xaf8ec6, no target check). A synced impact goes through the damage
   request to the target; the target answers with an event the manager listens to (handler 0xaf7a10, message 0xba86f28, the one `AttackFailedEvent` kind 4 also uses; and
   0xaf7bd0 for 0xc26b838), which runs 0xaf64e0 (chains 0xaf6710 / 0xaf67c0 / 0xaf6870 / 0xaf6f70 / 0xaf6ac0 / 0xaf5510 / 0xaf50d0). **[take]** The answer comes at once when the
   target's reaction is an ordinary hit reaction (the apply is before the frame's anim solve: frame order in section 4), and later in the frame, after the solve and the hero's
   update, when the target joins the hero's synced move as a guest (BotStateSyncedHitReact, the React_Combo_* classes). One swing that hits a guest and another enemy shows both
   (4045: the guest, after the solve; 4046: the other target, before it).
c. **The target's share**: 0xaf6010(hero actor, target handle) (and the message twin 0xaf5e60 on the manager): when the pending list is not empty, `x` = the hero's HitPause
   `+0x60` now (0 without the component), replaced by the target's HeroTargetHitPauseModifier value (component 0xb1f32e0; 0xf29fe0(comp, `mgr +0x1160`, out) = first match of
   its `{Selector, HitPauseDuration}` pairs on the current WAM move) when it matches; `x > 0` and the target on the list: `Apply(target, x, 0, 0)` and the entry leaves the list (the
   last entry takes its place). Callers: the bots' reaction states at their start: BotStateSyncedHitReact vf2 (0x888980), BotStateFlung vf2 (0x8341b0), BotStateKnockUp vf2
   (0x8484f0), BotStateHitReactGame / LizardHitReact vf28 (0x843fe0, which runs it on the damage event), BotStateDeathAnimGame vf28 (0x8238a0), and 0x81be00 / 0x7549c0 / 0x8e3b40 /
   0x9788a0 / 0x7e2ec0 / 0x756500 / 0x757490 / 0x9792c0. **[take]** All three guests got the hero's `0.068 s` on the same frame as the hero. The six hero applies on targets that
   answered at once (BotStateHitReactGame enters on the damage event, before the confirmation lists the target) got none **[inferred: the bot states are not hooked]**. The hunters
   have no matching modifier (the share was the hero's full remaining time) **[take]**.
d. **Damage events** (generic): 0x3425430(damage system, target) applies `Apply(target, property 4 of the event = HitPauseTime 0xa0fb18ac, direction * factor, freeze 0)` for
   targets with a 0xbae9a10 ... (ShotDamageData +0x38, webshooters' 0.1, AOEData/ShockwaveSpawnData `HitPauseTime`). Not seen in the take.
e. **The enemies' own pauses** **[take]**: 0x330b7c0 (vf33 +0x108 of BotStateMeleeAimSymbiotePete / VenomTentacleWave / MeleeWraith / PounceWraith ..., the melee-attack states' message
   handler) applies `Apply(the state's own actor, property 4 of the hit message)` when its attack hits: 0.1 s (4075, 4198, 5252) and 0.075 s (4862) on the attacking hunters. The
   hero is not paused by it. Other callers of Apply (hero states 0x1231c00, 0x12621c0, 0x1282770, 0x12859c0, 0x1285cb0 (the web strike / whip family), 0x11d44a0, bot states
   0x754xxx .. 0x9788a0, 0x32d0110 .. 0x3328370, 0xb7d8c0, 0xb9a2a0 .. 0xb9ccb0): not read one by one.
f. **Clip events**: `AnimHitPauseEvent` (0xd1e5a170, `Duration` at `+0x138`) and `HitPauseUpdateEvent` exist; the hero's finisher / combat clips carry none. Handlers not read.

The separate "job pause" (`CombatJobPauseTimes`) is another system and is not the hit pause.

## 3. The numbers of the install **[install]**

- Peter's WAM moves: all 82 `WAMActionNodeDef` of data/gta/tuning/wam_peter.twam have `HitPauseDuration = 0`, `SkipHitPauseOnNonBots = 0`, `SkipHitPauseOnNonTargets = 0`. So
  `mgr +0x1174` is 0 for every move: the duration comes from the clip's impact payload alone.
- The `SyncedAnimImpactDataHero` payload `HitPauseDuration` (`+0x38`) in Peter's 503 combat clips with impact events: 303 impacts do not name it (the class default, taken as <= 0:
  no pause), 69 name 0, 37 name -1, 200 clips carry a positive value 0.01 .. 0.1 s, mostly 0.03 / 0.033 / 0.04 / 0.05 / 0.06 / 0.067 / 0.068 / 0.09 / 0.1 s. The finishers' impacts
  name none (-1 / 0 / absent): a finisher has no hit pause; combo hits and the dodge-attack / uppercut / spin kick moves do.
- The take's hero hits: Combo_Ground_1 (class 0x017bc414) 0.06 s (3571, 4459, 5301; no guest class), Combo_Ground_3 (0xef75a538, guest React_Combo_Ground_3) 0.068 s (4045, 4046, 4518),
  Combo_Wall_1 (0x477872ae, guest React_Combo_Wall_1) 0.068 s (3979), Combo_Wall_2 (0xde712314, guest React_Combo_Wall_2) 0.068 s (4008, 4013). The class default of an absent field
  is not read from the exe (the host assumes -1; any value <= 0 gives the same result here).
- BotStateWallFlop (vtable 0x53039c0): vf12 (0x894ab0) calls 0x8943c0, which reflects the flung bot's velocity at the wall and applies `Apply(its own actor, state +0x1ec)`; +0x1ec is
  copied from the state's init data `+0x84` at its OnEnter (0x892850), 0.0334 s in the take.

## 4. What the take shows **[take]**: dev/hitpause-1

Recorded by the lead with `x@0.4*4,wait:3` five times on hunters (fight.log: combos at record frames 3501, 3922, 4391, 4822, 5239) with re/specs/enemyreact/hit_pause.spec,
finisher_feel.spec (cc_solve: the synced manager's 0xcb0 bytes, so both participants' clip times at `+0x4c + 0x344 i + 0x330`; ts_update), health, focus, state. 60 fps, 2,886 frames.
Read by tests/melee/hit_pause_replay.cpp and the scratch readers.

- **19 Apply calls in 16 frames, 79 Tick calls in 65 frames, 81 event posts, 17 Ends.** By caller (the return address in the stack dump): 9 from 0xaf64e0 (the hero's pause), 3 from
  0xaf6010 (the guests' share), 3 from 0x8943c0 (BotStateWallFlop, 0.0334 s on the guest 16, 13 and 2 frames after its share), 4 from 0x330b7c0 (an enemy's own pause). Shake vector 0,
  freeze 0, 0xa17e880 = 1, 0xc279cf1 = 0 in all.
- **Frame order** (record order): HitPause ticks, anim solve (cc_solve), hero update, the synced confirmations (hero's Apply, the guest's share, a bot state's Apply), ts_update. The
  unsynced target's answer is before the solve: Apply, post, solve (3571). `Apply` posts once (the immediate path), every continuing Tick posts once, the ending Tick posts none.
- **Countdown**: the first Tick comes the frame after an apply (not on the apply frame) with the full duration before it (3980: 0.068 -> 0.0512 -> 0.0346 -> 0.0174 -> 0.0009 -> End at
  3984), dt 0.0162 .. 0.0185 (the frame times); a second Apply of the same actor takes the max (4046: 0.068 over 0.0512 left gives 0.068). The component is destroyed at the End (a new
  Apply finds it fresh).
- **The freeze is the clip time** (the replay checks 25 held frames and 6 thaw frames on the manager's clip times): 3980 .. 3983 the hero's and the guest's `+0x330` stay at
  0.3000 (the impact time) while the pause has time left, 3984 (the tick that ends it) both step 0.0228 as before; 3571 .. 3574 the hero's stays at 0.4724 and steps to 0.5013 at 3575;
  4008 .. 4012 stays at 0.321, 4013 steps to 0.34. The hero's actor matrix does not move (0.00 cm) on the held frames; the shown position of a frame lags the motion by one frame.
  The guest's clip time appears at the first held frame (-1 before: the join) and equals the hero's from then on.
- The target-only pause (3996, 0.0334 s, ticks 0.0169 and 0.0179): one tick leaves time (0.0165), the next ends it, so the ped's clip holds one frame while the hero's steps normally.
- The manager's clip time before the impact steps 0.011 .. 0.045 a frame (the manager's rates), after the pause 0.0228 .. 0.0233: the clip rates are not the pause's.
- Round one's stand-stills of the hero's matrix in the older takes (feedback-1, finisher-feel-1 .. 4, whip-4: 3 to 5 frames after a lunge or impact) are this pause.

## 5. The port and the host

- port/melee/hit_pause.cpp: Set (0x342a3a0), Apply, End, Tick, SystemDt, ImpactDuration, TargetAllowed, `ImpactPause` (0xaf64e0) and `TargetShare` (0xaf6010) on the `Pending` list
  image. Oracle and replay as above; tests/melee/hit_pause_test.cpp checks the frame counts (0.06 s holds 3 ticks, 0.068 s 4, under global scales 1, 0.2, 0.05).
- Host (gta/plugin/src/msm2host): `HostWam::hitPause` runs `ImpactPause` at the impact's damage request (ped = bot, so the Skip gates see a bot); a synced guest's hit is staged
  and applied at the start of the next frame's HitPause system (before the tick), any other target's at once; `HostWam::update` ticks before the impact manager's update;
  `heroHitPaused()` feeds `Ported::animAdvance` (the hero's graph advances with step 0, no events), the three `Paused()` environments of the melee states (0x342a180) and the guests
  through `EnemyHero`. `HostEnemies`: a ped's HitPause component ticks on `EnemyHero::realDt` (the unscaled frame time), holds the ped's graph (step 0, not the world's dt: the guest
  clock falls back to the world's for a hero dt of 0), its reaction clip time and its flight; the share is asked at the guest's join (`HitPauseShare`, once; a staged hero pause counts
  as applied) and the ped's component runs **one frame ahead** of the hero's (the manager reads a guest's clip one advance late: it updates before the bot host, so the advance that
  stands still is the one before the frame the manager shows still). `HostEnemies::pause(ped, s)` is the target-only pause (BotStateWallFlop is not hosted; the test uses it).
- tests/host/hit_pause_host.cpp (real HostWam over the press rig): a guest's impact holds the hero on exactly the 4 frames after the impact's, any other target's on its own frame and
  the next 3. tests/host/melee_manager_host.cpp (real graph, manager and bot host): Combo_Wall_1 with the take's ticks: 4 held frames, the first the one after the impact, hero and
  guest clip times bit-equal across them, the ped the manager places too, both step on the next frame in lockstep; a ped's own 0.0334 s with the take's two ticks holds its clip one frame
  while the hero steps every frame.

## 6. Not proven, and stand-ins

1. Whatever holds the clip behind HitPauseUpdateEvent (handlers not found): the effect is measured on the manager's clip times of the hero and the guest and the hero's matrix; the
   hero's mover and camera were not looked at. 2. The unsynced target's share rests on the bot states' order, not on a hook (no bot state is hooked in the take). 3. The class default of an
   absent `HitPauseDuration`. 4. The remaining Apply callers (section 2e) and the handlers of AnimHitPauseEvent / HitPauseUpdateEvent. 5. Real time against scaled time (the global scale is
   1.0 throughout). 6. HeroTargetHitPauseModifier is not hosted (the hunters had none that matched). 7. BotStateWallFlop and the enemies' own pauses (section 2e) are not hosted;
   the ped's flight and its HitReact clip hold, but a GTA ped's ragdoll does not. 8. The host asks the share at a synced guest's join only; the reaction states of section 2c that
   start later (KnockUp, Flung) are not hooked to it. 9. The ped's component runs one frame ahead of the hero's by the host's order, and its tick uses the current frame's real
   dt for the next frame's.
