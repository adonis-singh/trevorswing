# claude-refs

Workstream: hole-free MSM2 references for the perched side-by-sides (every script row has its own encoded image, so
sbs_host can render). Tool harness/present_reference.py; scratch data/scratch/claude-refs/ (run_refs.py: takes in
order under the msm2 lock, one lock per take; update_config.py: points a perch config at a new take;
spot_pipeline.py: claude-sbs's perch pipeline on this worktree; sheet.py: contact sheet through the map).

## Handoff

- Tool works: `MSM2_OWNER=<you> harness/present_reference.py record dev/<name> <session json> [--seconds S]
  [--like <old reference> --window N]`, `finish`, `map --out DIR` (a dry run of `map` on dev/peter_fall_answer_1004
  reproduces its video_present_map.json images, unavailable suffix and recording end exactly).
- Specs: hook/specs/present_reference/answer.spec (dev/peter_fall_answer_1004's 37-hook union), testset/perch.spec,
  testset/input.spec, present_reference/input.spec (at_input 0x113d250 TM + clock, ia_axis 0x348aad0 every caller),
  testset/camera.spec (claude-airfix's perched camera idle time): 326 hooks, the game runs at ~58 fps.
- Holds no lock between takes. Next: see the table below for which references remain.

## 2026-10-05

Takes run at ~58-60 fps; the old test-set references ran at 37-41 fps, so a window in rows covers less game time.
Each config's window becomes the new take's rows over the old window's game time, a `split` row likewise.
Replays drift (testset.1005-0709/high_swings wall-runs where testset.1004-0159's swing-jumps), so run_refs.py takes up
to 5 per pad and keeps the first whose hero states over that game time equal the old reference's (else the latest
first difference). Failed takes seen: a dropped image inside the script (EOS-unrelated, load), and two tail cases the
map contract (presentation.py) rejects: the last input's image not encoded before EOS, and the first post-recording
Present's NVAPI log millisecond overlapping the recorder's last QPC. Both are retaken, not relaxed.

Peter's perch tangent and facing are measured from his path's first 2 m; a take whose jump leaves the perch a few
degrees differently turns both together (perch and facing unchanged in the world). update_config.py then re-orients
the same perch with sbs_spot's formula, which keeps Trevor's start facing; it fails if they do not turn together.
