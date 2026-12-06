#!/usr/bin/env bash
# kernel-cam.sh - run the smoke test's real-camera section against a REAL
# Video4Linux2 capture device, with no camera.
#
# Linux carries a test driver, vivid (the Virtual Video Test Driver), that
# is a capture device to a program: it lists formats, takes the stream
# calls and delivers frames of a test picture at a frame rate. With it
# loaded, tests/smoke_test.c lists it through openpnp-capture, opens it
# near 640 by 480, and must be handed frames that are a picture: every
# ioctl and every buffer a webcam would see. It is not a webcam: no USB, no
# lens, and none of the settings a UVC camera has.
#
#   bash tests/kernel-cam.sh <path to the built camxt_smoke>
#
# Needs root (it loads a module and opens its device). A machine whose
# kernel has no vivid, or where this may not load one, is NOT a failure:
# the script says so, runs the smoke test with no camera, and exits with
# the smoke test's status. Set CAMXT_REQUIRE_KERNEL_CAM=1 to make a missing
# module a failure.
set -uo pipefail

smoke="${1:?usage: kernel-cam.sh <camxt_smoke>}"
require="${CAMXT_REQUIRE_KERNEL_CAM:-0}"
sudo="sudo"
[ "$(id -u)" = "0" ] && sudo=""

note() { echo "NOTE kernel-cam: $*"; }

before="$(ls /dev/video* 2>/dev/null | wc -l)"

# Runners ship the common modules only; the rest are a package away.
if ! $sudo modprobe vivid n_devs=1 2>/dev/null; then
  $sudo apt-get install -y "linux-modules-extra-$(uname -r)" >/dev/null 2>&1 || true
fi

cam_env=()
if $sudo modprobe vivid n_devs=1 2>/dev/null; then
  sleep 1
  after="$(ls /dev/video* 2>/dev/null | wc -l)"
  if [ "$after" -gt "$before" ] || [ "$after" -gt 0 ]; then
    note "vivid loaded: $(ls /dev/video* 2>/dev/null | tr '\n' ' ')"
    cam_env=("CAMXT_TEST_REQUIRE_CAMERA=1")
  else
    note "vivid loaded but made no /dev/video device"
    [ "$require" = "1" ] && exit 1
  fi
else
  note "this kernel ($(uname -r)) has no vivid module to load: the smoke test runs with no camera"
  [ "$require" = "1" ] && exit 1
fi

# As root: the device node belongs to root and the video group.
$sudo env "${cam_env[@]}" "$smoke"
status=$?
$sudo modprobe -r vivid 2>/dev/null || true
exit $status
