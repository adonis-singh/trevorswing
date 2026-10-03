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

Next: repaired `data/recordings/dev/hdr-ground` has 8,553 HDR window pre/post pairs and recorded object
positions/listeners. Compare the original bus update and inspect the normalization gain's caller before
applying it to the player; then distance attenuation.
