# claude-spidersense: GTA's attacks as MSM2's attack warnings (halo, dodge windows, damage filter)

Worktree data/worktrees/claude-spidersense, branch claude-spidersense: 15 commits on main a8c06268b, not merged.

## Handoff

- Goal: while Trevor is hosted (MSM2 mode, fists), GTA's attacks are posted into MSM2's HeroDodgeManager attack
  queue as MSM2's bots post theirs, and MSM2's code runs the windows, dodge decision, damage filter and the
  HeroSpiderSenseManager halo. Port: port/ (MSM2 code, no GTA natives). Host: gta/plugin/src/msm2host.
- Port, with the oracle that checks each group (counts as the commit messages state them):
  - Attack queue (ce3cd3cc7): RegisterAttack 0x108fe30, ops 0x108fb90 / 0x108fbf0, drain 0x1089ba0, AddAttack
    0x10846b0, activation 0x1084570, clear 0x10859b0, description 0x108e640 / finalize 0x108f160 / dodge time
    0x108ed90 / perfect window 0x1087420. tests/state/threat_queue_oracle.cpp, state_threat_queue_oracle:
    "2M checks, 0 mismatches".
  - Attack windows and sense pass (7fb80b526): 0x108b1f0, 0x108ceb0, registered message 0x108a650.
    tests/state/threat_window_oracle.cpp, state_threat_window_oracle: "1.6M checks, 0 mismatches" at that commit.
  - HeroSpiderSenseManager (9cb45821e): 0x10f50a0, 0x10f4b90, 0x10f5110, 0x10f4c10, 0x10f54a0, 0x10f5700, update
    0x10f5a60. tests/state/spider_sense_oracle.cpp, state_spider_sense_oracle: "3.5M checks, 0 mismatches".
  - Dodge reaction, damage filter, beat pass (4f2d3e0a3): 0x1088650, 0x10883f0, 0x1085220, 0x108a2b0, 0x108cb90,
    0x108c620. state_threat_window_oracle: "4.1M checks, 0 mismatches".
  - Counter immunity 0x108a410, hit reset 0x108a5f0, record lookup 0x1087740, dodge time scale 0x108a940 (a0d2107ca):
    state_threat_window_oracle, "(4.1M checks, 0 mismatches)".
  - Spec re/specs/spidersense/threat.spec (491630b87): hooks on 0x108fe30, 0x108fb90, 0x108fbf0, 0x10846b0 and the
    window, dodge and sense functions; dumps the HeroDodgeConfig, the time scale references, settings +0x358, TM +0xb64
    and the sense globals. Its header cites docs/re/spider-sense.md, which is not in this branch.
- Host, per the header comments of threats.h and threat_host.h:
  - Gunmen (armed peds in combat with Trevor, or already tasked, within kReach 120 m; threats.h names gangs, cops
    while wanted, any ped Trevor fought) take MSM2 attack jobs. Each job registers with time to impact -1 (the dodge
    time). Offers are spaced by kOfferDelay 1.5 s, a repost waits 1 s, and a shot is followed by a 1 s cooldown. One
    shot per impact (SET_PED_SHOOTS_AT_COORD) at Trevor's chest, or 1.5 m beside him when the attack was marked
    dodged (threats.cpp).
  - Melee peds: GTA's swing (IS_PED_PERFORMING_MELEE_ACTION, target Trevor, within kMeleeReach 3 m) registers with
    kMeleeImpact 0.45 s; the swing's end unregisters it.
  - Damage filter: a GTA hit from an attacker in MSM2's immune list is not passed to the hero's hit path (Host::tick);
    GtaThreats::filtered restores the health (armour loss stays).
  - Halo: ss_halo on the head bone, with ss_glow behind it while the imminent danger is on (fades over 0.1 s, red over
    0.05 s). Ranged warning: a beam from the shooter's right hand to Trevor's chest, about 0.15 m wide, orange-red in
    the perfect window. Textures: the trevorswing_fx dictionary.
  - Time scale: MSM2's dodge envelope via SET_TIME_SCALE; reset to 1 at mode exit (GtaThreats::end).
  - Wiring: Host::enter / exit call threats_.begin / end; Host::tick calls filtered, threat, frame and apply;
    ported.cpp builds HostThreats and loads threat.tsth; dodge.cpp routes the decision, counter immunity and time
    scale through HostThreats; main.cpp sends takeThreatEvents as "evt threat ..." lines; Host::status shows threats=.
- STAND-INs in this branch (the ones in ported.cpp were already on main):
  - threats.h:12: the ranged job manager. MSM2's JobManagerRangedAttack is not ported; GTA's jobs use FightRing timing.
  - threat_host.h:143: the dodge time scale stands in for MSM2's time scale manager 0x2daf1b0 on key 10 (the
    TimeScaleRampedPrius envelope, run in real time; dodge.cpp ClearDebugValue cuts it when the key goes off).
  - threat_host.cpp:311: AttackerReact; 0x1086c60 answers no direction (a GTA ped has no bot anim graph).
  - threat_host.cpp:347: BeatToThePunch; the hero's melee move against GTA peds is not offered (returns false).
  - Not labelled as a STAND-IN: threats.cpp:16-17 kMeleeImpact 0.45 s, "measured, see the log". No measurement is in
    the branch.
- Throw paths (threats.cpp has none; host.cpp adds none):
  - threat_host.cpp:21, unreached(), std::logic_error. Always thrown by: ComponentHandle :193, HitReactReference :194,
    ShotReference :195, InState :197, HandleObject58 :230, AssetObject :232, Component120 :241, DefaultWindows :240,
    HandleGet / EntityLookup / ActorValue / LayerTime :258-261, ParryPenalty :269, TrackAttacker :274,
    HitReactNotify :309, TimeScaleSet :327, ModifierAllows :332, PacketBegin / Interrupts :350-351, ObjectCount :114,
    EffectParam :95. Conditional: FindEffect :92 (handle nonzero); FindHandleObject :111 (sense) and :227 (dodge env)
    (handle nonzero); OnScreen :221 (target not the hero); Difficulty :236 (attacker not in this frame's actors, or
    category outside 0x11..0x16); PickReaction :256 (record 0x8c bit 3 and 0x88 bit 5 set, kind < 2, int64 at +0x28
    below 0); AttackerPosition :264 and ActorMatrix :335 (attacker not in this frame's actors); SlowMoHint :271
    (manager +0x1d98 bit 1); CreateRangedWarning :303 (a weapon); TimeScaleEnv::Prius :143 (a config reference at an
    offset the tuning file lacks).
  - threat_host.cpp:44: std::runtime_error when threat.tsth cannot be opened (called from ported.cpp:361).
  - threat_host.cpp:73: std::runtime_error for a bad file: magic not TSTH0001, a short read, or HeroDodgeConfig size
    not 0x1410.
  - dodge.cpp:87 (ResolveTarget) and :92 (NotifyTarget): logic_error for a non-null counter target. Other unreached()
    calls in dodge.cpp were already on main.
  - port/state/spider_sense.cpp:103: logic_error when DebugDraw() is nonzero with the halo on (global 0xb22042c). The
    host's SenseEnv::DebugDraw returns 0.
- Data files:
  - data/gta/tuning/threat.tsth, loaded at ported.cpp:361. Made by gta/plugin/tools/threat_tuning.py SESSION OUT.tsth
    from an MSM2 take recorded with re/specs/spidersense/threat.spec, plus MSM2's DifficultyModConfig files under
    data/msm2/configs. The main checkout's data/gta/tuning/ has a threat.tsth; I did not open it.
  - trevorswing_fx.ytd, from gta/plugin/tools/spidersense_fx.py (ycdtool fromxml, A8R8G8B8 256x256, mips to 4x4) into
    data/gta/spidersense/. anim/pack.py (18911ae6f) puts it in the trevorswing cdimage. data/gta/spidersense is not
    present in the worktree or the main checkout, so it has not been built here.
- MSM2 recording dev/spidersense-1, as cited in the commits and comments: registration at frame 3832, warning at 3833,
  halo 3880-3905, red state 3898-3905, time scale ramp 9188-9198. Not opened from this worktree.

## Not known from the branch

- Whether any GTA session was run with this code, and its result. No commit or file records one.
- Whether the user has seen it or accepted it. I did not read swarm/board.md.
- Whether the branch builds, or its oracles still pass, after the rebase onto main a8c06268b on 10-10. The reflog
  shows the rebase finished at 14392d508. The counts above are what the commit messages state; nothing was re-run.
- The source of kMeleeImpact 0.45 s. threats.cpp:16 says "see the log", and this file is that log.
- The FightRing numbers (configs/other/fightring.config) and the recording dev/spidersense-1 were not opened.
- Job caps: threats.h says MaxOnScreenAttackersA1 / MaxOffScreenAttackersA1 follow the difficulty, but threats.cpp:157
  always reads kMaxOnScreen[4] and kMaxOffScreen[4]. Which is intended is not stated.
- Aim timing: threats.h says TASK_AIM_GUN_AT_ENTITY starts "from the job on". threats.cpp:150 tasks each gunman on the
  first frame he is in combat with Trevor, before any job. Not resolved in the branch.
- Whether the halo, ranged warnings and time scale look right in GTA. No commit message says so.

## Behaviour change to review before merging

Per threats.h, while Trevor is hosted the armed peds fighting him no longer fire by GTA's combat AI: the host takes the
gun (TASK_AIM_GUN_AT_ENTITY, no GTA shot) and fires one shot per impact on MSM2's attack-job timing. Per threats.h,
GTA damage from an attacker in MSM2's damage filter (a dodged attack's immunity) is undone before it becomes a hit
packet. AGENTS.md (Death/damage, user agreed 2026-10-06) says health and damage are GTA's, so this needs the user's
decision before merge.

## Commits (newest first)

- 14392d508 10-07 01:46 spidersense_fx.py: bolder halo ticks and rings (MSM2 dev/spidersense-1 3880-3896)
- ebbe670b0 10-07 01:25 GtaThreats: the halo's red state keeps the rings visible over a wider, softer glow; the ranged
- 91e498485 10-07 01:19 HostThreats: the GTA side's posts land in the queue after the drain (MSM2's bots post after th
- 77c4c5c28 10-07 01:11 GtaThreats events on the control channel (evt threat ...): the posts, halo / imminent starts a
- eea5b9235 10-07 01:10 GtaThreats status: the next impact's lead
- 91020912f 10-07 01:10 GtaThreats: a gunman the host tasked stays an attacker (the aim task replaces his combat task)
- 18911ae6f 10-07 01:08 pack.py: trevorswing_fx.ytd (the spider sense halo textures) in the trevorswing cdimage
- bdf9166a5 10-07 01:07 HostThreats: the dodge's full TimeScaleRampedPrius envelope (blend in, hold, blend out in real
- a367003eb 10-07 01:00 Host GTA's attacks as MSM2's attack records: HostThreats (the queue, drain, windows, sense, da
- 491630b87 10-07 00:50 threat.spec: the HeroDodgeConfig dump, its time scale references and parry penalties, the sett
- a0d2107ca 10-07 00:49 Port Start's counter immunity 0x108a410, the hit reset 0x108a5f0, the record lookup 0x1087740
- 4f2d3e0a3 10-07 00:36 Port the dodge reaction per attack 0x1088650 (dodged / accurate / perfect, the dodged message)
- 9cb45821e 10-07 00:24 HeroSpiderSenseManager oracle (0x10f50a0, 0x10f4b90, 0x10f5110, 0x10f4c10, 0x10f54a0, 0x10f570
- 7fb80b526 10-07 00:22 Port MSM2's attack windows 0x108b1f0 (dodge / perfect / parry windows, summary flags, attacker
- ce3cd3cc7 10-07 00:02 Port MSM2's attack queue: RegisterAttack 0x108fe30 / ops 0x108fb90 0x108fbf0, drain 0x1089ba0,
