# Goal: a standalone game where a GTA V character swings through Los Santos with Marvel's Spider-Man 2's real traversal

**End state (revised 2026-09-30 19:20): a standalone executable.** Not a mod. It runs without `GTA5_Enhanced.exe`
and without `Spider-Man2.exe`. It loads the player's own copies of both games' data files at first launch
(nothing from either game is redistributed) and runs on our own engine, in C++. In it, Trevor Philips
(pinned 2026-09-30 22:05; keep the ped a config value but Trevor is the target) walks, runs, drives and shoots through Los Santos
exactly as in GTA V, and when the swing trigger is held, moves exactly as Spider-Man does in MSM2.

"Exactly" is not a figure of speech; see "What exact means". Both games are treated the same way: the
systems we need are located in the original binary, reimplemented, and verified against recordings of the
original running on this machine. GTA V is bigger, so "the systems we need" is a deliberate subset (below),
chosen so the game feels like GTA where the player looks, and we are smart about reusing community
knowledge (CodeWalker's format readers, the modding community's documented structures) wherever it saves
work without lowering the standard.

## Immediate delivery sequence (user, 2026-10-04)

The user wants playable and exact sooner. Follow `swarm/DELIVERY.md`: close an exact Phase 1 host comparison in parallel with a real standalone Peter walk/jump/land session, then extend the same live runtime through swing/landing, Miles, driving and world behavior. These are intermediate demonstrations; all final scope, exactness and acceptance requirements below still apply. Prioritize observed integrated blockers over additional isolated component coverage or refinement.

## Two phases, one repo

**Phase 1 — host build (the current work; keep going).** GTA V runs as the host, a ScriptHookV plugin drives
the ped with the ported MSM2 traversal. This is not throwaway: it is (a) the fastest way to a playable
result, (b) the only place the MSM2 port can be exercised inside a real city before our engine exists, and
(c) the **oracle recorder for GTA**: the same plugin, plus a hook DLL if natives are not enough, records
GTA's systems (locomotion, vehicle physics, ped reactions, timecycle) frame by frame for Phase 2's
differential tests. Phase 1 milestones are the original build order 1–8 below, unchanged.

**Phase 2 — standalone engine.** Our runtime, in C++ (`engine/`), replaces GTA5_Enhanced.exe. Parts of GTA V
needed, in priority order; each is located, ported and verified like the MSM2 systems:

1. **World.** Load Los Santos from the player's RPFs: map placement (ymap/ytyp), drawables and textures
   (ydr/ydd/yft/ytd), static and prop collision (ybn), the timecycle/weather data. Format reading is a
   solved community problem (CodeWalker.Core, already used in `volumes/`); port or bind it, do not
   re-derive. Verified by loading every asset in the downtown region without error and by geometry
   checks against the Phase 1 collision extraction.
2. **Renderer.** GTA's look: its lighting model, timecycle (time of day, weather), shadows, fog, the sky.
   Oracle: screenshots from the real GTA at scripted camera positions, times and weathers (Phase 1
   plugin), diffed against our renderer at the same positions. Exactness here is per-pixel closeness with
   a documented tolerance and a documented list of what is not reproduced (e.g. specific post effects),
   because GPU shader output cannot be bit-matched across drivers. Everything else stays bit-exact.
3. **Player locomotion.** GTA's on-foot movement, jumping, climbing, falling and ragdoll entry for the
   player ped, plus the player's animation playback (ycd clips, blending). Recorded from the real game
   with scripted inputs; verified bit-exact where the code is deterministic.
4. **Vehicles and traffic.** Vehicle physics (handling.meta driven), vehicle rendering, ambient traffic
   spawning and driving AI, so the streets are alive and swinging into a car does what GTA does.
5. **Pedestrians.** Ambient peds, their reactions (flee, film, fight), ragdoll. GTA's ragdoll is
   NaturalMotion Euphoria middleware (behaviour runtime, muscle controller, RAGE ragdoll solver) compiled
   into the binary; it is lifted bit-exact like every other GTA system, from recordings of the whole
   Euphoria agent state across frames. Nothing in Phase 2 is approximated except GPU shader output
   (item 2's documented tolerance). It is the largest single Phase 2 item; start it early.
6. **Police / wanted system, weather cycle, day-night, ambient audio.** In that order.
7. Everything not on this list (missions, story, radio, phone, shops, interiors beyond what is visible
   from the street) is out of scope unless it becomes needed for something above.

The MSM2 traversal, already being ported for Phase 1, moves into the engine unchanged: it was written
against recordings, not against GTA, so it does not care which runtime hosts it.

**Exit criteria for Phase 2:** the standalone build boots to downtown Los Santos from the player's own
game files, the player walks and drives as in GTA, holds the trigger and swings with the verified MSM2
traversal, traffic and peds behave, and a side-by-side video of the same scripted session in real GTA and
in our engine shows them matching.

## What "exact" means

The reference is the real game running here (MSM2 for traversal, GTA V for its systems). For every ported
function or state machine:

1. Record, from the real game via in-process hooks (or ScriptHookV natives where they expose the same
   values), the inputs, the relevant state before the call, and the outputs and state after it, every
   frame, during real play sessions.
2. Feed the same inputs and starting state to the port and compare the outputs and state exactly
   (integers bit for bit; floats bit for bit, which means matching the original's operation order,
   SIMD and FMA use).
3. A system is **done** only when its differential tests pass on every recorded session in the test set.
   "Close enough" is not done. The renderer is the one documented exception (tolerance-based).

Attach points cannot be copied: Insomniac's designers wrapped every Manhattan building in hand-placed
volumes and swings choose points on them. Los Santos has none, so generate equivalent volumes from GTA's
map collision. That generated data is new and documented as such. The code that scores and selects
attach points on those volumes is ported exactly and tested exactly against recorded MSM2 cases.

**Side-by-side videos** are part of the evidence for every system that has a visual result: the same
input recording drives the original and the port, rendered next to each other. Agents review them too.

## Phase 1 build order (core first)

1. **Harness.** Run MSM2 without a monitor (gamescope headless), drive it with a virtual gamepad, take
   screenshots, load a hook DLL into it under Proton, and record traversal state every frame. *(done)*
2. **Find the traversal code** in the MSM2 binary: swing controller and its state machine, attach-point
   query and scoring, web-zip, point launch, swing camera, and the tuning data they read. Document every
   function you identify in `docs/re/`. *(mostly done)*
3. **Port and verify** the core: swing physics and state machine, attach-point scoring, web-zip, point
   launch, swing camera. Each with differential tests against recordings. **This is the current
   priority and the milestone that decides whether the approach holds. Start it now, in parallel with
   anything else; do not wait for other workstreams.**
4. **GTA side.** The ScriptHookV plugin drives the ped; attach queries use the generated volumes plus GTA
   raycasts. The plugin doubles as the GTA oracle recorder for Phase 2.
5. **Animation.** Retarget MSM2's swing animations onto GTA's ped skeleton.
6. **Cross-game interactions**, following one rule: when MSM2 traversal touches something from GTA, GTA
   reacts the way GTA natively would. Table in `docs/cross-game.md`.
7. **Full traversal set** (see below).
8. **Demo video**, captured headless.

## Mode switch

The player is a normal GTA character until the swing button is pressed. On foot, driving, shooting: pure
GTA. Holding the swing trigger (RT, as in MSM2) hands the ped over to the ported MSM2 traversal state
machine, seeded with the ped's current position and velocity; from that frame the ported code drives the
ped and camera. When the ported state machine reaches a grounded state, or the player cancels, control
returns to GTA locomotion with the velocity carried over, so a landing becomes a GTA run or roll. The two
handovers are part of the spec: the entry must match how MSM2 enters swing states from its own ground
states (there is an original to check against), and the exit follows the native-reaction rule.

## Full traversal set

After the core is verified, port every MSM2 traversal ability that makes sense in Los Santos, each to the
same standard: slingshot (web line launch, the charged catapult), wall crawl and wall run, web wings
(document what to do about wind tunnels, which GTA lacks), air tricks, corner tether, loop-de-loop, swing
kick and dive, charged jump, and the skill-tree upgrades that modify these (tuning-data differences;
make them selectable). Each is its own row in `PENDING.md`. Skip an ability only if Los Santos cannot
provide what it needs, and say why.

## Working rules for this scale

- Parallelism: the workstreams are independent; run them as parallel subagents (up to 16) and do not
  block the lead on one of them. Recording is serial (one MSM2 or GTA instance per lock); porting and RE
  are not. A lead that has been waiting on a single subagent for more than 30 minutes is doing it wrong.
- Reuse: CodeWalker.Core for GTA formats, the RE community's documented GTA structures, Insomniac's GDC
  material, the existing `harness/` recorder design for the GTA recorder. Never lower the verification
  standard to save time; do save time on everything that is not verification.
- `PENDING.md` is the map of the whole project (both phases). Keep it current; a row's status must match
  the evidence in `docs/`.

## Environment (verified before handoff)

See `docs/ENVIRONMENT.md` for paths, versions and the exact commands that were tested.

## Trevor's voice and the fall handover (added 2026-09-30 22:05)

- **Falling screams.** In GTA, Trevor's falling lines are triggered by GTA's own fall task. While the
  ported MSM2 code drives the ped, GTA does not know he is falling, so the plugin (and later the engine)
  must trigger the same speech through GTA's speech system under the same conditions GTA uses (fall
  height / airtime thresholds, recorded from the real game as part of the GTA oracle work), with Trevor's
  own lines, interrupted the way GTA interrupts them when a web attaches or he lands. Same rule for his
  landing grunts and his reactions to near misses with traffic. Native-reaction rule, applied to audio.
- **Free fall into swing.** Trevor falling under GTA physics (jumped off a roof, bailed from a helicopter)
  and then holding RT must flow into a swing with no hitch: the handover seeds MSM2's Fall state with his
  GTA position and velocity, MSM2's own air CheckTransitions and entry blend take it from there (this is
  the Jump/Fall → Swing path already demonstrated in the host build), ragdoll stays suppressed through
  the handover, and the swing animation blends from GTA's fall pose. Verify with a side-by-side: the same
  RT press at the same fall velocity in real MSM2 (from a rooftop drop) and in the host build.

## Outfit (added 2026-09-30 22:30)

Trevor swings in his underwear. That is the default outfit for the demo and the game (the state of the current save is correct; keep it, and make sure Phase 2 loads the same outfit components). Do not "fix" it.

## Feel (added 2026-09-30 23:35)

The user watched the 23:19 host session and judged the animation and feel not there yet. That session ran the stand-in controller with single clips at phase; it is not a measure of the port. The acceptance test for feel is a side-by-side video: the same input script in real MSM2 (left) and Trevor in the host build (right), with the ported physics driving the ped, MSM2 graph variables driving clip selection and blends, the ported swing camera, and Peter clips against Peter recordings (or Miles clips against the Miles test set; do not mix). Until that video exists, no traversal row is more than ported.

## The player in the standalone engine is Peter Parker (added 2026-10-02 20:25)

The user's decision: in the standalone engine (Phase 2) the player is MSM2's Peter Parker, exact, in the GTA
world. The GTA host build (Phase 1) keeps Trevor until the engine has Peter; nothing in the host changes for this.

- **Peter himself.** His mesh, skeleton, suit, skin, hair and eye materials and textures are read from the
  player's own MSM2 install at run time (msm2::assets), never committed. He is drawn with MSM2's character
  shaders, ported like GTA's: exact against frame captures of MSM2 at matched poses and lighting, with a
  documented tolerance only for GPU shader output.
- **Animation on his own skeleton.** MSM2's clips play natively on Peter's skeleton through the ported anim
  graph and an exact port of MSM2's clip decoder; no retarget, no baked GTA clips. Hand, foot and pose
  checks compare against MSM2 recordings bone for bone.
- **Off the web he is MSM2's Peter too.** Ground movement (idle, walk, run, sprint, stops, turns, jumps,
  landings, ledges) is MSM2's own locomotion, ported and verified like the traversal, replacing GTA's on-foot
  ped movement for the player. His voice, efforts and footsteps are MSM2's (lines and rules from MSM2's audio
  data and code), replacing Trevor's GTA speech rules for the player.
- **Still GTA's world.** Everything around him stays GTA's: map, collision, traffic, peds, vehicles, police,
  weather, ambient audio, and the GTA systems that react to the player (wanted, ped reactions, vehicle
  impacts). Where a GTA system needs a CPed for the player (collision capsule, targeting, wanted), the player
  is a CPed whose physics and animation are driven by MSM2's code, as the host does with Trevor today.
- **Driving (user decision 2026-10-03):** in the standalone engine only, use GTA's vehicle animations
  (entry/exit, seated, steering, bikes and aircraft) retargeted onto Peter's skeleton, preserving GTA's
  timing and hand-on-wheel IK. This is the approved exception to native MSM2 animation above for actions
  MSM2 does not provide. Phase 1 keeps Trevor and GTA's normal driving animations; this decision does not
  change the host character. The choice is approved, not an implementation or verification claim.
- **Open, decide when reached:** the player's ragdoll (Euphoria needs a character set for Peter's body).
  Raise it on the board with options when the work gets there; do not approximate silently.

## Hero swap and suits (added 2026-10-02 20:30)

The user's request: in the standalone engine the player can switch between Peter and Miles at any time and
pick any suit each of them has in MSM2.

- **Both heroes, each his own.** Miles uses Miles' skeleton, clips, anim graph, traversal tuning and skill
  data, voice and efforts, exactly as Peter uses his (the Peter-against-Peter / Miles-against-Miles rule of
  the Feel section applies to every check). Switching is instant from a menu or button; if MSM2's own hero
  switch transition is cheap to port, use it.
- **Every suit.** The suit list is MSM2's own catalogue read from the player's install (every suit and its
  colour/style variants, for both heroes). Each suit is its own mesh, materials and textures, drawn with the
  ported character shaders; suit-specific parts (capes and other cloth, glow, animated or emissive materials,
  symbiote effects) are ported, not dropped. A suit selection menu in the engine; the choice persists.
- **Verification.** Each hero is checked against MSM2 recordings of that hero; each suit's look against MSM2
  captures of that suit in the same pose and light. Suits with cloth or effects need an MSM2 capture in
  motion.
