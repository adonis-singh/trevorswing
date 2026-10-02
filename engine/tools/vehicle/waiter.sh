#!/usr/bin/env bash
# Waits for the gta5b lock (the recordings instance; polls every 3 s), then boots the engine-vehicle session, records a
# drive with record_drive.py (which ends with the game's memory dump), stops the game and releases the lock (also on
# failure), and then fetches the pages the recorded vehicle hooks miss from that dump (fetch_snapshot.py, no game).
# With KEEP=1 the game keeps running after the recording (stop it with engine/tools/vehicle/session.py stop).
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
trap - EXIT
if [ "${KEEP:-0}" = 1 ]; then
  echo "$(date +%T) game kept running"
else
  echo "$(date +%T) stopping"
  python3 engine/tools/vehicle/session.py stop
fi
python3 -u engine/tools/vehicle/fetch_snapshot.py "$1" || exit 1
echo "$(date +%T) snapshot fetched"
