#!/usr/bin/env bash
set -eu
device=$(realpath "${1:?pass the J13 USB-UART /dev/serial/by-id path}")
test -c "$device"
exec sudo docker run --rm --network host --device="$device:/dev/ra8t2" \
    "${AGENT_IMAGE:-microros/micro-ros-agent:jazzy}" serial --dev /dev/ra8t2 -b 115200 -v 4
