# swing-port

## 2026-10-03 — Codex resume, row 11 media analysis

Resumed the clean worktree from the Cursor handoff. Dropped the obsolete quota-block revert during rebase:
main already has the migration resolution in BLOCKED.md. No audio WIP was discarded.

72c09861: `Pcm` retains the WEM `akd ` loudness/downmix gains, peak and packed six-byte envelope points.
`Analysis::Envelope` ports source 0x4db0110, generic 0x4db2e10 and wrapper 0x4dadd80. The player's HDR peak
uses the envelope when the inherited setting enables it. Loudness gain and attenuation remain unported;
voice participation and envelope timing in the mixer remain inferred.

Shared build `data/build-head/72c098615da82f653d2b019b632071d9af404089`: Linux and Windows plugin headcheck
PASS; `ctest -R wwise` 6/6 PASS. `wwise_analysis_oracle`: 100,000 random envelopes, 7,842 media (7,699 akd),
34,312,109 checks, zero mismatches, including seek/loop cache resets, repeated samples, delayed position
clamping and bitwise output from all three readers. Evidence: `data/scratch/swing-port/analysis-tests.log`
and the shared build's `Testing/Temporary/LastTest.log`. No render or acceptance claim.

Next: repaired `data/recordings/dev/hdr-ground` has 19,120 HDR window pre/post pairs and recorded object
positions/listeners. Compare the original bus update and inspect the normalization gain's caller before
applying it to the player; then distance attenuation.

## 2026-10-03 — Normalization and HDR replay

6150b04a / 625d8821 / a0387580: normalization factor from VPL gain update 0x4ded740, and an isolated
CAkHdrBus exponential window update with exe oracle. The release callback in the first oracle had swapped
output arguments; corrected before queueing. Shared a0387580 headcheck PASS. All seven Wwise tests PASS;
analysis/gain oracle 50,469,689 checks/0; HDR oracle 200,000 random updates plus all 19,120 calls in
dev/hdr-ground, 1,172,080 checks/0, no missing dumps. Parameter lookup results are taken from the recorded
cache, not re-derived. Evidence: hdr-release-tests.log, hdr-ground-replay.log under data/scratch/swing-port.

The exe settings 0xaaae904/0xaaae90c are 48000 Hz/512 samples; player frame size corrected from 1024.
The recorded HDR release coefficient 0.807886779 matches 512 / (48000 * 0.05). The recorded bus window
stays at zero because all peaks are below threshold: it does not identify which voices contributed.

Audio render on the same old dev/abilities_ground call table: 925 posts, mean -37.6 dB / peak -7.6
(recorded mean -33.5 / peak -7.6, includes city bed). data/scratch/swing-port/audio/analysis-render.log,
abilities_ground_analysis.wav, sheet_analysis.jpg. Sheet inspected: Miles perches on the roof, drops by
the dumpsters, moves through the street and wall-runs. Diagnostic only, no Feel acceptance.

Next attenuation: ak_set_position captures front/up float vectors and f64 position at +0x18. Repaired
hdr-ground has 52,073 position calls, 20,511 multi-position calls, 1,897 listener-list calls. Attenuation
curves are already parsed (ReadAttenuation); property 0x46 is AttenuationID. Exe paths: 0x4db5810 and
0x4db67e0 evaluate ray attenuation; 0x4db7870 prepares positioned spread/focus; 0x4e3a580 calls it.
Saved disassembly under data/scratch/swing-port/{attenuation,attenuation_secondary,attenuation_rays,emitter_rays}.asm.

## 2026-10-03 12:42 — Consolidated anim-blend: native ray attenuation

Continued inherited swing-port worktree as the same anim-blend process. 5d9084de shared Linux/Windows
headcheck PASS. Native 0x4db67e0 ray gains in port/wwise/attenuation.cpp: distance dry/game/user curves,
cone volume, four modulation/curve gain channels and the prepared per-ray gain, in original order.
Curve selectors reuse their cursor, including aliased dry/auxiliary tables. The attached context's
0x4d69170 query gates obstruction; occlusion defaults remain active independently. No guessed distance law.

wwise_attenuation_oracle: 100000 random contexts, 1–8 rays each, 1449817 checks/0. Compares all0x98 ray
bytes, shared curve cursors and every modulation argument. Native curve evaluation and gain math run
unchanged; only attenuation object lookup, context refresh and modulation parameter lookup are hosted.
Covers absent/configured attenuation, custom/default/missing/aliased curves, all interpolation types,
linear/dB scaling, cone endpoints, zero inputs/gains and modulation presence/absence. Evidence
 data/scratch/swing-port/attenuation_{headcheck,oracle}.log.

Not wired to Player yet. Repaired hdr-ground supplies object positions/listeners but has no ray-gain
calls; requested a bounded ray/context/attenuation dump from sole harness owner. Next: bank/runtime
cone setup, native emitter/listener geometry, recorded ray comparison, then player positioning/mix.

## 2026-10-03 13:02 — Consolidated anim-blend: authored attenuation tables

8dda3ed9 shared Linux/all-targets and Windows plugin headcheck PASS. Native loader0x4e018d0 explains
why directly using authored bank curves would produce wrong ray gain: volume-selected scaling0
becomes4, scaling2 shifts by1/rebuilds, cone angles use half radians. AttenuationTables now owns
native prepared tables/cursors and exposes a default ray context; live RTPC overrides remain explicit.
Original loader numeric code, coefficient builder and evaluator run unchanged; only allocation/free/
memcpy hosted. 10000 random+7279 real objects/all3018 banks,113299 curves,2396558 checks/0. Existing
ray-gain oracle rerun1449817/0. Logs data/scratch/swing-port/attenuation_init_{headcheck,oracle,gain}.log.
No Player mix/render claim. Next: replay the harness's new ray-boundary take, then native geometry.

## 2026-10-03 13:12 — Captured ray gain replay

80c23848 shared Linux/all-targets and Windows PASS. wwise_attenuation_replay on repaired
 dev/audio-ray-modulation:77994 first rays,76146 configured,1717 modulated;77994 whole0x98-byte
comparisons/0 mismatches/0 incomplete. Native prepared tables and live parameter lookup outputs come
from nested helpers on the same audio thread; aliases share cursors. Context refresh bits are external
cached inputs. Missing nonzero attenuation, required/truncated curves or successful modulation fail.
This checks only the captured first ray; multi-ray mixing/geometry and Player positioning remain open.
Earlier dev/audio-ray-boundaries:67026 first rays/0 numeric mismatches,1654 incomplete calls FAIL
because my original modulation output stack offset was wrong. The harness correction is+0x30 (input
+0x28), retained old failure evidence. Logs data/scratch/swing-port/attenuation_replay{,_modulation}.log.
The game/contact sheet belongs to msm2-harness: audio-ray-modulation.jpg, Miles perch-jump/fall/ledge/crawl.

## 2026-10-03 15:30 — packed codebooks, executable-data loader removed

- Consolidated anim-blend continued the clean inherited swing-port branch. Codebooks now accepts/owns
  ww2ogg-format packed data (books then LE u32 offsets, final offset locating the table). Constructor checks
  the598-book count, zero first offset, strict order and table bounds. tools/wwise_codebooks.py imports only
  the installed library into ignored data/audio/packed_codebooks_aoTuV_603.bin:71991 data bytes/74387 packed.
  Runtime callers read the data file; removed the now-unused image loader/header/CMake source in this change.
- Independently compared all598 extracted entries/71991 bytes with the installed vgmstream aoTuV603
  library, all equal. Packed sha25600a93eab267d281401b1efd54e888a2e183299b9e6c446c48d09f701a89d9d27.
  Format source https://github.com/hcs64/ww2ogg/blob/master/src/codebook.cpp; no game-derived table committed.
- First build caught constructor Get name shadowing, corrected with explicit LE byte reads. Published420a9ee6
  Linux/all-target and Windows plugin PASS. Native codebook comparison598/0; existing decoder suite7842
  media passes:830 Vorbis/74286533 samples,7012 Opus/174235875 samples within existing1/4 tolerances.
  Player resolver1710 TXTPs/19745 leaves/0. Logs codebooks-{headcheck,tests,stdlib}.log and shared LastTest.log.
- Re-rendered unchanged dev/abilities_ground925 posts/189.7s from15 real banks, PCM WAV byte-identical to
  existing abilities_ground_analysis.wav; runtime openat trace has zero Spider-Man2.exe opens. Duplicate
  output removed after comparison; canonical audio retained. Inspected existing six-frame reference sheet
  sheet_analysis.jpg: Miles perched, by dumpsters, then street swinging and wall-running. Diagnostic only;
  positioned mix, hierarchy/modulation and native gameplay/audio-output integration remain open. Evidence
  data/scratch/swing-port/audio/codebooks-{render,openat,wave-compare}.log, sheet_analysis.jpg.

## 2026-10-03 15:57 — native parent/default parameter reader

- 0f796d5b adds wwise_parameter.h /parameter.cpp, ReadParameter0x4d77560 with typed nonowning parent/default
  nodes, shared bindings and caller-initialized cache state. No guessed binding lifecycle or Player wiring.
  Matching control/parameter ids, mask/subscriber-presence order, first defaults chain, cache priority and
  cursor/rotation writes follow native code. UCOMISS unordered equality and add/max operand order use simd.h.
- Shared Linux/all-target +Windows PASS. Original-executable oracle200k cases(two float modes) x8 queries,
 81.6M checks/0;1,205,528 matches and3,382,840 ordered property-presence queries. All native curve/math
  bodies execute, only subscriber vf3 hosted. Checks include12 shared/aliased bindings,6 parent/default nodes,
  repeated cache inputs, sentinel/NaN cache values, zero/subnormals, accumulation0/1/2 and unrecognized values.
- Compiled the reader and same oracle arithmetic through TSE_SIMD_PORTABLE, linking published shared library
  for the existing curve port:81.6M checks/0 as well. First scratch build lacked tests/common include, fixed
  without code changes. Logs parameter-{headcheck,oracle,portable,portable-build}.log.
- Codebook branch697c283b merged d3ae626c. No games, new render, full-recording verification or Feel claim.
  Next native binding initialization/subscription before this reader replaces Player parameter paths.

## 2026-10-03 17:08 — fresh obstruction boundary replay

On shared715709f0, wwise_attenuation_replay checks dev/swing-contexts579/579 first
rays:559 configured,21 modulated, zero incomplete inputs or numeric mismatches.
The newly captured native4d69170 obstruction answer is readable on every paired call;
required nonzero objects and successful modulation remain strict. Earlier repaired
audio-ray-modulation77994/0 and retained legacy-boundary failures stay as recorded.
Evidence data/scratch/swing-port/audio/ray-swing-contexts.log/exit. No Player geometry,
mix integration, native audio output or Feel claim; this session/contact sheet belongs
to msm2-harness and contains Peter perched/jumping/swinging/wallrunning.
