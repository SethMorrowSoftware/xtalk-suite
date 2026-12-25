#!/usr/bin/env python3
"""Runs web/share.php, the meeting point of No Cloud Quick Share's links, on
PHP's own server and holds it to what its header promises: notes arrive once,
whole and in order, however often a request is repeated and however many come at
once; one address cannot speak for another; the pieces of a relayed file reach
their recipient only, within the limits, and are thrown away; and a request that
is not what it should be, or too much of it, is refused in words.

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
SOURCE = os.path.join(HERE, "..", "web", "share.php")
FOLDER = "nocloud-rooms"
PIECE = 1048576
FAILS = []
COUNT = [0]
URL = ""


def check(ok, what, saw=None):
    COUNT[0] += 1
    if not ok:
        FAILS.append(what)
        print("FAIL  %s%s" % (what, "" if saw is None else "  (saw %r)" % (saw,)))


def raw(data, method="POST", kind=None):
    req = urllib.request.Request(URL, data=data, method=method)
    if kind:
        req.add_header("Content-Type", kind)
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            return r.status, dict(r.headers), r.read()
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read()


def wrap(text):
    return base64.urlsafe_b64encode(text.encode("utf-8")).decode().rstrip("=")


def send(text):
    return raw(("m=" + wrap(text)).encode())[2].decode("utf-8", "replace")


class End:
    """One address at one link, as the app keeps it."""

    def __init__(self, room, me=None):
        self.room = room
        self.host = me == "host"
        self.me = me or secrets.token_hex(8)
        self.secret = secrets.token_hex(16)
        self.epoch, self.after, self.sent, self.quiet = "0", 0, 0, 0

    def section(self, out=(), op=None):
        head = ["=", op or ("host" if self.host else "join"), self.room, self.me, self.secret,
                self.epoch, str(self.after), str(self.sent)]
        return "\n".join(["\t".join(head)] + [">\t%s\t%s" % (to, m) for to, m in out])

    def text(self, out=(), op=None):
        return "NQ1\n" + self.section(out, op)

    def read(self, lines, sent=0):
        """The lines of this end's section of an answer."""
        top = lines[0].split("\t")
        assert top[0] == "=" and top[1] == self.room, lines[0]
        if top[2] != "ok":
            return "\t".join(top[2:])
        self.epoch, self.after, self.quiet = top[3], int(top[4]), int(top[6])
        self.more = top[5] == "1"
        self.sent += sent
        return [tuple(line.split("\t")[2:]) for line in lines[1:]]

    def swap(self, out=(), lose=False):
        """One exchange. With lose, the answer never arrives."""
        answer = send(self.text(out)).split("\n")
        if lose:
            return []
        if not answer[0].startswith("ok\tNQ1\t"):
            return answer[0]
        return self.read(answer[1:], len(out))

    def put(self, to, n, piece, name="piece"):
        mark = "x" + secrets.token_hex(12)
        head = "\t".join(["NQ1", "put", self.room, self.me, self.secret, to, str(n)])
        body = (("--%s\r\nContent-Disposition: form-data; name=\"m\"\r\n\r\n%s\r\n--%s\r\n"
                 "Content-Disposition: form-data; name=\"f\"; filename=\"%s\"\r\n"
                 "Content-Type: application/octet-stream\r\n\r\n") % (mark, wrap(head), mark, name)).encode()
        body += piece + ("\r\n--%s--\r\n" % mark).encode()
        return raw(body, kind="multipart/form-data; boundary=" + mark)[2].decode("utf-8", "replace")

    def get(self, n):
        head = "\t".join(["NQ1", "get", self.room, self.me, self.secret, str(n)])
        return raw(("m=" + wrap(head)).encode())[2]


def link(ends=1):
    room = secrets.token_hex(32)
    host = End(room, "host")
    host.swap()
    rest = [End(room) for _ in range(ends)]
    for p in rest:
        p.swap()
    return [host] + rest


def test_notes():
    host, ann, bob = link(2)
    check(ann.swap([("host", "one"), ("host", "two")]) == [], "nothing waits for somebody nobody wrote to")
    check(host.swap() == [(ann.me, "one"), (ann.me, "two")], "two notes arrive, in order")
    check(host.swap() == [], "a note that was fetched is not sent again")
    host.swap([(ann.me, "for-ann"), (bob.me, "for-bob")])
    check(ann.swap() == [("host", "for-ann")], "a recipient gets what was written to them")
    check(bob.swap() == [("host", "for-bob")], "and nobody else's")
    big = "a" * 64000
    ann.swap([("host", big)])
    check(host.swap() == [(ann.me, big)], "the longest note arrives whole")
    ann.swap([("host", big)])
    ann.swap([("host", big)])
    ann.swap([("host", big)])
    ann.swap([("host", big)])
    first = host.swap()
    check(0 < len(first) < 4 and host.more, "an answer that would be too long stops short and says so", len(first))
    check(len(first) + len(host.swap()) == 4, "and the next one brings the rest")
    check(ann.quiet <= 11, "a recipient is told how long ago the sender was here", ann.quiet)


def test_many_links():
    pairs = [link() for _ in range(5)]
    for i, (host, guest) in enumerate(pairs):
        guest.swap([("host", "note%d" % i)])
    gone = End(secrets.token_hex(32))
    asked = [h for h, _ in pairs[:2]] + [gone] + [h for h, _ in pairs[2:]]
    lines = send("NQ1\n" + "\n".join(e.section() for e in asked)).split("\n")
    parts, now = [], []
    for line in lines[1:]:
        if line.startswith("="):
            now = []
            parts.append(now)
        now.append(line)
    check(len(parts) == 6, "one request can ask for several links", len(parts))
    got = [e.read(p) for e, p in zip(asked, parts)]
    check(got[2] == "no\tnone", "one that is not there is told so in its own place", got[2])
    check([g[0][1] for i, g in enumerate(got) if i != 2] == ["note%d" % i for i in range(5)],
          "and does not stand in the way of the others", got)


def test_repeats():
    host, ann = link()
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
    host, *rest = link(5)
    each = 30

    def talk(p):
        for i in range(each):
            p.swap([("host", "%s-%d" % (p.me, i))])

    got = []
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        jobs = [pool.submit(talk, p) for p in rest]
        while not all(j.done() for j in jobs):
            got += host.swap()
        for j in jobs:
            j.result()
    got += host.swap()
    check(len(got) == each * len(rest), "five recipients writing at once lose nothing", len(got))
    for p in rest:
        mine = [m for who, m in got if who == p.me]
        check(mine == ["%s-%d" % (p.me, i) for i in range(each)], "and each one's notes stay in order")


def name_of(room):
    return hashlib.sha256(("nocloud-room|" + room).encode()).hexdigest()[:40]


def pieces(folder, room):
    return sorted(n for n in os.listdir(folder) if n.startswith("p" + name_of(room)))


def test_relay(folder):
    host, ann, bob = link(2)
    one, two = os.urandom(PIECE), os.urandom(5000) + b"\r\n--x\r\n\x00"
    check(ann.get(0) == b"ok\twait", "a piece that is not there yet is waited for")
    check(host.put(ann.me, 0, one) == "ok\t1", "the sender leaves a piece of the biggest size")
    check(host.put(ann.me, 0, one) == "ok\t1", "which counts once however often it is sent")
    check(host.put(ann.me, 1, two) == "ok\t2", "and another")
    check(bob.get(0) == b"ok\twait", "nobody else gets them")
    check(ann.get(0) == b"NQ1D" + one, "the recipient gets the first as it was sent")
    check(ann.get(0) == b"NQ1D" + one, "and again, when the answer was lost")
    check(ann.get(1) == b"NQ1D" + two, "then the second")
    check(len(pieces(folder, host.room)) == 1, "and the first is thrown away", pieces(folder, host.room))
    check(ann.get(2) == b"ok\twait" and not pieces(folder, host.room), "and then the second")
    for i in range(4):
        host.put(ann.me, 2 + i, b"x")
    check(host.put(ann.me, 6, b"x") == "no\twait", "no more than four pieces wait at one time")
    for name in pieces(folder, host.room):
        with urllib.request.urlopen("%s/%s/%s" % (URL.rsplit("/", 1)[0], FOLDER, name), timeout=10) as r:
            check(r.read() == b"", "a piece's file sends nothing if it is asked for")
    check(host.put(bob.me, 0, b"") .startswith("no\tbad"), "an empty piece is refused")
    check(host.put(bob.me, 0, b"a" * (PIECE + 1)).startswith("no\tbad"), "and one that is too big")
    check(host.put("0" * 16, 0, b"a") == "no\tgone", "and one for somebody who is not there")
    check(ann.put(bob.me, 0, b"a").startswith("no\tbad"), "only the sender leaves pieces")
    thief = End(host.room, ann.me)
    check(thief.get(2) == b"no\ttaken", "and nobody fetches them in another's name")
    fake = End(host.room, "host")
    check(fake.put(ann.me, 9, b"a") == "no\ttaken", "or leaves them in the sender's")
    check(host.put("../../../../etc", 0, b"a").startswith("no\tbad"), "an address that is a path is refused")
    check(send(host.text(op="bye")).startswith("ok"), "the sender stops the link")
    check(pieces(folder, host.room) == [], "and its pieces go with it")
    check(ann.get(2) == b"no\tover", "and whoever asks for one is told")


def test_relay_spent():
    host, ann = link()
    piece = os.urandom(PIECE)
    said = ""
    for n in range(120):
        said = host.put(ann.me, n, piece)
        if said != "ok\t1":
            break
        ann.get(n + 1)
    check(n == 100000000 // PIECE and said == "no\tspent", "one link may pass 100 MB and no more", (n, said))


def test_who(folder):
    host, ann = link()
    thief = End(host.room, ann.me)
    check(thief.swap() == "no\ttaken", "an address belongs to whoever came with it first")
    other = End(host.room, "host")
    check(other.swap() == "no\ttaken", "and so does the sender's")
    ann.swap([("host", "still-here")])
    check(host.swap() == [(ann.me, "still-here")], "the owner is not put out by it")
    check(send(thief.text(op="bye")).endswith("no\ttaken") and host.swap() == [], "nobody can say goodbye for somebody else")
    lost = End(secrets.token_hex(32))
    check(lost.swap() == "no\tnone", "a link that was never opened is not there")
    check(ann.read(send(ann.text(op="bye")).split("\n")[1:]) == [], "a recipient can leave")
    check(host.read(send(host.text(op="bye")).split("\n")[1:]) == [], "and the sender")
    check(ann.swap() == "no\tover", "the link is over when its sender leaves, and whoever asks is told")
    check(host.swap() == "no\tover", "a request of the sender's that comes in late does not open it again")

    # a link the server has lost (its folder was cleared) is opened again by the
    # sender's next request, and everybody's numbers start again
    host, ann = link()
    host.swap([(ann.me, "one")])
    os.unlink(os.path.join(folder, "r" + name_of(host.room) + ".php"))
    check(ann.swap() == "no\tnone", "a link the server has lost is not there")
    host.swap()
    check(ann.swap([("host", "again")]) == [], "a link its sender opens again can be joined again")
    check(host.swap() == [(ann.me, "again")], "and works, with numbers left over from the first one")


def test_bad():
    host, ann = link()
    good = ann.section().split("\t")

    def with_(i, v):
        t = list(good)
        t[i] = v
        return "NQ1\n" + "\t".join(t)

    bad = {
        "another version": "NQ2\n" + ann.section(), "no such op": with_(1, "peek"),
        "a room that is not hex": with_(2, "../" * 21 + "a"), "a short room": with_(2, "ab"),
        "an address that is a path": with_(3, "../../../../etc"), "a sender that calls itself a recipient": with_(3, "host"),
        "a short secret": with_(4, "abc"), "an epoch that is not hex": with_(5, "<?php"),
        "a number that is not one": with_(6, "1e3"), "a negative number": with_(7, "-1"),
        "a missing field": "NQ1\n" + "\t".join(good[:7]), "an extra field": "NQ1\n" + "\t".join(good + ["x"]),
        "a note before any link": "NQ1\n>\thost\tx\n" + ann.section(), "a line that is neither": ann.text() + "\nhello",
        "a note to another recipient": ann.text([(secrets.token_hex(8), "x")]), "a note to oneself": ann.text([(ann.me, "x")]),
        "a note that is not base64url": ann.text([("host", "a b")]), "a note that is not ASCII": ann.text([("host", "caf\u00e9")]),
        "a note too long": ann.text([("host", "a" * 64001)]), "too many notes": ann.text([("host", "a")] * 401),
        "too much at once": ann.text([("host", "a" * 60000)] * 3),
        "too many links": "NQ1\n" + "\n".join([ann.section()] * 25),
        "a piece with no number": "NQ1\tget\t%s\t%s\t%s" % (ann.room, ann.me, ann.secret),
        "a piece with a number that is a path": "NQ1\tget\t%s\t%s\t%s\t../x" % (ann.room, ann.me, ann.secret),
        "a piece with no file": "NQ1\tput\t%s\thost\t%s\t%s\t0" % (host.room, host.secret, ann.me),
        "an op of its own": "NQ1\tlist\t%s" % ann.room,
    }
    for what, text in bad.items():
        answer = send(text)
        check(answer.startswith("no\tbad"), "%s is refused" % what, answer[:80])
    for what, data in {"nothing": b"", "another field": b"x=1", "a list": b"m[]=1", "bytes": b"m=%00%ff",
                       "not base64": b"m=!!!!"}.items():
        status, _, answer = raw(data)
        check(status == 200 and answer.startswith(b"no\tbad"), "%s is refused" % what, answer[:80])
    check(host.swap() == [], "none of it reached the sender")


def test_limits(folder):
    room = secrets.token_hex(32)
    host = End(room, "host")
    host.swap()
    full = [End(room).swap() for _ in range(24)]
    check(full[:23] == [[]] * 23 and full[23] == "no\tfull", "a link holds its sender and 23 more", full[22:])
    host, ann = link()
    for i in range(12):
        host.swap([(ann.me, "%02d" % i + "b" * 60000)])
    got = []
    for _ in range(12):
        got += ann.swap()
    check(0 < len(got) < 12 and got[-1][1].startswith("11"), "whoever stops collecting keeps the newest", len(got))
    many = [End(secrets.token_hex(32), "host").swap() for _ in range(22)]
    check("no\tbusy" in many, "one address cannot open links without end", many[-1])
    send(host.text(op="bye"))
    check(End(secrets.token_hex(32), "host").swap() == [], "a link that was stopped makes room for another")
    # and they are cleared away when they are over: make every one of them old
    for name in os.listdir(folder):
        path = os.path.join(folder, name)
        if name.startswith("r"):
            text = open(path).read()
            at = text.index('"seen":') + 7
            open(path, "w").write(text[:at] + "1000" + text[text.index(",", at):])
        elif name.startswith("p"):
            os.utime(path, (1000, 1000))
    check(ann.swap() in ("no\tnone", "no\tover"), "a link whose sender is long gone is over")
    check(End(secrets.token_hex(32), "host").swap() == [], "old links make room for new ones")
    left = [n for n in os.listdir(folder) if n[0] in "rp"]
    check(len(left) == 1, "and leave nothing behind", left)


def test_kept(folder):
    host, ann = link()
    ann.swap([("host", "a-note")])
    names = [n for n in os.listdir(folder) if n.startswith("r")]
    check(names and not any(host.room in n for n in names), "the folder names no room")
    for name in names:
        text = open(os.path.join(folder, name)).read()
        check(text.startswith("<?php exit; ?>\n"), "a link's file sends nothing if it is asked for")
        check(ann.secret not in text and host.secret not in text and host.room not in text,
              "no secret and no room is written down")
        with urllib.request.urlopen("%s/%s/%s" % (URL.rsplit("/", 1)[0], FOLDER, name), timeout=10) as r:
            check(r.read() == b"", "and it does not, on a server that reads no .htaccess")
    check(os.path.exists(os.path.join(folder, ".htaccess")), "the folder is closed to visitors")
    for name in names:
        open(os.path.join(folder, name), "w").write("<?php exit; ?>\n{\"epoch\":")
    check(host.swap() == [] and ann.swap() == [], "a file that was cut short is a new link, not an error")


def test_page():
    status, head, text = raw(None, "GET")
    check(status == 200 and b"Testing this server" in text, "a person sees the test page")
    check("connect-src 'self'" in head.get("Content-Security-Policy", ""), "which can talk to this server only")
    check(b"Warning" not in text and b"Notice" not in text, "and shows no PHP warning")
    # openxtalk.org, 2026-12-25: Rocket Loader took the script and "Testing this server" stayed
    check(text.count(b"<script") == text.count(b'<script data-cfasync="false"') == 1,
          "whose script Cloudflare's Rocket Loader leaves alone")


def main():
    global URL
    php = shutil.which("php")
    if not php:
        print("SKIP  no php on this machine: web/share.php was not run")
        return 0
    with tempfile.TemporaryDirectory(prefix="nocloud-web-") as root:
        shutil.copy(SOURCE, os.path.join(root, "share.php"))
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        URL = "http://127.0.0.1:%d/share.php" % port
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
            folder = os.path.join(root, FOLDER)
            test_page()
            test_notes()
            test_many_links()
            test_repeats()
            test_together()
            test_relay(folder)
            test_relay_spent()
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
        print("test-web-share: %d of %d checks failed" % (len(FAILS), COUNT[0]))
        return 1
    print("test-web-share: OK (%d checks of web/share.php on %s)" % (
        COUNT[0], subprocess.run([php, "-r", "echo 'PHP ', PHP_VERSION;"], capture_output=True, text=True).stdout))
    return 0


if __name__ == "__main__":
    sys.exit(main())
