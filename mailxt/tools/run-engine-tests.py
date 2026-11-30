#!/usr/bin/env python3
"""run-engine-tests.py - run mailxt's tests on a real engine, against local
servers, and check what the servers received with Python's own parser.

    python3 tools/run-engine-tests.py ENGINE
    python3 tools/run-engine-tests.py ENGINE --explicit   # explicitVariables on

      ENGINE   standalone-community from an OXT-Beyond release's
               -binaries archive (or any LiveCode 9 standalone engine that
               takes -ui and a script file)

WHAT RUNS. tools/mailservers.py starts, on 127.0.0.1 only: SMTP servers in
seven modes (implicit TLS, STARTTLS, LOGIN-only, no STARTTLS, bytes
injected after STARTTLS, a server that never greets, no TLS), IMAP over TLS
and STARTTLS with a seeded mailbox, an OAuth2 sign-in page and a token
endpoint behind TLS. A thread plays the browser: the engine's test hands it
the sign-in address through a file, and it follows the redirect back to the
engine's loopback listener, as a person's browser would. Then
tests/engine-tests.livecodescript runs on the engine.

TWO VERDICTS. The engine's own checks (its TAP lines), and this file's
checks of every message the SMTP servers recorded, made with Python's email
package: an independent reading of what mailxt composed, so a bug that
mailxt's own parser shares with its composer cannot hide.

WHAT GREEN MEANS. The engine exited 0, its last line is "SUMMARY passed
failed" with no failure and at least FLOOR checks, and every Python check
passed. A run that printed nothing, or stopped part way, fails.

No real mail is sent: the SMTP servers accept only example.test recipients
and deliver nowhere, and every address the engine is given is 127.0.0.1.
"""

import argparse
import hashlib
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from email import message_from_bytes, policy
from http.server import HTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import mailservers as ms  # noqa: E402

LIB = os.path.join(MEMBER, "src", "mailxt.livecodescript")
TEST = os.path.join(MEMBER, "tests", "engine-tests.livecodescript")
EXAMPLES = [os.path.join(MEMBER, "examples", "send-invoices.livecodescript")]
# The full run made 165 engine checks on 2026-11-30. The floor sits just
# under it: raise it with the count, never lower it to pass.
FLOOR = 166
TIMEOUT = int(os.environ.get("MAILXT_TEST_TIMEOUT", "300"))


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
            print("not ok - py: " + name + (" # " + detail if detail else ""))


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def fake_browser(path, stop, control):
    """Waits for the engine to write a sign-in address into path, then
    visits it and follows the redirect, like a browser. The control file
    is read just before each visit: the engine writes it before it starts
    the sign-in, so the answer can never be the previous one's."""
    while not stop.is_set():
        if os.path.exists(path) and os.path.getsize(path) > 0:
            with open(path) as f:
                url = f.read().strip()
            os.remove(path)
            control.sync()
            try:
                urllib.request.urlopen(url, timeout=15).read()
            except Exception as exc:  # the engine's test reports the outcome
                print("# fake browser: %s" % exc)
        time.sleep(0.05)


class Control(object):
    """The engine flips the sign-in page's answer through a file."""

    def __init__(self, path, oauth):
        self.path = path
        self.oauth = oauth

    def sync(self):
        if os.path.exists(self.path):
            with open(self.path) as f:
                self.oauth.deny = f.read().strip() == "deny"


def python_checks(smtp, res):
    """Reads every recorded message with Python's email package."""
    got = {}
    for rec in smtp.messages:
        msg = message_from_bytes(rec["data"].replace(b"\r\n", b"\n"), policy=policy.default)  # the line ends Python reads as its own
        got[str(msg["subject"])] = (rec, msg)
        # The guard: nothing recorded was addressed outside example.test.
        res.check(all(r.endswith("@example.test") for r in rec["rcpts"]),
                  "only example.test recipients (%s)" % msg["subject"])
        res.check(all(len(line) <= 78 for line in rec["data"].split(b"\r\n")),
                  "no line over 78 characters (%s)" % msg["subject"])
        res.check(rec["data"].endswith(b"\r\n") and b"\n" not in rec["data"].replace(b"\r\n", b""),
                  "CRLF line endings only (%s)" % msg["subject"])
        res.check(rec["secure"], "sent only over TLS (%s)" % msg["subject"])
        if rec["size_param"] is not None:
            res.check(abs(rec["size_param"] - len(rec["data"])) <= len(rec["data"]) // 50 + 10,
                      "the SIZE parameter is the message's size (%s)" % msg["subject"])

    def need(subject):
        if subject not in got:
            res.check(False, "the server received %r" % subject, "have: %s" % sorted(got))
            return None, None
        return got[subject]

    rec, msg = need("SMTP tls plain")
    if msg is not None:
        res.check(rec["mech"] == "PLAIN", "PLAIN was the mechanism")
        res.check(sorted(rec["rcpts"]) == ["ada@example.test", "bcc@example.test", "cc@example.test"],
                  "the envelope holds To, Cc and Bcc", str(rec["rcpts"]))
        res.check(msg["Bcc"] is None and b"bcc@example.test" not in rec["data"], "no Bcc in the message")
        res.check(str(msg["To"]) == "Ada Lovelace <ada@example.test>", "To", str(msg["To"]))
        res.check(msg["Message-ID"] is not None and str(msg["Message-ID"]).endswith("@example.test>"),
                  "a Message-ID in the sender's domain")
        res.check(msg["Date"] is not None and msg["Date"].datetime is not None, "a Date Python can read")
        atts = [p for p in msg.iter_attachments()]
        res.check(len(atts) == 1 and atts[0].get_filename() == "invoice.pdf", "one attachment, invoice.pdf")
        if atts:
            res.check(atts[0].get_content_type() == "application/pdf", "its type")
            res.check(atts[0].get_payload(decode=True) == ms.PDF_BYTES, "its bytes, exactly")
        body = msg.get_body(preferencelist=("plain",))
        res.check(body is not None and body.get_content() == "Hello Ada,\nyour invoice is attached.\n",
                  "the text body", repr(body.get_content() if body is not None else None))

    rec, msg = need("Round trip €")
    if msg is not None:
        res.check(msg.get_body(preferencelist=("html",)).get_content() == "<h1>Round</h1>\n", "round trip html")
        res.check(msg.get_content_type() == "multipart/mixed", "mixed at the top")

    rec, msg = need("SMTP login")
    if msg is not None:
        res.check(rec["mech"] == "LOGIN", "AUTH LOGIN was used")
    rec, msg = need("SMTP xoauth2")
    if msg is not None:
        res.check(rec["mech"] == "XOAUTH2" and rec["auth"] == "shop@example.test", "XOAUTH2 for the right user")
    for n in (1, 2, 3):
        rec, msg = need("Batch %d" % n)
        if msg is not None:
            res.check(rec["rcpts"] == ["customer%d@example.test" % n], "batch %d went to its customer" % n)
    for bad in ("SMTP partly refused", "SMTP xoauth2 bad", "SMTP wrong password", "SMTP insecure",
                "SMTP no starttls", "SMTP inject", "SMTP untrusted", "SMTP starttls untrusted", "SMTP wrong name",
                "SMTP starttls wrong name", "SMTP silent", "SMTP dead",
                "SMTP refused 1", "SMTP refused 2", "SMTP refused 3", "SMTP refused 4"):
        res.check(bad not in got, "nothing arrived for %r" % bad)
    for good in ("SMTP noverify", "SMTP after refusals", "SMTP after sign-in", "SMTP logged", "SMTP logged token"):
        res.check(good in got, "%r arrived" % good)


COMPILE_SCRIPT = """script "mailxt-compile-check"
on startup
   local tScript, tOut
   create stack "mailxtCompileHolder"
   set the defaultStack to "mailxtCompileHolder"
   set the explicitVariables to ($MAILXT_EXPLICIT is "1")
   repeat for each line tFile in $MAILXT_FILES
      put url ("file:" & tFile) into tScript
      -- keep the line numbers: the script line becomes a comment
      put "--" into line 1 of tScript
      create button "b"
      set the script of button "b" to tScript
      put tFile & tab & line 1 of the result & return after tOut
      delete button "b"
   end repeat
   put tOut into url ("file:" & $MAILXT_OUT)
   quit 0
end startup
"""


def xpath(path):
    """A path as the engine likes it: forward slashes, on Windows too."""
    return path.replace("\\", "/") if os.name == "nt" else path


def compile_check(engine, files, explicit, work):
    """Compiles each script in the engine, as a button script, and returns
    the errors. A script that does not compile makes a -ui engine sit
    silent until it is killed, so this runs first and names the line."""
    script = os.path.join(work, "compile-check.livecodescript")
    with open(script, "w") as f:
        f.write(COMPILE_SCRIPT)
    out = os.path.join(work, "compile.txt")
    env = dict(os.environ, MAILXT_FILES="\n".join(xpath(f) for f in files), MAILXT_OUT=xpath(out),
               MAILXT_EXPLICIT="1" if explicit else "0")
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    try:
        subprocess.run([engine, "-ui", xpath(script)], env=env, cwd=work, timeout=60,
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
                errors.append("%s does not compile at %s (%s)" % (os.path.relpath(path, MEMBER), where, err))
    return errors


def main():
    # A Windows console prints in cp1252, which has no U+FFFD: an engine
    # line carrying one crashed the runner there (CI, 2026-11-30) and hid
    # the verdict. Escape what the console cannot show instead.
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="backslashreplace")
        except (AttributeError, ValueError):
            pass
    ap = argparse.ArgumentParser()
    ap.add_argument("engine")
    ap.add_argument("--explicit", action="store_true",
                    help="turn explicitVariables on before loading the library")
    args = ap.parse_args()
    if not os.path.isfile(args.engine):
        sys.exit("run-engine-tests: no engine at %s" % args.engine)
    work = tempfile.mkdtemp(prefix="mailxt-tests-")
    try:
        return run(args, work)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def run(args, work):
    errors = compile_check(args.engine, [LIB, TEST] + EXAMPLES, args.explicit, work)
    if errors:
        for e in errors:
            print("not ok - " + e)
        print("run-engine-tests: FAIL - the scripts do not compile")
        return 1
    print("ok - the library, the tests and the example compile%s" % (" with explicitVariables on" if args.explicit else ""))
    ctx, cert = ms.make_cert(work)
    smtp = ms.SmtpState()
    box = ms.Mailbox()
    ms.seed_messages(box)
    oauth = ms.OAuthState()
    env = dict(os.environ)
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    servers = []
    for mode in ("tls", "starttls", "loginonly", "nostarttls", "inject", "silent", "plain"):
        srv = ms.Threaded(("127.0.0.1", 0), ms.smtp_handler(smtp, ctx, mode, box))
        servers.append(ms.serve(srv))
        env["MAILXT_SMTP_" + mode.upper()] = str(srv.server_address[1])
    for mode in ("tls", "starttls"):
        srv = ms.Threaded(("127.0.0.1", 0), ms.imap_handler(box, ctx, mode))
        servers.append(ms.serve(srv))
        env["MAILXT_IMAP_" + mode.upper()] = str(srv.server_address[1])
    auth = ms.serve(HTTPServer(("127.0.0.1", 0), ms.auth_handler(oauth)))
    token = ms.serve(ms.TlsHTTPServer(("127.0.0.1", 0), ms.token_handler(oauth), ctx))
    servers += [auth, token]
    env["MAILXT_AUTH_URL"] = "http://127.0.0.1:%d/auth" % auth.server_address[1]
    env["MAILXT_TOKEN_URL"] = "https://127.0.0.1:%d/token" % token.server_address[1]
    env["MAILXT_DEAD_PORT"] = str(free_port())
    pdf = os.path.join(work, "invoice.pdf")
    with open(pdf, "wb") as f:
        f.write(ms.PDF_BYTES)
    seed = os.path.join(work, "seed.pdf")
    with open(seed, "wb") as f:
        f.write(ms.PDF_BYTES)
    out = os.path.join(work, "out.txt")
    open(out, "w").close()
    env.update({
        "MAILXT_LIB": xpath(LIB), "MAILXT_CA": xpath(cert), "MAILXT_PDF": xpath(pdf),
        "MAILXT_SEEDPDF": xpath(seed), "MAILXT_TMP": xpath(work), "MAILXT_OUT": xpath(out),
        "MAILXT_BROWSER": xpath(os.path.join(work, "browser.txt")),
        "MAILXT_CONTROL": xpath(os.path.join(work, "control.txt")),
        "MAILXT_EXPLICIT": "1" if args.explicit else "0",
    })
    stop = threading.Event()
    control = Control(env["MAILXT_CONTROL"], oauth)
    threading.Thread(target=fake_browser, args=(env["MAILXT_BROWSER"], stop, control), daemon=True).start()

    log = open(os.path.join(work, "engine.log"), "w+")
    # The engine's output goes to a file it inherits: on Windows the engine
    # is a GUI-subsystem program, and a pipe loses what it writes.
    proc = subprocess.Popen([args.engine, "-ui", xpath(TEST)], env=env, cwd=work, stdout=log, stderr=subprocess.STDOUT,
                            start_new_session=(os.name != "nt"))
    try:
        code = proc.wait(timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        if os.name == "nt":
            proc.kill()
        else:
            os.killpg(proc.pid, signal.SIGKILL)
        proc.wait()
        code = "timeout"
    stop.set()
    for srv in servers:
        srv.shutdown()
    log.seek(0)
    engine_log = log.read()
    with open(out, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    for line in lines:
        print(line)
    if engine_log.strip():
        print("# engine output:\n" + engine_log)

    res = Results()
    python_checks(smtp, res)
    summary = lines[-1].split() if lines and lines[-1].startswith("SUMMARY") else None
    problems = []
    if code != 0:
        problems.append("the engine exited %s" % code)
    if summary is None:
        problems.append("no SUMMARY line: the run stopped part way")
    else:
        passed, failed = int(summary[1]), int(summary[2])
        if failed:
            problems.append("%d engine check(s) failed" % failed)
        if passed + failed < FLOOR:
            problems.append("only %d engine checks ran (floor %d)" % (passed + failed, FLOOR))
    if res.failed:
        problems.append("%d Python check(s) failed: %s" % (len(res.failed), "; ".join(res.failed)))
    print("")
    if summary:
        print("engine: %s passed, %s failed; python: %d passed, %d failed"
              % (summary[1], summary[2], res.passed, len(res.failed)))
    if problems:
        print("run-engine-tests: FAIL - " + "; ".join(problems))
        return 1
    print("run-engine-tests: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
