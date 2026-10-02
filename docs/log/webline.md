# webline

The web-line system [cache+0x2e8] (HeroRopeManager, vtable 0x5395950): the ropes the hero shoots, their
polyline, waves, sway, hand curve and strands. RE notes: `docs/re/webline.md`; spec `harness/hook/specs/testset/webline.spec`.

## Done

- bf4cb61a `port/webline/rope.cpp`: UpdateRope 0xaafef0 (release / retract, aim point, frame, travel, polyline
  with waves, ripple and released sag, fixed polylines, timers), FarEnd 0xaad4c0, CaptureFrame 0xab52f0,
  KillRope 0xaac940, Sway 0xaaf1f0, Window 0xaad260, Tune 0xaabbf0, StepToward 0x3114020.
  `port/webline/hero.cpp`: Hero vf+0x88 HandCurve 0x10e9af0, vf+0x90 Strands 0x10ea3f0, noise 0x10eb920.
- 45bbc2b9 `tests/webline/webline_oracle`: the exe's 0xaafef0 on a fake manager (Hero vtable copy, engine slots
  stubbed) against the port on the same memory, plus unit checks of strands, hand curve and sway.
  200,000 cases, 0 failed.

## Oracle setup that matters

- 0xa019980 is the 4x4 identity only after the startup initialiser 0x294fa0 runs; FarEnd reads it for a slot
  without an entity. Without it the far end's y/z came out as the bare position (the mismatch that looked like
  a rounding difference in the polyline).
- 0xaafef0's powf (0x506fc8f) reaches ucrtbase's error path on negative travel or shape: needs the msvcrt debug
  channel off, kernel32 stubs (IsBadStringPtrA, GetLastError, SetLastError, TlsGetValue) and a TEB in GS.
- The exe writes strand[k][count - first] unchecked: a swing line (kind 2) with points < first (up to 12 with
  the 8 hand points) writes outside the record. Cases keep kind-2 configs at 13+ points.
- The game runs with FTZ|DAZ (`ts::set_game_mxcsr()`).

## Handoff

Next, in order: the API (acquire 0xaac7a0 / 0xaabd20 / 0xab2800, far end set 0xab5290, release 0xab51d0 /
0xab25e0 / 0xab5230 / 0xab5170 / 0xaae910), the manager update 0x10e9550 / 0xaaad00 and slot refresh 0xaab420 /
0xaab480 / 0x10eb680, splat 0xab39a0 and effect placement (+0x9a8 / +0x9ac); then Output polylines and strands
for the renderer, replacing the host's 1-px DRAW_LINE stand-in (host.cpp), and the corner lines.
