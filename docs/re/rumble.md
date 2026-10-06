# Controller rumble (MSM2 v1.131.0.0)

MSM2's rumble is audio: haptic Wwise events play sounds routed to init's Wwise Motion device (1156359885, plugin
0x01FB0007, top bus 991002117). Nothing in the traversal code sets motor speeds. The rumble the ported states were
given as STAND-INs (`Rumble*` overrides in slingshot.cpp, wallrun_leap.cpp, launch.cpp, ported.cpp) are other
things: `[cache+0x60]` vf+0x50 / +0x58 is HeroAbilityLock (docs/re/ability-lock.md), 0x1346690 "Wall Run Leap Launch"
spawns a camera shake, 0x10f1ed0 / 0x10ece70 on `[cache+0x188]` / `[cache+0x180]` are not pad output.

## From event to motor

1. Triggers. Most haptic events are Conduit responses (docs/re/hero-audio.md): Conduit Sound 0x29cc9a0 posts the
   authored response's event (name at response +0x148) when its actor event arrives (0x29cd590 <- 0x29ced1e). Seen on
   Peter's takes (hook spec data/scratch/claude-polish/rumble_dev.spec, cond_sound, the event's vtable):

   | actor event (crc32_name) | haptic event |
   |---|---|
   | PlayerSwingStartEvent 4bda4014 | HAP_Hero_Swing_LP |
   | PlayerSwingCompleteEvent cdd16db5 | HAP_Hero_Swing_LP_STOP |
   | HeroRopeFiredEvent ef6e3c2a | HAP_Hero_Web_Swing_Traversal_Shoot |
   | HeroOnLandEvent 0b47a06a | HAP_Hero_Land_gen |
   | HeroOnJumpEvent 2903bc21 | HAP_Hero_Jump_gen |
   | HandspringExitOnEvent 2d62526c (clip event) | HAP_Hero_Land_Roll |
   | HandplantEvent e944bdd7 (clip event) | HAP_HERO_hand_default_plant |
   | HeroDiveStartEvent f1554854 / HeroDiveEndEvent 54595073 | HAP_Hero_Dive_LP / _STOP |
   | HeroWingsuitStartEvent e2d240ca / HeroWingsuitStopEvent 09e4ff0a | HAP_Wing_Suit_LP / _STOP |
   | HeroJumpChargeStart 23a215dc / HeroJumpChargeEnd 1ba4fc2e | HAP_Hero_Jump_Charge_Charging / _Abort |
   | HeroWebSwingLetGoLowEvent dad04fc5, HeroWebSwingJumpMediumEvent e5b5a000, HeroWebSwingJumpHighEvent bfd0639a | HAP_Hero_Swing_Release_Jump_Let_Go / _Medium / _High |
   | HeroWallRunImpactEvent 70e48e0e | HAP_Hero_Swing_Hit_Building |
   | AirTrickRevolutionEvent 0d89b467, AirTrickTransitionOnEvent 2c38e1a9 (clip events) | HAP_Hero_Traversal_Tricks_Whooshes |

   The authored Conduit is conduit\characters\hero\hero_aud_shared_spiderhero\hero_aud_shared_spiderhero.conduit
   (section 0xCEB30E68, msm2lib.config): per event class hash, filters with selectors (event fields by reflected name,
   the sender's kIsLocalHero, constants), ContinueType and responses (kSound: SoundEventName / SoundEventId). The
   haptic filters test only kIsLocalHero except HeroOnJumpEvent (LaunchState +0x138, enum 0x95fb0cbb: kStationary 3
   or kRun 0), HeroPointLaunchEvent (LaunchPower +0x138, enum 0xfa034b7d: kMax 2 posts _Perfect and, Continue,
   _Standard) and HandspringExitOnEvent (JumpDriverName Fall_Land_Roll_ToHandspring). HAP_Wing_Suit_* come from the
   suit's Conduit (data/scratch/character-audio/conduit-authored.json), HeroWingsuitStartEvent / StopEvent.
   Code posts without a Conduit: HAP_Hero_Jump_gen and HAP_Hero_Land_gen (SoundSource 0x2d37b10 <- 0x2d38e60 <-
   0x29383a0 <- 0x29386f6 <- 0x28ce50e, the anim system's clip SoundEvents: type 0x3609711f, the event name's crc32
   in field 0x9c64655a; HAP_Hero_Jump_gen is in 33 of Peter's clips, HAP_Hero_Land_gen in 51), HAP_Webzip_LP,
   HAP_Hero_QuickRecovery_Launch / _Land. A landing often posts HAP_Hero_Land_gen twice (Conduit and clip, 4 frames
   apart); a jump posts HAP_Hero_Jump_gen once (the clip, or the Conduit for a ground launch). Other events also have Motion children (a web
   shot's WPN_gdgt_webShooter_traversal_shoot / _impact sent both motors to 1.0 on dev/claude_polish_rum_peter_swing_launch
   frames 3052-3054), so the Motion mix is more than the HAP_ events.
2. Mix. The Motion bus renders on the audio thread at 48 kHz in 512-sample frames. Sources are Sony's Seismix
   synthesizer (0x00830402, docs/re/wwise.md) or media. The top bus has a Wwise Peak Limiter (fx 383430035) and a
   company-64 effect 0x1D130403 (fx 253312663), volume / bus volume / LPF RTPCs and child bus ducking, so the mix is
   not a plain sum. HAP_Hero_Swing_LP's sound (516029552) has MakeUpGain -13 dB and an RTPC curve on
   game parameter 901181443 (0x35b6b203, name not in data/msm2/wwise_names.tsv) on MakeUpGain (0 dB up to 0.75,
   -0.61 scaled at 5). The traversal shaker 0xf815f0 sets Swing_Rumble (0x2491284f).
3. Sink. NixxesAkMotionSink (vtable 0x812bf00, create 0x2d2af80) wraps a device; Init vf6 0x2d2b010 picks a Sony pad
   sink (0x4cf5960 / 0x4cf5ca0) when .data 0x9f6ac30 is set, else NxInputRumbleSink (vtable 0x812be78, base
   constructor 0x4cf4710, 2 channels: config 0x3102 from vf1 0x2d2b140). Consume 0x4cf47b0 keeps per channel the peak
   of |sample| x the volume ramp; OnFrameEnd 0x4cf4990 publishes (vf8 0x2d2b370: the peaks to .data 0x9f6ac18, bit 63
   of .data 0x9f6ac28) and clears them on the first two frames after a Consume (so two silent frames follow the
   last sound). Port: msm2/rumble_sink.h, oracle tests/rumble/sink_oracle.cpp.
4. Pad. The sound update 0x2d508b0 (main thread, each game frame) takes the latest published peaks when bit 63 is
   set: NxInputImpl vf72 0x31c12f0(pad, motor 0 / 1, value) clamps to [0, 1] into the device (+0xec, dirty +0xfc).
   The gamepad update (0x32211af) adds the trigger-effect emulation's motor terms 0x32147c0 (0 without trigger
   effects) and calls GamepadXInput vf3 0x3222230: XInputSetState(user +0x11c, {trunc(left x 65535), trunc(right x
   65535)}) through the pointer .data 0xc1dd688, gated by .data 0xc1dd670 and 0xa027a39.

   So a game frame's motor speeds are the peaks of the last audio frame the audio thread finished before it: the
   recordings show the XInputSetState values equal the previous rumble_send peaks (1.25-1.6 audio frames per game
   frame at 60 fps).

## GTA's pad shake

SET_CONTROL_SHAKE (native 97a041099e92c69f, handler 0x1cfad20, obfuscated; follows to 0x4e9370(control, duration,
frequency, 1, 0) for frequency <= 256) builds one rumble effect from k = frequency / 256 (0x1ed1c60): k = 0: both
motors 0; k < 0.1: heavy (+0x10) = (k / 0.1 x 70 + 50) / 120, light (+0x14) = 0; else light = (k x 185 + 15) / 200
and heavy 0 below 0.9, else 120.0. The effect's apply (vtable 0x25ef110 slot 1 0x1ed1c00) sets the device's actuator
0 to light and 1 to heavy. One frequency gives one of those pairs, so SET_CONTROL_SHAKE alone cannot give MSM2's
(left, right) pairs; the host writes MSM2's two values into the control's active effect (CControl +0x283a8 heavy,
+0x283ac light) after starting it. 0x4e9370 does nothing while CControl +0x285a8 is -4 (the last input came from
keyboard / mouse; data/scratch/claude-polish/padcheck.py saw -4 in harness sessions with the hook's pad).
