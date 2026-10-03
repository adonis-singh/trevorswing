# MSM2's Wwise data and the Vorbis and Opus decoders (PENDING row 11 step 2)

MSM2 runs Wwise 2022.1: soundbank BKHD version 145. Formats follow vgmstream (`src/meta/wwise.c`,
`src/coding/vorbis_custom_utils_wwise.c`, both from hcs's ww2ogg); the vgmstream-cli built with FFmpeg is in
`data/tools/vgmstream/build/cli`.

## Soundbanks and media

- A `.soundbank` asset (`sound\banks\NAME.soundbank`) holds a Wwise bank from its `BKHD` chunk on: `BKHD`, `DIDX`
  (media index, 12 bytes per medium: u32 id, u32 offset in `DATA`, u32 size), `DATA`, `HIRC` (objects: u8 type,
  u32 size, u32 id, body; types 1 State, 2 Sound, 3 Action, 4 Event, 5 RanSeq, 6 Switch, 7 ActorMixer, 9 Layer,
  14 Attenuation, 16/17 Fx, 19/20/22 modulators).
- A medium in `DATA` is either whole or a prefetch: its RIFF `data` chunk declares more bytes than are present. The
  full stream of a prefetched medium is the asset `0xE000000000000000 | media id` (in `d/wem_a/b/c`).
- Codecs in the hero banks: the `chr_playable_traversal_` banks are all Wwise Vorbis (fmt 0xFFFF);
  `chr_playable_foley_shared` has 298 Vorbis and 1071 Wwise Opus (fmt 0x3041) media; footsteps
  (`chr_playable_vanity_foot_*`) are Opus.

## Wwise Vorbis (fmt 0xFFFF, 0x30 bytes of extradata)

- fmt chunk: u16 0xFFFF, u16 channels, u32 rate, u16 0x30 at 0x10; u32 samples at 0x18, u32 setup offset in `data` at
  0x28, u32 first audio packet offset at 0x2c, u8 short and long blocksize exponents at 0x40 and 0x41. Each packet in
  `data` follows a u16 size; no granule positions.
- The setup is packed (ww2ogg "v62"): codebooks are 10-bit ids into the aoTuV 6.03 library, and the floor, residue,
  mapping and mode fields are trimmed. MSM2's exe carries the library: 598 packed codebooks from file offset 0x8c26020,
  with a pointer table at RVA 0xaab5960 (599 entries, the last one past the end). It's byte-identical to vgmstream's
  `vcb_list_aotuv603`. `tools/wwise_codebooks.py` imports the installed table to ignored
  `data/audio/packed_codebooks_aoTuV_603.bin` (598 books/71991 bytes plus599 LE u32 offsets).
  `msm2::wwise::Codebooks` owns a validated copy of this packed library and reads no executable. The offset
  footer follows [ww2ogg's library format](https://github.com/hcs64/ww2ogg/blob/master/src/codebook.cpp).
  The native decoder test compares every imported book byte with the executable's table before media checks.
- Audio packets have no type bit and no long-window neighbour flags, and their mode field is at least one bit wide.
  With one mode (the 6-12 kHz media, short and long blocks both 512) every packet still starts with a 0 mode bit,
  while Vorbis I codes ilog(modes - 1) = 0 bits. vgmstream keeps the bit and its libvorbis decode matches ours with the
  bit dropped. With the bit kept, stb_vorbis and ffmpeg both decode silence and ffmpeg reports overreads.
- `msm2::wwise::DecodeWem` (`port/wwise/wem.cpp`) reads the RIFF chunks and picks the codec by fmt tag. The Vorbis
  path (`vorbis.cpp`) rebuilds the id, comment and setup headers and every audio packet, writes them one per Ogg page
  with exact granule positions (the last page at the header's sample count), and decodes with stb_vorbis
  (`port/third_party/stb_vorbis.c`, v1.22, public domain).

## Wwise Opus (fmt 0x3041)

- fmt chunk: u16 0x3041, u16 channels, u32 rate (48000); u32 samples at 0x18, u32 packet count at 0x1c, u16 pre-skip
  at 0x20, u8 version (1) at 0x22, u8 channel mapping at 0x23 (0: mono or stereo; the hero media are all 0). The `seek`
  chunk holds a u16 size per packet; `data` holds the raw Opus packets back to back.
- MSM2 decodes them with its own libopus 1.2.1 (the `opus_strerror` table at file offset 0x8c0b7c0, "libopus 1.2.1"
  at 0x8c0b870, next to the Vorbis codebooks). Wwise's Opus source creates a multistream decoder
  (`opus_multistream_decoder_create` 0x4d206b0, called at 0x4d1db3f with 48000, channels, streams, coupled, mapping)
  and decodes with `opus_multistream_decode_float` 0x4d20240 (called at 0x4d1c03a); 4028 (`OPUS_RESET_STATE`) at
  0x4d1db0c reuses a decoder. Other entry points: `opus_multistream_decoder_get_size` 0x4d20b10, `_init` 0x4d20b80,
  `opus_decoder_get_size` 0x4d23390, `opus_decoder_init` 0x4d233e0, `opus_decoder_create` 0x4d22ea0 (no callers),
  `opus_decode_native` 0x4d21e50, `opus_decoder_ctl` 0x4d230c0.
- MSM2's build has `ENABLE_UPDATE_DRAFT` (the RFC 8251 decoder changes, off by default in 1.2.1's configure and
  win32 config): without it, hybrid packets decode with the old folding at band start+1 and differ by up to 0.4 of
  full scale at 8-16 kHz for one or two packets.
- `port/third_party/opus` is libopus 1.2.1's decoder subset (BSD, `COPYING`), built with OPUS_BUILD, USE_ALLOCA,
  HAVE_LRINT(F) and ENABLE_UPDATE_DRAFT, no RTCD and no SIMD. Its only x86 intrinsic in this build is
  `float_cast.h`'s `float2int` under `__GNUC__ && __SSE__` (cvtss2si, the same rounding as `lrintf`, which other
  targets use). `DecodeOpus` (`port/wwise/opus.cpp`) decodes every packet, drops the pre-skip and keeps the header's
  sample count, as vgmstream does.
- FFmpeg's Opus decoder (which vgmstream uses) is not libopus: it differs from libopus by up to 0.8 of full scale on
  transients, so it is a reference only for channels, rate and length.

## Bank reader

`msm2::wwise::ReadBank` (`port/wwise/bank.cpp`) reads BKHD, DIDX/DATA and the HIRC objects: State, Sound (source:
plugin 0x00040001 Vorbis or 0x00140001 Opus, stream type, media id), Action (every version 145 type in wwiser's
`CAkAction__Create` table), Event, RanSeq, Switch, ActorMixer, Layer, Attenuation, the LFO, Envelope and Time
modulators, and Bus and AuxBus (parent, props, positioning, aux, HDR bits, ducks, effect slots and mixer, metadata,
RTPC curves, states; 481 buses and 355 aux buses in `init`). The node base follows `CAkParameterNodeBase__SetNodeBaseParams`: FX and metadata slots, bus, parent,
props and ranges, positioning (an automation path unless the 3D position type is Emitter), aux, advanced settings,
state chunk, RTPC curves. It does not read effects (16, 17; a source plugin's sound names its CAkFxCustom
parameter object, 17, as its media id), music (10-13) or audio devices (21). The 94 hero events of dev/abilities_ground (Miles) are in 14 banks: the
`chr_playable_` traversal (shared, spidermiles), foley, vanity (cloth_spih_tactical, foot_spim_classic, foot_spih,
hand_default), design and finishers banks, `wpn_gdgt_webshooter`, `nv_switch_master_heroes`, `haptics_global`
(controller), `amb_i20_city_global` and `phys_wood_tree`.

## Event resolver

`msm2::wwise::EventVoices` (`port/wwise/player.cpp`) lists the sounds one event can start, with the switches and
states given, over a `Hierarchy` of loaded banks. It follows Play (0x0403) actions to their target and PlayEvent
(0x2103) actions to another event, adding the action's DelayTime (AkPropID 0x0f, ms) and each node's InitialDelay
(0x3b, s). A random/sequence container yields every playlist child, a layer every child, a switch the children of
the package for the current state or switch value (its default switch when unset). Each voice's volume is the sum
of Volume (0x00) and MakeUpGain (0x06) over the node and its parents plus the props of their current states (RTPC
parameter ids 0 and 7); a ranged prop counts as its value plus the mean of the range. A sound loops by its Loop
prop (0x3a, 0 forever); a continuous container (bit 3 of its flags) loops by its sLoopCount, a step container never.

## Random and sequence picks

`port/wwise/random.cpp` is the exe's CAkRanSeqCntr choice of the next child (`msm2/wwise_random.h`).

- Generator: AKRANDOM, a 64-bit LCG at 0xc2e9d00 (`seed * 0x5851F42D4C957F2D + 1`, value `seed >> 33`), seeded
  with `_time64(0)` at sound engine init (0x4d5eb82), so MSM2's picks differ per boot.
- Container fields (bank loader 0x4de4dca): +0x13a avoid-repeat count, +0x13c bits 4-5 random mode (1 shuffle),
  +0x13d bits 0-2 mode (1 sequence), bit 3 weights in use (set by the playlist reader 0x4de52f0 when a child's
  weight is not the default 50000; the bank's `_bIsUsingWeight` is not read), 4 reset at each play, 5 restart
  backward, 6 continuous, 7 global. The playlist +0x108 is {id, weight} pairs (vtable 0x8c22550) or ids
  (sequence, 0x8c225b8); a random playlist refuses a child listed twice (0x23).
- State: a global container keeps one CAkRandomInfo (0x4dac860, 0x4dacff0, weights 0x4de29f0) or CAkSequenceInfo
  (0x4dac8a0) at +0x120, others one per game object in the map at +0x110.
- Random pick 0x4de46b0: a new cycle starts when the counter of unplayed children is 0 (a continuous container's
  loop state ends it after its last loop); the value `rand % remaining weight` (or `% remaining items`) walks the
  children that are open (shuffle: not played this cycle and not blocked; normal: not blocked when avoid-repeat
  is on). Normal mode (0x4de5700) blocks the last min(avoid, n - 1) picks; shuffle blocks at least the last one.
- Step pick (0x4de3300, one child per post): child 0 when there is one, else the next in sequence (forward, at
  the end back to 0 or, restart backward, turning) or a random pick. A child that is not loaded is skipped
  there; the port fails on it instead.
- Music playlists (CAkMusicRanSeqCntr, 0x4d0f6e0 / 0x4d0f800) use the same CAkRandomInfo and an
  AK_MusicPlaylistSelect callback (0x4d73c10); not ported (the bank reader skips music objects).

## Action randomizers

The same generator draws an action's ranged properties and the play probability (`msm2/wwise_random.h`).

- Integer range (0x4d87fe0, RANGED_MODIFIERS {min, max}): `min + trunc(r * (1 / (2^31 - 1)) * (max - min) + 0.5)`
  in double; no draw when max == min. The action's DelayTime (prop 0x0f, 0x4dfcdb0) and TransitionTime (0x10,
  0x4dfce70) are the prop value plus this over the prop's range; the delay is drawn when the event is posted.
- Float range (inlined, e.g. the container transition at 0x4de54ba): `float(r * (1 / (2^31 - 1)) * (max - min)) +
  min`; no draw when max == min. The seek and set-volume/pitch actions' values use it as base + range; that they
  use this instance of the template is inferred, not traced.
- Probability (CAkActionPlay execute 0x4e456d0, block 0x4e458c8): with prop 0x11 set, 0 % plays nothing without a
  draw, otherwise the play is skipped when `r * (100 / (2^31 - 1)) > percent`. 59 hero play actions set it
  (20-80 %). The transition time is drawn after it.

## Runtime player

`msm2::wwise::Player` (`port/wwise/player.cpp`) runs posted events over time: actions wait for their delay and run
at the start of a 512-sample audio frame (exe settings 0xaaae90c = 512, 0xaaae904 = 48000 Hz). Play walks the hierarchy as the resolver does, picking one child per
random/sequence container per post (state per game object or global); Stop_E/Stop_E_O remove the target's voices
(all objects / the action's); SetState and SetSwitch set gamesyncs; Seek_E/Seek_E_O move the target's voices to the
drawn position (a fraction of the sound when relative); Set/ResetPitch and Set/ResetVolume keep a modifier per node
and object (absolute or offset values, reset to 0) that ramps over the transition time and adds to every voice
under the node; a play action's transition time is a fade-in. Each audio frame a voice's gain adds OutputBusVolume
(prop 0x18, state param 0x2b) over its nodes and Volume + BusVolume (0x00, 0x05) with their states up the bus
chain from the nearest node's output bus, plus the RTPC curves on Volume, MakeUpGain and OutputBusVolume (nodes) or
Volume, BusVolume and MakeUpGain (buses); its pitch adds the Pitch curves of its nodes and Pitch with its states and
curves up the bus chain. Media come from the bank or, streamed, from the
asset `0xE000000000000000 | media id`. The mix resamples linearly by pitch and puts mono on both channels at -3 dB.

RTPC curves are the exe's CAkConversionTable {GraphPoint* points; u32 count; u32 scaling}, ported exactly in
`port/wwise/curve.cpp` (`msm2/wwise_curve.h`). Build 0x4cf39e0 (copies at 0x4d0abb0 and 0x4de66b0) allocates
(n + 2) x 20 bytes: the 12-byte points with sentinels {-FLT_MAX, first y, constant} and {FLT_MAX, last y, constant}
around them, then 8 bytes {a, b} per segment, b = dy and a = 1 / dx, then by interpolation: constant a = 0, linear
a = dy / dx, sine and sine-recip a x pi/2, S-curve and inverted S-curve a x pi, log1 b x -0.5, exp1 b x 0.5. Eval
0x4cf34f0 walks from the cached segment, takes t = (x - from) a and, through the jump table at 0x4cf39b8, returns
t + y (linear, constant) or the segment's polynomial; the scaling then maps the value: 2 (dB, values in [-1, 1])
sign x -20 log10(1 - |v|) with a bit-trick log, 3 a fast 10^v (0 below -37), 4 that of v x 0.05. Every hero
Volume curve is scaled 2 and additive (accumulation 2). A curve's x is its game parameter's value on the voice's game
object, else the global value (game object 0), else the default from init's STMG chunk (u16 filter behaviour, f32
volume threshold, u16, u16, state groups, switch groups, then u32 n x {id, f32 value, u32 ramp type, f32 up, f32
down, u8 built-in}).

Only voices whose bus chain ends on init's "System" device 3859886410 (plugin 0x00AE0007) are mixed. init has
three more devices: Wwise Motion 1156359885 (0x01FB0007, the controller's haptics; its top bus is 991002117),
Controller Speaker 1334442663 (0x00B30007) and No Output 2317455096 (0x00B50007). In the 14 hero banks 1,270
sounds go to Wwise Motion, among them all 517 Seismix 0x00830402 and 14 0x00840402 sounds; the other 20,089 go to
System through master 2392784291.

HDR: every hero sound reaches the speakers through HDR bus 3587590657 (bIsHdrBus, exponential release; threshold
0, ratio 2 or the exclusive RTPC 1672270189 on parameter 0x24, release 0.05 s; its EQ shareset 750878164 has one
band on at 0 dB gain). The exe's volume pass 0x4dd3630 runs once per audio frame:
- Buses, top down: each bus's +0x14 is its level in dB down to the device (20 log10 of its gain plus its parent's).
- Voices (0x4e3bc30): a connection's level +0x19c is 20 log10 of the voice's gain (its volume, fades and
  attenuation) plus its output bus's +0x14. When the voice's byte +0x200 has bit 7 and minus its envelope (vf 0x60
  of its VPL node when +0x13f bit 0, else 0) is below its active range +0xc0, the level plus the envelope raises
  the HDR bus's peak +0x1c8. The voice keeps, per HDR bus, its own compressed level: threshold + o, plus
  (level - threshold - o) (1 - 1/ratio) when positive, o being the HDR bus's +0x14.
- HDR buses (0x4dd3f90, CAkHdrBus of 0x1e0 bytes made by 0x4dd3000 when the bus flags 0xe0000 are set): target =
  threshold, plus (peak - o - threshold) (1 - 1/ratio) when positive; the window top +0x1cc takes a higher target
  at once and otherwise moves to (1 - c) target + c top, c = expf(-512 / (48000 release)) (+0x1d4); +0x1d0 =
  top + o; the peak goes back to -4096. Threshold, ratio and release come from 0x4dd6330 / 0x4dd6230: an RTPC
  curve on parameter 0x22, 0x24 or 0x23 when the bus has one, else the prop 0x1b, 0x1c or 0x1d, else the AkPropID
  defaults at 0xaaae5c0 (96, 16, 1; HDRActiveRange 0x21 is 12). The linear release mode keeps the top in linear
  gain; it is not ported (no hero bus uses it).
- Gain (0x4e3c3e0): each connection's gain is multiplied by 10^((o - max(+0x1d0, own compressed level)) / 20),
  with the exe's fast Pow10 and log (`msm2/wwise_curve.h`).

The port follows these steps with dB sums for the levels. Two parts are not traced and are inferred: which voices
have bit 7 (the port counts every voice) and where the active range comes from (the port takes prop 0x21 of the
nearest node with bOverrideHdrEnvelope, else the top node; 6,093 hero nodes set it to 0, so those never raise the
window). 6,517 hero sounds have bNormalizeLoudness and
bEnableEnvelope in their advanced settings (wwiser `bOverride*` bits 0-1). Both come from the media's `akd ` chunk
(1,736 of 1,858 hero media; parsed by 0x4daf740 into the source's +0x10): f32 loudness normalization gain (linear,
0.26-0.69 in the samples read), f32 downmix normalization gain (1), u32 envelope points, f32 envelope peak (dB),
then 6-byte points {u32 sample position, u16 attenuation in dB below full scale; the peak is minus the least}.

`ReadAnalysis` retains those gains and packed points on the decoded `Pcm`. `Analysis::Envelope` ports source
vf0x90 (0x4db0110) and the generic reader 0x4db2e10, reached by source wrapper 0x4dadd80. The source clamps
decoded sample position minus its pipeline delay to zero. The reader scans from its cached segment, resetting
to the first point after a seek or loop, interpolates attenuation in sample space in the original arithmetic
order, and returns minus that attenuation minus the media peak; after the last point it holds its value. A
missing chunk or empty envelope returns zero. The player evaluates at its decoded position before the audio
frame, when the nearest envelope override enables it, and adds the result to the level that raises the HDR
peak. Its source position and pipeline timing still need comparison with a recorded voice; the recorded HDR
bus window alone checks the aggregate.

Normalization gain is read by the VPL gain update 0x4ded740 (callers 0x4debec4 and 0x4decc12): with media
analysis it always takes the downmix gain at +4, and multiplies the loudness gain at +0 when the source PBI's
+0x156 bit 5 is set. Missing analysis gives gain 1. It multiplies the fast dB-to-linear gain and caches the
dB sum; unchanged dB keeps the previous gain. `Analysis::Gain` supplies this media factor to the mix after
the HDR volume pass. The player's setting comes from the nearest analysis override's bNormalizeLoudness.
The full VPL volume and positioning chain still needs replay.

`HdrWindow::Update` is the exponential 0x4dd3f90 step, including the changing flag and peak reset. Release
uses the exe's 512-sample frame size; the old player used Wwise's default 1024 and has been corrected.
`wwise_hdr_oracle` compares 200,000 random updates, including changed release parameters, with the exe.
On dev/hdr-ground it also compares all 19,120 pre/post calls using the cached parameter lookup results:
1,172,080 checks, zero mismatches, no missing dumps. The bus level is always -6.113458 dB, and peaks never
exceed -6.305679, so its threshold-0 window remains at 0. This recording cannot discriminate voice peak
participation. No whole-set or Feel verification is claimed.


Continuous containers (20 in the hero banks, all random, most looping forever; transition modes 0 none x1, 1
crossfade amp x9, 2 crossfade power x3, 5 trigger rate x7) play a chain of children per post. Traced:
- The continuation item (40 bytes, the PBI's list at +0x388) is {container, CAkRandomInfo*, loop state, ..}; the
  loop state at +0x10 is {s16 loops left, u8 flags: 1 looping, 2 forever}, from the container's loop count.
- The pick 0x4de3730: no children, no child; one child counts the loop down (not when forever) and fails at 0;
  random containers get a fresh CAkRandomInfo on the first pick and then SelectRandomly with the loop state, which
  fails when a new cycle would start after the last loop. Sequence containers step with 0x4de49d0 (not ported).
- The first child (0x4d9e7cd): the pick, the mode (0x4de5470), then always the transition time 0x4de54b0
  (base + the float randomizer over [min, max]; a container with an RTPC on param 0xF is not ported).
- The next child (CAkContinuousPBI 0x4e403c0): the pick (failure ends the chain), then the transition time again
  only for modes 1-3.

From Wwise's documented behaviour, not traced: the next child starts at the current one's end (none, sample
accurate), the transition time before it with a linear crossfade (amp; power also linear, counted as skipped),
that long after it (delay) or after its start (trigger rate). A child that renders nothing (a source plugin) ends
its chain. Stop actions end the chains under their target.

Not ported, counted by `Player::skipped`: the output to the other devices, source plugins (SoundSeed Woosh
0x00780002, Sine 0x00640002), media with more than 2 channels (downmix), game parameter
actions, game parameter ramping (applied at once), built-in game parameters (default used), RTPC curves on other
parameters or of a type other than a game parameter, set/reset actions on buses, ducking, fade curves other than linear (applied at once),
attenuation and positioning, effects. Node props with a range still use the mean of the range. The 0x00830402
sounds name a CAkFxCustom with a 774-byte block of synthesis parameters (frequencies, gains, envelopes) and no
media: Sony's Seismix haptics synthesizer (company 64; source plugin vtable 0x8c4fee0, Init 0x4f0c640, Execute
0x4f0c480, GetDuration 0), registered in .data at 0xaab78f8 (create 0x4f08bc0, params
0x4f08c20; allocations tagged `...\wws_gattaca\acx\sdk\plugins\akw2\factory\seismix_plugin.cpp`); 0x00840402 at
0xaab7818 (create 0x4f087f0, params 0x4f08850) is its sibling from the same factory. SoundSeed Woosh 0x00780002
registers at 0xaaaf718 (create 0x4e71ef0, params 0x4e73100).

## Tests

`wwise_bank_test` reads all 3,018 soundbanks in the install (`data/msm2/asset_list.txt`): every object it reads ends
at its section size (383,000 objects with 1,353 buses; 87,526 events, the same count as a Python HIRC scan).
`tests/wwise/wwiser_refs.py` writes 13 hero banks and `init` with one line of fields per object from wwiser's XML dump
(prop values as the raw u32 at wwiser's offsets, and init's STMG game parameters) to `data/audio/wwiser`. The test
prints the same fields from its structs: 30,070 objects, 0 lines differ.

`wwise_curve_oracle` builds 100,000 random curves (1-8 points, every interpolation, scalings 0-4) through the exe's
0x4cf39e0 and the port, compares the built tables byte for byte, and evaluates each at 50 points through 0x4cf34f0
and `CurveTable::Eval`: 0 built differently, 5,000,000 evaluations, 0 mismatched. Planted changes (log1's b factor,
the S-curve's clamp) fail it with 35,828 tables and 2,020 evaluations.

`tests/wwise/vgmstream_refs.py` writes every Vorbis and Opus medium of the hero traversal (shared, spiderpete,
spidermiles), foley and footstep (spih, spim_classic) banks, whole, with vgmstream-cli's `-i` decode (loops ignored)
to `data/audio/vgmstream` (7,842 media, 540 MB). `wwise_wem_test` decodes each: same channels, rate and length as
vgmstream, and every 16-bit sample within 1 of vgmstream for Vorbis (830 media, 74,286,533 samples; stb_vorbis and
libvorbis round floats differently) and within 4 of the exe's own libopus for Opus (7,012 media, 174,235,875 samples;
6,920 within 1). The exe runs in the test process through `swingoracle`, with memset/memcpy/memmove bound and a TEB
at gs whose stack limit is 0 for `__chkstk`; the remaining difference is the exe's SSE comb filter and inner products
(RTCD), which sum in another order than the C ones.

`wwiser_refs.py` also writes wwiser's TXTPs for the 13 banks (`-g -gv=0dB -gwd`: one file per event and switch or
state combination, 1,710). `wwise_player_test` resolves each TXTP's event with its gamesyncs and compares the
leaves (media or plugin, volume to 0.01 dB, delay to the ms, loop count): 19,745 leaves, 0 differ. wwiser plays
nothing for a switch group a TXTP does not set, so the test sets such groups to 0.

`wwise_random_oracle` builds 20,000 random containers (1-10 children, default or random weights, avoid-repeat
0-10, normal or shuffle, random or sequence, restart backward or not) as the exe's container fields and playlist,
with its allocator redirected to the host, and runs 60 picks on each through the exe's SelectRandomly (with and
without a loop state) and step pick: 1,200,000 picks, the index, loop result, seed and every CAkRandomInfo field
after each equal. Planted changes (shuffle's minimum avoid list, the walk's start value) fail it. It then draws
200,000 integer ranges (a fifth of them empty) through the exe's 0x4d87fe0: value and seed equal.

`wwise_analysis_oracle` compares the reader with all three exe entries above, including each cached cursor,
on 100,000 random packed envelopes and all 7,842 saved media (7,699 `akd ` chunks). Cases include repeated
sample positions, exact point boundaries, backwards seeks, loops and pipeline delay beyond the decoded
position: 34,312,109 checks, zero mismatches. Shared build 72c09861, all six Wwise tests pass; Linux and
Windows plugin headchecks pass. This proves the envelope reader, not the whole audio mix or Feel acceptance.

`tests/wwise/take_calls.py` writes a take's hero Wwise calls (the hook's posts, switches, states and RTPCs, on the
take's audio.wav clock) to `data/audio/takes/<session>.tsv`; `wwise_take_render` plays them through the Player
from `init` and the 14 banks into a wav. dev/abilities_ground (925 posts, 185 s): the hero sounds' bursts fall
where the take's do; continuous container 358944329 (crossfade amp, 1 s, forever) starts 23 times, each ended by
the take's stops, the longest running children 2-8 from 112 to 128 s; 202856219 (trigger rate) ends at its child,
which goes to Wwise Motion. 373 voices go to Wwise Motion (295 Seismix, 78 media). The take sets 17 game
parameters on the 3 hero objects. The take also has the city bed, and ours is 5.0 dB louder on average (mean
-28.5 dB against -33.5; -26.4 before HDR, -25.8 before RTPC curves, -18.8 with the Motion voices, -17.2 before bus
volumes) without loudness normalization, the HDR envelope or attenuation (382 and 380 of the take's sounds use the
first two); 29 RTPC curves on parameters 3, 4, 16, 17, 24, 29-32 and 38-40 are not applied.

After analysis/envelope and the 512-sample correction (shared a0387580), the same dev/abilities_ground calls
render at mean -37.6 dB, peak -7.6, against the recording's mean -33.5 and peak -7.6. The recording includes
the city bed, whereas this player renders hero events only. Evidence: data/scratch/swing-port/audio/analysis-render.log
and abilities_ground_analysis.wav; inspected six-frame reference sheet sheet_analysis.jpg shows Miles perched,
dropping into the street, moving by dumpsters and wall-running. This is diagnostic audio evidence, not a demo
or side-by-side acceptance. Seven Wwise tests pass; expanded media analysis/gain oracle: 50,469,689 checks/0.

## Positioned ray gain pass

0x4db67e0 evaluates the prepared emitter/listener ray (0x98B), not the object distance itself.
Ray+0x30 distance, +0x34 emitter angle; output+0x3c/+0x40/+0x44 dry/game/user-aux gain and+0x88
cone interpolation fraction. Its prepared gain+0x6c multiplies all three last. Attenuation runtime
selector slots0,1,2,7,10,13,16 at+0x1f8 select the conversion tables at+0x30 (24B each, cursor+0x10).
Selector0xff is absent;0xfe uses a global default for the latter four roles. 0x4d69170 disables
obstruction when the attached context vf8 says so; occlusion is independent. Cone volume comes from
behavior+0x180 in dB, angles from attenuation+0x18/+0x1c in runtime units.

port/include/msm2/wwise_attenuation.h supplies explicit context, mutable curve cursors and the modulation
lookup boundary0x4d77560. Native pass/order vs executable:100k contexts/1449817 checks/0 on5d9084de.
Bank/runtime setup, ray geometry and Player integration remain pending; recorded comparison needs
ak_ray_gain inputs. The port does not infer missing context/modulation values.

The native bank loader 0x4e018d0 prepares attenuation curves differently from a general RTPC curve.
If any volume selector (slots0,1,2,7,10,13,16) uses a curve, scaling0 becomes scaling4 (dB-to-linear);
scaling2 shifts every ordinate by1 and rebuilds the coefficients with scaling0. Other scalings and
filter-only curves retain their authored scaling. Cursors start at1. Cone angles use one multiply
by float bits0x3c0efa35 (half radians per degree); the remaining three parameters retain their bits.
AttenuationTables owns these prepared tables and Bind supplies the bank-default ray context. Current
RTPC cone volume, obstruction enable and modulation/default-curve inputs remain explicit host inputs.
wwise_attenuation_init_oracle executes the original loader/table builder/evaluator with only memory
allocation/copy hosted:10000 random objects plus7279 real attenuations from all3018 installed banks,
113299 curves,2396558 checks/0. RTPC registration is outside this table-preparation comparison.

wwise_attenuation_replay <session> checks each captured first ray against the full native0x98-byte
post state. ak_ray_curve provides exact prepared points, scaling and starting segment; ak_ray_mod
provides the live lookup result (entry stack input+0x28, output pointer+0x30). Helpers are nested by
thread and record order. Null attenuation is allowed only for rax0, required missing data fails.
Corrected dev/audio-ray-modulation:77994 rays/0, including1717 modulated calls. This establishes the
ray pass on recorded inputs; geometry, multi-ray mix, full-set replay and Player integration remain open.

## Parameter hierarchy conversion

`ReadParameter` ports0x4d77560: a query matches binding control id(+0) and parameter id(+8), scans each
child/parent(+0x78), then the first nonnull defaults chain(+0x80). A property-mask bit avoids the embedded
subscriber vf3 lookup; absent/clear masks use the explicit ParameterEnv presence boundary. Bindings retain
their shared conversion cursor and two cached input/value pairs, rotating only after evaluation. UCOMISS/JNE
cache tests preserve native unordered equality. Accumulation0 replaces/returns early,1 adds in native operand
order,2 uses native max; other values retain output while still reporting a match.

Shared0f796d5b `wwise_parameter_oracle`:200k cases,81.6M value/cache/cursor/order checks,0 mismatches;
1,205,528 matches and3,382,840 property queries. Six parent/default nodes and twelve aliased bindings per
case,8 sequential queries, both FTZ/DAZ modes; cached NaNs, zero/subnormal inputs, sentinel misses and every
curve interpolation/scaling. Native curve evaluation executes in the oracle, only property presence hosted.
The same test with the parameter reader/oracle arithmetic compiled TSE_SIMD_PORTABLE passes81.6M/0.
Binding initialization/subscription and Player/ray integration remain separate; callers supply actual cache
state. Logs data/scratch/swing-port/audio/parameter-{headcheck,oracle,portable}.log.

## Listener geometry and built-in parameters

`wwise_position.h` ports ray geometry0x4db82a0, listener spherical angles0x4dba790,
listener transform setter0x4dbbbf0 and built-in dispatch0x4df7d60. AkTransform has
float front/up followed by three double position coordinates. Ray+0..2f holds that
transform; geometry writes distance30, emitter angle34, listener angle38 and effective
scale60, preserving every other byte. Double position subtraction precedes float
conversion; squared lengths add Y,X,Z. Listener scale90 multiplies emitter scale78
only when their owning objects' +58 identities differ. A nonnull distance probe98
uses its owner's first position when count38 is nonzero, otherwise listener position;
probe distance changes attenuation but never the angular origin. Listener spherical
angles use unscaled geometric distance when the probe exists, otherwise ray distance.
Native polynomial/branch order is retained, including zero/NaN comparisons.

The transform setter copies up and front into the basis and computes up-cross-front
without normalization. Built-in ids1..9 are distance, azimuth, elevation, emitter angle,
obstruction, occlusion, listener angle and caller inputs8/9. Dispatch order is1,4,7,2,3,5,6,8,9,
filtered by the object's 9-bit subscription mask; angular outputs convert to degrees.
The parameter manager's actual subscription/value propagation remains outside this port.

`wwise_position_oracle` compares full rays, setter outputs, angles and ordered built-in
calls with the executable across400k cases/two float modes:2.2M checks/0. Includes
empty/nonempty probes, shared/distinct object identity, zero scales, coincident points,
axis boundaries, nonunit bases, subnormals and NaN front components. Initial geometry/
angles/dispatch shared d6bfebdfa passed1.6M/0, along with existing attenuation/parameter
oracles. `wwise_position_replay` expects `ak_ray_position` and exact pointer-checked
listener/emitter/owner/probe dumps; missing required targets and unmatched calls fail.
Fresh dev/swing-ray-position:681 recorded ray pairs pass with0 mismatches/incomplete,
486 same-owner and all native-null probes (shared469066f63). Player mix/Feel remain open.

`SelectListenerRays` ports0x4dbaa70: select ray listener key80, dry/game/user-aux
routing, divide by context reference gain only above the supplied native minimum,
and retain the smallest nonnegative field64 and its index in the selected array.
`NormalizeRaySpread` ports0x4db85c0: authored context spread/focus normalize each
ray's8c/90 values through native clamped polynomials before its gain is multiplied.
Both preserve NaN/signed-zero instruction semantics. Selection/normalization oracle
adds200k cases,0..16 rays, every route, identity filters, threshold boundaries,
arbitrary IEEE values, both float modes; combined4,004,194 checks/0, also portable.
These are mix preparation, not a stereo panner or a Player integration claim.

`PrepareRayFrames` ports0x4db7870's 0x34-byte spatial input for each ray: source
front/up/position, spread/focus, field64 metadata and channel mask. Listener flag94
false emits native neutral frames. Position type0 uses listener-relative identity;
nonzero types transform/scalewise translate the emitter position, and type2 also
transforms emitter orientation through the listener basis. An optional source frame
is composed in the original addition order. Spread/focus tables use the scaled
listener-space distance and share their conversion cursors, including aliased tables;
ray58/5c/70 supply defaults/limit, ray78 intersects the channel mask. No caller volume,
speaker matrix or stereo law is invented here. The output is the input of the pending
native panner/mixer dispatch4db9730.

100k spatial-preparation cases compare whole output arrays and both curve cursors:
1..8 rays, position types0..3, enabled/disabled listener spatialization, transformed
and untransformed frames, none/either/both/aliased curves, signed zeros/subnormals and
NaN source orientation. Combined geometry/selection/preparation oracle700k cases,
4,303,579 checks/0 on native and portable arithmetic. Runtime tests still need actual
recorded geometry and downstream integration before claiming positioned audio.

## Gameplay SoundSource parameters

`sound_source.h` ports component set2d38870/2d38900 and reset2d38590. The caller
supplies the actual thread identity result of30838d0, which compares TLS+b0 with
globala018c98. Calls on other threads queue to component handle1c without mutating
the cache. Direct calls search the ordered24-byte records at178/count184/capacity180.
UCOMISS/JNE treats unordered like equal for active duplicate suppression. A changed
entry sets flags bit0 and updates value, retaining its stored diagnostic name. New
entries use native `Final-Build Game Parameter`, preserve reserved bytes and send the
caller's name on the first dispatch. Full capacity reports overflow without mutation.
Reset only clears active bit0 and sends resets when a matching active entry exists.
Source handles at48/stride12/count154 receive ordered calls. Lower source2d53300/
2d52830 and queued2d4c400/2d4c390 services remain explicit required boundaries.

`sound_source_oracle` checks full guarded cache/component state and all boundary
arguments against the executable:200k scenes,2.4M retained operations,10,198,326
calls,7.2M checks/0 native and portable. This enables the existing Jump SoundParam/
SoundDeinit boundary; hosting and actual parameter-manager propagation remain open.

## Channel matrices

`wwise_matrix.h` ports default routing4dc79d0, LFE isolation4dc7e50 and speaker
mapping4dbf660. Configs retain native packed count/type/mask. Matrices are
input-major with output width rounded to8 floats; default clears the full padded
matrix, while LFE/speaker operations preserve padding and unvisited rows. The
ambisonic default route skips native sparse-channel holes for counts1..11.
Speaker mapping uses exact18-position coefficients for1..7 horizontal channels,
then the native separate identity pass for common height speakers. Unrecognized
horizontal layouts retain their native no-write behavior. Invalid buffer lengths
and layouts outside the original table domain throw, never substitute a panner.
Original complete helpers including real UCRT memset pass400k cases/600k guarded
matrix comparisons0. Source panning, device speaker caches and Player integration
remain pending.

`wwise_panner.h` adds native4dbf2d0 direction basis,4dca600 transforms (xyz writes,
fourth lane untouched),4dc4540 zero-spread direction samples and4dbe1d0 horizontal
speaker-pair powers. Basis normalization/near-axis fallback and pair half-plane
selection preserve IEEE comparisons and original operation order; power adds to
the two mapped channels in order, including identical indices. Full400k-case
oracle compares basis,transform,in-place,zero-spread and pair powers:2M checks0,
both native and portable. Native device-cache construction remains required;
the enclosing dispatch is checked below.

`BuildHorizontalPairs` ports4dc1f20 for native horizontal counts2..7, using the
actual device angles. The two/three-channel rings add two rear sectors; other
counts retain native channel order. The inverse pair coefficients retain native
reciprocal/multiplication order. Packed5067ac3 has different tiny/negative-angle
semantics from SinCosF: it evaluates existing vector-sine lanes on angle+0 and
angle+pi/2. Public Vsinf exposes that already-ported lane without another sine
implementation (shared math ownership ACK20:44). Extended400k oracle compares
builder buffers/guards plus all earlier panner outputs:2.4M checks0 native and
portable. Allocation/cache management remains open; outer spread dispatch is checked below.

SoundSource switches2d38b30 now share the same explicit thread/source boundaries.
The native48-byte cache suppresses identical existing values,retains unrelated
bytes,and atomically publishes appended entries; full capacity only reports.
`NameHash` ports307b760's native C-locale lowercase FNV1 (multiply then XOR,
null/empty0). Actual UCRT lowercase/native hash is checked on200k byte strings.
Combined parameter/switch retained oracle:4.8M operations/22,962,229 ordered calls/
14.6M full-state checks0,also portable. Skin audio application3654250 and lower
mixer lifecycle remain separate next steps.


`PanSpeakers` ports the complete native4dc5690 standard horizontal-speaker
matrix dispatch with eight translated math functions. It reuses the checked
DirectionBasis, TransformDirections, ZeroSpreadDirections, PanDirection and
DefaultMatrix ports. Spread/focus transformations, center blending, selected
input channels, native headphone mode, power normalization and padded-row
square roots retain native operation order. Mono through seven-channel native
horizontal layouts are supported; ambisonic, height and LFE domains are explicit
unsupported paths. Native speaker-pair and spread-template caches remain required
SpeakerPanEnv services, supplied from actual device inputs. Empty caches preserve
the native no-write branches. No executable mapping or game asset is needed by
the port; lift_panner.sh regenerates algorithm constants and source.

The whole native4dc5690 oracle controls only those two cache services, retaining
all original arithmetic and actual UCRT copies. It checks every padded matrix
word/guard, ordered cache queries and input immutability on40000 cases in two
MXCSR modes, all seven layouts, cache misses and continuous/grid-valued knobs.
Native and portable runs each pass120001 checks. This is a math/cache-boundary
port, not positioned Player playback or recorded-game verification.


`BuildSpreadSamples` ports native4dc2b30 and4dc8680 resize, using actual device+88
sample density. Horizontal sample counts round up to four; three-dimensional
spherical-cap rows round up to two with eight azimuths each. Existing native
SinCosF and Wine-UCRT crt_cosf ports supply all trigonometry. Native5*pi/4 uses
literal407b53d2 (a recomputed rounded expression gives407b53d1); the initial
mismatch and fix are retained in spread-initial.log. Buffer capacity growth is
capacity-oldCount+newCount; allocation failure returns2 without changing metadata
or samples. Success returns1, preserves untouched bytes and emits fourth lanes0.
Caller owns pool0 aligned allocation and release; no device-density default.
Native+portable oracle each80000 retained calls/9769 allocations/1937 failures/
240001 full-buffer,metadata and ordered allocation-argument checks0. Native
original math/resize/CRT runs, only pool allocator controlled. Valid domain is
channels1..7,finite nonnegative density and representable row counts; device
lookup/list lifecycle and positioned Player integration remain open.


`GetHorizontalPairs`4dc4ac0 and `GetSpreadSamples`4dc7bf0 now port persistent device
cache lookup/creation. Pair keys preserve the entire packed channel config;
spread keys combine channels with the3D sign bit. Cache hits retain existing
samples even if device angles/density change. Native growth starts at1 and adds
oldCapacity +oldCapacity/2 to oldCapacity; pair rows reallocate while spread rows
allocate/move ownership/free their prior table. Failed creation removes its newly
appended row, preserving unused bytes. All generators above are reused. Pool0
allocation/reallocation/free and the two device critical sections remain mandatory
SpeakerCacheEnv services; no process-global cache or arbitrary configuration.
The owner supplies native invalidation/teardown and retains returned borrowed rows.

Complete native cache math/builders versus typed ports:64000 retained lookups/
185240 allocator+lock calls/6595 misses/320000 checks0, also portable. Same-address
heap replay compares all allocated,untouched and released bytes,metadata,returned
pointers,lock/allocator order and live ownership. Native original trigonometry and
cache helpers run unchanged; only pool/OS locks controlled. Logs speaker-cache-
{oracle,portable}.log. Runtime Player/emitter/HDR integration remains open.
