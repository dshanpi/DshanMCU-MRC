#!/usr/bin/env bash
# Run from the repository root. No compiler or DFP binaries are vendored.
set -euo pipefail
cd "$(dirname "$0")/.."
fetch() {
    local dir="vendor/$1" url="https://github.com/$2.git" rev="$3"
    shift 3
    if [ -e "$dir" ]; then
        test "$(git -C "$dir" rev-parse HEAD)" = "$rev" || {
            echo "Refusing to replace $dir. Expected $rev." >&2
            exit 1
        }
        return
    fi
    git init -q "$dir"
    git -C "$dir" remote add origin "$url"
    git -C "$dir" fetch --depth=1 --filter=blob:none origin "$rev"
    git -C "$dir" sparse-checkout set --cone "$@"
    git -C "$dir" checkout -q --detach "$rev"
}
fetch cmsis ARM-software/CMSIS_6 6f0a58d01aa9bd2feba212097f9afe7acd991d52 CMSIS/Core/Include
fetch fsp renesas/fsp d685696e94ce5f0ab26969db7e7a66201457e23a ra/fsp/src/bsp/cmsis/Device/RENESAS/Include
fetch kernel FreeRTOS/FreeRTOS-Kernel 0adc196d4bd52a2d91102b525b0aafc1e14a2386 include portable/GCC/ARM_CM85_NTZ portable/MemMang
fetch microros_arduino micro-ROS/micro_ros_arduino 5917738c089d353c47885a0f0926fa0de1ee6cf2 src
fetch tinyusb hathach/tinyusb 331c263400dd5ccf77264cab1fa6bbd9f374b44e src
