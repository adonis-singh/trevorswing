# claude-wam-targets log

Owner: claude-wam-targets (Claude), worktree data/worktrees/claude-wam-targets, scratch data/scratch/claude-wam-targets.
Workstream: the target side of the WAM attack pick (HeroWAMTargetPicker, 0xfc8320, 0xfc97e0) for claude-wam.

## Handoff

- Works: port/wamtarget (msm2/wam_target.h): TargetPick 0xfc8320 for types 1 / 5 / 8 and type 0 in the air, the air /
  swing kick / perch selections, fill, pick, score, stick update, context target 0xfc97e0, over a host World.
  `wamtarget_oracle` (1M cases default, 0 mismatches; 4M over seeds 1-4, 0) and `wamtarget_replay` on dev/wamtgt-3
  (42 picks, 283 checks, 0 mismatches). docs/re/wam-targets.md.
- Not done: type 0 on the ground (0xfb0580 / 0xfb0020 / 0xfb7f70), kind 6 (0xfaded0 / 0xfb56d0), the vault pick
  0xfada70; a reproducible enemy test set (the hunter base's AI diverges between runs).
- No game, lock or unit held.
- References: save data/saves/peter_motorpool; sessions dev/wamtgt-1, dev/wamtgt-live2, dev/wamtgt-2 (video),
  dev/wamtgt-3 (replay spec data/scratch/claude-wam-targets/take/rp.spec); live driver data/scratch/claude-wam-targets/
  fight.py (closed loop on the take's own rec.bin, tail.py).

## 10-06 06:30 References, RE, port, tests

- Enemies: open-world crimes are random (Hunter Spying had rooftop hunters; Tanker Strike / Arson are fires) and do not
  survive a load. The hunter bases replay from Missions > Hunter Bases; peter_motorpool is a manual save on the
  Motorpool's start perch. A pad made from the live take's recorded pad states (game ms per line) does not reproduce:
  dev/wamtgt-2 kicked a mounted gun instead of the roof hunter and Peter was shot dead. No test set json.
- Contact sheets (looked at): data/scratch/claude-wam-targets/sheet_wamtgt2_kick.jpg, sheet_wamtgt2_kick2.jpg: Peter
  in the air over the overgrown courtyard, hunters and a beast below, the kick into a mounted gun beside a jeep
  (4097-4128), then he is hit and flung (4150-4200).
- Targeting types seen: air melee type 1 kind 1 (0xfaf920), swing kick type 1 kind 3 (0xfb1a70), on the ground type 0
  (0xfb0580 / 0xfb0020), perch type 5 (0xfb12f0). The swing kick with a target: TweakSync mode 0, the hunter aimed at
  the target (0xf3d8f0), damage 0x10b7ff0 16 frames later (wamtgt-3 11382 / 11400, 11848 / 11864).
- Static map (subagent notes data/scratch/claude-wam-targets/re_notes.md) checked function by function with the
  oracle; NaN branches follow the instructions (vcomiss / jbe, vucomiss / jne: a NaN component counts as zero).
  MSM2 leaves the filter's +0xc4 (ground reach switch) uninitialized in these selections: the port takes 0.
- Picker +0x5c / +0x68 bit 0 are written every frame by 0xfb7c80 (the attack picker update 0xfcb280): UpdateStick.
- Mutants (data/scratch/claude-wam-targets/mutate.py): 17 of 18 caught, the survivor equivalent.

## 10-06 07:30 Target lists, graph, vault pick; hunter values (for claude-wam)

- Ported 0xfb2930 / 0xfb3600 / 0xfb31c0 (TargetList1/2/3), 0xfddd50 (TargetGraph = TargetInfo::graph) and the vault
  pick 0xfada70 (VaultPick, World::RangedTargets, MeleeConfig::vault). wamtarget_oracle seeds 1-6: 6,000,000 cases,
  0 mismatches. Mutants: 24 of 26 caught at 100k cases; the unrolled max order of 0xfb2930 (MSM2's loop is unrolled
  by 4 and those blocks take max(|z|, |y|)) is caught by seed 4 at 1M (a NaN z with x = 0), the aim-actor one is
  equivalent.
- dev/wamtgt-4 (tg.spec): the lists, 0xfbe9c0 and 0x69a3d0 were never called; the values MSM2's hunters answer are in
  docs/re/wam-targets.md (scripts values*.py in scratch).
