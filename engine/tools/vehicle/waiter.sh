#!/usr/bin/env bash
# Waits for the gta5b lock (the recordings instance; polls every 3 s), then boots the engine-vehicle session, records a drive with
# record_drive.py, fetches the pages the recorded vehicle hooks still miss (fetch_snapshot.py) and stops the game
# again (also on failure). With KEEP=1 the game keeps running after a successful fetch (stop it with
# engine/tools/vehicle/session.py stop).
#   [KEEP=1] engine/tools/vehicle/waiter.sh <recording name> [pad]   (log: data/engine/vehicles/waiter.log)
set -u
cd "$(dirname "$0")/../../.."
export GTA_INSTANCE=gta5b
LOG=data/engine/vehicles/waiter.log
exec >> "$LOG" 2>&1
echo "$(date +%T) waiter for $1"
until python3 gta/harness/gtalock.py lock engine-vehicle; do sleep 3; done
echo "$(date +%T) lock taken"
trap 'echo "$(date +%T) stopping"; python3 engine/tools/vehicle/session.py stop' EXIT
python3 engine/tools/vehicle/session.py start || exit 1
python3 engine/tools/vehicle/record_drive.py "$@" || exit 1
echo "$(date +%T) recorded"
python3 -u engine/tools/vehicle/fetch_snapshot.py "$1" || exit 1
echo "$(date +%T) snapshot fetched"
if [ "${KEEP:-0}" = 1 ]; then
  trap - EXIT
  echo "$(date +%T) game kept running"
fi
