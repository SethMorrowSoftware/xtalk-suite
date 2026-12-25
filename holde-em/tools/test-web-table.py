#!/usr/bin/env python3
"""Runs web/table.php, the post office of holde-em's web tables, on PHP's own
server and holds it to what its header promises: messages arrive once, whole and
in order, however often a request is repeated and however many come at once; one
address cannot speak for another; and a request that is not what it should be, or
too much of it, is refused in words.

PHP is not a dependency of the suite, so without a `php` on the PATH this says
SKIP and passes. CI's runners have one.
"""
import base64
import concurrent.futures
import hashlib
import os
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "web", "table.php")
FAILS = []
COUNT = [0]
URL = ""


def check(ok, what, saw=None):
    COUNT[0] += 1
    if not ok:
        FAILS.append(what)
        print("FAIL  %s%s" % (what, "" if saw is None else "  (saw %r)" % (saw,)))


def raw(data, method="POST"):
    req = urllib.request.Request(URL, data=data, method=method)
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            return r.status, dict(r.headers), r.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read().decode("utf-8", "replace")


def send(text):
    wrapped = base64.urlsafe_b64encode(text.encode("utf-8")).decode().rstrip("=")
    return raw(("m=" + wrapped).encode())[2]


class Player:
    """One address at one table, as the game keeps it."""

    def __init__(self, room, me=None):
        self.room = room
        self.host = me == "host"
        self.me = me or secrets.token_hex(8)
        self.secret = secrets.token_hex(16)
        self.epoch, self.after, self.sent = "0", 0, 0

    def text(self, out=(), op=None):
        head = ["HE1", op or ("host" if self.host else "join"), self.room, self.me, self.secret,
                self.epoch, str(self.after), str(self.sent)]
        return "\n".join(["\t".join(head)] + ["%s\t%s" % (to, m) for to, m in out])

    def swap(self, out=(), lose=False):
        """One exchange. With lose, the answer never arrives."""
        answer = send(self.text(out)).split("\n")
        top = answer[0].split("\t")
        if lose:
            return []
        if top[0] != "ok":
            return "\t".join(top)
        self.epoch, self.after = top[1], int(top[2])
        self.sent += len(out)
        return [tuple(line.split("\t", 2)[1:]) for line in answer[1:]]


def table(players=1):
    room = secrets.token_hex(32)
    host = Player(room, "host")
    host.swap()
    rest = [Player(room) for _ in range(players)]
    for p in rest:
        p.swap()
    return [host] + rest


def test_messages():
    host, ann, bob = table(2)
    check(ann.swap([("host", "h\tone"), ("host", "two")]) == [], "nothing waits for a player nobody wrote to")
    check(host.swap() == [(ann.me, "h\tone"), (ann.me, "two")], "two messages arrive, in order, tabs and all")
    check(host.swap() == [], "a message that was fetched is not sent again")
    host.swap([(ann.me, "for ann"), (bob.me, "for bob")])
    check(ann.swap() == [("host", "for ann")], "a player gets what was written to them")
    check(bob.swap() == [("host", "for bob")], "and nobody else's")
    big = "w\t" + "a" * 63990
    ann.swap([("host", big)])
    check(host.swap() == [(ann.me, big)], "a message as long as the game's longest arrives whole")


def test_repeats():
    host, ann = table()
    ann.swap([("host", "once")], lose=True)
    ann.swap([("host", "once"), ("host", "next")])
    check(host.swap() == [(ann.me, "once"), (ann.me, "next")],
          "a request repeated because its answer was lost delivers nothing twice")
    host.swap([(ann.me, "a")])
    before = ann.after
    ann.swap(lose=True)
    check(ann.after == before and ann.swap() == [("host", "a")], "an answer that was lost is given again")
    check(ann.swap() == [], "and then it is over")


def test_together():
    host, *rest = table(5)
    each = 30

    def talk(p):
        for i in range(each):
            p.swap([("host", "%s %d" % (p.me, i))])

    got = []
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        jobs = [pool.submit(talk, p) for p in rest]
        while not all(j.done() for j in jobs):
            got += host.swap()
        for j in jobs:
            j.result()
    got += host.swap()
    check(len(got) == each * len(rest), "five players writing at once lose nothing", len(got))
    for p in rest:
        mine = [m for who, m in got if who == p.me]
        check(mine == ["%s %d" % (p.me, i) for i in range(each)], "and each one's messages stay in order")


def file_of(folder, room):
    return os.path.join(folder, "t" + hashlib.sha256(("holdem-room|" + room).encode()).hexdigest() + ".php")


def test_who(folder):
    host, ann = table()
    thief = Player(host.room, ann.me)
    check(thief.swap() == "no\ttaken", "an address belongs to whoever came with it first")
    other = Player(host.room, "host")
    check(other.swap() == "no\ttaken", "and so does the host's")
    ann.swap([("host", "still here")])
    check(host.swap() == [(ann.me, "still here")], "the owner is not put out by it")
    check(send(thief.text(op="bye")) == "no\ttaken" and host.swap() == [], "nobody can say goodbye for somebody else")
    lost = Player(secrets.token_hex(32))
    check(lost.swap() == "no\tnone", "a table that was never opened is not there")
    check(send(ann.text(op="bye")).startswith("ok") and send(host.text(op="bye")).startswith("ok"), "players can leave")
    check(ann.swap() == "no\tover", "the table is over when its host leaves, and whoever asks is told")
    check(host.swap() == "no\tover", "a request of the host's that comes in late does not open it again")
    check(send(ann.text(op="bye")).startswith("ok"), "and leaving it still works")

    # a table the server has lost (its folder was cleared) is opened again by the
    # host's next request, and everybody's numbers start again
    host, ann = table()
    host.swap([(ann.me, "one")])
    os.unlink(file_of(folder, host.room))
    check(ann.swap() == "no\tnone", "a table the server has lost is not there")
    host.swap()
    check(ann.swap([("host", "again")]) == [], "a table its host opens again can be joined again")
    check(host.swap() == [(ann.me, "again")], "and works, with numbers left over from the first one")


def test_bad():
    host, ann = table()
    good = ann.text().split("\t")

    def with_(i, v):
        t = list(good)
        t[i] = v
        return "\t".join(t)

    bad = {
        "another version": with_(0, "HE2"), "no such op": with_(1, "peek"), "a room that is not hex": with_(2, "../" * 21 + "a"),
        "a short room": with_(2, "ab"), "an address that is a path": with_(3, "../../../../etc"),
        "a host that calls itself a player": with_(3, "host"), "a short secret": with_(4, "abc"),
        "an epoch that is not hex": with_(5, "<?php"), "a number that is not one": with_(6, "1e3"),
        "a negative number": with_(7, "-1"), "a missing field": "\t".join(good[:7]), "an extra field": "\t".join(good + ["x"]),
        "a line with no address": ann.text() + "\nhello", "a message to another player": ann.text([(secrets.token_hex(8), "x")]),
        "a message to oneself": ann.text([(ann.me, "x")]), "a message with a control character": ann.text([("host", "a\x07b")]),
        "a message that is not ASCII": ann.text([("host", "caf\u00e9")]), "a message too long": ann.text([("host", "a" * 64001)]),
        "too many messages": ann.text([("host", "a")] * 601), "too much at once": ann.text([("host", "a" * 60000)] * 8),
        "a number with a line end after it": with_(7, "1") + "\r\n\r\nno address",
    }
    for what, text in bad.items():
        answer = send(text)
        check(answer.startswith("no\tbad"), "%s is refused" % what, answer[:80])
    for what, data in {"nothing": b"", "another field": b"x=1", "a list": b"m[]=1", "bytes": b"m=%00%ff",
                       "not base64": b"m=!!!!"}.items():
        status, _, answer = raw(data)
        check(status == 200 and answer.startswith("no\tbad"), "%s is refused" % what, answer[:80])
    check(host.swap() == [], "none of it reached the host")


def test_limits(folder):
    room = secrets.token_hex(32)
    host = Player(room, "host")
    host.swap()
    full = [Player(room).swap() for _ in range(24)]
    check(full[:23] == [[]] * 23 and full[23] == "no\tfull", "a table holds its host and 23 more", full[22:])
    host, ann = table()
    for i in range(12):
        host.swap([(ann.me, "%02d" % i + "b" * 60000)])
    got = []
    for _ in range(12):
        got += ann.swap()
    check(0 < len(got) < 12 and got[-1][1].startswith("11"), "a player who stops collecting keeps the newest", len(got))
    many = [Player(secrets.token_hex(32), "host").swap() for _ in range(14)]
    check("no\tbusy" in many, "one address cannot open tables without end", many[-1])
    send(host.text(op="bye"))
    check(Player(secrets.token_hex(32), "host").swap() == [], "a table that was closed makes room for another")
    # and they are cleared away when they are over: make every one of them old
    for name in os.listdir(folder):
        if name.startswith("t"):
            path = os.path.join(folder, name)
            text = open(path).read()
            at = text.index('"seen":') + 7
            open(path, "w").write(text[:at] + "1000" + text[text.index(",", at):])
    check(ann.swap() == "no\tnone", "a table whose host is long gone is over")
    check(Player(secrets.token_hex(32), "host").swap() == [], "old tables make room for new ones")
    left = [n for n in os.listdir(folder) if n.startswith("t")]
    check(len(left) == 1, "and leave nothing behind", left)


def test_kept(folder):
    host, ann = table()
    ann.swap([("host", "a note")])
    names = [n for n in os.listdir(folder) if n.startswith("t")]
    check(names and not any(host.room in n for n in names), "the folder names no room")
    for name in names:
        text = open(os.path.join(folder, name)).read()
        check(text.startswith("<?php exit; ?>\n"), "a table's file sends nothing if it is asked for")
        check(ann.secret not in text and host.secret not in text and host.room not in text,
              "no secret and no room is written down")
        base = URL.rsplit("/", 1)[0]
        with urllib.request.urlopen("%s/holdem-tables/%s" % (base, name), timeout=10) as r:
            check(r.read() == b"", "and it does not, on a server that reads no .htaccess")
    check(os.path.exists(os.path.join(folder, ".htaccess")), "the folder is closed to visitors")
    for name in names:
        open(os.path.join(folder, name), "w").write("<?php exit; ?>\n{\"epoch\":")
    check(host.swap() == [] and ann.swap() == [], "a file that was cut short is a new table, not an error")


def test_page():
    status, head, text = raw(None, "GET")
    check(status == 200 and "Testing this server" in text, "a person sees the test page")
    check("connect-src 'self'" in head.get("Content-Security-Policy", ""), "which can talk to this server only")
    check("Warning" not in text and "Notice" not in text, "and shows no PHP warning")
    # openxtalk.org, 2026-12-25: Rocket Loader took nocloud's twin of this script and never ran it
    check(text.count("<script") == text.count('<script data-cfasync="false"') == 1,
          "whose script Cloudflare's Rocket Loader leaves alone")


def main():
    global URL
    php = shutil.which("php")
    if not php:
        print("SKIP  no php on this machine: web/table.php was not run")
        return 0
    with tempfile.TemporaryDirectory(prefix="holdem-web-") as root:
        shutil.copy(SOURCE, os.path.join(root, "table.php"))
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        URL = "http://127.0.0.1:%d/table.php" % port
        env = dict(os.environ, PHP_CLI_SERVER_WORKERS="6")
        log = open(os.path.join(root, "log.txt"), "w+")
        server = subprocess.Popen([php, "-d", "error_reporting=-1", "-d", "log_errors=1", "-d", "error_log=" + root + "/errors.txt",
                                   "-S", "127.0.0.1:%d" % port, "-t", root], stdout=log, stderr=log, env=env,
                                  start_new_session=True)
        try:
            for _ in range(100):
                try:
                    socket.create_connection(("127.0.0.1", port), 0.2).close()
                    break
                except OSError:
                    time.sleep(0.05)
            folder = os.path.join(root, "holdem-tables")
            test_page()
            test_messages()
            test_repeats()
            test_together()
            test_who(folder)
            test_bad()
            test_kept(folder)
            test_limits(folder)
            errors = os.path.join(root, "errors.txt")
            said = open(errors).read() if os.path.exists(errors) else ""
            check(said == "", "PHP had nothing to complain about", said[:400])
        finally:
            os.killpg(server.pid, 15)
            server.wait(10)
            log.close()
    if FAILS:
        print("test-web-table: %d of %d checks failed" % (len(FAILS), COUNT[0]))
        return 1
    print("test-web-table: OK (%d checks of web/table.php on %s)" % (
        COUNT[0], subprocess.run([php, "-r", "echo 'PHP ', PHP_VERSION;"], capture_output=True, text=True).stdout))
    return 0


if __name__ == "__main__":
    sys.exit(main())
