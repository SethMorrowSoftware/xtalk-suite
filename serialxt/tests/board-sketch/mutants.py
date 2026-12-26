#!/usr/bin/env python3
"""mutants.py - can tests/board-sketch/sketch-test.lc fail?

The sketch test says the Arduino sketch answers as the simulated board does.
That is worth something only if it would have said otherwise of a sketch
that does not, and a blind check still prints PASS. Each entry of MUTANTS
breaks examples/serialxt-board/serialxt-board.ino in one way an edit might
and names the check of sketch-test.lc that must then FAIL. The broken copy
is written to a temporary folder (the sketch itself is never touched), built
for an Uno and run on the emulated one by run.sh, and the entry passes when
run.sh exits non-zero AND that check is printed as a FAIL. Other checks may
fail beside it; the named one must.

    OXT_SERVER=<OXT-Beyond>/server-community \\
    SB_LCM=<serialxt.lcm> SB_LIBRARY=<the library, no extension> \\
       python3 tests/board-sketch/mutants.py [words of a mutant's name ...]

It first runs run.sh over the sketch as it is and wants it green: a mutant
"caught" by a test that fails anyway proves nothing.

It needs an engine, an AVR compiler and simavr, so it is the native lane's
(the suite's .github/workflows/native-serialxt.yml, job `engine`) and not
tools/run-gates.sh's. Without them it says so and exits 2: a fixture that
did not run is not a pass.

A mutant whose text is no longer in the sketch exactly once is a failure of
this file, named as such: the sketch was edited under it.

Exit 0 = every mutant was caught by the check it names; 1 = the list of
those that were not.
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(os.path.dirname(HERE))
SKETCH = os.path.join(MEMBER, "examples", "serialxt-board", "serialxt-board.ino")
RUN = os.path.join(HERE, "run.sh")

# (name, the sketch's text, what replaces it, the check that must FAIL)
MUTANTS = [
    ("the board greets with another word",
     'F("READY serialxt board")', 'F("HELLO serialxt board")',
     "both greet when they start"),
    ("PING is answered otherwise",
     'F("PONG")', 'F("PONGG")',
     "PING"),
    ("a command's case matters",
     'strcasecmp_P(gLine, PSTR("PING")) == 0', 'strcmp_P(gLine, PSTR("PING")) == 0',
     "ping, in small letters"),
    ("a carriage return alone ends no command",
     "if (c == '\\r' || c == '\\n') {", "if (c == '\\n') {",
     "PING, ended by a carriage return alone"),
    ("a bell is kept in a command",
     "if (c < 0x20 || c > 0x7e) {", "if (c > 0x7e) {",
     "a bell inside a command is left out"),
    ("LED OFF leaves the lamp as it was",
     "    gLed = false;\n    digitalWrite(LED_BUILTIN, LOW);\n    Serial.println(F(\"OK LED OFF\"));",
     "    digitalWrite(LED_BUILTIN, LOW);\n    Serial.println(F(\"OK LED OFF\"));",
     "LED? when it is off"),
    ("an unknown command is not named back",
     "    Serial.println(gLine);", '    Serial.println(F("?"));',
     "an unknown command is named back"),
    ("the longest command is 79 characters",
     "const byte kLineMax = 80;", "const byte kLineMax = 79;",
     "the longest command, 80 characters"),
    ("RATE takes 9",
     "value < 10 ||", "value < 9 ||",
     "RATE 9 is refused"),
    ("RATE takes 60001",
     "value > 60000UL", "value > 60001UL",
     "RATE 60001 is refused"),
    ("RATE 0 stops nothing",
     "if (gRate > 0 && millis() - gLastReading >= gRate) {", "if (millis() - gLastReading >= gRate) {",
     "after RATE 0 neither sends a reading"),
    ("a reading names its light otherwise",
     'F(" light=")', 'F(" lux=")',
     "a reading names the same numbers in the same order"),
    ("readings count by two",
     "gCount += 1;", "gCount += 2;",
     "the sketch's readings are well formed, count up by one and show the lamp out"),
    ("a board that falls behind leaves readings out",
     "    gLastReading += gRate;\n", "    gCount += (millis() - gLastReading) / gRate - 1;\n    gLastReading += gRate;\n",
     "nor does the sketch"),
    ("a reading never shows the lamp lit",
     "Serial.println(gLed ? 1 : 0);", "Serial.println(0);",
     "a reading then shows the lamp lit, on both"),
]


def run_sketch(server, lcm, library, sketch, work):
    """run.sh over one sketch: (exit status, its FAIL lines, its last line)."""
    env = dict(os.environ)
    env["SERIALXT_SKETCH"] = sketch
    try:
        done = subprocess.run(["bash", RUN, server, lcm, library, work], env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=240)
        code = done.returncode
        text = done.stdout.decode("utf-8", "replace")
    except subprocess.TimeoutExpired as late:
        code = 124
        text = (late.stdout or b"").decode("utf-8", "replace") + "\nFAIL the run finished - timed out"
    lines = [line for line in text.splitlines() if line.strip()]
    fails = [line for line in lines if line.startswith("FAIL ")]
    return code, fails, (lines[-1] if lines else "no output")


def main(argv):
    server = os.environ.get("OXT_SERVER", "")
    lcm = os.environ.get("SB_LCM", "")
    library = os.environ.get("SB_LIBRARY", "")
    if not server or not lcm or not library:
        print("board-sketch mutants: NOT RUN - it needs OXT_SERVER (OXT-Beyond's server-community), SB_LCM "
              "(the compiled serialxt.lcm) and SB_LIBRARY (the built library's path, no extension)")
        return 2
    for path in (server, lcm, SKETCH, RUN):
        if not os.path.isfile(path):
            print("board-sketch mutants: NOT RUN - there is no file %s" % path)
            return 2
    with open(SKETCH, encoding="utf-8") as handle:
        source = handle.read()

    problems = []
    names = [m[0] for m in MUTANTS]
    for name in sorted(set(n for n in names if names.count(n) > 1)):
        problems.append("two mutants are named %r" % name)
    for name, old, new, label in MUTANTS:
        if source.count(old) != 1:
            problems.append("%r: its text is in the sketch %d times, not once - the sketch was edited under it"
                            % (name, source.count(old)))
        if old == new:
            problems.append("%r changes nothing" % name)
    if problems:
        for problem in problems:
            print("board-sketch mutants: FAIL - " + problem)
        return 1

    wanted = [m for m in MUTANTS if not argv or any(word in m[0] for word in argv)]
    if not wanted:
        print("board-sketch mutants: FAIL - no mutant's name holds any of: %s" % " ".join(argv))
        return 1

    missed = []
    with tempfile.TemporaryDirectory(prefix="serialxt-sketch-") as folder:
        # the sketch as it is: green, or nothing below means anything
        base = os.path.join(folder, "base")
        code, fails, last = run_sketch(server, lcm, library, SKETCH, base)
        if code == 2:
            print("board-sketch mutants: NOT RUN - %s" % last)
            return 2
        if code != 0 or fails:
            print("board-sketch mutants: FAIL - the test is not green over the sketch as it is (exit %d, %s)" % (code, last))
            for line in fails[:10]:
                print("    " + line[:300])
            return 1
        print("green  the sketch as it is: %s" % last)

        def one(index):
            name, old, new, label = wanted[index]
            work = os.path.join(folder, "mutant-%d" % index)
            os.makedirs(work)
            # the Arduino core is the same for every sketch: built once above
            shutil.copy(os.path.join(base, "core.a"), os.path.join(work, "core.a"))
            path = os.path.join(work, "mutant.ino")
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(source.replace(old, new))
            return run_sketch(server, lcm, library, path, work)

        # each run has its own emulated board and its own port; an engine
        # that waits keeps a processor busy, so no more at once than that
        workers = max(1, min(3, (os.cpu_count() or 2) - 1))
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(one, range(len(wanted))))

    for (name, old, new, label), (code, fails, last) in zip(wanted, results):
        seen = [line for line in fails if line.startswith("FAIL " + label + " - ")]
        if code != 0 and seen:
            print("caught  %s  [%s]" % (name, label))
            continue
        missed.append(name)
        if code == 0:
            print("MISSED  %s: the test passed over it: %s" % (name, last))
        else:
            print("MISSED  %s: the test failed, but not at \"%s\" (exit %d, %s)" % (name, label, code, last))
            for line in fails[:6]:
                print("        " + line[:260])

    print()
    if missed:
        print("board-sketch mutants: FAIL - %d of %d mutants were not caught by the check they name: %s"
              % (len(missed), len(wanted), "; ".join(missed)))
        return 1
    print("board-sketch mutants: OK - %d of %d mutants run, each caught by the check it names"
          % (len(wanted), len(MUTANTS)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
