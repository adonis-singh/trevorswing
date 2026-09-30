# Goal: Trevor swings through Los Santos with Marvel's Spider-Man 2's real traversal

Trevor Philips, in the real GTA V (Enhanced, story mode, offline), swings through Los Santos using the
traversal of **Marvel's Spider-Man 2** (Insomniac / Nixxes, PC). Not a lookalike: MSM2's own swing code
and tuning, reimplemented in C++ and verified against the original game running on this machine.
GTA stays the real game, so its cars, traffic, pedestrians, police, physics, weather and day/night are
exactly GTA's without any porting.

## What "exact" means

The reference is the real MSM2 running here. For every ported function or state machine:

1. Record, from the real game via in-process hooks, the inputs, the relevant state before the call, and
   the outputs and state after it, every frame, during real play sessions.
2. Feed the same inputs and starting state to the port and compare the outputs and state exactly
   (integers bit for bit; floats bit for bit, which means matching the original's operation order,
   SIMD and FMA use).
3. A system is **done** only when its differential tests pass on every recorded session in the test set.
   "Close enough" is not done.

Attach points are the one part that cannot be copied: Insomniac's designers wrapped every Manhattan
building in hand-placed volumes and swings choose points on them. Los Santos has none, so generate
equivalent volumes from GTA's map collision. That generated data is new and documented as such. The
code that scores and selects attach points on those volumes is ported exactly and tested exactly against
recorded MSM2 cases.

## Build order (core first)

1. **Harness.** Run MSM2 without a monitor (gamescope headless), drive it with a virtual gamepad, take
   screenshots, load a hook DLL into it under Proton, and record traversal state every frame.
2. **Find the traversal code** in the MSM2 binary: swing controller and its state machine, attach-point
   query and scoring, web-zip, point launch, swing camera, and the tuning data they read. Use Insomniac's
   GDC 2019 talk "Concrete Jungle Gym: Building Traversal in Marvel's Spider-Man" (Doug Sheahan) and the
   Game Developer interviews as the map. Document every function you identify (address in this build,
   what it does, how you know) in `docs/`.
3. **Port and verify** the core: swing physics and state machine, attach-point scoring, web-zip, point
   launch, swing camera. Each with differential tests against recordings.
4. **GTA side.** A C++ ScriptHookV plugin (ScriptHookV 1158.13 matches this GTA build). Trevor is the
   player. Each frame, the ported controller drives Trevor's ped; attach queries use the generated volumes
   plus GTA raycasts, so webs can also attach to moving vehicles and helicopters.
5. **Animation.** Retarget MSM2's swing animations (downswing, upswing, kick, zip, launch) from
   Insomniac's skeleton onto GTA's ped skeleton and play them through GTA's animation system on Trevor.
6. **Cross-game interactions**, following one rule: when MSM2 traversal touches something from GTA, GTA
   reacts the way GTA natively would. Swinging into a car gives GTA's vehicle physics impulse; landing on
   a moving truck rides it on GTA physics; zipping to a helicopter attaches to GTA's helicopter physics;
   pedestrians react with GTA's own panic, ragdoll and phone-filming; the wanted system keeps working.
   Keep these rules in a table in `docs/cross-game.md`.
7. **Later, after the core passes:** wall crawling and wall running, air tricks, web wings.
8. **Demo video**, captured headless, of Trevor swinging through downtown Los Santos (swing, zip, point
   launch, landing on traffic).

Success after one week looks like steps 1 to 6 passing with evidence, plus the demo. Step 7 is a bonus.

## Environment (verified before handoff)

See `docs/ENVIRONMENT.md` for paths, versions and the exact commands that were tested.

## Mode switch (added 2026-09-30 18:55)

The player is a normal GTA character until the swing button is pressed. On foot, driving, shooting: pure
GTA, the plugin only watches input. Holding the swing trigger (RT, as in MSM2) hands the ped over to the
ported MSM2 traversal state machine, seeded with the ped's current GTA position and velocity; from that
frame the ported code drives the ped and camera. When the ported state machine reaches a grounded state,
or the player cancels, control returns to GTA's own locomotion with the velocity carried over, so a landing
becomes a GTA run or roll. The two handovers are part of the spec: the entry must match how MSM2 enters
swing states from its own ground states (there is an original to check against), and the exit follows the
native-reaction rule (GTA decides what a ped with that velocity does).

## Full traversal set (added 2026-09-30 19:03)

Step 7 is not a small bonus list. After the core (swing, zip, point launch, camera) is verified, port every
MSM2 traversal ability that makes sense in Los Santos, each to the same standard (located, ported, verified
against recordings): slingshot (web line launch from the ground, the charged catapult), wall crawl and wall
run, web wings including wind tunnels' physics where GTA has an analogue (none by default; document the
decision), air tricks, corner tether (`HeroStateSwingCorner`), loop-de-loop, swing kick and dive, charged
jump, and the skill-tree upgrades that modify these (swing speed tiers, faster zips, etc.), which are
tuning-data differences rather than new code and should be selectable. Add each to PENDING.md as its own
row. Only skip an ability if it depends on something Los Santos cannot provide, and say why in PENDING.md.
