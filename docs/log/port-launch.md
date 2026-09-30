# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- State: started 2026-09-30 19:20. RE of CheckTransitions launch block in progress; no port code yet.
- Lock: none held.
- Next: write `launch.spec`, record `dev/launch-*` with `harness/pads/testset/point_launch.pad`, port the
  launch velocity (0x13a5ae0 launch block + 0x13a9170).

## Log
