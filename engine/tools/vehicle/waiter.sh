#!/usr/bin/env bash
# Waits for the gta5 lock (polls every 15 s), then boots the engine-vehicle session, records a drive with
# record_drive.py, fetches the pages veh_physics still misses (fetch_snapshot.py), watches the writers of the vehicle
# controls (+0x9dc steer, +0x9e4 throttle, +0x9e8 brake, +0x9ec handbrake) while the player drives, and stops the game
# again (also on failure).
#   engine/tools/vehicle/waiter.sh <recording name> [pad]   (log: data/engine/vehicles/waiter.log)
set -u
cd "$(dirname "$0")/../../.."
LOG=data/engine/vehicles/waiter.log
exec >> "$LOG" 2>&1
echo "$(date +%T) waiter for $1"
until python3 gta/harness/gtalock.py lock engine-vehicle; do sleep 15; done
echo "$(date +%T) lock taken"
trap 'echo "$(date +%T) stopping"; python3 engine/tools/vehicle/session.py stop' EXIT
python3 engine/tools/vehicle/session.py start || exit 1
python3 engine/tools/vehicle/record_drive.py "$@"
echo "$(date +%T) recorded, exit $?"
python3 engine/tools/vehicle/fetch_snapshot.py "$1"
echo "$(date +%T) snapshot, exit $?"
for off in 9dc 9e4 9e8 9ec; do python3 engine/tools/vehicle/watch_drive.py veh $off 4 1000; done
python3 engine/tools/weather_peek.py 13 10
