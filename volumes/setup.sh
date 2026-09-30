#!/usr/bin/env bash
# One-time setup: CodeWalker.Core at a pinned commit (+ Linux path patch), the extractor build, and the Python venv.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CW_DIR="${CODEWALKER_DIR:-$HOME/Games/tools/CodeWalker}"
CW_COMMIT=485d56bec00262ed7fa472261cce7bbc6202b96e

if [ ! -d "$CW_DIR/.git" ]; then
  git clone https://github.com/dexyfex/CodeWalker.git "$CW_DIR"
fi
git -C "$CW_DIR" fetch --depth 200 origin "$CW_COMMIT" 2>/dev/null || true
git -C "$CW_DIR" checkout -q -f "$CW_COMMIT"
git -C "$CW_DIR" apply "$HERE/codewalker-linux.patch"

CODEWALKER_DIR="$CW_DIR" dotnet build "$HERE/cwextract" -c Release

python3 -m venv "$HERE/.venv"
"$HERE/.venv/bin/pip" install -q -r "$HERE/requirements.txt"
