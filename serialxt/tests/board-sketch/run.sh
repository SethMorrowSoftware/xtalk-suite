#!/bin/bash
# run.sh - the Arduino sketch, built for an Uno, on an emulated one, beside the
# simulated board it copies.
#
#   bash tests/board-sketch/run.sh ENGINE MODULE LIBRARY [WORKDIR]
#      ENGINE   OXT-Beyond's server engine (server-community)
#      MODULE   serialxt.lcm, compiled from src/serialxt.lcb
#      LIBRARY  the built native library WITHOUT its extension
#      WORKDIR  where to build (a new temporary folder if not given)
#
# It needs, none of which this member ships or links into anything it ships:
#   avr-gcc and avr-libc       the compiler an Arduino IDE uses for an Uno
#   the Arduino AVR core       /usr/share/arduino/hardware/arduino/avr, or $ARDUINO_AVR
#   simavr's library, libelf   the emulated ATmega328P
# On Debian and Ubuntu:
#   apt-get install gcc-avr avr-libc arduino-core-avr libsimavr-dev libelf-dev
#
# Steps: the sketch is compiled as the IDE compiles one (Arduino.h in front, a
# prototype for every function) with every warning on, and linked with the core;
# avr-uno-pty.c runs it and joins its serial port to a pseudo terminal;
# sketch-test.lc opens that through serialxt beside "sim:board" and wants the
# same answers from both.
#
# Exit 0 only when sketch-test.lc passed. Exit 2, saying NOT RUN, when a tool is
# missing: a test that could not run is not a pass.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MEMBER="$(cd "$HERE/../.." && pwd)"
# SERIALXT_SKETCH names another sketch to try in its place (mutants.py does)
SKETCH="${SERIALXT_SKETCH:-$MEMBER/examples/serialxt-board/serialxt-board.ino}"

if [ $# -lt 3 ]; then
  echo "usage: run.sh ENGINE MODULE LIBRARY [WORKDIR]" >&2
  exit 2
fi
ENGINE="$1"; MODULE="$2"; LIBRARY="$3"
WORK="${4:-$(mktemp -d)}"
AVR="${ARDUINO_AVR:-/usr/share/arduino/hardware/arduino/avr}"
CORE="$AVR/cores/arduino"
VARIANT="$AVR/variants/standard"

not_run() { echo "NOT RUN - $1" >&2; exit 2; }
command -v avr-gcc >/dev/null || not_run "avr-gcc is not installed"
command -v avr-g++ >/dev/null || not_run "avr-g++ is not installed"
[ -f "$CORE/Arduino.h" ] || not_run "no Arduino AVR core at $AVR (set ARDUINO_AVR)"
[ -f /usr/include/simavr/sim_avr.h ] || [ -n "${SIMAVR_CFLAGS:-}" ] || not_run "simavr's headers are not installed"
[ -x "$ENGINE" ] || not_run "no engine at $ENGINE"
[ -f "$MODULE" ] || not_run "no module at $MODULE"
[ -f "$SKETCH" ] || not_run "no sketch at $SKETCH"

mkdir -p "$WORK/core" || exit 1
FLAGS="-mmcu=atmega328p -DF_CPU=16000000L -DARDUINO=10819 -DARDUINO_AVR_UNO -DARDUINO_ARCH_AVR -Os -ffunction-sections -fdata-sections -I$CORE -I$VARIANT"

echo "== the sketch, as the Arduino IDE compiles it for an Uno"
{
  echo '#include <Arduino.h>'
  grep -E '^(void|int|long|bool|byte|char|float|unsigned long) +[A-Za-z_][A-Za-z0-9_]* *\([^;]*\) *\{ *$' "$SKETCH" | sed -e 's/ *{ *$/;/'
  echo "#line 1 \"$(basename "$SKETCH")\""
  cat "$SKETCH"
} > "$WORK/sketch.cpp"
# the sketch with every warning on and none allowed; the core as it is
avr-g++ $FLAGS -std=gnu++11 -fno-exceptions -fno-threadsafe-statics -Wall -Wextra -Werror \
  -c "$WORK/sketch.cpp" -o "$WORK/sketch.o" || { echo "FAIL - the sketch does not compile" >&2; exit 1; }
# the core is the same for every sketch: one already built in WORKDIR is used
if [ ! -f "$WORK/core.a" ]; then
  for f in "$CORE"/*.c; do
    avr-gcc $FLAGS -std=gnu11 -w -c "$f" -o "$WORK/core/$(basename "$f").o" || exit 1
  done
  for f in "$CORE"/*.cpp; do
    avr-g++ $FLAGS -std=gnu++11 -fno-exceptions -fno-threadsafe-statics -w -c "$f" -o "$WORK/core/$(basename "$f").o" || exit 1
  done
  for f in "$CORE"/*.S; do
    [ -e "$f" ] || continue
    avr-gcc $FLAGS -x assembler-with-cpp -c "$f" -o "$WORK/core/$(basename "$f").o" || exit 1
  done
  avr-ar rcs "$WORK/core.a" "$WORK"/core/*.o || exit 1
fi
avr-gcc -mmcu=atmega328p -Os -Wl,--gc-sections "$WORK/sketch.o" "$WORK/core.a" -lm -o "$WORK/sketch.elf" \
  || { echo "FAIL - the sketch does not link" >&2; exit 1; }
avr-size "$WORK/sketch.elf"
# an Uno has 32256 bytes for a sketch and 2048 of memory
read -r TEXT DATA BSS <<<"$(avr-size "$WORK/sketch.elf" | awk 'NR==2 {print $1, $2, $3}')"
if [ $((TEXT + DATA)) -gt 32256 ] || [ $((DATA + BSS)) -gt 1536 ]; then
  echo "FAIL - the sketch does not fit an Uno with room to run: $((TEXT + DATA)) bytes of program, $((DATA + BSS)) of memory" >&2
  exit 1
fi

echo "== the emulated Uno"
cc -O2 -Wall -Wextra -Werror ${SIMAVR_CFLAGS:-} -o "$WORK/avr-uno-pty" "$HERE/avr-uno-pty.c" ${SIMAVR_LIBS:--lsimavr -lelf} -lutil -lm \
  || { echo "FAIL - avr-uno-pty does not build" >&2; exit 1; }
PORT="$WORK/uno"
rm -f "$PORT"
"$WORK/avr-uno-pty" "$WORK/sketch.elf" "$PORT" > "$WORK/board.log" 2>&1 &
BOARD=$!
trap 'kill "$BOARD" 2>/dev/null; wait "$BOARD" 2>/dev/null' EXIT
for _ in $(seq 1 50); do
  grep -q '^ready ' "$WORK/board.log" 2>/dev/null && break
  kill -0 "$BOARD" 2>/dev/null || break
  sleep 0.1
done
if ! grep -q '^ready ' "$WORK/board.log" 2>/dev/null; then
  echo "FAIL - the emulated board did not start:" >&2
  cat "$WORK/board.log" >&2
  exit 1
fi
echo "the board's port is $PORT -> $(readlink "$PORT")"

echo "== the sketch beside the simulated board"
"$ENGINE" "$HERE/sketch-test.lc" "$MODULE" "$LIBRARY" "$PORT" | tee "$WORK/sketch-test.txt"
STATUS=${PIPESTATUS[0]}
if ! kill -0 "$BOARD" 2>/dev/null; then
  echo "FAIL - the emulated board stopped during the test:" >&2
  cat "$WORK/board.log" >&2
  exit 1
fi
LAST="$(grep -E '^SUMMARY [0-9]+ [0-9]+$' "$WORK/sketch-test.txt" | tail -1)"
if [ "$STATUS" -ne 0 ] || [ -z "$LAST" ] || [ "${LAST##* }" != "0" ] || [ "$(echo "$LAST" | awk '{print $2}')" = "0" ]; then
  echo "FAIL - sketch-test.lc: exit $STATUS, ${LAST:-no SUMMARY line}" >&2
  exit 1
fi
echo "OK - $LAST"
