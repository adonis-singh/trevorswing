#!/usr/bin/env bash
# Builds audiotool against the CodeWalker.Core checkout made by volumes/setup.sh (as engine/importer/build.sh).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CW_DIR="${CODEWALKER_DIR:-$HOME/Games/tools/CodeWalker}"
[ -f "$CW_DIR/CodeWalker.Core/CodeWalker.Core.csproj" ] || "$HERE/../../../volumes/setup.sh"
CODEWALKER_DIR="$CW_DIR" dotnet build "$HERE" -c Release -o "$HERE/../../../data/engine/bin/audiotool"
