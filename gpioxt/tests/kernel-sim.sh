#!/usr/bin/env bash
# kernel-sim.sh - run the smoke test's hardware section against REAL kernel
# GPIO lines and a REAL I2C device node, with no board.
#
# Linux carries two test devices that behave like hardware to a program:
#   gpio-sim   a GPIO chip whose lines are pulled and read through sysfs
#   i2c-stub   an SMBus device of registers that keep what is written
# With them loaded, tests/smoke_test.c opens the chip through lg, claims
# lines, reads what sysfs pulls, drives what sysfs reads back, runs software
# PWM, and receives the kernel's edge events on lg's thread. That is every
# ioctl a board would see. It is not a board: no voltage changes.
#
#   bash tests/kernel-sim.sh <path to the built gpioxt_smoke>
#
# Needs root (it loads modules and makes a chip). A machine whose kernel
# has no such module, or where this may not load one, is NOT a failure: the
# script says which part it could not do, runs the smoke test with what it
# has, and exits with the smoke test's status. Set GPIOXT_REQUIRE_KERNEL_SIM=1
# to make a missing module a failure.
set -uo pipefail

smoke="${1:?usage: kernel-sim.sh <gpioxt_smoke>}"
require="${GPIOXT_REQUIRE_KERNEL_SIM:-0}"
sudo="sudo"
[ "$(id -u)" = "0" ] && sudo=""

missing=0
note() { echo "NOTE kernel-sim: $*"; }

config=/sys/kernel/config
chip_env=()
cleanup() {
  if [ -d "$config/gpio-sim/gpioxt" ]; then
    $sudo sh -c "echo 0 > $config/gpio-sim/gpioxt/live" 2>/dev/null || true
    $sudo rmdir "$config/gpio-sim/gpioxt/bank0" "$config/gpio-sim/gpioxt" 2>/dev/null || true
  fi
}
trap cleanup EXIT

# Runners ship the common modules only; the rest are a package away.
if ! $sudo modprobe gpio-sim 2>/dev/null; then
  $sudo apt-get install -y "linux-modules-extra-$(uname -r)" >/dev/null 2>&1 || true
fi

if $sudo modprobe gpio-sim 2>/dev/null; then
  [ -d "$config/gpio-sim" ] || $sudo mount -t configfs none "$config" 2>/dev/null || true
  if $sudo mkdir -p "$config/gpio-sim/gpioxt/bank0" \
     && $sudo sh -c "echo 8 > $config/gpio-sim/gpioxt/bank0/num_lines" \
     && $sudo sh -c "echo 1 > $config/gpio-sim/gpioxt/live"; then
    chip="$($sudo cat "$config/gpio-sim/gpioxt/bank0/chip_name")"
    dev="$($sudo cat "$config/gpio-sim/gpioxt/dev_name")"
    chip_env=("GPIOXT_TEST_CHIP=${chip#gpiochip}" "GPIOXT_TEST_SIM_DIR=/sys/devices/platform/$dev/$chip")
    note "gpio-sim made $chip (8 lines) as $dev"
  else
    note "gpio-sim loaded but its chip could not be made"
    missing=1
  fi
else
  note "this kernel ($(uname -r)) has no gpio-sim module to load"
  missing=1
fi

i2c_env=()
if $sudo modprobe i2c-dev 2>/dev/null && $sudo modprobe i2c-stub chip_addr=0x1d 2>/dev/null; then
  bus=""
  for name in /sys/bus/i2c/devices/i2c-*/name; do
    if grep -q "SMBus stub" "$name" 2>/dev/null; then
      bus="$(basename "$(dirname "$name")")"
      bus="${bus#i2c-}"
    fi
  done
  if [ -n "$bus" ] && [ -e "/dev/i2c-$bus" ]; then
    i2c_env=("GPIOXT_TEST_I2C=$bus:0x1d")
    note "i2c-stub is bus $bus, address 0x1d"
  else
    note "i2c-stub loaded but its bus was not found"
    missing=1
  fi
else
  note "this kernel has no i2c-stub or i2c-dev module to load"
  missing=1
fi

# As root: the device nodes are root's on a runner.
$sudo env "${chip_env[@]}" "${i2c_env[@]}" \
  ASAN_OPTIONS="${ASAN_OPTIONS:-}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-}" "$smoke"
status=$?

if [ "$status" -eq 0 ] && [ "$missing" -ne 0 ] && [ "$require" = "1" ]; then
  echo "kernel-sim: a kernel test device was missing and GPIOXT_REQUIRE_KERNEL_SIM=1"
  exit 1
fi
exit "$status"
