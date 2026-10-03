#!/usr/bin/env bash
# Lead and workers use the same Codex runner and session persistence.
set -eu
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
exec "$REPO/swarm/run.sh" lead
