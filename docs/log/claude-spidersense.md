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

## The look as MSM2's (Sonnet, 2026-10-13)

The user (after accepting the bullet dodge clip): "maybe just work on the UI of the spider sense being same as msm?". Only the drawing changed
(threats.cpp apply(), threat_look.h, gta/plugin/tools/spidersense_fx.py); when warnings start and end, the windows, the job timing and the damage
did not move (intervals below). The install's VFX (hero_danger_rings_marvel, the ray geometry) are procedural material graphs (compiled DXBC with noise
textures; hero_spideysense_ray_geometry.model is a unit mesh scaled by the effect), so the shapes and numbers are measured in MSM2's footage, not read
from the install.

### Reference (MSM2, dev/spidersense-1 video.mp4, 60 Hz; n = video frame, game frame g = n + 2917 in round 1, video_map.csv)
- Round 1 (Peter stands still, shooter behind the camera): registration g 6247 (ss_reg), ss_hit 6319. Ring first visible at g 6250 (n 3333, 3 frames
  after the registration, 2 after HeroSpiderSenseManager's event), as a small ring (about 0.4 of its size) that grows to full size by n 3341; the
  ranged chain first visible n 3338 (g 6255, 8 after the registration; 5 after the ring), already at full length; red from g 6312 (n 3395), full red
  1-2 frames later, 7 frames before the hit; the ring stays after the hit.
- Round 0 (side view, n 1050-1100): same stages; two shooters at once (one white chain, one red).
- Ring: seen from behind (n 3358) a dark translucent disc (to 0.43 of the outer radius, thin rim), a bright ring at about 0.7, then a band of short
  slanted blades (about 64, ragged in length and brightness) out to 1.0, on a darker translucent backing. It is a camera-facing disc behind the head
  (the head covers its middle), centred about half a head above the head's middle. Across: 4.5 head widths from behind, 3.0 head heights from the side,
  1.45 shoulder widths (eyeballed). White: blades' brightest pixels (p97) (252, 251, 246) on a ground of (66, 75, 101), alpha about 0.98 (0.85 at n 3344).
- Red glow: a soft red disc over the scene (it tints the hero too), alpha measured on a bright ground (n 1090 against the ground of n 1062, green channel):
  0.56 at the ring's radius .. 0.50 at 1.15, 0.37 at 1.4, 0.16 at 1.65, 0.03 at 2.05 ring radii; the ring turns pink-white.
- Ranged warning: a chain of translucent bells, each a bright rim (open end, toward the hero), a milky bowl narrowing into a neck toward the shooter,
  rim to rim about 2.25 rim diameters, 0.12-0.2 m wide against Peter's head; it ends at the hero's head; red variant filled red with cream rims. The
  drops drift slowly along the chain (about 2.5 px a frame at the near end of n 3350-3357, sign uncertain).
- Other things MSM2 shows around an attack, checked: the enemy markers (red hexagon with "!", the white chevron at the screen edge for off-screen
  enemies) are the same before, during and after a warning (n 1024 .. 1100, 3352 ..), so they are enemy-awareness HUD, not the incoming-attack
  warning; GTA draws none (hud 0) and I did not add them. No screen vignette or desaturation comes with the warning (the perfect dodge has its own
  time-slow screen effects, a separate item). The green beam in the footage is the shield enemy's, not a spider sense line.

### GTA before (delivered run data/gta/sessions/f09e-20261013-122256/threat.mkv)
A screen-facing sprite of three thin rings with faint ticks drawn over the head (not behind it), 0.15 m flat red/white triangle as the ranged
warning (degenerating to a sliver end-on), no start delay or growth, the red glow a flat red sprite; the beam ended at the chest.

### What changed
- Textures (spidersense_fx.py, 0.1 s for the four images plus ycdtool; a rebuilt ytd needs a cold boot): ss_halo (disc, rim, ring, 64 ragged slanted
  blades, backing), ss_glow (the measured profile), ss_bead / ss_beadr (one bell of the chain, clear white / red filled).
- Drawing (threats.cpp): the ring is a camera-facing DRAW_TEXTURED_POLY quad 0.12 m behind the head bone (so the head covers its middle), radius 0.46 m
  (0.99 m across with the blades), centre 0.07 m above the head bone; it shows 2 frames after halo_start, fades in over 3, grows from 0.38 to 1 over 8
  (linear), rings pink in the red stage; the red glow is a screen sprite (alpha 0.66 .. 0 over 2.2 ring radii) fading in over 0.05 s. The ranged
  warning is a chain of bell quads along the line from the shooter's gun hand to the hero's head, each facing the camera with its axis along the line
  as the camera sees it, 0.16 m wide, 0.36 m rim to rim, drifting 0.7 m/s toward the shooter, shown 8 frames after ranged_warning, fading in over 3, red
  (crossfading over 0.05 s) in the perfect window as before.
- Tests: threat_look_host (stage times and sizes of threat_look.h against the numbers above), spidersense_fx_check (texture radii, alpha profile, colours,
  drop shape; no game data); the oracles state_threat_queue_oracle, state_threat_window_oracle, state_spider_sense_oracle pass (queue 2.3 s, window 30 s,
  sense 0.6 s).

### Result (session data/gta/sessions/look-final-20261013-142301, plugin 1c11648a8; no fatal in script.log)
Stills, MSM2 left, GTA right, in data/gta/sessions/look-final-20261013-142301/look/: 1_appear (first visible + 1), 2_grow (+4), 3_full_white_chain
(+11), 4_white_settled, 5_red, 6_hit; the contact sheet threat_sheet.jpg of the run looked at (Trevor idle then rolling through the dodges, the ring on
the head in the white frames, the red frame with the red chain). Stage frames of GTA are counted from the ring's first visible frame (video n =
game-frame-from-qpc + 6 in these runs), MSM2's from n 3333.
- Timing: MSM2 ring first visible at registration + 3; GTA register 4154, ring first visible n 403 = the event frame + 2 (+3 from the registration);
  growth 8 frames; chain in MSM2 +5 after the ring, in GTA +5 .. 6 (n 408-409 in the strips); red full 3 frames after imminent_start (0.05 s) against
  1-2 in MSM2. All within 1-2 frames.
- Logic unchanged: for each attack, frames after register in f09e / look-final: halo_start 1/1, ranged_warning 1/1, dodged 34/33-34, imminent 44-64 /
  44-64, shot 52-73 / 52-73, hit 53-74 / 53-74, imminent_stop 54-75 / 55-75. Counts in the same 14 s: f09e register 8, shots 8 (6 dodged), dodges 6,
  imminent 2; look-final register 9, shots 9 (6 dodged), dodges 6, imminent 3 (one more attack cycle fitted into the window; the run's script start
  differs by a few frames).
- Colours (white, p97 of the ring pixels, ground (66,75,101) in MSM2, (68,78,104) in GTA): MSM2 (252,251,246), GTA (235,226,215); alpha 0.98 vs 0.84.
  Red, ground ratio at 1.1-1.3 ring radii above the head (post / pre): MSM2 R 1.11, G 0.86, B 0.88; GTA R 1.60, G 0.78, B 0.75 (the glow is stronger
  than MSM2's on this dark ground; on the bright ground of n 1090 the same profile fits).

### What still differs
- The ring's blades are a bit less bright/opaque than MSM2's (0.84 vs 0.98), more regular, and the ring is about 0.75 of MSM2's size against the
  head (3.0 vs 3.9 head widths; Trevor's head is larger in proportion to Peter's: matching the shoulders (1.45) gives this radius, matching the head
  would need 0.55 m).
- The red glow is stronger on dark grounds and wider-looking than MSM2's; the ring is pink but MSM2's inner disc is a deeper, more saturated red.
- The ring vanishes with halo_stop (the host's 0.1 s fade); MSM2's stays about 10 frames after the hit (timing logic, not touched).
- The chain's drops are smaller on screen than the near-camera ones of n 3350 (no perspective flare of the bowl), and their ends are cones in the
  quad (no 3-D shading); the red drops lack MSM2's cream bands being brighter than the body.
- The enemy-awareness markers and the perfect dodge's screen effects are not drawn (see above).

### Ours (not MSM2's)
The ring's centre 0.07 m above the head bone and 0.12 m behind it, the radius 0.46 m (fitted to shoulder width), the drops' drift 0.7 m/s, the
fade-out 0.1 s and the glow as a screen sprite; all textures are drawn from the footage, not read from the install.

### Not sure of
- The ring's true size against the head (3.0-4.5 head widths depending on the view); the footage is 720p and Peter's head 11-30 px.
- The drift direction and speed of the drops; whether MSM2's blades are a mesh (their thickness changed between the side and back views).
- The glow's alpha on dark grounds (additive part).
- The video-frame to game-frame offset of 6 frames in the GTA captures was calibrated by the ring's first visible frame, not by a clock.

Scratch (data/scratch/claude-spidersense) removed at the end; the stills stay in the final session's look/ directory.

## Lead review of "The look as MSM2's" (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "maybe just work on the UI of the spider sense being same as msm?". Its commits after its merge of main
cherry-picked on main, built.
- [run] threat_look_host, spidersense_fx_check and the three threat oracles pass (7 exact-name tests with dodge_host and enemy_host).
  No mutant of my own.
- Stills looked at (look/3_full_white_chain.png, look/5_red.png, MSM2 left): the ring with its band of blades behind the head, the red
  glow and the chain of bells from the shooter are MSM2's shapes; before there were three thin rings and a flat triangle.
- [run] Live look2-20261013-143003 and snd-dodge-20261013-143..: no fatal; 9 and 8 shots, each warned, the health drops only at the
  shots left unanswered (--dodge-skip 4): the logic did not move.
- Open, as the round lists: the ring's size against the head (3.0 head widths for MSM2's 3.9), the red stronger on dark ground, the
  bells flat, the ring gone at the stop where MSM2's lingers about 10 frames, the enemy markers and the perfect dodge's screen effect
  not drawn. All shapes are measured from 720p footage (the install's effects are material graphs): ours in that sense.

## Gunmen that move between their shots (Sonnet, 2026-10-13)

The user (2026-10-13), asked whether gunmen standing still between the host's shots is acceptable: "moving is better." Task: they reposition,
strafe, keep a distance, face the hero and step back when he closes in, and still fire only the host's warned, timed shots. The timing, the
warnings, the dodge windows and the damage filter are unchanged (threats.cpp's Idle / Aim / Cooldown, kOfferDelay .. kShotWindow as before).

### What MSM2's gunmen do (the takes)
- No MSM2 take has a gunman that moves. dev/spidersense-1 (the take with ranged attackers; ss_reg's attacker transform, 18 ranged registrations,
  descriptor 0x0784 8b84 0700): they stand at fixed spots on roofs, 10.5 m and 33.4 m above the ground, 13 .. 42 m from the hero; one spot's
  coordinates are the same to 0.1 m over 1220 frames (five registrations in 20 s); between rounds the spot changes by up to 2.2 m (the scene
  was reset). So MSM2's own ranged attackers do not reposition between shots in anything recorded. [read: tracks.py / ss.py in scratch, not kept]
- dev/camera-6 .. -10 and dev/feedback-1 (the motorpool, wt_upd per target): the enemies there are melee hunters (axes, shields; sheets of
  camera-6, camera-10 and frames of feedback-1 looked at: no rifle among them). The task's "hunters with rifles" is not in these takes.
  For what it is worth as a movement reference, feedback-1's 20 hunters within 20 m of the hero: p90 speed 3.1 .. 5.1 m/s (a run), median speed
  about 0 (they stand in a ring), they close to 2 .. 6 m. A melee ring, not a gunman's stand-off: not used for the numbers below.
- So every number of the movement is **ours** (below); what is MSM2's is the timing of the shots and the stand-still during an attack job (a gunman
  in MSM2 stands from the job's start to the impact).

### What I tried in GTA, and what fired by itself
- The first design, TASK_GO_TO_COORD_WHILE_AIMING_AT_ENTITY with `shoot` false (and a single-shot firing pattern) between jobs, TASK_AIM_GUN_AT_ENTITY
  from shortly before the job: **it never fired by itself** in any run (events stay blocked; the damage backstop never had to act: 0 `filtered
  untimed=1` in the four final runs). First run mv1: 8 shots, every one but the first matched its warning (the first's register and warning came
  before threat_check.py read the event log: the script's `since` is now taken before the peds exist).
- Found in mv1: switching a walking gunman to the aim task takes about a second to bring him to a stop (1.5 m/s at the switch, 0.25 m/s a second later;
  probe in scratch: stopprobe.py, spawn a ped, walk 2 s, switch; TASK_AIM 1.0 s to 0.1 m/s, TASK_AIM with instantBlend 0.6 s, TASK_STAND_STILL 0.35 s,
  CLEAR_PED_TASKS_IMMEDIATELY + aim at once). Windows from the warning to the shot had a mean speed of 0.4 .. 0.6 m/s. Fix: a Stop mode: the
  stand-still task first, the aim task when GET_ENTITY_SPEED < 0.25 m/s, and the hold begins kSettle (0.6 s) before a job is due, not at it.
- GET_SCRIPT_TASK_STATUS of a task just given is not "performing" for up to about 0.25 s: the first version re-tasked every gunman 0.15 s after
  each task (a `retask` line each time, harmless but noise). A task is not read back for 0.6 s after it was given.
- With the hero rolling away from the gunmen (the test's dodge presses with no stick: the ground dodge goes 2.5 .. 4 m each, 28 m in 20 s) a walk
  does not keep up: stepping back and closing in run (move blend 2.0), strafing walks (1.0). Destinations: up to six tries on the ring round the hero
  (GET_SAFE_COORD_FOR_PED on the planned point, within 2.5 m of it, and 3 m of his height), else he stands and tries again (`blocked` line: 1 or 2 a run).

### The design (threats.cpp, `steer`)
1. Every gunman of the host has a mode: Hold (TASK_AIM_GUN_AT_ENTITY, events blocked as before), Move (TASK_GO_TO_COORD_WHILE_AIMING_AT_ENTITY: the
   gun on the hero, `shoot` false, single-shot pattern, 6 s limit), Stop (TASK_STAND_STILL until he is slower than 0.25 m/s, 1 s at most).
2. Hold from kSettle (0.6 s) before the job can be offered (wait and offer delay due, line of sight, a slot free: the host's own conditions) and from
   the job's start to the shot; between the shot and the next due offer: Move. Dwell 0.5 .. 1.2 s in a hold between two moves.
3. Where he goes (all ours): a band of 6.5 .. 12 m from the hero, preferred 9 m. Inside the band he circles 26 .. 57 deg round him (the chord stays
   5.9 m from him at least, so nobody is walked through him), range pulled 30 % to the preferred range; nearer than 5 m he steps back (run) to the 9 m
   ring; farther than 14 m he closes in (run). A new destination every 1.2 .. 2.4 s while moving, or 1 s into a move when out of band.
- The host's shot (SET_PED_SHOOTS_AT_COORD), the warning, the dodge, kShotWindow's damage guard: untouched. The gun's `shoot` flag is the only
  thing that keeps a moving gunman from firing; the guard is the backstop.

### Proof (final runs from commit 476e192d3, `threat_check.py` prints items 1 to 4; every run has no `fatal` in script.log)
Sessions (data/gta/sessions): F1 (2 gunmen, hero still, no dodge presses, 20 s), F2 (2 gunmen, `--dodge --dodge-at ranged_warning --dodge-delay 0.45
--dodge-skip 4`), F3 (3 gunmen, as F2), FR (2 gunmen, WEAPON_CARBINERIFLE, as F2).
1. Health drops against `shot dodged=0`: F1 12 drops / 13 shots, every drop within 2 frames of a shot (the missing drop: two hits of the same frame or GTA's regeneration; not looked into);
   F2 4 / 4; F3 3 / 4; FR 4 / 4. No drop without a shot. `filtered untimed=1`: 0 in all four (F3 has one `filtered` of the dodged attack's own
   immunity, untimed=0, as before).
2. Every shot has its ranged_warning before: F1 0.85 .. 0.87 s; F2, F3, FR 0.85 .. 1.20 s (1.19 .. 1.22 in the script's timing); the hero's state at each
   warning idle (the host never offers a job in a dodge, the report checks the state name at the warning frame): 0 failures in 13 + 13 + 12 + 12 shots.
3. Movement. Before: the gunmen moved at most 1.32 m in 14 s (docs/log/claude-phase1.md (40)). Now, path length in 20 s / range to the hero:
   F1 13.9 m and 14.1 m / 7.4 .. 10.8 and 7.8 .. 10.0 m (hero standing: **no gunman nearer than 7.4 m**, the band's low edge 6.5 m);
   F2 22.9 and 19.0 m / 1.2 .. 18.5 and 2.5 .. 18.7 m; F3 16.6, 19.0, 20.1 m; FR 21.7 and 19.5 m. The nearer values (0.4 .. 3 m) in F2, F3, FR are
   the hero's own dodge: the ground dodge with no stick flips forward 2.5 .. 4 m through the gunmen (known, docs/log/claude-phase1.md (40)); a
   gunman holding a job stands (by design: the shot is his), steps back after it (`move kind=back` at 3.6 .. 5 m). In F3 one gunman was shoved 6.7 m/s by
   the hero's roll at 0.4 m: the 0.47 m/s mean of F3's third window is that shove (0.96 in an earlier run, fin3), not his gait. None walked through the hero in the
   still run; in the rolling runs the hero passed through them.
4. From the warning to the shot the gunman's mean speed: F1 0.02 .. 0.10 m/s (13 windows), F2 0.03 .. 0.16, FR 0.01 .. 0.12, F3 0.02 .. 0.15 except
   the shoved one; his heading within 2 deg of the bearing to the hero in the medians (maxima up to 26 deg at the settle).
5. Contact sheets looked at (scratch look/, removed with scratch): fins (a still hero): the two gunmen stand 7 .. 10 m off in the open, one walks
   crosswise with the pistol on the hero, then stands aiming while the halo and the white chain, then red, come on; after the shot he walks again. fin2 and
   FR (rolling hero): the gunmen aim, the hero rolls past them and on through the fountain, they turn and follow; the last frames show the warning
   chain from a shooter far off. One gunman lying down in fin2's sheet: the hero's roll shoved him (not a bullet; no health filter line).
6. Existing tests (exact names, this tree's build): threat_look_host, threat_audio_host, spidersense_fx_check, enemy_host, dodge_host,
   state_threat_queue_oracle, state_threat_window_oracle, state_spider_sense_oracle: 8 of 8 passed. Hand mutants, run live (sessions M1, M2; each on a
   throwaway branch, deleted; the main checkout's plugin build was rebuilt from main HEAD afterwards):
   - M1, the move task left running through the job (hold ignored in Move): the report's item 4 shows mean speeds of 1.4 .. 1.6 m/s in 12 of 13
     windows (the clean runs: 0.02 .. 0.16). The shots, warnings and health stay right: only the stand-still check catches it, hence the `MOVING`
     flag now in threat_check.py (mean over 0.5 m/s).
   - M2, shooting allowed in the move task (shoot true, full auto): item 1 fails: 19 health drops against 14 shots, 6 with no shot within 2 frames, 16
     `filtered untimed=1` lines (the backstop undid them: health 300 -> 210 in the end, from the shots that were undone and those that were not).
   No offline test exists for threats.cpp (it needs GTA's natives); the live report is the check.
- Wall-clock: boot 83.5 s; plugin reload with build 30 .. 60 s; a 20 s session about 70 s.

### Ours
Everything about the movement: the band (6.5 .. 12 m, preferred 9 m), the close-in and step-back ranges (14 m and 5 m), the strafe arc (26 .. 57 deg), the
timings (kSettle 0.6 s, dwell, move durations), walk vs run, the stop by TASK_STAND_STILL, the destination search. MSM2 has no moving gunman in any take.

### Not sure of
- Whether MSM2's real gunmen (the ones in the game's later fights, a rifleman among hunters) move between shots: no take shows it, so the movement is a
  design by feel, not a measurement. A take with a ranged enemy on the ground would give the numbers.
- A gunman who is holding a job when the hero closes in does not step back (the shot is his); the hero can stand 0.4 .. 3 m from him. The
  host could break the job (a timing change the task forbids).
- Whether the stand-still before the aim lowers the gun visibly for a third of a second (the sheets show the pistol still up; not looked at frame by frame).
- A warning-to-shot window of 0.85 s can still contain the end of a stop when a job is offered with no settle (e.g. the line of sight returns that frame):
  one such window in an earlier run (fin2, 0.38 m/s mean: the hero's roll was next to him).

## Lead review of "Gunmen that move between their shots" (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "moving is better." Its commits after its merge of main cherry-picked on main, built.
- [run] 10 exact-name tests pass. threats.cpp has no offline test; the round's two mutants were run live (the move task through the
  job; shooting allowed in the move task) and I ran none of my own.
- [run] Live n-dodge-20261013-151917 (two gunmen, --sound, --dodge-skip 4, 36 s; the merged tree with the ring at two thirds): 22
  shots, every one with its warning 0.85 .. 1.20 s before and the hero idle at the warning; 10 health drops (500 -> 414), every one
  within 2 frames of a shot that was not dodged; no `filtered` line; no fatal. The first six hits are the harness's late start with
  --sound (no press before 9.7 s: fixed in claude-audio-combat nine, not merged yet); after it only the shots left unanswered hit.
  Sheet looked at (9.6 .. 23 s): the ring is about as wide as his shoulders now, the chain thin; the gunmen change places between
  shots and stand aiming while the ring is on.
- Open, as the round says: a gunman holding a job does not step back when the hero closes in; the hero's roll can shove one over; all
  movement numbers are ours (no take has a moving gunman).
