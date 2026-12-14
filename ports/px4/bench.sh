#!/usr/bin/env bash
# Use a dedicated PX4 instance. Only the IMU receiver and listeners run.
set -euo pipefail
bin=$(realpath "${1:?pass the PX4 build bin directory}")
dev=$(realpath "${2:?pass the MRC USB CDC tty}")
test -x "$bin/px4-mrc_imu" && test -c "$dev" || exit 2
dir=$(mktemp -d)
cd "$dir"
instance=$((100 + $$ % 5000))
printf '#!/bin/sh\nexit 0\n' > minimal.sh
"$bin/px4" -d -i "$instance" -s "$dir/minimal.sh" >daemon.log 2>&1 &
daemon=$!
cleanup() {
    kill "$daemon" 2>/dev/null || true
    wait "$daemon" 2>/dev/null || true
}
trap cleanup EXIT
sleep 1
kill -0 "$daemon" 2>/dev/null || { cat daemon.log; exit 1; }
timeout 22 "$bin/px4-mrc_imu" --instance "$instance" "$dev" 1000 >stream.log 2>&1 &
stream=$!
sleep 2
timeout 5 "$bin/px4-listener" --instance "$instance" sensor_accel -n 2
timeout 5 "$bin/px4-listener" --instance "$instance" sensor_gyro -n 2
timeout 5 "$bin/px4-listener" --instance "$instance" vehicle_imu -n 3
rc=0
wait "$stream" || rc=$?
cat stream.log
"$bin/px4-shutdown" --instance "$instance" || true
exit "$rc"
