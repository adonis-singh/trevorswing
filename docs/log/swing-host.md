# swing-host log (swarm agent: ported MSM2 swing in the GTA host)

## Handoff

(2026-10-01 02:00)
- Claim: replace the stand-in swing in the GTA plugin with the ported MSM2 swing states.
- Done: attach point read 0xf475b0 ported (`port/attach/point.cpp`, `msm2/attach_point.h`), oracle test
  `attach_point_oracle` 0 mismatches on all 18 test set sessions.
- Next: host tuning snapshot from recordings, PortedTraversal (hunter + swing OnEnter/UpdateMotion/Update/
  CheckTransitions) in `gta/plugin/src/msm2host/`, offline check, GTA session.

## 2026-10-01 02:00: attach point read 0xf475b0

- TransitionSwing reads the attach point through 0xf47550 -> 0xf475b0 (docs/re/attach-points.md had it as debug
  draw only). It moves the selected point toward the hero by up to 1 + 5 x setting 0x5b and picks the arc pivot
  (anchor or point). Section "Attach point read 0xf475b0" in docs/re/attach-points.md.
- `data/build-swinghost/tests/attach/attach_point_oracle data/recordings tests/testset.txt`: 18/18 sessions PASS,
  0 mismatches (e.g. abilities_ground 241080 checks, swing_dive 247244), recorded states 1877 per session max and
  8 mutations each (flat faces, anchor mode, reject, stick, W, setting 0x5b, H).
