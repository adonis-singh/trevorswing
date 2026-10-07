# claude-audio: MSM2's own sounds in the GTA mod (webs, swings and wind, web wings, suit, landings, footsteps, combat)

Worktree data/worktrees/claude-audio, scratch data/scratch/claude-audio.

## Handoff

- Approach A (MSM2's own Wwise in GTA's process) decided and running: msm2host/exe_image.{h,cpp} maps
  Spider-Man2.exe from the install, msm2host/wwise_engine.{h,cpp} sets the sound engine up as Sound::Initialize does,
  src/exetls/exetls.c is the exe's implicit-TLS slot. `wwise_test` (main.cpp) is the prototype command.
- Next: the hero audio module on the host (game objects, listener, banks, clip SoundEvents, Conduit responses, code
  posts and RTPCs, footsteps), GTA's player sounds off in MSM2 mode, settings row, reference comparisons.

## 2026-10-07 Approach: A (MSM2's Wwise inside GTA), with evidence

Spider-Man2.exe 1.131.0.0 exports the whole Wwise 2022.1 SDK API by name (PE export table: 337 AK symbols:
AK::MemoryMgr, AK::StreamMgr::Create / CreateDevice / SetFileLocationResolver, AK::SoundEngine::Init / LoadBank* /
RegisterGameObj / SetPosition / PostEvent / SetRTPCValue / SetSwitch / SetState / RenderAudio / SetOutputVolume /
StartOutputCapture / RegisterCaptureCallback, AK::MusicEngine, g_pAKPluginList). Its CRT is the DLL CRT (ucrt,
vcruntime140, msvcp140), its .text is plain, it has a .reloc directory. So the engine runs from the install, in GTA's
process, without translation:

- Mapping (exe_image.cpp): sections copied to a fresh base, DIR64 relocations, imports resolved with GTA's Wine DLLs
  (Coherent UI, HBAO+, AGS, crs-client and steam_api64 are not loaded; their imports and any import Wine lacks go to
  a trap that names it and stops), .pdata registered (RtlAddFunctionTable), implicit TLS (template 0x165 bytes,
  index c349cf0; Wwise's AkTls* cache and the thread-safe statics epoch at +0x160 use it) through a no-CRT DLL whose
  only TLS slot gets the exe's template (Wine allocates the block in every thread, the loader copies the template
  into new ones).
- Static state: the exe's C++ dynamic initializers (_initterm(__xc_a 0x529c218, __xc_z 0x52f3260), 44553 entries)
  never run, except those Wwise needs: 43890..44207 (the Wwise SDK and plugin libraries: 60 plugin registrations into
  g_pAKPluginList, the SDK's InitializeCriticalSection'd locks and tables; the next library starts at 44208) and
  MSM2's own audio plugin registrations 30155/30157-30159 (Wwise Motion sink 0x1fb, company 80/81 plugins). Their
  destructor registrations go to the exe's own onexit table (c349cc0, ucrt _initialize_onexit_table), run at unload.
  Nothing of the licence or anti-tamper layer runs (no entry point, no TLS callback, no other initializer).
- Settings (wwise_engine.cpp): Sound::Initialize 0x2d2c090's order and values (memory 0x2d422c0 with Wwise's
  default hooks, stream manager, IO device 0x2d3fd70 with MSM2's values read from a live msm2b (IO memory 16 MiB,
  granularity 128 KiB, 220 ms buffering, 384 concurrent IOs, deferred lined-up scheduler), sound engine
  (init +0xc 0x80000, +0x4c 0x10, +0x50 0x1000; platform +0x8 0xf, +0x14 2, +0x24 0), music engine,
  SetBankLoadIOSettings(1048.576, 0x32)). The low-level IO hook and resolver (MSM2's are game code: 0x9f73e00/08)
  are the host's with MSVC's slot order (IAkFileLocationResolver: Open(id), Open(name) fails as MSM2's; IAkIOHookDeferred);
  streamed media are the install's assets 0xE000000000000000 | id, read and served on the host's IO thread.
- Result on gta5b (Trevor downtown, 2026-10-07): engine up in 194 ms; init + chr_playable_traversal_shared /
  _spiderpete, chr_playable_foley_shared, wpn_gdgt_webshooter banks loaded (1-4 ms each); PostEvent
  WPN_gdgt_webShooter_traversal_shoot returns playing id 1 and Wwise's own audio thread renders it into a new
  WASAPI stream of GTA's process (PipeWire sink-input, float32 stereo 48 kHz, next to GTA's 12-channel stream):
  data/scratch/claude-audio/proto1.wav, -30 dB RMS, peak 0.12, 0.3 s long.

B (decode the .wem media and re-implement events in our mixer) is not needed. It would be approximate even with the
ported pieces (msm2::wwise::Player: no positioning, ducking, effects, source plugins such as SoundSeed Woosh,
streaming of long media); A has all of it because it is MSM2's code.
- Streaming (same day): MSM2's AkAsyncIOTransferInfo is {u64 position +0, u32 buffer size +8, u32 requested +0xc,
  buffer +0x10, callback +0x18, cookie +0x20, user +0x28} (its Read 0x2d3f6f0); Wwise opens streams while holding
  the stream manager's locks and completions take them, so archive reads and transfers run on two host threads (a
  single queue deadlocked: Wwise's audio thread stopped). Six traversal one-shots with streamed media
  (Dive_Enter whoosh .. Swing_Begin, opens of 6-349 KB) play: data/scratch/claude-audio/p8.wav. Hot reload of the
  core (Term, the exe's onexit table, unmap) and a re-init work in the same GTA process.
- The swing whoosh / web tension loops are silent with only HorizontalSpeed / Hero_Momentum set: their RTPCs come
  from MSM2's code (next section's list); they are driven when the host sets what MSM2 sets.
- gamescope-wl segfaulted three times today (12:20:15 and 12:24:55, the latter in three instances at once, two of
  them not GTA with this plugin): not caused by the plugin. The first GTA exit at 12:20 was the IO hook's fail-fast
  (read past a medium, the transfer layout above), seen in wwise.log once it existed.

Evidence clips (Mac ~/Desktop/trevorswing-videos/audio/): msm2_wwise_in_gta_webshooter.m4a,
msm2_wwise_in_gta_streamed_traversal.m4a.

### What MSM2 drives, from dev/abilities_ground's hero Wwise calls (data/audio/takes/abilities_ground.tsv)

- Posts: footsteps (CHR_SPIM_fs_classic_foot_master), suit cloth (CHR_SPIH_fol_cloth_tactical_*), hand plants,
  web shots (WPN_gdgt_webShooter_traversal_shoot), swing whoosh / web tension loops and stops, swing jump whooshes,
  landings, efforts (HERO_NV_*), dives, wall-run whooshes, HAP_* (Wwise Motion).
- RTPCs on the hero's 3 objects: CameraHeight, HorizontalSpeed, VerticalSpeed, FallDistanceToLanding,
  HeroFallTimeToLand, Hero_Momentum, FallTime, Swing_Rumble, Fall_Distance_On_Land, Player_Swing_Time.
- Switches: the movement switch 948417558 (Run, WallRun, Walk, Land, Shuffle, Crawl, Jump), GROUND_MATERIAL,
  Material, hand_material, Exert_Swinging; states (IsSwinging, ...).
- Sources in MSM2: actor events (0x2a3eea0, the ported states' Sound/PostEvent/SoundEvent STAND-INs) answered by
  Conduits (hero_aud_shared_spiderhero: 102 event classes, 197 kSound + 11 kWWise responses; hero_aud_spiderpete: 26,
  140 + 5; the suit's vanity conduit), clip SoundEvents of the hero graph (SoundSource 0x2d37b10), SoundSource
  parameters set by code (fall 0x12ddac5.., swing time 0x132dd6f, CameraHeight 0x105a8f5, HorizontalSpeed 0x10bbb48,
  Swing_Rumble 0xf81748, Exert_Swinging in the tracker's UpdateAudio 0xf33910), footsteps (graph Footstep events,
  ground material).
