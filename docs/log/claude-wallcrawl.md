# claude-wallcrawl: wall crawl and HeroStateScaledAnimToLedge to "ported (tests verified; Feel pending)"

## Handoff

- Worktree data/worktrees/claude-wallcrawl, branch claude-wallcrawl. No game lock held.
- Done: HeroStateWallCrawlPerch + PerchLocal + TM +0x570/+0x590 + WallCrawlPerchClearanceChecker ported with the exe
  oracle `wallcrawl_perch_oracle` (port/wallcrawl/perch.cpp, msm2/wallcrawl_perch.h).
- Perch port merged (c59b149e5). Perch hosted (HostWallCrawl State::Perch; wallcrawl_host 53/53).
- Open on Perch: the jumps off it (+0x2d8 / +0x2e0, jump type 0x19) need an AirTuning kind 0x19 (airtuning.py from
  testset/swing_hang frame 2124 + HeroTraversalConfig's type 0x19 configs; air.h/air.cpp are claude-answers' area).

## Log

### 10-05 Perch
- Found what kept the row partial: crawl Idle's TM +0x570 0x11257f0 -> +0x590 0x1125d20 requests
  HeroStateWallCrawlPerch after 8 s idle on any wall (.data 0x99e8374 = 1, 0x99e8370 = 8.0). swing_hang shows it:
  Idle at frame 1892 (62.80 s), Perch at 2084 (70.82 s), Jump on A at 2124. The doc had only the stealth prompt
  route. ToZip is requested only from the tunnel slot +0x450 (no WebTunnel actors in LS): unreachable.
- Ported Perch shared (OnEnter 0x13ef880, setup 0x13f04c0, feet 0x13f00a0, batch A 0x13f10c0, batch B, pre-update
  0x13f0f30, done 0x13f0030, OnExit 0x13efbc0), PerchLocal (OnEnter 0x13f19f0, CheckTransitions 0x13f2080, batch A
  0x13f27d0 + aim 0x13f2de0, batch B 0x13f28c0, camera callback 0x13f2bd0, line 0x13f2d80, OnExit 0x13f2670),
  +0x570 (with 0x1137db0), +0x590 (request 0x13efea0 / 0x13db530) and the clearance checker 0x13f1700.
- wallcrawl_perch_oracle (seed 7): 100,000 state cases / 800,572 steps and 100,000 transition cases, 0 mismatches;
  mutations 20/25 (5 equivalent). util.h now holds the request fill 0x13db530 (Fill) and RotRows that
  transitions.cpp and corner.cpp had as copies; BaseLocal +0x1e0 named (f1e0, 1.0 from the ctor).

### 10-05 Perch hosted
- HostWallCrawl State::Perch with PerchW / PerchTransW / ClearanceW; Idle and Move's TM +0x570 run the port.
  ZipState::WallCrawlPerch added (zip.h/zip.cpp/ported.cpp one line each). wallcrawl_host perch run: Idle at 74,
  Perch at 315 (8.03 s), 67 Perch frames 0 off the face, stick up at 375 -> Enter at 382 -> climb to y 29.2; 53/53.
- PerchSharedMessage (0x13da300 -> 0x13da520) ported and in the oracle (100,000 cases, 0 mismatches).
