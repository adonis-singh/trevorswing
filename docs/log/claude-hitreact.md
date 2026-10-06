# claude-hitreact: MSM2 hit reactions on Trevor (Phase 1 step 3, Trevor's side)

While Trevor is in MSM2 mode (unarmed, hosted, frozen to GTA), a hit from GTA becomes an MSM2 DamagePacket, and
MSM2's own hit-reaction code chooses and plays the reaction. GTA keeps the health: GTA applies its own damage to
the ped, and a lethal hit hands the ped back to GTA, which plays its death.

RE notes: docs/re/hit-react.md. Videos: Mac ~/Desktop/trevorswing-videos/hit-reactions/.

## What runs

- port (exe oracles, 0 mismatches each):
  - HeroHealth bookkeeping: knockback immunity 0xee4c00, stagger meter 0xee5460, TimeSinceHit 0xee6260
    (tests/state/hit_react_health_oracle.cpp, 200k x 3).
  - TransitionHitReact 0x1115bc0 (hit_react_transition_oracle, 200k).
  - HeroStateHitReact / HeroStateReactRecover (hit_react_state_oracle).
  - HeroStateAirHitReact / Local overrides (air_hit_react_oracle, 100k x 13 functions).
  - TransitionWallFlop 0x112cdc0 (wall_flop_oracle, 1M).
  - HeroStateWallFlop / Local: processor OnEnter, OnExit, batch; driver OnEnter, CheckTransitions, OnExit
    (wall_flop_state_oracle, 200k x 6).
  - The air reaction's flight: vf41 with its vf56 0x12c1440 (base AirDisplacement along +0x3ac, magnitude 1),
    vf57 and vf58 (AirMotionHitReact). vf56 is a 10-instruction thunk; vf57 / vf58 are in the AHR oracle. vf41
    itself has no AHR replay (state_air_motion lists AirHitReact as unported; dev/hitref-ahr was not recorded with
    the air motion spec).
- host (gta/plugin/src/msm2host):
  - GTA side (herohit.cpp `HeroHits`): every frame, the ped's health + armour loss since the last frame, the weapon
    kind (HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, 0, 1) melee, (ped, 0, 2) any weapon; GET_WEAPONTYPE_GROUP 0xB7BBD827
    sniper), the damager (HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY over peds within 150 m and vehicles), the explosion
    centre (IS_EXPLOSION_IN_AREA bisection); then CLEAR_ENTITY_LAST_DAMAGE_ENTITY / CLEAR_PED_LAST_WEAPON_DAMAGE.
  - Vehicles: GTA stops a car dead against the frozen ped and applies no damage at all. The host detects the
    contact itself (vehicle bounding box within 0.45 m of the ped, previous-frame closing speed >= 2 m/s) and
    applies GTA's own damage for that speed with APPLY_DAMAGE_TO_PED (WEAPON_RAMMED_BY_CAR), from a calibration
    of GTA's damage on the unhosted Trevor (blista on Legion Square's road, gta5): 3.6 m/s 0, 5.2 m/s 1, 6.6 m/s 27,
    7.7 m/s 41, 9.6 m/s 44, 11.6 m/s 35, 13.6 m/s 41, 17.6 m/s 87; linear between points, last slope above.
  - MSM2 side (ported.cpp): `hitRecord` builds the packet, runs HeroHealth's immunity and stagger, records it;
    `hitReactCheck` runs TransitionHitReact before the state's checks every frame (as HTM vf263 does). Its
    HeroStateHitReact / HeroStateReactRecover run as ground states (ground.cpp); HeroStateAirHitReact runs in the
    air driver (air.cpp: its check prefix, landing vf28 into ReactRecover or JumpLandIdle, flight motion, rate
    floors); HeroStateWallFlop runs as Move::WallFlop and falls when its clip ends.
  - Reaction entry from every hosted state (round 2): when TransitionHitReact requests HeroStateAirHitReact or
    HeroStateHitReact, the current state leaves through its own OnExits first (`hitLeave`: new leave() on the web
    zip, wings, point launch, perch, sprint mount, scaled ledge, ledge vault, slingshot, vault dismount, wall crawl,
    wall run and its sub-states; the swing kick, pivot and ledge crest exits; the air driver's dive, air trick,
    over-ledge, dismount and air melee states leave inside the air reaction's entry). On a wall (macro 0x14000) the
    request is the crawl's release, TM vf180 0x1126250 TransitionWallCrawlToFall(1, 0, 0), into
    HeroStateWallCrawlToFall. Where MSM2 declines (the wall run, see below) the host declines the same way. Each
    hero_hit event carries TransitionHitReact's inputs and answer (f7d0, f801, l7c0 = TM +0x7c0, gap, f6e0, up_vy,
    cooldowns, taken air / ground / release).
  - The air reaction's body size (round 2): its processor OnEnter 0x10bb290 sets HeroMoverManager's body-size
    override (+0xe9f, size +0xe48 = 0x107c610 mode 7 kAirHitReact: bottom 1.06, top 1.3, radius 0.6; the default
    body is 0.86 / 1.3 / 0.4) and OnExit 0x10ba890 clears it; the per-frame selection vf15 0x10b9ff0
    (SelectHeroBodySize -> vf16 SetBodySize) runs while it is set and on the frame it clears, as MSM2 applies the
    size every frame of the reaction (dev/hitref-trav2 6379..6414). Tuning data/gta/tuning/herobody.tshb from
    dev/hitref-body (gta/plugin/tools/herobody_tuning.py).
- tuning: data/gta/tuning/hitreact.tshr (HeroReactConfig, ConsecutiveHitTime 1.0, stagger threshold 100, from
  dev/hitref-cfg: gta/plugin/tools/hitreact_tuning.py); data/gta/tuning/airhitreact.tsahr (the AHR jump kind:
  driver, transition data, configs, processor, from dev/hitref-ahr: gta/plugin/tools/airhitreact_tuning.py).
- GTA's own reactions while hosted: the ped is frozen (FREEZE_ENTITY_POSITION) with ragdoll off, so GTA plays no
  stagger, flinch or ragdoll; checked on every take (contact sheets, the `ragdoll` column 0 throughout).

## GTA hit -> MSM2 packet (the design)

MSM2's enemy data (data/msm2/configs, dev/hitref-* recordings) gives the levels:

| GTA hit (signal)                         | Type / Category  | KnockbackLevel     | KnockbackAmount | MSM2 source                       |
|------------------------------------------|------------------|--------------------|-----------------|-----------------------------------|
| melee (weapon kind 1)                    | 1 kMelee         | 3 kKnockback       | -1              | hunter punch (hitref-4, -6)       |
| bullet, not sniper (weapon kind 2)       | 2 kBullet        | 1 kTwitch          | 15              | rifle bullets (hitref-4)          |
| sniper (weapon group 0xB7BBD827)         | 2 kBullet        | 5 kKnockdown       | 15              | sniper (hitref-2, -5)             |
| explosion (a blast within 12 m in the    | 4 kExplosion     | 5 kKnockdown       | 35              | rocket_fisk_enemy_weapon blast    |
| last 20 frames, or weapon EXPLOSION)     |                  |                    |                 |                                   |
| fire                                     | 3 kFire          | 1 kTwitch          | 15              | as bullets                        |
| vehicle, closing < 6 m/s                 | 7 kKinetic       | 3 kKnockback       | 0               | (no MSM2 car hits)                |
| vehicle, closing >= 6 m/s                | 7 kKinetic       | 5 kKnockdown       | 0               | (no MSM2 car hits)                |
| other                                    | 6 kScript        | 0 kNone            | 0               |                                   |

Amount = GTA's health + armour loss. The attacker is the damager entity (its position gives the hit direction);
explosions have no attacker in TransitionHitReact's type mask, so their direction is HitDirection from the
explosion centre. Twitches in the air do nothing (TransitionHitReact needs level >= 3 in the air), as in MSM2;
seven bullets within ConsecutiveHitTime (1 s) reach the stagger threshold and play a knockback.

## GTA results (gta5b, plugin 1554cc4fe, bake from main 9f3d55a0b, takes in data/scratch/claude-hitreact/gta2)

| take          | what happened                                                                                      |
|---------------|----------------------------------------------------------------------------------------------------|
| melee         | Lost biker punches: hit_react (React_Knockback, pushed away from the attacker) -> idle, twice      |
| cop           | pistol from 10 m: twitches (no state change)                                                       |
| copjump       | pistol while jumping: twitches in the air (no state change); stagger -> hit_react on the ground x2 |
| carslow       | blista at 3.3 m/s: hit_react (React_Knockback), GTA damage 0                                       |
| carfast       | blista at 11.6 m/s: hit_react (React_Knockdown) -> react_recover -> idle, GTA damage 35            |
| sniperjump    | sniper (cop, 12 m): hit_react (React_Knockdown) -> react_recover, repeated                         |
| sniperswing   | sniper hit mid swing: swing -> air_hit_react -> react_recover -> run (no GTA ragdoll, MSM2 poses)   |
| smgswing      | SMG while swinging: twitches only, the swing went on                                               |
| wallflop      | sniper hits in the air, 3 m in front of a wall: air_hit_react -> wall_flop (React_WallHit_Hero)    |
|               | -> fall -> jump_land_idle, six times in one take                                                    |
| explosion5    | EXPLODE_VEHICLE 5 m away: lethal; the host hands the ped to GTA (last_exit=dead), GTA's death     |
| explosion     | EXPLODE_VEHICLE 7 m away: no damage, no reaction                                                   |

Explosions (round 1): EXPLODE_VEHICLE's blast is lethal within 5.4 m and harmless from 5.5 m (hosted and
unhosted). Round 2 below has the non-lethal explosion.

## Round 2: hits in every traversal state, the wall run, a non-lethal explosion, the body size

GTA takes on gta5b / gta5 in data/scratch/claude-hitreact/gta3..gta15 (hitgta.py scenarios), MSM2 takes
dev/hitref-trav, dev/hitref-trav2, dev/hitref-wallrun (explore.spec: every HeroHealth packet, TransitionHitReact's
inputs and answer, the hero's state requests). In dev/hitref-wallrun every non-lethal level >= 3 packet the
hunters landed was taken: BeamMove 8566 and BeamIdle 15704 (perch) and Swing 11110 -> AirHitReact; AlertedIdle,
Run, JumpLandIdle, SprintMount 18838 (HeavyKnockdown), MeleeSynced 23492 -> HitReact. The five sniper packets it
did not react to were lethal (amount 105: HeroStateDeath), one of them in a web zip (11569).

What MSM2 does per state, what the host does, and the evidence:

| state (host name)          | f7d0 macro    | MSM2's answer to a level >= 3 hit                     | GTA evidence (take frame)                     |
|----------------------------|---------------|--------------------------------------------------------|-----------------------------------------------|
| perch (beam_idle, beam_*)  | 0x180002      | air: HeroStateAirHitReact (bit 20 forces level 5)      | perchsniper 3905, 10499; MSM2 hitref-wallrun 8566 (BeamMove), 15704 (BeamIdle) |
| web zip (zip)              | 0x2000        | air: AirHitReact                                       | zipsniper 5929                                |
| glide (glide)              | 0x10000000    | air: AirHitReact (the wings' exit, WingsStateExit Jump)| glidesniper 7802                              |
| wall crawl Idle/Move/Corner (wall_crawl) | 0x4000 | the crawl's release: TM vf180 TransitionWallCrawlToFall(1, 0, 0) -> HeroStateWallCrawlToFall, then fall | wallwalksniper 4194, 4289, 4378, 4858 |
| wall crawl other sub-states| 0 / lock 1    | declined while HeroAbilityLock 1 is held (crawl enter, from / to wall run) | wallwalksniper (taken=0)            |
| wall run (wall_run)        | 4             | declined: the wall run's OnEnter holds HeroAbilityLock 1 (TM +0x7c0 bit 1) | gta14 bulletwallrun 4978, 5007; gta15 7446, 7475 (taken=0, l7c0=2) |
| swing, swing release, jump, fall | 0x20 ...| air: AirHitReact                                       | sniperswing, sniperjump (round 1)             |
| air trick, over-ledge, air melee, air dodge | 0x20 / 0x2020 | air: AirHitReact                       | offline fuzz (below)                          |
| sprint mount, synced melee | 0             | ground: HeroStateHitReact                              | MSM2 hitref-wallrun 18838 (SprintMount), 23492 (MeleeSynced) |
| dodge to wall              | 0x20000       | air: AirHitReact                                       | offline fuzz                                  |
| wall flop                  | 0x20000000    | air: AirHitReact                                       | offline fuzz                                  |

The wall run: no MSM2 take has a packet that lands during a wall run (dev/hitref-wallrun: 3 rounds near the
hunters, 7 wall runs, 34 packets, none in a wall run; a second take driven at a wall near the hunters found no
fight and no wall run and was deleted). The decline is MSM2's
code: the wall run states' base OnEnter 0x1414180 takes HeroAbilityLock [cache+0x60] vf10 0x33cf040(1, 3, 0) (a
counted lock, index 1, set 3) and OnExit 0x1422f60 releases it (vf11 (1, 3)); the HTM input update copies the lock
mask into TM +0x7c0, and TransitionHitReact returns false with TM +0x7c0 bit 1 set before it looks at the
level. The GTA takes bulletwallrun (gta14, gta15) show it on the host running that code: two sniper rounds
(SHOOT_SINGLE_BULLET_BETWEEN_COORDS from 5 m, owner a cop holding a sniper rifle) during a wall run, both
taken=0 with TM +0x7c0 = 2 (lock 1), the wall run goes on; in gta14, 6 frames later the wall run's top mount ends it (lock released) while the second
hit is still inside TransitionHitReact's 0.1 s TimeSinceHit window, and that hit plays an AirHitReact from the
sprint mount. Round 1's "sniper hit during a wall run, no reaction" was an SMG twitch (level 1).

HostRun's processor OnEnter release of HeroAbilityLock (1, 3) (run_proc.cpp `env.AbilityUnlock()`, MSM2's
vf+0x58(1, 3)) was a no-op stand-in; it runs now (1d908f2c5), so a lock 1 that a wall run or crawl state
leaves behind no longer makes later states decline hits (Idle and HitReact already released it).

Non-lethal explosion: a ped's thrown grenade. TASK_THROW_PROJECTILE with WEAPON_GRENADE (0x93E220BD) at a point
2.5 m in front of Trevor deals 157 to 165 damage (non-lethal at 200 health + 100 armour). HeroHits classifies it as
an explosion (the blast is tracked every frame within 12 m; GTA lists a blast in IS_EXPLOSION_IN_AREA for only one
or two frames, and ADD_EXPLOSION blasts report no weapon), so the packet is kExplosion / kKnockdown 5 / 35 with
no attacker in the type mask and HitDirection from the blast centre: grenade (gta11 6069, 6703, 7315: idle ->
hit_react React_Knockdown -> react_recover) and grenadejump (gta11 9244: jump -> air_hit_react). ADD_EXPLOSION /
ADD_OWNED_EXPLOSION (types 0, 2, 7, damage scales 0.01 to 1) and EXPLODE_VEHICLE stay binary on Trevor, hosted
and unhosted: lethal within about 5.4 m, nothing beyond (expgrid, expgrid2, expcal). A sniper bullet within 30 m
of an older blast was first taken as an explosion (snipewallrun 10206); the reach is 12 m now.

Offline sweeps (tse_game TSE_HITS_EVERY=N: sniper knockdown, punch knockback, explosion knockdown, pistol twitch
in turn through Traversal::hit; TSE_HITS_LOG one line per hit). The first sweeps (every 37 frames, 300 scripts)
found the throws fixed in round 2: the crawl release's dangling frame, a reaction on the mode's first frame, the
roll's web zip type, the below-all sweep radius under the 0.6 m air reaction body. The last sweeps (every 211
frames, freeplay_fuzz seeds 9800+ downtown x120 and 9950+ world x24, 1290 hits) have no hit throw. Per state
(taken air / ground / crawl release, declined): perch not reached offline (GTA takes above); zip 22 air, 2 ground,
4 declined; glide 18 air, 6 declined; wall crawl 28 release, 5 air, 1 ground, 11 declined under lock 1, 5
declined; wall run 30 declined, all under lock 1; air dive 3 air, 1 declined; air trick 1 air, 1
declined; air melee 7 air; over-ledge 8 air, 1 declined; scaled ledge 2 air; sprint mount 3 air, 1 ground; synced
melee 11 ground, 4 declined; dodge to wall, air dodge, traversal dodge, swing, swing jump, jump, fall: air (or
ground where TransitionHitReact's air test fails). All 260 declines outside lock 1 are the pistol twitches (every
fourth hit, level 1: no reaction in the air, no ground animation). Not reached by any sweep or take: ledge
vault, vault dismount, ledge crest, slingshot, point launch, pivot dismount, swing kick (each has its leave() and
the hit path above; untested).

Play builds: no hit throws. The only aborts in the sweeps are the standalone's own hand-offs (water entry, below
all geometry), which the plugin answers by handing the ped to GTA.

## Videos (Mac ~/Desktop/trevorswing-videos/hit-reactions/)

- gta_*.mp4: each take whole, GTA only (melee_punches, cop_pistol, cop_pistol_jumping, car_slow, car_fast,
  sniper_jumping, sniper_while_swinging, smg_while_swinging, wall_flop, explosion_lethal).
- sbs_*.mp4 (and *_quarter_speed.mp4): MSM2 recording (left) and the GTA take (right), cut 0.6 s before the hit:
  melee_knockback (hitref-6 3843 | melee), sniper_knockdown (hitref-5 4393 | sniperjump), air_knockdown
  (hitref-2 5895 | sniperswing), car_knockdown (hitref-5 4393 | carfast; MSM2 has no car hits, same level).
  The MSM2 melee reference is cut short by a sniper hit 17 frames later in that recording. No MSM2 recording has a
  wall flop or a car hit, so those are GTA only. The MSM2 videos are variable-rate: cuts use each frame's pts.
- Round 2 (data/scratch/claude-hitreact/clips2.py), GTA cuts around the hit: gta_perch_sniper (gta5 10499),
  gta_zip_sniper (gta4 5929), gta_glide_sniper (gta4 7802), gta_wall_crawl_sniper (gta4 4194: three releases),
  gta_grenade_knockdown (gta11 6069), gta_grenade_jumping (gta11 9244), gta_wall_run_sniper_ignored (gta14 4978).
  Side-by-sides: sbs_grenade_knockdown (hitref-5 4393 | grenade 6069), sbs_grenade_air (hitref-2 5895 |
  grenadejump 9244), sbs_zip_air (hitref-2 5895 | zipsniper 5929), each with a quarter-speed copy. No MSM2
  recording has a non-lethal hit in a zip, glide or crawl (the zip hit in dev/hitref-wallrun 11569 was lethal),
  so their MSM2 side is the same-level air reaction.

## Not done / open

- No MSM2 take has Peter hit during a wall run, a zip, a glide or a wall crawl (the hunters' fire did not land
  there in four takes); those outcomes rest on the code (above) and the GTA takes of the host running it.
- HeroStateWallFlop's self damage packet (amount c6) is not recorded into HeroHealth (c6 is 0 from GTA hits).
- The GTA camera clips into the wall during the wall flop (camera, not the reaction).
- The standalone's collision (data/engine/cache) has no Maze Bank tower: a 36 x 9 m hole with nothing under it
  (x -92..-56, y -821..-812, tse_ray). Hit sweeps at mazebank_plaza end there in below-all hand-offs (freeplay_fuzz
  9462 after an air reaction; 9 of 10 below-all ends in seeds 9800+ are plain jumps and falls into it). Not a hit
  reaction issue; not checked whether the plugin's GTA world has the same gap.
