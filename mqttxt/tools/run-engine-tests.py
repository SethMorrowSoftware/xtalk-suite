#!/usr/bin/env python3
"""run-engine-tests.py - run mqttxt's tests on a real engine, against
brokers on this computer, and check what the brokers received.

    python3 tools/run-engine-tests.py ENGINE
    python3 tools/run-engine-tests.py ENGINE --explicit   # explicitVariables on
    python3 tools/run-engine-tests.py ENGINE --as-extension   # as an IDE loads it
    python3 tools/run-engine-tests.py ENGINE --window   # with its user interface
    python3 tools/run-engine-tests.py ENGINE --only tls,ws   # some groups
    python3 tools/run-engine-tests.py --web PLAYER        # in a web page

      ENGINE   standalone-community from an OXT-Beyond release's
               -binaries archive (or any LiveCode 9 standalone engine that
               takes -ui and a script file)
      PLAYER   the StackPlayer folder of an OXT-Beyond release's
               -web-player archive (the one with play/index.html in it)

WHAT RUNS. tools/mqttbroker.py starts, on 127.0.0.1 only: an MQTT 3.1.1
broker over plain TCP, TLS, WebSockets and WebSockets over TLS, and beside
it listeners that go wrong on purpose (one that never answers, one that
hangs up, each CONNACK refusal, bytes that are not MQTT, one byte a
segment, no answer to a ping, answers that come late, no QoS 2, TLS that
starts late, certificates for another name, from another authority, for an
address and with no common name, six kinds of wrong WebSocket answer, and
one that takes orders from the test: cut the line, go quiet, stop reading,
send these bytes). Where Mosquitto is installed it is started too, on
ports of its own, with the same four transports, and the tests of a broker
that behaves run against both. A small Python client is connected to each
broker: it answers a question the engine asks, and it sees everything the
engine publishes. Then tests/engine-tests.livecodescript runs on the
engine.

TWO VERDICTS. The engine's own checks (its TAP lines), and this file's
checks of what the Python broker recorded and the Python client received:
an independent reading of the bytes mqttxt put on the wire, so a fault
that mqttxt's decoder shares with its encoder cannot hide.

HOW THE LIBRARY IS LOADED. With "start using", as an app does it; with
--as-extension, into the backscripts, as an IDE does it with a script
library that was installed as an extension. The tests are the same.

HOW THE ENGINE RUNS. With -ui, which is how a script runs without a
window. With --window the same tests run in the engine as an app has it,
its user interface started. It matters on Windows, where the two have
nothing in common below a script's socket commands: with a user interface
Windows posts a message for each socket that has something to do, and
without one the engine asks select() (docs/engine-findings.md, findings 6
and 14). The tests are over before any window would open, so nothing
appears on the screen. On Linux --window needs an X display.

WHAT GREEN MEANS. The engine exited 0, its last line is "SUMMARY passed
failed" with no failure and at least FLOOR checks, and every Python check
passed, of at least PY_FLOOR. A run that printed nothing, or stopped part
way, fails.

IN A WEB PAGE (--web). The same test script is the stack that the Stack
Player opens in headless Chromium (tests/web-browser-test.mjs: node, and
Playwright with its Chromium). A page has no sockets, so mqttxt's
connection is the browser's own WebSocket there: every listener the test
names is a WebSocket one, the groups about sockets, TLS and the two
examples do not run (refusals, tls, ws, faults, demo, ha), and a group of
the page's own does (page).
The player and the stack are served from 127.0.0.1 by this file, and
Chromium is told to accept the test broker's key and no other, so wss://
to it works while a certificate from another authority is still refused.

Nothing here reaches a broker that is anyone's: every listener is bound
to 127.0.0.1 and every address the engine is given is this computer's.
"""

import argparse
import functools
import http.server
import json
import os
import random
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import mqttbroker as mb  # noqa: E402

LIB = os.path.join(MEMBER, "src", "mqttxt.livecodescript")
TEST = os.path.join(MEMBER, "tests", "engine-tests.livecodescript")
WEB_DRIVER = os.path.join(MEMBER, "tests", "web-browser-test.mjs")
# The groups of tests/engine-tests.livecodescript, and the ones that have
# a place in a web page (runAll there).
GROUPS = ("pure", "refusals", "page", "py", "mosq", "tls", "ws", "faults", "inject", "quiet",
          "alive", "busy", "objects", "log", "demo", "ha", "all")
NOT_IN_A_PAGE = ("refusals", "tls", "ws", "faults", "demo", "ha")
ONLY_IN_A_PAGE = ("page",)
EXAMPLES_DIR = os.path.join(MEMBER, "examples")
DEMO = os.path.join(EXAMPLES_DIR, "mqtt-desk.livecodescript")
HA = os.path.join(EXAMPLES_DIR, "home-assistant-device.livecodescript")
# The checks of a full run, counted on 2026-12-26: the engine's without
# Mosquitto and what Mosquitto's group adds, then this file's own in the
# same two parts. The floors sit at the counts: raise them with the
# counts, never lower them to pass. They are there because a run that
# checks less than it did is not the run that was green before.
FLOOR = 860
FLOOR_MOSQUITTO = 219
PY_FLOOR = 89
PY_FLOOR_MOSQUITTO = 24
# The same four for a run in a web page (--web), counted the same day.
WEB_FLOOR = 499
WEB_FLOOR_MOSQUITTO = 149
WEB_PY_FLOOR = 52
WEB_PY_FLOOR_MOSQUITTO = 14
# The samples the docs show (README, guide, doc-block examples), each of
# which must compile: a floor, so that a reader of the docs that finds
# none does not pass for one that found them all good.
SAMPLES_FLOOR = 44
TIMEOUT = int(os.environ.get("MQTTXT_TEST_TIMEOUT", "600"))
USER = "tester"
PASSWORD = b"secret word"


class Results(object):
    def __init__(self):
        self.passed = 0
        self.failed = []

    def check(self, cond, name, detail=""):
        if cond:
            self.passed += 1
            print("ok - py: " + name)
        else:
            self.failed.append(name)
            print("not ok - py: " + name + (" # " + str(detail)[:400] if detail != "" else ""))


def free_ports(count):
    """That many ports nobody has right now, for a program that opens its
    own (Mosquitto). All are held at once and then let go, so that no two
    are the same."""
    held = [socket.socket() for _ in range(count)]
    for s in held:
        s.bind(("127.0.0.1", 0))
    ports = [s.getsockname()[1] for s in held]
    for s in held:
        s.close()
    return ports


def dead_port():
    """A port nothing listens on, where the system refuses a connection at
    once. It is taken from below the ports a system hands out by itself
    (from 32768 on Linux, from 49152 on Windows and macOS), so no listener
    of this run and no program that asks for any port can be given it. To
    hold it, bound and not listening, would be surer still, but macOS then
    answers a connection with silence and not with a refusal (seen in the
    lane, 2026-12-26). That it refuses is tried before it is used."""
    for port in random.sample(range(20000, 30000), 200):
        with socket.socket() as s:
            try:
                s.bind(("127.0.0.1", port))
            except OSError:
                continue    # somebody has it
        with socket.socket() as s:
            s.settimeout(5)
            try:
                s.connect(("127.0.0.1", port))
            except ConnectionRefusedError:
                return port
            except OSError:
                pass        # no answer, or another error: not a refusal
    raise RuntimeError("no port on this computer refuses a connection")


def patterned(count):
    return bytes(i % 256 for i in range(count))


def xpath(path):
    """A path as the engine likes it: forward slashes, on Windows too."""
    return path.replace("\\", "/") if os.name == "nt" else path


class Peer(threading.Thread):
    """A client nobody in the engine wrote, at one broker: it keeps every
    message published under t/, and answers <base>/ask with five messages
    under <base>/tell/."""

    def __init__(self, port, name):
        threading.Thread.__init__(self, daemon=True)
        self.name_ = name
        self.seen = []
        self.error = None
        self.done = threading.Event()
        self.client = mb.Client(port, "python-peer-" + name, username=USER, password=PASSWORD, keepalive=0)
        if self.client.connack["code"] != 0:
            raise RuntimeError("the %s broker refused the Python peer (code %d)" % (name, self.client.connack["code"]))
        self.client.subscribe("t/#", 2)

    def run(self):
        try:
            while not self.done.is_set():
                m = self.client.wait_message(0.2)
                if m is None:
                    continue
                self.seen.append(m)
                if m["topic"].endswith("/peer/ask"):
                    base = m["topic"][:-len("/ask")]
                    self.client.publish(base + "/tell/text", "from python: gr\u00fc\u00dfe \u20ac", qos=1)
                    self.client.publish(base + "/tell/bin", patterned(256), qos=2)
                    self.client.publish(base + "/tell/empty", b"", qos=0)
                    self.client.publish(base + "/tell/big", patterned(100000), qos=1)
                    self.client.publish(base + "/tell/done", "done", qos=1)
        except Exception as exc:  # reported with the verdict
            self.error = exc

    def stop(self):
        self.done.set()
        self.join(3)
        self.client.disconnect()

    def payloads(self, topic):
        return [m["data"] for m in self.seen if m["topic"] == topic]


def find_mosquitto():
    exe = shutil.which("mosquitto")
    if exe is None:
        for cand in ("/usr/sbin/mosquitto", "/usr/local/sbin/mosquitto", "/opt/homebrew/sbin/mosquitto"):
            if os.path.isfile(cand):
                exe = cand
                break
    passwd = shutil.which("mosquitto_passwd")
    return exe, passwd


def start_mosquitto(work, certs):
    """Starts a Mosquitto of this run's own: four listeners on 127.0.0.1,
    the test certificate, the test user. Returns (process, ports), or
    (None, reason)."""
    exe, passwd_tool = find_mosquitto()
    if exe is None or passwd_tool is None:
        return None, "mosquitto or mosquitto_passwd is not installed"
    passwd = os.path.join(work, "mosquitto.passwd")
    try:
        subprocess.run([passwd_tool, "-b", "-c", passwd, USER, PASSWORD.decode()], check=True,
                       capture_output=True, timeout=30)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired, OSError) as exc:
        return None, "mosquitto_passwd failed: %s" % exc
    ports = dict(zip(("tcp", "tls", "ws", "wss"), free_ports(4)))
    lines = ["per_listener_settings false", "allow_anonymous true", "password_file " + passwd,
             "persistence false", "log_dest file " + os.path.join(work, "mosquitto.log"), "log_type all",
             "listener %d 127.0.0.1" % ports["tcp"],
             "listener %d 127.0.0.1" % ports["tls"],
             "certfile " + certs["good_cert"], "keyfile " + certs["good_key"],
             "listener %d 127.0.0.1" % ports["ws"], "protocol websockets",
             "listener %d 127.0.0.1" % ports["wss"], "protocol websockets",
             "certfile " + certs["good_cert"], "keyfile " + certs["good_key"]]
    if hasattr(os, "geteuid") and os.geteuid() == 0:
        # as root Mosquitto would become the user "mosquitto", who cannot
        # read this run's folder
        lines.insert(0, "user root")
    conf = os.path.join(work, "mosquitto.conf")
    with open(conf, "w") as f:
        f.write("\n".join(lines) + "\n")
    proc = subprocess.Popen([exe, "-c", conf], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + 15
    waiting = set(ports.values())
    while waiting and time.time() < deadline:
        if proc.poll() is not None:
            return None, "mosquitto exited with %s: %s" % (proc.returncode, read_tail(os.path.join(work, "mosquitto.log")))
        for port in list(waiting):
            try:
                socket.create_connection(("127.0.0.1", port), timeout=0.5).close()
                waiting.discard(port)
            except OSError:
                pass
        time.sleep(0.1)
    if waiting:
        proc.kill()
        proc.wait()
        return None, "mosquitto did not open its ports: %s" % read_tail(os.path.join(work, "mosquitto.log"))
    return proc, ports


def read_tail(path, count=12):
    try:
        with open(path, errors="replace") as f:
            return " | ".join(f.read().splitlines()[-count:])
    except OSError:
        return "(no log)"


COMPILE_SCRIPT = """script "mqttxt-compile-check"
on startup
   local tScript, tOut, tFile
   create stack "mqttxtCompileHolder"
   set the defaultStack to "mqttxtCompileHolder"
   set the explicitVariables to ($MQTTXT_EXPLICIT is "1")
   repeat for each line tFile in $MQTTXT_FILES
      put url ("file:" & tFile) into tScript
      -- keep the line numbers: the script line becomes a comment
      put "--" into line 1 of tScript
      create button "b"
      set the script of button "b" to tScript
      put tFile & tab & line 1 of the result & return after tOut
      delete button "b"
   end repeat
   put tOut into url ("file:" & $MQTTXT_OUT)
   quit 0
end startup
"""


GUIDES = (os.path.join(MEMBER, "README.md"), os.path.join(MEMBER, "docs", "getting-started.md"))
FENCED = re.compile(r"^```livecodescript\n(.*?)^```", re.M | re.S)
OPENS_HANDLER = re.compile(r"^(private\s+)?(on|command|function)\s", re.M)
DOC_ELEMENT = re.compile(r"^(Summary|Description|Returns|The result|It|Example|References|Tags|"
                         r"p[A-Z][A-Za-z0-9]*(?: \([a-z ]+\))?):")


def doc_samples(work):
    """Every sample a reader might copy, as a script that must compile:
    the fenced samples of the README and the guide, and every Example of
    the library's doc blocks (which the API reference and an IDE's
    dictionary show). A sample that has handlers of its own stands as it
    is; a run of statements is put inside a handler. Returns
    ([path], {path: where the sample is from})."""
    folder = os.path.join(work, "samples")
    os.mkdir(folder)
    paths, labels = [], {}

    def add(label, body):
        body = body.strip("\n")
        if not OPENS_HANDLER.search(body):
            body = "on mqttxtSample\n" + body + "\nend mqttxtSample"
        path = os.path.join(folder, "sample-%03d.livecodescript" % (len(paths) + 1))
        with open(path, "w") as f:
            # line 1 is the compile check's to overwrite (a script file's `script` line)
            f.write("-- " + label + "\n" + body + "\n")
        paths.append(path)
        labels[path] = label

    for guide in GUIDES:
        with open(guide, encoding="utf-8") as f:
            text = f.read()
        for n, m in enumerate(FENCED.finditer(text), 1):
            add("%s, sample %d" % (os.path.relpath(guide, MEMBER), n), m.group(1))
    with open(LIB, encoding="ascii") as f:
        lines = f.read().split("\n")
    i = 0
    while i < len(lines):
        if not lines[i].startswith("/**"):
            i += 1
            continue
        block = []
        i += 1
        while i < len(lines) and not lines[i].startswith("*/"):
            block.append(lines[i])
            i += 1
        # the handler the block is for: the next line that is not blank
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        owner = lines[j].split()[1] if j < len(lines) and OPENS_HANDLER.match(lines[j]) else "the library"
        example, count = None, 0
        for line in block + ["Tags:"]:
            if DOC_ELEMENT.match(line):
                if example is not None:
                    count += 1
                    add("the doc block of %s, example %d" % (owner, count), "\n".join(example))
                example = [] if line.startswith("Example:") else None
            elif example is not None:
                example.append(line)
    return paths, labels


def compile_check(engine, files, explicit, work, labels=None):
    """Compiles each script in the engine, as a button script, and returns
    the errors. A script that does not compile makes a -ui engine sit
    silent until it is killed, so this runs first and names the line.
    labels: what to call a file in an error, where its path says little."""
    script = os.path.join(work, "compile-check.livecodescript")
    with open(script, "w") as f:
        f.write(COMPILE_SCRIPT)
    out = os.path.join(work, "compile.txt")
    env = dict(os.environ, MQTTXT_FILES="\n".join(xpath(f) for f in files), MQTTXT_OUT=xpath(out),
               MQTTXT_EXPLICIT="1" if explicit else "0")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    try:
        subprocess.run([engine, "-ui", xpath(script)], env=env, cwd=work, timeout=90,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return ["the compile check did not finish"]
    if not os.path.exists(out):
        return ["the compile check wrote nothing"]
    errors = []
    with open(out) as f:
        for line in f.read().splitlines():
            path, _, err = line.partition("\t")
            if err.strip():
                # "code,line,column,token": the engine's error position
                bits = err.split(",")
                where = "line %s column %s" % (bits[1], bits[2]) if len(bits) > 2 else err
                name = (labels or {}).get(path) or (labels or {}).get(os.path.normpath(path)) \
                    or os.path.relpath(path, MEMBER)
                errors.append("%s does not compile at %s (%s)" % (name, where, err))
    return errors


def python_checks(broker, conf, peers, groups, res, web=False):
    """What the Python broker recorded and the Python peers received.
    groups: the groups that ran. web: the run was in a web page."""
    def ran(group):
        return group in groups

    def port(name):
        return int(conf[name])

    # Nothing the engine sent broke the protocol, anywhere it was not meant to.
    expected = {port("f.misc")} if "f.misc" in conf else set()
    stray = [f for f in broker.faults if not any("port %d)" % p in f for p in expected)]
    res.check(not stray, "nothing mqttxt sent broke MQTT 3.1.1 or RFC 6455", "; ".join(stray[:4]))
    large = [(e["client"], e["size"]) for e in broker.events("ws-large")]
    res.check(not large, "no WebSocket frame was larger than %d bytes, the most that some brokers take" % mb.MAX_FRAME, large[:4])
    connects = broker.packets(kind="connect")
    res.check(all(p["protocol"] == "MQTT" and p["level"] == 4 for p in connects) and (len(connects) > 0 or not ran("py")),
              "every CONNECT says MQTT, level 4 (%d of them)" % len(connects))
    for peer in peers:
        res.check(peer.error is None, "the Python peer at the %s broker ran to the end" % peer.name_, peer.error)

    for peer in peers:
        name = peer.name_
        if not ran(name):
            continue
        base = "t/%s" % name
        for tr in (("ws", "wss") if web else ("tcp", "tls", "ws", "wss")):
            b = "%s/%s" % (base, tr)
            res.check(peer.payloads(b + "/q1") == ["one \u00e9\u20ac".encode("utf-8")],
                      "%s %s: the peer got the text as UTF-8" % (name, tr), peer.payloads(b + "/q1"))
            res.check(peer.payloads(b + "/bin") == [patterned(256)], "%s %s: the peer got all 256 byte values" % (name, tr))
            res.check(peer.payloads(b + "/big") == [patterned(70000)], "%s %s: the peer got the 70000 bytes" % (name, tr))
            res.check(peer.payloads(b + "/empty") == [b""], "%s %s: the peer got the empty message" % (name, tr))
            qos = [m["qos"] for m in peer.seen if m["topic"] in (b + "/q0", b + "/q1", b + "/q2")]
            res.check(qos == [0, 1, 2], "%s %s: three messages, at QoS 0, 1 and 2, in order" % (name, tr), qos)
        res.check(peer.payloads(base + "/will/vanished") == ["gone without a word \u2620".encode("utf-8")],
                  "%s: the peer got the will of the client that was dropped" % name, peer.payloads(base + "/will/vanished"))
        res.check(peer.payloads(base + "/will/left") == [], "%s: and no will of the client that said goodbye" % name)
        burst = [m["topic"] for m in peer.seen if m["topic"].startswith(base + "/burst/")]
        res.check(burst == ["%s/burst/%d" % (base, i) for i in range(1, 201)], "%s: the peer got the burst of 200, in order" % name, len(burst))

    if ran("py"):
        wd = broker.packets(client="mx-py-wd", kind="connect")
        res.check(len(wd) == 1 and wd[0].get("willTopic") == "t/py/will/vanished" and wd[0].get("willQos") == 1
                  and wd[0].get("willRetain") is False, "the will is in CONNECT as it was given", wd)
        we = broker.packets(client="mx-py-we", kind="connect")
        res.check(len(we) == 1 and we[0].get("willData") == b"\x00\xff\x80", "a binary will travels as its bytes")
        res.check(len(broker.packets(client="mx-py-wd", kind="disconnect")) == 0, "mqttDrop sends no DISCONNECT")
        first = "mx-t-py-ws" if web else "mx-t-py-tcp"
        res.check(len(broker.packets(client=first, kind="disconnect")) == 1, "mqttDisconnect sends one DISCONNECT")
        keeper = [p["cleanSession"] for p in broker.packets(client="mx-py-keeper", kind="connect")]
        res.check(keeper == [False, False, True], "cleanSession is in CONNECT as it was asked for", keeper)
        url = broker.packets(client="mx-py-urlpw", kind="connect")
        res.check(len(url) == 1 and url[0].get("username") == USER and url[0].get("password") == PASSWORD,
                  "a user and a password from the address arrive percent-decoded")
        anon = broker.packets(client="mx-py-anon", kind="connect")
        res.check(len(anon) == 1 and "username" not in anon[0] and "password" not in anon[0],
                  "a client with no user name sends none")
        subs = broker.packets(client="mx-py-h", kind="subscribe")
        res.check(all(len(p["filters"]) == 1 for p in subs) and len(subs) >= 4, "each SUBSCRIBE carries one filter", len(subs))

    if ran("tls"):
        res.check(broker.packets(port=port("f.wrongname")) == [], "nothing was sent to the broker with a certificate for another name")
        got = set(p.get("clientId") for p in broker.packets(port=port("f.stray"), kind="connect"))
        res.check(got == {"mx-tls-noverify"}, "only the client with verify false sent anything to the untrusted broker", got)
        res.check(broker.packets(client="mx-tls-ip") == [] and broker.packets(client="mx-tls-unknown") == [],
                  "nothing was sent when the certificate did not cover the address, or no authority was trusted")
        res.check(len(broker.packets(client="mx-tls-address", kind="connect", port=port("py.tlsip"))) == 1,
                  "the broker whose certificate is for the address 127.0.0.1 was reached by that address")
        if broker.packets(port=port("f.nocn")):
            # no check: mqttxt cannot see a certificate, so the answer is
            # the engine's. It is said, so that a green run does not read
            # as "every wrong certificate is refused" on such an engine.
            print("# NOTE: this engine took a trusted certificate that names only another host and has no "
                  "common name (docs/engine-findings.md, finding 12: engines up to OXT-Beyond 0.2.9)")

    if ran("ws"):
        lines = [e["line"] for e in broker.events("ws-request", port=port("py.ws"))]
        res.check("GET /some/path?token=sesame HTTP/1.1" in lines, "the path and query of a ws:// address are the request's", lines[-4:])
        res.check("GET /mqtt HTTP/1.1" in lines, "ws:// with no path asks for /mqtt")
        hosts = set(e["headers"].get("host") for e in broker.events("ws-request", port=port("py.ws")))
        res.check(hosts == {"127.0.0.1:%d" % port("py.ws")}, "the Host header names the host and the port", hosts)
        pongs = [e["pongs"] for e in broker.events("ws-closed", port=port("f.wspieces"))]
        res.check(any(p and all(x == b"are you there" for x in p) for p in pongs),
                  "a ping in the middle of a message is answered with a pong that carries its bytes", pongs)
        res.check(len(broker.packets(client="mx-ws-text", kind="disconnect")) == 0,
                  "after a text frame the client leaves without more MQTT")

    if ran("page"):
        requests = broker.events("ws-request")
        res.check(len(requests) > 0 and all(e["headers"].get("origin", "").startswith("http://127.0.0.1:") for e in requests),
                  "every connection was the browser's own WebSocket: each request names the page it came from",
                  [e["headers"].get("origin") for e in requests][:3])
        lines = [e["line"] for e in broker.events("ws-request", port=port("py.ws"))]
        res.check("GET /some/path?token=sesame HTTP/1.1" in lines, "the path and query of a ws:// address are the request's", lines[-4:])
        res.check("GET /mqtt HTTP/1.1" in lines, "ws:// with no path asks for /mqtt")
        res.check(broker.packets(port=port("f.stray")) == [],
                  "nothing was sent to the broker whose certificate the browser does not trust")
        res.check(len(broker.packets(client="mx-page-text", kind="disconnect")) == 0,
                  "after a text frame the client leaves without more MQTT")

    if ran("faults") or ran("page"):
        res.check(len(broker.packets(port=port("f.closing"), kind="connect")) >= 3, "the client that was hung up on came back at least three times")
        outstanding = worst = 0
        for e in broker.record:
            if e["client"] != "mx-one" or e["event"] not in ("in", "out"):
                continue
            kind = e["packet"]["type"]
            if e["event"] == "in" and kind == "publish" and e["packet"]["qos"] > 0:
                outstanding += 1
                worst = max(worst, outstanding)
            elif e["event"] == "out" and kind in ("puback", "pubcomp"):
                outstanding -= 1
        res.check(worst == 1 and len(broker.packets(client="mx-one", kind="publish")) == 6,
                  "maxInflight 1: never more than one message unacknowledged on the wire", worst)

    if ran("inject"):
        def count(kind, pid):
            return len([p for p in broker.packets(client="mx-inj", kind=kind) if p["id"] == pid])
        res.check(count("pubrec", 77) == 2 and count("pubcomp", 77) == 2,
                  "a repeated QoS 2 message is received twice on the wire and released twice",
                  (count("pubrec", 77), count("pubcomp", 77)))
        res.check(count("puback", 78) == 1, "the PUBLISH to a wildcard was acknowledged")
        res.check(count("pubrel", 0x1234) == 1, "a PUBREC nobody asked for is answered with PUBREL, so the broker can finish")
        res.check(len(broker.packets(client="mx-inj", kind="connect")) == 8, "the client reconnected once for every fault",
                  len(broker.packets(client="mx-inj", kind="connect")))

        hasty = [(p["type"], p["filters"][0][0] if p["type"] == "subscribe" else p["filters"][0])
                 for p in broker.packets(client="mx-hasty") if p["type"] in ("subscribe", "unsubscribe")]
        res.check([t for t, f in hasty if f == "t/toggle"] == ["subscribe", "unsubscribe", "subscribe", "unsubscribe"],
                  "a filter taken and dropped twice in a row: the broker is told each time, in that order", hasty)
        once = broker.packets(client="mx-qos1", kind="publish")
        res.check([(p["topic"], p["qos"], p["dup"]) for p in once] == [("t/qos1/%d" % i, 2, False) for i in range(1, 6)]
                  and not broker.packets(client="mx-qos1", kind="pubrel"),
                  "a broker that takes QoS 2 as QoS 1 got each message once, at QoS 2, and no PUBREL",
                  [(p["topic"], p["qos"], p["dup"]) for p in once])
        if not web:
            for cid, topic in (("mx-slow-wait", "t/slow/waited"), ("mx-slow-bye", "t/slow/left")):
                sizes = [len(p["data"]) for p in broker.packets(client=cid, kind="publish") if p["topic"] == topic]
                res.check(sizes == [8000000] and broker.packets(client=cid, kind="publish")[-1]["data"] == patterned(8000000),
                          "%s: all 8000000 bytes arrived at the broker that was slow to read them" % cid, sizes)
            res.check(len(broker.packets(client="mx-slow-bye", kind="disconnect")) == 1,
                      "... and after them the goodbye of the client that was leaving")
            cut = [p["topic"] for p in broker.packets(client="mx-slow-cut", kind="publish")]
            res.check(cut == ["$test/cut", "t/slow/next"],
                      "the message that was cut off never arrived, and is not sent again: at most once", cut)

    if ran("quiet"):
        one = broker.packets(client="mx-mute", kind="publish")
        first = [p for p in one if p["topic"] == "t/mute/one"]
        res.check(len(first) == 2 and not first[0]["dup"] and first[1]["dup"] and first[0]["id"] == first[1]["id"],
                  "with a session, an unacknowledged QoS 1 message is sent again with DUP and the same id",
                  [(p["dup"], p["id"]) for p in first])
        second = [p for p in one if p["topic"] == "t/mute/two"]
        res.check(len(second) == 2 and second[1]["dup"] and second[0]["id"] == second[1]["id"],
                  "... and a QoS 2 message too", [(p["dup"], p["id"]) for p in second])
        rel = broker.packets(client="mx-mute", kind="pubrel")
        res.check(len(second) == 2 and len(rel) == 1 and rel[0]["id"] == second[0]["id"], "... which is then released once")
        again = [p for p in broker.packets(client="mx-mute2", kind="publish") if p["topic"] == "t/mute2/one"]
        res.check(len(again) == 2 and not again[1]["dup"], "without a session the message is published again, not marked DUP",
                  [(p["dup"], p["id"]) for p in again])
        res.check(len(broker.packets(client="mx-mute", kind="pingreq")) >= 1, "the client pinged the broker that went quiet")

    if ran("alive"):
        # the last of the clients that were to stay up: a computer that
        # stops for a moment costs the shorter keep-alive times
        ka = [p["clientId"] for p in connects if p["clientId"] in ("mx-ka1", "mx-ka3", "mx-ka10")][-1:]
        ka = ka[0] if ka else "none"
        pings = len(broker.packets(client=ka, kind="pingreq"))
        res.check(pings >= 2, "%s: pings were sent while idle" % ka, pings)
        ka0 = broker.packets(client="mx-ka0", kind="connect")
        res.check(len(broker.packets(client="mx-ka0", kind="pingreq")) == 0 and len(ka0) == 1 and ka0[0]["keepAlive"] == 0,
                  "keepAlive 0: none, and CONNECT says 0")
        timed_out = [e["client"] for e in broker.events("keepalive-timeout")]
        res.check(ka not in timed_out and "mx-ka0" not in timed_out, "the broker never had to time either out", timed_out)
        res.check(len(broker.packets(client="mx-noping", kind="pingreq")) >= 1, "the broker that answers no ping was pinged")

    if ran("busy"):
        who = ["connect", "new", "ping", "bye", "leave"] + ([] if web else ["tls"])
        came = [len(broker.packets(client="mx-busy-" + c, kind="connect")) for c in who]
        res.check(came == [1] * len(who), "a busy app: each client connected once, and none twice", came)
        left = [len(broker.packets(client="mx-busy-" + c, kind="disconnect")) for c in ("bye", "leave")]
        res.check(left == [1, 1], "... and the two that left said goodbye, though the app was busy", left)
        if not web:
            res.check(broker.packets(port=port("f.latestray")) == [], "... and a broker whose certificate was refused got nothing")

    if ran("demo"):
        # the demo's two clients, read off the wire: the desk and its
        # pretend device
        said = [(p["topic"].split("/", 2)[-1], p["data"], p["retain"])
                for p in broker.packets(kind="publish") if p["topic"].startswith("mqttxt-demo/")]
        device = [p for p in broker.packets(kind="connect") if p["clientId"].startswith("mqtt-desk-device-")]
        res.check(len(device) == 2 and all(p.get("willTopic", "").endswith("/status")
                                           and p.get("willData") == b"offline" and p.get("willRetain") is True
                                           for p in device),
                  "the demo's device connects with its last will each time: offline, retained", device)
        res.check(("status", b"online", True) in said, "the device announces itself online, retained")
        res.check(("lamp/set", b"ON", False) in said and ("lamp/set", b"OFF", False) in said,
                  "the desk asks for the lamp on, and off")
        res.check(("lamp/state", b"ON", True) in said and ("lamp/state", b"OFF", True) in said,
                  "the device reports its lamp's state, retained")
        temps = [d for t, d, r in said if t == "attic/temperature"]
        res.check(len(temps) >= 1 and all(len(d) <= 5 and d.replace(b".", b"").isdigit() for d in temps),
                  "the device publishes temperatures", temps[:3])
        ids = [p["clientId"] for p in broker.packets(kind="connect") if p["clientId"].startswith("mqtt-desk-")]
        desk = [c for c in ids if not c.startswith("mqtt-desk-device-")]
        # twice to the broker that takes it, once to the one that says no
        name = desk[0] if desk else "none"
        res.check(len(desk) == 3 and set(desk) == {name}
                  and [len(broker.packets(client=name, kind=k, port=port("py.tcp")))
                       for k in ("connect", "disconnect")] == [2, 2],
                  "the desk says goodbye each time it leaves", desk)
        kinds = [p["type"] for p in broker.packets(client=name, port=port("f.refuse5"))]
        res.check(kinds == ["connect"], "... and says nothing more to a broker that refused it", kinds)
        res.check(("waited", b"hello from the desk", False) in said,
                  "what the desk was asked for before it was connected went out afterwards")
        res.check(all(len(broker.packets(client=p["clientId"], kind="disconnect")) == 0 for p in device),
                  "the device, whose plug was pulled, says none")

    if ran("ha"):
        # the Home Assistant example, read off the wire: what a real Home
        # Assistant would have to parse
        me = "oxt-oxt_stack_1"
        hello = broker.packets(client=me, kind="connect")
        res.check(len(hello) == 1 and hello[0].get("willTopic") == "oxt/oxt_stack_1/availability"
                  and hello[0].get("willData") == b"offline" and hello[0].get("willRetain") is True
                  and hello[0].get("willQos") == 1,
                  "the Home Assistant example connects with its last will: offline, QoS 1, retained", hello)
        res.check(len(hello) == 1 and hello[0].get("username") == USER and hello[0].get("password") == PASSWORD,
                  "... with the user and the password of the address it was given")
        configs = {}
        for pkt in broker.packets(client=me, kind="publish"):
            if pkt["topic"].startswith("homeassistant/") and pkt["data"]:
                configs.setdefault(pkt["topic"], []).append(pkt)
        parsed = {}
        problems = []
        for topic, pkts in configs.items():
            for pkt in pkts:
                try:
                    parsed[topic] = json.loads(pkt["data"].decode("utf-8"))
                except ValueError as exc:
                    problems.append("%s: %s" % (topic, exc))
        res.check(sorted(configs) == ["homeassistant/sensor/oxt_stack_1_temperature/config",
                                      "homeassistant/switch/oxt_stack_1_switch/config"]
                  and all(len(v) == 2 for v in configs.values()),
                  "it announces a sensor and a switch, each twice (at the start, and when Home Assistant said online)",
                  dict((k, len(v)) for k, v in configs.items()))
        res.check(not problems and len(parsed) == 2, "every announcement parses as JSON", problems)
        sensor = parsed.get("homeassistant/sensor/oxt_stack_1_temperature/config", {})
        switch = parsed.get("homeassistant/switch/oxt_stack_1_switch/config", {})
        res.check(sensor == {"name": "Temperature", "unique_id": "oxt_stack_1_temperature",
                             "state_topic": "oxt/oxt_stack_1/temperature", "unit_of_measurement": "\u00b0C",
                             "device_class": "temperature", "state_class": "measurement",
                             "availability_topic": "oxt/oxt_stack_1/availability",
                             "device": {"identifiers": ["oxt_stack_1"], "name": "OXT stack",
                                        "manufacturer": "OpenXTalk", "model": "mqttxt example"}},
                  "the sensor's says what Home Assistant needs: its topics, degrees Celsius, its device", sensor)
        res.check(switch == {"name": "Switch", "unique_id": "oxt_stack_1_switch",
                             "command_topic": "oxt/oxt_stack_1/switch/set",
                             "state_topic": "oxt/oxt_stack_1/switch/state",
                             "payload_on": "ON", "payload_off": "OFF",
                             "availability_topic": "oxt/oxt_stack_1/availability",
                             "device": {"identifiers": ["oxt_stack_1"], "name": "OXT stack",
                                        "manufacturer": "OpenXTalk", "model": "mqttxt example"}},
                  "the switch's too: where it is told, where it answers, the same device", switch)
        res.check(all(not pkt["retain"] for pkts in configs.values() for pkt in pkts),
                  "the announcements are not left with the broker (a retained one would bring back a deleted device)")
        said = [(pkt["topic"], pkt["data"], pkt["retain"]) for pkt in broker.packets(client=me, kind="publish")]
        res.check(("oxt/oxt_stack_1/availability", b"online", True) in said
                  and said[-1] == ("oxt/oxt_stack_1/availability", b"offline", True),
                  "online is kept by the broker, and offline is the last thing the example says", said[-3:])
        res.check(len(broker.packets(client=me, kind="disconnect")) == 1, "haStop says goodbye")

    if ran("all"):
        for cid in ("mx-all-a", "mx-all-b"):
            res.check(len(broker.packets(client=cid, kind="disconnect")) == 1, "mqttDisconnectAll: %s said goodbye" % cid)
        for peer in peers:
            if peer.name_ == "py":
                res.check(peer.payloads("t/all/will/a") == [] and peer.payloads("t/all/will/b") == [],
                          "mqttDisconnectAll: no will was published")


def main():
    # A Windows console prints in cp1252, which has no U+FFFD: escape what
    # the console cannot show rather than crash on it.
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="backslashreplace")
        except (AttributeError, ValueError):
            pass
    ap = argparse.ArgumentParser()
    ap.add_argument("engine", help="the standalone engine; with --web, the Stack Player's folder")
    ap.add_argument("--web", action="store_true",
                    help="run in a web page: ENGINE is the StackPlayer folder of a -web-player archive")
    ap.add_argument("--explicit", action="store_true",
                    help="turn explicitVariables on before loading the library")
    ap.add_argument("--as-extension", action="store_true",
                    help="load the library as an IDE loads an installed extension: into the backscripts")
    ap.add_argument("--window", action="store_true",
                    help="start the engine with its user interface, as an app has it, and not with -ui")
    ap.add_argument("--strict-names", action="store_true",
                    help="fail when the engine takes a trusted certificate that names only another host and has no "
                         "common name (OXT-Beyond 0.2.10 and later refuse it; docs/engine-findings.md, finding 12)")
    ap.add_argument("--only", default="",
                    help="run only these groups (comma-separated); the floor is then not applied")
    ap.add_argument("--require-mosquitto", action="store_true",
                    help="fail when Mosquitto is not installed, rather than skip its group")
    ap.add_argument("--no-mosquitto", action="store_true", help="do not start Mosquitto even where it is installed")
    ap.add_argument("--keep", action="store_true", help="keep the run's folder (certificates, logs)")
    ap.add_argument("--verbose", action="store_true", help="print every message the library sends the test stack")
    args = ap.parse_args()
    if args.web:
        if not os.path.isfile(os.path.join(args.engine, "play", "index.html")):
            sys.exit("run-engine-tests: %s is not a Stack Player folder (no play/index.html in it)" % args.engine)
        if args.explicit or args.as_extension or args.window or args.strict_names:
            sys.exit("run-engine-tests: --explicit, --as-extension, --window and --strict-names are for a "
                     "desktop engine")
    elif not os.path.isfile(args.engine):
        sys.exit("run-engine-tests: no engine at %s" % args.engine)
    work = tempfile.mkdtemp(prefix="mqttxt-tests-")
    try:
        return run(args, work)
    finally:
        if args.keep:
            print("# the run's folder is kept: %s" % work)
        else:
            shutil.rmtree(work, ignore_errors=True)


def desktop_listeners(broker, certs, work):
    """The listeners of a run on a desktop engine: name -> port."""
    cafolder = os.path.join(work, "cafolder")
    os.mkdir(cafolder)
    shutil.copy(certs["ca"], os.path.join(cafolder, "ca.pem"))
    conf = {"ca": xpath(certs["ca"]), "cafolder": xpath(cafolder), "dead": dead_port(),
            "demo": xpath(DEMO), "ha": xpath(HA)}
    conf["py.tcp"] = broker.listen()
    conf["py.tls"] = broker.listen(transport="tls", ctx=certs["good"])
    conf["py.ws"] = broker.listen(transport="ws")
    conf["py.wss"] = broker.listen(transport="wss", ctx=certs["good"])
    for mode in ("silent", "closing", "garbage", "fragment", "noping", "late", "qos1", "inject"):
        conf["f." + mode] = broker.listen(mode)
    for code in range(1, 6):
        conf["f.refuse%d" % code] = broker.listen("refuse:%d" % code)
    conf["f.wrongname"] = broker.listen(transport="tls", ctx=certs["wrong"])
    conf["py.tlsip"] = broker.listen(transport="tls", ctx=certs["ip"])
    conf["f.nocn"] = broker.listen(transport="tls", ctx=certs["nocn"])
    conf["f.stray"] = broker.listen(transport="tls", ctx=certs["stray"])
    conf["f.latetls"] = broker.listen("late-tls:1.1", "tls", certs["good"])
    conf["f.latestray"] = broker.listen("late-tls:0.4", "tls", certs["stray"])
    # a plain listener that is asked for TLS and for a WebSocket: what it
    # is sent then is not MQTT, and its faults are the test's doing
    conf["f.misc"] = broker.listen()
    for mode in ("ws-404", "ws-badaccept", "ws-noprotocol", "ws-wrongprotocol", "ws-text", "ws-pieces"):
        conf["f." + mode.replace("-", "")] = broker.listen(mode, "ws")
    conf["f.wsinject"] = broker.listen("inject", "ws")
    return conf


def page_listeners(broker, certs):
    """The listeners of a run in a web page: every one a WebSocket's, under
    the names the test script uses on a desktop too ("py.tcp" is the plain
    one there, and the plain one of a page is ws://)."""
    conf = {"dead": dead_port()}
    conf["py.ws"] = broker.listen(transport="ws")
    conf["py.tcp"] = conf["py.ws"]
    conf["py.wss"] = broker.listen(transport="wss", ctx=certs["good"])
    for mode in ("silent", "closing", "noping", "late", "qos1", "inject"):
        conf["f." + mode] = broker.listen(mode, "ws")
    for code in range(1, 6):
        conf["f.refuse%d" % code] = broker.listen("refuse:%d" % code, "ws")
    conf["f.stray"] = broker.listen(transport="wss", ctx=certs["stray"])
    for mode in ("ws-404", "ws-badaccept", "ws-wrongprotocol", "ws-text"):
        conf["f." + mode.replace("-", "")] = broker.listen(mode, "ws")
    return conf


def run_on_engine(args, work, conf):
    """Runs the test script on the desktop engine. Returns (exit code or
    "timeout", the script's lines, what the engine printed)."""
    conf_file = os.path.join(work, "conf.txt")
    with open(conf_file, "w") as f:
        for k in sorted(conf):
            f.write("%s=%s\n" % (k, conf[k]))
    out = os.path.join(work, "out.txt")
    open(out, "w").close()
    env = dict(os.environ)
    if not args.window:
        for k in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(k, None)
    env.update({"MQTTXT_LIB": xpath(LIB), "MQTTXT_CONF": xpath(conf_file), "MQTTXT_OUT": xpath(out),
                "MQTTXT_WINDOW": "1" if args.window else "0",
                "MQTTXT_STRICT_NAMES": "1" if args.strict_names else "0",
                "MQTTXT_EXPLICIT": "1" if args.explicit else "0", "MQTTXT_ONLY": args.only,
                "MQTTXT_EXTENSION": "1" if args.as_extension else "0",
                "MQTTXT_VERBOSE": "1" if args.verbose else "0"})
    log = open(os.path.join(work, "engine.log"), "w+")
    # The engine's output goes to a file it inherits: on Windows the
    # engine is a GUI-subsystem program, and a pipe loses what it writes.
    command = [args.engine] + ([] if args.window else ["-ui"]) + [xpath(TEST)]
    proc = subprocess.Popen(command, env=env, cwd=work, stdout=log,
                            stderr=subprocess.STDOUT, start_new_session=(os.name != "nt"))
    try:
        code = proc.wait(timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        if os.name == "nt":
            proc.kill()
        else:
            os.killpg(proc.pid, signal.SIGKILL)
        proc.wait()
        code = "timeout"
    log.seek(0)
    engine_log = log.read()
    log.close()
    with open(out, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    return code, lines, engine_log


class PlayerPages(http.server.SimpleHTTPRequestHandler):
    """The Stack Player's folder as a site, with this run's files under
    /t/. Nothing is listed and nothing is logged."""
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map,
                          **{".wasm": "application/wasm", ".js": "text/javascript"})
    run_folder = None

    def translate_path(self, path):
        clean = path.split("?", 1)[0].split("#", 1)[0]
        if clean.startswith("/t/"):
            return os.path.join(self.run_folder, os.path.basename(clean))
        return http.server.SimpleHTTPRequestHandler.translate_path(self, path)

    def list_directory(self, path):
        self.send_error(404)
        return None

    def log_message(self, fmt, *a):
        pass


def run_in_page(args, work, conf, certs):
    """Runs the test script in the Stack Player, in headless Chromium.
    Returns what run_on_engine returns."""
    node = shutil.which("node")
    if node is None:
        return "no node", [], "node is not installed: the page is driven by tests/web-browser-test.mjs"
    site = os.path.join(work, "site")
    os.mkdir(site)
    page_conf = dict(conf)
    page_conf["run.only"] = args.only
    page_conf["run.verbose"] = "1" if args.verbose else "0"
    # One stack file in the archive, so that the player opens it without
    # asking which: the library travels beside it under a name that is not
    # a stack's, with its bytes as they are in src/.
    with zipfile.ZipFile(os.path.join(site, "mqttxt-web-tests.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        z.write(TEST, "mqttxt-web-tests.livecodescript")
        z.write(LIB, "mqttxt-library.txt")
        z.writestr("conf.txt", "".join("%s=%s\n" % (k, page_conf[k]) for k in sorted(page_conf)))
    handler = functools.partial(PlayerPages, directory=os.path.abspath(args.engine))
    PlayerPages.run_folder = site
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    url = "http://127.0.0.1:%d/play/index.html?stack=/t/mqttxt-web-tests.zip" % httpd.server_address[1]
    try:
        proc = subprocess.run([node, WEB_DRIVER, url, "--seconds", str(TIMEOUT),
                               "--trust", mb.spki_hash(certs["good_cert"])],
                              capture_output=True, text=True, encoding="utf-8", errors="replace",
                              timeout=TIMEOUT + 120, cwd=work)
        code, printed = proc.returncode, proc.stdout + proc.stderr
    except subprocess.TimeoutExpired as exc:
        code, printed = "timeout", (exc.stdout or "") if isinstance(exc.stdout, str) else ""
    finally:
        httpd.shutdown()
        httpd.server_close()
    lines, other = [], []
    for line in printed.splitlines():
        if line.startswith("MQTTXT "):
            lines.append(line[len("MQTTXT "):])
        elif line.strip() and not line.startswith("web-browser-test: the run came to its end"):
            other.append(line)
    # what else the page said (the player's own lines, a page error) is
    # shown when the run did not end well, and with --verbose
    shown = "\n".join(other) if (code != 0 or args.verbose) else ""
    return code, lines, shown


def run(args, work):
    if not args.web:
        examples = sorted(os.path.join(EXAMPLES_DIR, f) for f in os.listdir(EXAMPLES_DIR)
                          if f.endswith(".livecodescript")) if os.path.isdir(EXAMPLES_DIR) else []
        errors = compile_check(args.engine, [LIB, TEST] + examples, args.explicit, work)
        if errors:
            for e in errors:
                print("not ok - " + e)
            print("run-engine-tests: FAIL - the scripts do not compile")
            return 1
        print("ok - the library, the tests and %d example(s) compile%s"
              % (len(examples), " with explicitVariables on" if args.explicit else ""))
        # What the docs show a reader. Never with explicitVariables: a
        # sample is a fragment, and declares nothing.
        samples, labels = doc_samples(work)
        errors = compile_check(args.engine, samples, False, work, dict((xpath(k), v) for k, v in labels.items()))
        if errors or len(samples) < SAMPLES_FLOOR:
            for e in errors:
                print("not ok - " + e)
            if len(samples) < SAMPLES_FLOOR:
                print("not ok - only %d samples were found in the docs, of at least %d" % (len(samples), SAMPLES_FLOOR))
            print("run-engine-tests: FAIL - a sample in the docs does not compile")
            return 1
        print("ok - the %d samples of the README, the guide and the library's doc blocks compile" % len(samples))

    certs = mb.make_certs(work)
    broker = mb.Broker(users={USER: PASSWORD}, anonymous=True)
    if args.web:
        conf = page_listeners(broker, certs)
        # the Python peer is no page: it has a plain listener of its own
        peer_ports = {"py": broker.listen()}
    else:
        conf = desktop_listeners(broker, certs, work)
        peer_ports = {"py": conf["py.tcp"]}

    mosquitto = None
    if args.no_mosquitto:
        print("# Mosquitto: not started (--no-mosquitto)")
    else:
        mosquitto, got = start_mosquitto(work, certs)
        if mosquitto is None:
            if args.require_mosquitto:
                print("run-engine-tests: FAIL - Mosquitto is required here: %s" % got)
                broker.close()
                return 1
            print("# Mosquitto: %s; its group is skipped" % got)
        else:
            if args.web:
                conf["mosq.ws"] = conf["mosq.tcp"] = got["ws"]
                conf["mosq.wss"] = got["wss"]
            else:
                for tr, p in got.items():
                    conf["mosq." + tr] = p
            peer_ports["mosq"] = got["tcp"]
            print("# Mosquitto: started on 127.0.0.1, four listeners")

    peers = []
    problems = []
    code = None
    lines = []
    engine_log = ""
    try:
        for name in sorted(peer_ports, reverse=True):
            peers.append(Peer(peer_ports[name], name))
        for peer in peers:
            peer.start()
        if args.web:
            code, lines, engine_log = run_in_page(args, work, conf, certs)
        else:
            code, lines, engine_log = run_on_engine(args, work, conf)
        time.sleep(0.5)
    finally:
        for peer in peers:
            peer.stop()
        if mosquitto is not None:
            mosquitto.terminate()
            try:
                mosquitto.wait(timeout=10)
            except subprocess.TimeoutExpired:
                mosquitto.kill()
                mosquitto.wait()
        broker.close()

    for line in lines:
        print(line)
    if engine_log.strip():
        print("# engine output:\n" + engine_log)

    only = set(g.strip() for g in args.only.split(",") if g.strip())
    unknown = sorted(only - set(GROUPS))
    if unknown:
        problems.append("--only names no group: %s" % ", ".join(unknown))
    # the groups that had a place in this run
    groups = set(g for g in GROUPS if g not in (NOT_IN_A_PAGE if args.web else ONLY_IN_A_PAGE))
    if only:
        groups &= only
    if mosquitto is None:
        groups.discard("mosq")
    res = Results()
    python_checks(broker, conf, peers, groups, res, web=args.web)
    summary = lines[-1].split() if lines and lines[-1].startswith("SUMMARY") else None
    if code != 0:
        problems.append(("the browser run ended with %s" if args.web else "the engine exited %s") % code)
    if summary is None:
        problems.append("no SUMMARY line: the run stopped part way")
    else:
        passed, failed = int(summary[1]), int(summary[2])
        if args.web:
            floor = WEB_FLOOR + (WEB_FLOOR_MOSQUITTO if mosquitto is not None else 0)
        else:
            floor = FLOOR + (FLOOR_MOSQUITTO if mosquitto is not None else 0)
        if failed:
            problems.append("%d engine check(s) failed" % failed)
        if not only and passed + failed < floor:
            problems.append("only %d engine checks ran (floor %d)" % (passed + failed, floor))
    if res.failed:
        problems.append("%d Python check(s) failed: %s" % (len(res.failed), "; ".join(res.failed)))
    if args.web:
        py_floor = WEB_PY_FLOOR + (WEB_PY_FLOOR_MOSQUITTO if mosquitto is not None else 0)
    else:
        py_floor = PY_FLOOR + (PY_FLOOR_MOSQUITTO if mosquitto is not None else 0)
    if not only and res.passed + len(res.failed) < py_floor:
        problems.append("only %d Python checks ran (floor %d)"
                        % (res.passed + len(res.failed), py_floor))
    print("")
    if summary:
        print("%s: %s passed, %s failed; python: %d passed, %d failed%s"
              % ("page" if args.web else "engine", summary[1], summary[2], res.passed, len(res.failed),
                 "" if mosquitto is not None else "; Mosquitto's group did not run"))
    if problems:
        print("run-engine-tests: FAIL - " + "; ".join(problems))
        return 1
    print("run-engine-tests: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
