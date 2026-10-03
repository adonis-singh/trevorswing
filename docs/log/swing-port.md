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
