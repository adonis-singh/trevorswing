# Waiting on the user

## VPN disconnection: local-work blocker removed (2026-10-04)

NordVPN was reported disconnected at 20:56/20:58. Following the user's request
to resolve the resulting delay, offline gameplay, capture/rendering, builds and
local tests may continue under the existing locks and evidence gates. They do
not require a VPN connection. Agents must not reconnect or alter network settings.
Copyrighted downloads remain restricted to qBittorrent bound to `nordlynx`;
ordinary tool/library downloads retain the existing direct-download permission.
Actual image/tick and numerical-comparison gaps remain technical blockers.

## Cursor quota blocker resolved by provider migration (2026-10-03)

The user authorized replacing Cursor/Opus with Codex CLI, GPT-6.1 Sol at xhigh reasoning, and resuming the
existing roles and worktrees from per-agent handoffs. Codex's existing ChatGPT login passed a model smoke
check. The new runner preserves each Codex thread and pauses on quota exhaustion instead of retrying.

## Driving decision resolved (2026-10-03)

User approved option 1: GTA's vehicle clips (enter/exit, seated, steering, bikes and aircraft) retargeted
onto Peter's skeleton, with GTA's timing and hand-on-wheel IK. Scope: standalone engine (Phase 2) only.
Phase 1 remains Trevor with GTA's normal driving. This removes the user-decision blocker; implementation
and verification remain pending. Evidence and asset inventory: docs/log/gta-host.md; scope: GOAL.md.

## Stopped-owner model restart rejected (2026-10-05 00:19)

Restarting character-audio with the user-required `gpt-6.1-sol` and existing
ChatGPT login returned HTTP400: "The 'gpt-6.1-sol' model is not supported when
using Codex with a ChatGPT account." The supervisor stopped after its three
failures, preserving the Codex session, clean worktree and handoff. Evidence:
`.agent/swarm/character-audio/logs/codex-20261005-001935-3.jsonl`.

Do not repeat this restart or switch models, credentials, API or billing.
Resuming stopped owners needs the requested model to become available, or the
user to authorize a supported model. Existing active owners continue local
project work. The newly assigned tracked GPU object allocation was not edited;
lead takes that reached startup task while the character owner remains stopped.
