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
  `vcb_list_aotuv603`. `msm2::wwise::Codebooks` reads it from the image `msm2::loadImage` loads.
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
`CAkAction__Create` table), Event, RanSeq, Switch, ActorMixer, Layer, Attenuation and the LFO, Envelope and Time
modulators. The node base follows `CAkParameterNodeBase__SetNodeBaseParams`: FX and metadata slots, bus, parent,
props and ranges, positioning (an automation path unless the 3D position type is Emitter), aux, advanced settings,
state chunk, RTPC curves. It does not read buses (8, 18, in Init and the master banks), effects (16, 17), music
(10-13) or audio devices (21). The 94 hero events of dev/abilities_ground (Miles) are in 14 banks: the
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

## Tests

`wwise_bank_test` reads all 3,018 soundbanks in the install (`data/msm2/asset_list.txt`): every object it reads ends
at its section size (383,000 objects; 87,526 events, the same count as a Python HIRC scan). `tests/wwise/wwiser_refs.py`
writes 13 hero banks with one line of fields per object from wwiser's XML dump (prop values as the raw u32 at wwiser's
offsets) to `data/audio/wwiser`. The test prints the same fields from its structs: 28,005 objects, 0 lines differ.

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
