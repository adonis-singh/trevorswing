# Delivery priority — user direction, 2026-10-04

User: "have them aimed at the goal directionally more, less per component progress. I want something playable and exact (still exact just faster)."

This changes sequencing and coordination, not GOAL.md scope or exactness. Ten existing owners total, lead included, GPT-6.1 Sol/xhigh. Preserve sessions, current WIP and completed evidence. Finish an already-running check, then redirect at the next safe boundary; do not discard work.

## Deliver playable sessions

Two targets run in parallel:

1. **Phase 1 host session:** Trevor uses normal GTA walking/driving and the native traversal host. Host-integration and msm2-harness choose one existing nearly-complete traversal segment, identify its actual camera/transition/reference failure, fix it and produce the matching-input original/host comparison with all existing Feel gates. Then extend the session through the remaining required traversal and handovers. The accepted pacing diagnostic needs no reconfirmation. A single accepted segment does not finish Phase 1.
2. **Standalone session:** the existing C++ Game loads the user's actual Los Santos/hero data, creates a real Peter Actor/graph, accepts live input and renders a continuous real-time walk → jump/fall → upright landing session with native camera/collision. Extend that same live session to swing → land → walk, then Miles, swaps/driving and required world behavior. These are incremental milestones, not reduced final scope. Fixtures, seeded poses, controlled service callbacks and replay-only state cannot substitute for a live runtime milestone.

Before adding another general platform or component dependency, name the failing call/state in the current runnable session and explain why that dependency is necessary. Use existing checked services and APIs. An alternative boot route is valid only if it supplies all behavior required by the shown session with the same exactness evidence; bypasses, approximations and missing-provider defaults are not acceptable.

## Coordinate around the next actual failure

Lead owns the standalone runnable session and delivery coordination alongside its implementation. Keep a short current blocker list on the board: target, launch command/build, observed failure, owner, exact dependency/API and expected confirming run. Assign available owners to that list and negotiate narrow transfers; no duplicate implementations. Host-integration owns the equivalent Phase 1 list. Each owner acknowledges this direction with its next target and observed blocker, or a handoff request if its current area does not block a target.

After each blocking dependency is published, rerun the affected integrated session and report the next actual failure. Do not chain an unbounded list of guessed future dependencies. If a blocker has not moved for 30 minutes of active work, report the evidence, attempted fixes and a concrete scope/ownership decision on the next normal board check; do not start redundant captures or restart jobs just to satisfy a clock. A blocked owner offers a narrow useful transfer before retiring; existing STOP owners may resume for concrete assignments under the ten-owner cap.

Until these sessions work, defer renderer micro-optimizations, exhaustive audio subscription/lifetime expansion, explosion behavior, additional traffic/ragdoll refinements, suit polish and other later features unless the current session demonstrates they block correct execution. Preserve completed work for the full goal. Audio/physics/world owners help required live input, initialization, collision, Actor and frame-state integration through explicit handoffs; they do not edit another owner's files without agreement.

## Keep proof, reduce repeated overhead

Bit-exact comparisons, complete recorded-session verification, renderer tolerances and user Feel acceptance remain mandatory. Keep original failing evidence. Run changed-function checks while iterating, then batch related changes into one pinned relevant regression run before delivery; repeat a completed unchanged suite only for a new change or unresolved failure. Keep existing headcheck/merge safety gates. Use the shared build and finish pinned jobs; do not duplicate them. Batch shared PENDING/PROGRESS updates with a useful result, preserving peer edits when rebasing.

Results must say which integrated failure was removed or which session behavior became possible, plus the checks and remaining failure. Label component proof, integrated runtime proof and user acceptance separately. Report no playable change honestly. Do not count commits, checks or completed helper functions as overall playable completion. READY still requires the existing matched-reference, contact-sheet and acceptance gates.
