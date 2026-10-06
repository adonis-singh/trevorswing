# MSM2 hero hit reactions (RE notes)

Ported in port/state/hit_react_*.cpp, air_hit_react.cpp, wall_flop.cpp; hosted in gta/plugin/src/msm2host
(ported.cpp `hitRecord` / `hitReactCheck`, ground.cpp HitReact / ReactRecover, air.cpp AirHitReact, ported.cpp
WallFlop). Log of the work: docs/log/claude-hitreact.md.

## Damage packet to HeroHealth

A DamagePacket (0x298 bytes, msm2/state_hit_react.h kPkt*) reaches HeroHealth [cache+0x90]:

- vf11 0xee4c00: knockback immunity. A KnockbackLevel whose bit is set in HeroHealth +0x220 becomes kTwitch with
  KnockbackAmount 0 (unless the packet is lethal, vf15 0x3470240). Ground states set and clear bits through
  GroundHost::immunity.
- vf12 0xee5460 (same body as 0xee7620): stagger meter. If the time since the previously applied packet is above
  ConsecutiveHitTime (1.0 for Peter, UseUnique false), stagger = KnockbackAmount, else stagger += KnockbackAmount.
  Stagger threshold 100 turns twitches into a knockback.
- 0xee6260 TimeSinceHit: max(now - appliedTime, 0), or 1e30 when the reaction already ran for it or the packet asks
  to be ignored (+0x288 bit 2, custom 0xfa935c55).
- 0xee5bd0 Invulnerable: false while HeroHealth +0x230 bit 5 is clear (Peter in free roam).

## TransitionHitReact 0x1115bc0 (HTM vf263 0x1133fd0, every frame before the state's checks)

Chooses from the packet's KnockbackLevel, the attacker direction (or HitDirection without an attacker in the type
mask), the hero's air/ground state (HTM +0x7d0 macro bits 0x10001020 / 0x80000 / 0x100000, the mover ground gap,
MoverUpVelocity 0x1137ac0) and HeroReactConfig (SharedHeroConfig +0x9c8):

- ground: HeroStateHitReact (0xb231600 / local 0xb231a00) with the level's class (React_Knockback,
  React_Knockdown, ...), which recovers through HeroStateReactRecover (0xb231c00 / 0xb231d00).
- air (level >= 3), and FlyBack (6) on the ground unless TM +0x801 bit 4: HeroStateAirHitReact (jump type 0xe).

Gates before the level (in order): HTM +0x7d0 & 0x800800; dead; HeroHealth +0x100 bit 1; TimeSinceHit >= 0.1 s
(a hit stays live for 0.1 s, so a hit a state declined is taken if the next state, entered within 0.1 s, does not:
GTA take bulletwallrun, a wall run's hit taken by the sprint mount 6 frames later); invulnerable; the re-react
cooldowns TM +0xa00 / +0xa08 for levels <= TM +0xa10; then TM +0x7c0 bit 1 or level 0 returns false.

TM +0x7c0..+0x7cf is HeroAbilityLock's mask (ability_lock.h, copied by the HTM input update). Index 1 is a counted
lock in set 3: taken by the wall run states (the base OnEnter 0x1414180, vf10 0x33cf040(1, 3, 0), and the anim
entry, anim-to, idle, jump and to-ledge states' own OnEnters), by the crawl's enter, from-wall-run and
to-wall-run states (InputMode / AbilityLock); released by their OnExits (wall run OnExit 0x1422f60, vf11 (1, 3)),
and also by HeroStateIdle, HeroStateHitReact and HeroStateRun's processor OnEnter. While it is held no hit reacts:
MSM2 ignores hits during a wall run and those crawl sub-states.

Macro bits per hosted state (Ported::macro, from MSM2's states): web zip 0x2000, glide 0x10000000, wall run 4,
crawl Idle / Move / Corner 0x4000 (other crawl states 0), perch 0x100002 / 0x180002, dodge to wall 0x20000, wall
flop 0x20000000, air reaction 0x20000020, other air states 0x20. On a wall (& 0x14000) a level >= 2 hit takes the
crawl's release: .data 0x99e7af8 is 1, which skips HeroStateWallCrawlHitReact, so TM vf180 0x1126250
TransitionWallCrawlToFall(1, 0, 0) runs and the crawl falls (HeroStateWallCrawlToFall). Perch (bit 20) and bit 19
turn levels 3 and 4 into 5. In the air a level below 3 does nothing.

Live HeroReactConfig (dev/hitref-cfg): Knockback (1, 1, 0.2, 0), Knockdown (1, 1, 0, 0), AirKnockback (3, 0, 16, 22,
.., 0.2, 0.666), AirKnockbackTraversal (0.25, 6, 7, 22), AirKnockdown (8, 2, 16, 22), Flyback (15, 5, 16, 22),
PopUp (3, 8.75, 16, 15, .., 0.2, 0.333), Airborne (20, 25, 16, 22), SuperFlyback (25, 6, 16, 22).

## HeroStateAirHitReact (processor 0xb242c00, 0x4a0) / HeroStateAirHitReactLocal (0xb242d10, vtable 0x5452cf8, 0x408)

A HeroStateJump of type 0xe; overrides in msm2/state_air_hit_react.h. Driver vf12 0x12c1cf0 runs before
JumpLocal_CheckTransitions: TM +0xb8 (queued roll), B within 0.1 s -> TM +0xd0 TransitionDodgeToWall, TM vf208
TransitionWallFlop, and after the level's counter breakout time TM +0xc8 roll (0.2, flags 0x200). vf25 holds the
state until DefaultAirReactBreakoutTime; vf28 lands into HeroStateReactRecover (the request's landing class) or
JumpLandIdle. vf56 0x12c1440 is the base AirDisplacement 0x12ed990 along +0x3ac at magnitude 1; vf57 0x12c14a0 turns
the facing by the clip's root rotation; vf58 0x12c1e40 keeps the facing while +0x198 is non-zero. Processor vf22
(min rate 0.333 above level 3, else 0.8), vf24 (landing rate floor), vf31 empty (no air lean), vf32 the aim message.

Body size: processor OnEnter calls 0x10bb290(HeroMoverManager, 7): +0xe9f = 1 (override) and +0xe48 = the size
0x107c610(HeroMoverConfig_firstHero, mode) copies (0x3936730) from the config's size list (cfg +0x48 -> +0x3c0:
list +0x80 / count +0x88, 0x30-byte items, +8 type, +0x10 MoverBodySize; the default at +0x60). kAirHitReact (7):
bottom 1.06, top 1.3, radius 0.6, ground up 1.0, ground down 50, ground radius 0.12; default: 0.86, 1.3, 0.4, 1.0,
50, 0.18; scale 1.0 (dev/hitref-body). OnExit 0x10ba890 clears the override. HeroMoverManager vf15 0x10b9ff0
SelectHeroBodySize runs every frame from 0x10bc340 after the states and applies the override's size (vf16
SetBodySize), every frame of the reaction (dev/hitref-trav2 6379..6414).

## TransitionWallFlop 0x112cdc0 (TM vf208) and HeroStateWallFlop (0xb24bc50, 0x148) / Local (0xb24bd40, 0x158)

TransitionWallFlop: mover touched a wall (contact normal |y| <= 0.3), horizontal move into it (dot <= -0.5) at
>= 5 m/s. Request (0x48): contact x, z at TM +0x714 height, normal, attacker handle, the reaction's c6.

Processor OnEnter 0x133ea40: React_WallHit_Hero (0x23d87c8d) with kDirection North when facing into the wall, else
South; flop time = AnimScaleTranslationOffEvent (0xa2db0e32) time, else half the clip; approach speed max(mover
horizontal speed, 20); facing rates Mover_SetF5c8(-8, -15, 4 pi); HeroWallGraspStartEvent effect at the chest point;
HeroMacroState 0x20000000; a self damage packet (kKinetic, amount c6) when c6 >= 0. Batch 0x133f2a0 (via 0x133f0a0,
dt x proc +0x18): onto contact + 0.4 normal at the approach speed until the flop time, then off the wall at 4.5 m/s
slowing at 20 m/s^2; HeroState_Move with the facing; the wall feet lift 0.2 x normal. Driver OnEnter 0x133f5b0:
camera shake ShakeWebRushLandWall (HeroCameraConfig +0x1b8, "Wall Flop Impact", stopPrev 1, flag 0), wall hunter
wanted = -normal. vf12 0x133f7a0: once the clip ends, TransitionFall with the velocity's normal part clamped to
2..3 m/s. OnExit 0x133f760: the hunter's wanted cleared.
