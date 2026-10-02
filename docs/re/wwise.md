# MSM2's Wwise data and the Vorbis decoder (PENDING row 11 step 2)

MSM2 runs Wwise 2022.1: soundbank BKHD version 145. Formats follow vgmstream (`src/meta/wwise.c`,
`src/coding/vorbis_custom_utils_wwise.c`, both from hcs's ww2ogg); vgmstream-cli is built in `~/Games/tools/vgmstream`.

## Soundbanks and media

- A `.soundbank` asset (`sound\banks\NAME.soundbank`) holds a Wwise bank from its `BKHD` chunk on: `BKHD`, `DIDX`
  (media index, 12 bytes per medium: u32 id, u32 offset in `DATA`, u32 size), `DATA`, `HIRC` (objects: u8 type,
  u32 size, u32 id, body; types 1 State, 2 Sound, 3 Action, 4 Event, 5 RanSeq, 6 Switch, 7 ActorMixer, 9 Layer,
  14 Attenuation, 16/17 Fx, 19/20/22 modulators).
- A medium in `DATA` is either whole or a prefetch: its RIFF `data` chunk declares more bytes than are present. The
  full stream of a prefetched medium is the asset `0xE000000000000000 | media id` (in `d/wem_a/b/c`).
- Codecs in the hero banks: `chr_playable_traversal_shared` 409 and `_spiderpete` 143 media, all Wwise Vorbis
  (fmt 0xFFFF); `chr_playable_foley_shared` 298 Vorbis and 1071 Wwise Opus (fmt 0x3041, not decoded yet).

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
- `msm2::wwise::DecodeWem` (`port/wwise/vorbis.cpp`) rebuilds the id, comment and setup headers and every audio packet,
  writes them one per Ogg page with exact granule positions (the last page at the header's sample count), and
  decodes with stb_vorbis (`port/third_party/stb_vorbis.c`, v1.22, public domain).

## Bank reader

`msm2::wwise::ReadBank` (`port/wwise/bank.cpp`) reads BKHD, DIDX/DATA and the HIRC objects: State, Sound (source:
plugin 0x00040001 Vorbis or 0x00050001 Opus, stream type, media id), Action (every version 145 type in wwiser's
`CAkAction__Create` table), Event, RanSeq, Switch, ActorMixer, Layer, Attenuation and the LFO, Envelope and Time
modulators. The node base follows `CAkParameterNodeBase__SetNodeBaseParams`: FX and metadata slots, bus, parent,
props and ranges, positioning (an automation path unless the 3D position type is Emitter), aux, advanced settings,
state chunk, RTPC curves. It does not read buses (8, 18, in Init and the master banks), effects (16, 17), music
(10-13) or audio devices (21). The 94 hero events of dev/abilities_ground (Miles) are in 14 banks: the
`chr_playable_` traversal (shared, spidermiles), foley, vanity (cloth_spih_tactical, foot_spim_classic, foot_spih,
hand_default), design and finishers banks, `wpn_gdgt_webshooter`, `nv_switch_master_heroes`, `haptics_global`
(controller), `amb_i20_city_global` and `phys_wood_tree`.

## Tests

`wwise_bank_test` reads all 3,018 soundbanks in the install (`data/msm2/asset_list.txt`): every object it reads ends
at its section size (383,000 objects; 87,526 events, the same count as a Python HIRC scan). `tests/wwise/wwiser_refs.py`
writes 13 hero banks with one line of fields per object from wwiser's XML dump (prop values as the raw u32 at wwiser's
offsets) to `data/audio/wwiser`. The test prints the same fields from its structs: 28,005 objects, 0 lines differ.

`tests/wwise/vgmstream_refs.py` writes every Vorbis medium of the three hero banks above, whole, with vgmstream-cli's
`-i` decode (loops ignored) to `data/audio/vgmstream`. `wwise_vorbis_test` decodes each and compares: 777 media,
70,348,128 samples, same channels, rate and length, every 16-bit sample within 1 of vgmstream (stb_vorbis and
libvorbis round floats differently).
