#!/bin/busybox sh
# init.sh - the first program of the virtual machine that run.py starts, and,
# with the tests, the only one. It makes the machine a machine, loads the
# kernel's drivers, runs each test and turns the machine off.
#
# What it prints is what run.py reads, so its own lines have a form:
#
#   == <test>                 a test begins
#   == <test> ended <status>  and how it ended
#   kernel: <line>            the kernel's log, at the end
#   == off                    everything above was said
/bin/busybox --install -s /bin
export PATH=/bin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs dev /dev
mkdir -p /dev/pts
mount -t devpts devpts /dev/pts
echo 28 > /proc/sys/vm/mmap_rnd_bits # what a build under the thread sanitizer needs
echo "== Linux $(uname -r)"

# run.py wrote the order: each after the ones it depends on
while read -r module; do
    insmod "/modules/$module" || echo "== the kernel did not take $module"
done < /modules/order

export ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 TSAN_OPTIONS=halt_on_error=1
export SERIALXT_TEST_UART=/dev/ttyS1

# run <test> <program> [VARIABLE=value ...]
run() {
    test=$1 program=$2
    shift 2
    echo "== $test"
    env "$@" "/tests/$program"
    echo "== $test ended $?"
}

run drivers serialxt_drivers
run bluetooth serialxt_bluetooth

# Two USB boards that are each other's far end, which a process of their own
# is: plugged in, and pulled out.
plug_boards() {
    /tests/serialxt_drivers --pair > /pair &
    boards=$!
    tries=0
    until grep -q '^PAIR ' /pair || [ $((tries += 1)) -gt 200 ]; do sleep 0.1; done
    one=$(sed -n 's/^PAIR \([^ ]*\) .*/\1/p' /pair)
    other=$(sed -n 's/^PAIR [^ ]* \([^ ]*\).*/\1/p' /pair)
}
pull_boards() {
    # they are to be there until now: a test that lost them says only that
    # its port is gone
    kill $boards 2> /dev/null
    wait $boards
    how=$?
    [ $how -eq 0 ] || echo "== stopped: the program that plays the two boards, with $how: $(cat /pair)"
    # the kernel takes their ports away a moment after the boards have gone
    tries=0
    while { [ -e "$one" ] || [ -e "$other" ]; } && [ $((tries += 1)) -le 200 ]; do sleep 0.1; done
}

# The smoke test's part for two ports that are joined, three times. Its part
# over pseudo terminals is left out: it needs no machine of its own, and
# ctest has run it.
plug_boards
run boards serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT="$one" SERIALXT_TEST_PEER="$other"
pull_boards

# An FTDI adapter and a built-in port, joined outside the machine by run.py.
run adapter serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT=/dev/ttyUSB0 SERIALXT_TEST_PEER=/dev/ttyS1

# The smoke test's part for one port whose far end nobody told it about.
run uart serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT=/dev/ttyS1

# And that port once more, its output joined to its input inside the UART.
run echo serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT=/dev/ttyS1 SERIALXT_TEST_ECHO=chip

# And with only its sending half: nobody has opened the port at the far end.
run send serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT=/dev/ttyS1 SERIALXT_TEST_SEND=1

# The binding, on an engine, when run.py was given one. The test makes /pull
# when it wants the boards gone. Its input is a pipe nobody writes to: at the
# end of one the server engine's waits do not wait.
if [ -e /engine/server-community ]; then
    mkfifo /quiet
    plug_boards
    echo "== engine"
    HOME=/ /engine/server-community /tests/engine-ports.lc /engine/serialxt.lcm /engine/serialxt /pull <> /quiet &
    engine=$!
    while [ ! -e /pull ] && kill -0 $engine 2> /dev/null; do sleep 0.1; done
    pull_boards
    wait $engine
    echo "== engine ended $?"
fi

# The adapter again, which run.py pulls out when the test says so.
run unplug serialxt_smoke SERIALXT_TEST_NO_PTY=1 SERIALXT_TEST_PORT=/dev/ttyUSB0 SERIALXT_TEST_UNPLUG=1

dmesg | sed 's/^/kernel: /'
echo "== off"
poweroff -f
