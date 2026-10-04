# Waiting on the user

## VPN connection after reboot (2026-10-04 20:58)

`nordvpn status` reports `Status: Disconnected` (harness20:56 and lead20:58).
Agents have not changed network settings. The user must restore the connection:
AGENTS.md requires NordVPN to stay connected and forbids agents from changing it.
Local source analysis, builds and tests continue offline; downloads are deferred.

## Cursor quota blocker resolved by provider migration (2026-10-03)

The user authorized replacing Cursor/Opus with Codex CLI, GPT-6.1 Sol at xhigh reasoning, and resuming the
existing roles and worktrees from per-agent handoffs. Codex's existing ChatGPT login passed a model smoke
check. The new runner preserves each Codex thread and pauses on quota exhaustion instead of retrying.

## Driving decision resolved (2026-10-03)

User approved option 1: GTA's vehicle clips (enter/exit, seated, steering, bikes and aircraft) retargeted
onto Peter's skeleton, with GTA's timing and hand-on-wheel IK. Scope: standalone engine (Phase 2) only.
Phase 1 remains Trevor with GTA's normal driving. This removes the user-decision blocker; implementation
and verification remain pending. Evidence and asset inventory: docs/log/gta-host.md; scope: GOAL.md.
