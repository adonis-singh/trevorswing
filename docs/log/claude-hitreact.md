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
  - Reaction entry from: every ground state, the jump / fall / swing-release / swing-jump / launch states, the
    swing, the synced melee moves (HeroStateMeleeSynced), the dodge onto a wall and the wall flop. From the other
    traversal states (zip, wall run, wall crawl, perch, glide, ledge states, air dive, air trick, over-ledge,
    dismount, air melee windup) the host throws a named logic_error (dev build: abort; play build: hand-back).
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
| explosion (IS_EXPLOSION_IN_AREA)         | 4 kExplosion     | 5 kKnockdown       | 35              | rocket_fisk_enemy_weapon blast    |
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

Explosions: ADD_EXPLOSION, ADD_OWNED_EXPLOSION and SHOOT_SINGLE_BULLET_BETWEEN_COORDS have no effect from the
plugin; EXPLODE_VEHICLE's blast is lethal within 5.4 m and harmless from 5.5 m (hosted and unhosted), so no
non-lethal explosion hit could be produced; the knockdown mapping for it is from MSM2's rocket data. Peds given
grenade launchers or grenades did not fire them.

## Videos (Mac ~/Desktop/trevorswing-videos/hit-reactions/)

- gta_*.mp4: each take whole, GTA only (melee_punches, cop_pistol, cop_pistol_jumping, car_slow, car_fast,
  sniper_jumping, sniper_while_swinging, smg_while_swinging, wall_flop, explosion_lethal).
- sbs_*.mp4 (and *_quarter_speed.mp4): MSM2 recording (left) and the GTA take (right), cut 0.6 s before the hit:
  melee_knockback (hitref-6 3843 | melee), sniper_knockdown (hitref-5 4393 | sniperjump), air_knockdown
  (hitref-2 5895 | sniperswing), car_knockdown (hitref-5 4393 | carfast; MSM2 has no car hits, same level).
  The MSM2 melee reference is cut short by a sniper hit 17 frames later in that recording. No MSM2 recording has a
  wall flop or a car hit, so those are GTA only. The MSM2 videos are variable-rate: cuts use each frame's pts.

## Not done / open

- Hit reactions from the other traversal states (list above) throw.
- The air reaction's body size call 0x10bb290 (AirHitReact processor OnEnter) is a STAND-IN (capsule unchanged).
- HeroStateWallFlop's self damage packet (amount c6) is not recorded into HeroHealth (c6 is 0 from GTA hits).
- A sniper hit during a wall run left the wall run running (TransitionHitReact declined there; no throw).
- The GTA camera clips into the wall during the wall flop (camera, not the reaction).
