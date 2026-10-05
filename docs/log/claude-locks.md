# claude-locks: source of the HeroAbilityLock set-0 locks held from load

## Handoff

Done. No lock held, no game running. Nothing half done; see the last entry for the merge.

## 2026-10-05 03:10: captured, located, ported

- Dev spec `harness/hook/specs/ability_lock_source.spec` (additive; no testset spec changed): al_add 0x33cf040 with raw
  stack 0x400, a callers-filtered copy (ret 0x33d00af) with a DR0 watch on lock 41's set-0 counter, mask add/release
  0x33d0010 / 0x33d0330, HeroCharacterManager apply 0x106a110, moves -> mask 0x1068b10 (abilities bytes, CharacterName,
  post mask), apply 0x106b710, ToggleHeroMovesAction vf10 0x117d9b0. The watch armed after the first wave and saw no
  writes; the stack dumps gave the chain.
- Recording `data/recordings/dev/claude_locks_load` (`msm2.py record ... --from-load`, save peter_tower, 3 s idle pad
  `data/scratch/claude-locks/idle.pad`; 942 frames, 0.2 MB). MSM2 lock taken and released with msm2.py lock/unlock;
  msm2.py stopped its own gamescope.
- Chain: 0x33cf040 <- 0x33d00af (0x33d0010) <- 0x106b83c (0x106b710) <- 0x106a28f (0x106a110) <- 0x2cf2f6f (0x2cf2b70)
  <- 0x15d76f0 <- 0x3092c71, twice during the load (two hero lock objects), then ToggleHeroMovesAction reset (pin
  0x518ca14f, ret 0x117daa7) on the gameplay lock. The mask is HeroCharacterData +0x170 = CharacterOptions.Abilities.
  MoveAbilities of the entry named "Spider-Man" in configs/hero/hero_characterlistconfig.config; locks = lockable list
  (.rdata 0x54299f0) minus the moves the character has. Static config, no save/story state. Details:
  docs/re/ability-lock.md.
- Port: `port/include/msm2/hero_moves.h`, `port/abilitylock/moves.cpp` (MovesMask 0x1068b10, ApplyMoves = 0x106b710's
  lock part), `port/assets/hero_moves.cpp` (LoadCharacterMoves from the install: peter "Spider-Man", miles
  "MilesMoralesHero"). Host: SwingAnim::heroMoveAbilities (GraphSwingAnim loads it, the stand-in throws); Ported's
  constructor applies it to lock_.
- hero_moves_oracle (original 0x1068b10 and 0x106b710 with the real lock vtable, GetHeroPointerCache stubbed, its
  EMP/mover tail jumped over): MovesMask 1,000,000 cases, ApplyMoves 200,000 random lock states, Peter and Miles from
  the install (Peter's bools = the captured runtime bytes; locks = every testset.1004-0159 session's), 0 mismatches.
  Mutations caught 4/4 (one table index, no release loop, one lockable index, Peter's entry name).
- ctest on the worktree build: hero_moves_oracle, air_host, ground_host, perch_takeoff_host, launch_host,
  wallcrawl_host pass.
- Not hosted: 0x106b710's EMP enable/disable event and HeroMoverManager run control mode (0x10bb370), 0x106a110's other
  setup.
- Merged: e65638cc1 -> main 807c52596 (headcheck PASS, clang and mingw plugin).
