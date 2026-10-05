# HeroAbilityLock: the move-ability locks held from load (MSM2 v1.131.0.0)

HeroAbilityLock ([cache+0x60], IndexLockComponent, vtable 0x5418c38): add vf10 0x33cf040, release vf11 0x33cf200, mask
0x33cf900 (copied to TM +0x7c0..+0x7cf by the HTM input update), IsLocked vf14 0x33cf2b0. Port:
`port/abilitylock/lock.cpp`, spec `harness/hook/specs/testset/ability_lock.spec`.

## Set-0 locks present from load

Every recorded session holds set-0 counted locks from load (TM +0x7c4 = 0x08000200 for both heroes):
Peter 41 59 64 71 73 78 80 81, Miles 41 59 70 73 78 80 81 (first al_mask lock dump of every testset.1004-0159
session, count 1 each). They are the moves the hero's character does not have.

Captured in `data/recordings/dev/claude_locks_load` (spec `harness/hook/specs/ability_lock_source.spec`, `--from-load`,
save peter_tower, raw stack dumps unwound against the call sites):

    al_add 0x33cf040 (lock, index, set 0, time 0)
      <- 0x33d00af  IndexLock_AddMask 0x33d0010 (lock, mask, 4 words, set 0, invert 0)
      <- 0x106b83c  HeroAbilityLock_ApplyMoves 0x106b710 (actor, mask)
      <- 0x106a28f  HeroCharacterManager_ApplyCharacter 0x106a110 (hcm)
      <- 0x2cf2f6f (0x2cf2b70) <- 0x15d76f0 (0x15d76a0) <- 0x3092c71 (0x3092bb0): component setup at hero spawn

It ran twice during the load (frames 86 and 484 of the recording, two lock objects 0x2608c740 and 0x2627bb40: the
hero actor is created twice), each adding 41 59 64 71 73 78 80 81. At frame 549 ToggleHeroMovesAction vf10 0x117d9b0
(a script node, pin 0x518ca14f = reset) runs the same apply again on the gameplay lock: 0x1069520(HCM) + 0x170 ->
0x1068b10 -> 0x106b710, ret 0x117daa7; set 0 is not counted (vf19 0x33cf4c0: only set 2 counts), so the repeat leaves
count 1. No other set-0 add happened.

## The source: HeroCharacterData.CharacterOptions.Abilities.MoveAbilities

0x106a110 takes the character's HeroCharacterData (0x1ee77f0([hcm+0x90], [hcm+0x98]): list entry of 0x2a0 bytes) and
passes +0x170 = CharacterOptions (+0x148) . Abilities (+0x8) . MoveAbilities (+0x20) to:

- 0x1068b10(abilities, out): clears out (0x33cf7b0) and sets lock indices (0x33cf5f0) for each nonzero bool of
  HeroMoveAbilities (+0x20 Run .. +0x59 UseFaceGadget, reflection 0x9ac0700). 63 tests; some moves set two indices
  (Shoot 0x13 and 0x2d; DodgeOnGround / DodgeInAir / DodgeToWall also 0xa, DodgeInAir 0xd and 0xe). TargetMarking
  (+0x53) sets none. Table in `port/abilitylock/moves.cpp`.
- 0x106b710(actor, mask): the lockable set L = the 59 indices at .rdata 0x54299f0 (0x33cf610, built once into .data
  0xb21ffb0 under a thread-safe static guard); 0x33d0330(lock, mask & L, 4, 0, 0) releases those in set 0, then
  0x33d0010(lock, ~mask & L, 4, 0, 0) adds a set-0 counted lock (vf10 time 0) for the rest, both in index order.
  The rest of the function (from 0x106b83c) is not the lock: it sends StatusEffectTrackerEMPDisableEvent when
  index 19 (Shoot) is in the added mask, else EMPEnableEvent, and it sets the HeroMoverManager run control mode 0x10bb370
  ([cache+0xf0], CharacterOptions.DefaultRunControlMode (+0x88), 4 instead of 1 when index 21 (Sprint) is locked).

The data is static config: `configs/hero/hero_characterlistconfig.config` (HeroCharacterConfig) CharacterList. The
runtime entry for Peter is the one named "Spider-Man" (CharacterName read in the capture; its 58 bools are the config's
values with omitted fields false, byte for byte). Miles' locks are exactly those of "MilesMoralesHero" (DistractionLure
and RageMode false, RemoteHack, Crawl, RedirectDamage, DiveDodgeRoll, WallCrawlSplineFire omitted). The config also
names Roll, RollLong, RollShort, SuitPower, WebPounce, ZipJump, VenomPowers, which have no HeroMoveAbilities field in
this build (+0x5a..+0x5f stay 0 at runtime). The lock indices by move:

| lock | move | | lock | move |
|---|---|---|---|---|
| 41 | RemoteHack | | 73 | Crawl (TM +0x7c8 bit 9: wall crawl refuses with +0x7c0 bit 30) |
| 59 | DistractionLure | | 78 | RedirectDamage |
| 64 | Invisibility | | 80 | DiveDodgeRoll |
| 70 | RageMode | | 81 | WallCrawlSplineFire |
| 71 | MegaVenomBlast | | | |

Nothing here is save or story state: the character entry is fixed per hero and the lockable list is in .rdata.

## Host

`msm2::abilitylock::LoadCharacterMoves` reads the entry from the player's install, `MovesMask` (0x1068b10) and
`ApplyMoves` (0x106b710's lock part) apply it; the GTA host's Ported constructor runs them on its lock, as the hero's
spawn does. Oracle `hero_moves_oracle` (tests/abilitylock/moves_oracle.cpp) runs the originals against them.
Not hosted: 0x106b710's EMP events and run control mode, 0x106a110's other character setup.
