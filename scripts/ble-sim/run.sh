#!/usr/bin/env bash
#
# Simulate the status advertisement with BabbleSim: a split central with the
# broadcaster, its peripheral, two Bluetooth hosts and the observer, on one
# simulated radio. It builds the four images against unpatched ZMK and has
# ZMK's own app/run-ble-test.sh run them and compare what the observer read
# with test/snapshot.log: the key presses through a combo, two mod-taps, a lazy
# sticky key and a tap-dance, the modifiers, both batteries, and whether the
# payloads ever stop. The snapshot also has the two hosts: the first connects
# and does not pair, and the second can pair only if ZMK's own advertising goes
# on after that (src/status_broadcaster.c, restart_zmk_adv()). Range, the real
# controller's timing and a dongle with two halves stay with the hardware.
#
#   scripts/ble-sim/run.sh <west workspace>
#
# It runs in zmkfirmware/zmk-build-arm:4.1, the image of ZMK's BLE tests, on
# x86-64 (the simulated board is a 32-bit x86 program). The workspace is
# config/west.yml's, with the group `babblesim` and tools/bsim built:
# .github/workflows/ble-sim.yml has the commands. The script sets the
# workspace's west option build.cmake-args and writes only under zmk/app/ and
# tools/bsim/bin/ of it.
#
# When a change of the snapshot is right, copy the new one from the workspace:
# zmk/app/build/tests/ble/beacon/filtered_output.log. The five devices' whole
# output is output.log beside it, a line's d_NN being the device: 0 the
# central, 2 and 5 the hosts, 3 the peripheral, 4 the observer. A red run in CI
# keeps both files in its artifact ble-sim-output.
#
# Exit code: 0 the snapshot matched, 1 it did not or an image did not build,
# 2 a wrong argument.

set -euo pipefail

if [ $# -ne 1 ] || [ ! -d "$1/zmk/app" ] || [ ! -d "$1/tools/bsim/bin" ]; then
  echo "usage: run.sh <west workspace with zmk/ and a built tools/bsim/>" >&2
  exit 2
fi
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
module="$(cd "$here/../.." && pwd)"
ws="$(cd "$1" && pwd)"
export BSIM_OUT_PATH="$ws/tools/bsim"
export BSIM_COMPONENTS_PATH="$BSIM_OUT_PATH/components"

# run-ble-test.sh takes a path below app/ and names the programs after it;
# test/siblings.txt has the names.
cd "$ws/zmk/app"
case=tests/ble/beacon
rm -rf "$case"
cp -R "$here/test" "$case"

# Its west calls have no argument for a module; west adds this option to every
# build.
west config build.cmake-args -- "-DZMK_EXTRA_MODULES=$module;$here/battery"

# run-ble-test.sh builds the central and the peripheral itself, but drops the
# compiler's output. Built here first, with its arguments and in its
# directories, they can say why they fail, and all four build at once.
logs="$ws/zmk/app/build/beacon-logs"
mkdir -p "$logs"
build() {
  local name="$1"
  shift
  if ! west build -o=-j3 "$@" >"$logs/$name.log" 2>&1; then
    cat "$logs/$name.log"
    echo "error: the $name did not build (its output is above)" >&2
    return 1
  fi
  echo "built the $name in ${SECONDS}s"
}
mock="nrf52_bsim//zmk_test_mock"
echo "building the four images"
SECONDS=0
build host -d build/tests/ble/central -b nrf52_bsim tests/ble/central &
pids=($!)
build observer -d build/beacon-observer -b nrf52_bsim "$here/observer" &
pids+=($!)
build peripheral -d "build/${case}_peripheral" -b "$mock" -- \
  -DZMK_CONFIG="$PWD/$case" -DEXTRA_DTC_OVERLAY_FILE="$PWD/$case/peripheral.overlay" &
pids+=($!)
build central -d "build/$case" -b "$mock" -- \
  -DZMK_CONFIG="$PWD/$case" -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=y &
pids+=($!)
failed=0
for pid in "${pids[@]}"; do
  wait "$pid" || failed=1
done
[ "$failed" -eq 0 ] || exit 1
cp build/tests/ble/central/zephyr/zephyr.exe "$BSIM_OUT_PATH/bin/ble_test_central.exe"
cp build/beacon-observer/zephyr/zephyr.exe "$BSIM_OUT_PATH/bin/beacon_observer.exe"

SECONDS=0
status=0
BLE_TESTS_NO_CENTRAL_BUILD=y BLE_TESTS_QUIET_OUTPUT=y ./run-ble-test.sh "$case" || status=1
echo "run-ble-test.sh took ${SECONDS}s"
exit "$status"
