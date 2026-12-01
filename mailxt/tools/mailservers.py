#!/usr/bin/env python3
"""mailservers.py - the local servers mailxt's engine tests talk to.

Every server here listens on 127.0.0.1 only and delivers nothing: an SMTP
server that RECORDS what it is sent, an IMAP server over an in-memory
mailbox, and the two halves of an OAuth2 provider (a sign-in page that
answers at once, and a token endpoint behind TLS). Nothing the tests do can
reach a real mail server or a real person: the SMTP server refuses any
recipient outside example.test, and tools/run-engine-tests.py checks that
the engine's environment names no other host.

Python's standard library only (smtpd left it in 3.12, so the SMTP server
is written here; it is small because it needs to be only as good as the
client it tests is strict). Each server takes a MODE that switches on the
misbehaviour a test needs: no STARTTLS, bytes injected after STARTTLS's
go-ahead, a server that never greets, an AUTH LOGIN-only server.
"""

import base64
import hashlib
import json
import os
import re
import socket
import socketserver
import ssl
import subprocess
import threading
import urllib.parse
from email import message_from_bytes, policy
from email.message import EmailMessage
from http.server import BaseHTTPRequestHandler, HTTPServer

TOKEN = "good-token"
TOKEN2 = "good-token-2"
REFRESH = "refresh-1"
PASSWORD = "s3cret pass"
USER = "shop@example.test"
CLIENT_ID = "test-client.apps.example.test"
CLIENT_SECRET = "test-secret"


def make_cert(folder):
    """A throwaway CA-less certificate for 127.0.0.1 (and only that: a
    client that connects as "localhost" must refuse it)."""
    key = os.path.join(folder, "key.pem")
    cert = os.path.join(folder, "cert.pem")
    # MAILXT_OPENSSL names an OpenSSL 1.1.1 or later (-addext) where the
    # one on PATH is older or is LibreSSL.
    subprocess.run([os.environ.get("MAILXT_OPENSSL", "openssl"), "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                    "-keyout", key, "-out", cert, "-days", "2", "-subj", "/CN=127.0.0.1",
                    "-addext", "subjectAltName=IP:127.0.0.1"],
                   check=True, capture_output=True)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    return ctx, cert


class Threaded(socketserver.ThreadingMixIn, socketserver.TCPServer):
    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        # A client that refuses the certificate drops the handshake: that
        # is a test passing, not a server fault worth a traceback.
        pass


def b64(text):
    return base64.b64encode(text.encode()).decode()


# --------------------------------------------------------------------------
# SMTP
# --------------------------------------------------------------------------

class SmtpState(object):
    def __init__(self):
        self.messages = []      # dicts: mode, auth, mech, mail_from, rcpts, data, size_param
        self.sessions = 0
        self.lock = threading.Lock()


def smtp_handler(state, ctx, mode, box=None):
    """mode: tls (implicit TLS), starttls, nostarttls, inject, silent,
    loginonly, plain (no TLS at all, offers AUTH)."""

    class H(socketserver.StreamRequestHandler):
        def setup(self):
            if mode == "tls":
                self.request = ctx.wrap_socket(self.request, server_side=True)
            socketserver.StreamRequestHandler.setup(self)

        def w(self, line):
            self.wfile.write(line.encode() + b"\r\n")
            self.wfile.flush()

        def rl(self):
            line = self.rfile.readline(70000)
            if not line:
                raise EOFError
            return line.rstrip(b"\r\n").decode("utf-8", "replace")

        def caps(self, secure):
            out = ["250-test.example.test greets you", "250-SIZE 10000000", "250-8BITMIME"]
            if mode in ("starttls", "inject", "loginonly") and not secure:
                out.append("250-STARTTLS")
            if mode == "loginonly":
                out.append("250-AUTH LOGIN")
            else:
                out.append("250-AUTH PLAIN LOGIN XOAUTH2")
            out.append("250 HELP")
            return out

        def handle(self):
            with state.lock:
                state.sessions += 1
            if mode == "silent":
                self.rfile.readline()       # wait; never greet
                return
            secure = mode == "tls"
            authed = None
            mech = None
            mail_from = None
            rcpts = []
            size_param = None
            self.w("220 test.example.test ESMTP ready")
            try:
                while True:
                    line = self.rl()
                    verb = line.split(" ", 1)[0].upper()
                    if verb == "EHLO":
                        for c in self.caps(secure):
                            self.w(c)
                    elif verb == "STARTTLS" and mode in ("starttls", "inject", "loginonly") and not secure:
                        if mode == "inject":
                            # The go-ahead and a forged reply in one packet.
                            self.wfile.write(b"220 go ahead\r\n250 injected\r\n")
                            self.wfile.flush()
                        else:
                            self.w("220 go ahead")
                        self.request = ctx.wrap_socket(self.request, server_side=True)
                        self.rfile = self.request.makefile("rb")
                        self.wfile = self.request.makefile("wb")
                        secure = True
                    elif verb == "AUTH":
                        parts = line.split(" ")
                        m = parts[1].upper()
                        if m == "PLAIN":
                            raw = base64.b64decode(parts[2]).split(b"\0")
                            if raw[1].decode() == USER and raw[2].decode() == PASSWORD:
                                authed, mech = USER, "PLAIN"
                                self.w("235 2.7.0 accepted")
                            else:
                                self.w("535 5.7.8 bad credentials")
                        elif m == "LOGIN":
                            self.w("334 " + b64("Username:"))
                            u = base64.b64decode(self.rl()).decode()
                            self.w("334 " + b64("Password:"))
                            p = base64.b64decode(self.rl()).decode()
                            if u == USER and p == PASSWORD:
                                authed, mech = USER, "LOGIN"
                                self.w("235 2.7.0 accepted")
                            else:
                                self.w("535 5.7.8 bad credentials")
                        elif m == "XOAUTH2":
                            raw = base64.b64decode(parts[2]).decode()
                            ok = re.match(r"^user=([^\x01]+)\x01auth=Bearer ([^\x01]+)\x01\x01$", raw)
                            if ok and ok.group(2) in (TOKEN, TOKEN2):
                                authed, mech = ok.group(1), "XOAUTH2"
                                self.w("235 2.7.0 accepted")
                            else:
                                err = json.dumps({"status": "401", "schemes": "bearer", "scope": "https://mail.google.com/"})
                                self.w("334 " + b64(err))
                                if self.rl() == "":
                                    self.w("535 5.7.8 Username and Password not accepted")
                        else:
                            self.w("504 unknown mechanism")
                    elif verb == "MAIL":
                        m = re.match(r"(?i)^MAIL FROM:<([^>]*)>(.*)$", line)
                        if not m:
                            self.w("501 syntax")
                            continue
                        mail_from = m.group(1)
                        sm = re.search(r"SIZE=(\d+)", m.group(2))
                        size_param = int(sm.group(1)) if sm else None
                        rcpts = []
                        self.w("250 2.1.0 ok")
                    elif verb == "RCPT":
                        m = re.match(r"(?i)^RCPT TO:<([^>]*)>$", line)
                        addr = m.group(1) if m else ""
                        # The guard: nothing leaves example.test.
                        if not addr.endswith("@example.test") or addr.startswith("refuse"):
                            self.w("550 5.1.1 no such user here")
                        else:
                            rcpts.append(addr)
                            self.w("250 2.1.5 ok")
                    elif verb == "DATA":
                        if not rcpts:
                            self.w("554 no valid recipients")
                            continue
                        self.w("354 go ahead")
                        data = bytearray()
                        while True:
                            raw = self.rfile.readline(1000000)
                            if not raw:
                                raise EOFError
                            if raw == b".\r\n":
                                break
                            if raw.startswith(b".."):
                                raw = raw[1:]
                            data += raw
                        if box is not None and "inbox@example.test" in rcpts:
                            # Delivered: the round trip reads it back over IMAP.
                            box.add("INBOX", bytes(data))
                        with state.lock:
                            state.messages.append({
                                "mode": mode, "auth": authed, "mech": mech, "mail_from": mail_from,
                                "rcpts": list(rcpts), "data": bytes(data), "size_param": size_param,
                                "secure": secure})
                            n = len(state.messages)
                        self.w("250 2.0.0 OK queued as Q%d" % n)
                    elif verb == "RSET":
                        mail_from, rcpts = None, []
                        self.w("250 ok")
                    elif verb == "NOOP":
                        self.w("250 ok")
                    elif verb == "QUIT":
                        self.w("221 bye")
                        return
                    else:
                        self.w("502 not implemented")
            except (EOFError, ConnectionError, ssl.SSLError, OSError):
                return

    return H


# --------------------------------------------------------------------------
# IMAP
# --------------------------------------------------------------------------

class Mailbox(object):
    """Folders of (uid, flags, bytes)."""

    def __init__(self):
        self.lock = threading.Lock()
        self.folders = {"INBOX": [], "Archive": [], "Entw&APw-rfe": [], "[Gmail]/Sent Mail": []}
        self.special = {"[Gmail]/Sent Mail": "\\Sent", "Archive": "\\Archive"}
        self.next_uid = {k: 1 for k in self.folders}

    def add(self, folder, data, flags=()):
        with self.lock:
            uid = self.next_uid[folder]
            self.next_uid[folder] += 1
            self.folders[folder].append([uid, set(flags), data])
            return uid


def header_fields(data, names):
    head = data.split(b"\r\n\r\n", 1)[0]
    lines = head.split(b"\r\n")
    out = []
    keep = False
    for line in lines:
        if line[:1] in (b" ", b"\t"):
            if keep:
                out.append(line)
            continue
        name = line.split(b":", 1)[0].decode("latin-1").upper()
        keep = name in names
        if keep:
            out.append(line)
    return b"\r\n".join(out) + b"\r\n\r\n"


def imap_handler(box, ctx, mode):
    """mode: tls (implicit) or starttls."""

    class H(socketserver.StreamRequestHandler):
        def setup(self):
            if mode == "tls":
                self.request = ctx.wrap_socket(self.request, server_side=True)
            socketserver.StreamRequestHandler.setup(self)

        def w(self, data):
            if isinstance(data, str):
                data = data.encode()
            self.wfile.write(data + b"\r\n")
            self.wfile.flush()

        def caps(self):
            c = "IMAP4rev1 SASL-IR UIDPLUS MOVE"
            if mode == "starttls" and not self.secure:
                c += " STARTTLS"
            if self.secure:
                c += " AUTH=PLAIN AUTH=XOAUTH2"
            else:
                c += " LOGINDISABLED"
            return c

        def handle(self):
            self.secure = mode == "tls"
            self.authed = False
            self.folder = None
            self.w("* OK test IMAP ready")
            try:
                while True:
                    raw = self.rfile.readline(70000)
                    if not raw:
                        return
                    line = raw.rstrip(b"\r\n").decode("utf-8", "replace")
                    parts = line.split(" ", 2)
                    if len(parts) < 2:
                        self.w("* BAD no tag")
                        continue
                    tag, cmd = parts[0], parts[1].upper()
                    rest = parts[2] if len(parts) > 2 else ""
                    if cmd == "UID":
                        sub = rest.split(" ", 1)
                        cmd = "UID " + sub[0].upper()
                        rest = sub[1] if len(sub) > 1 else ""
                    if not self.dispatch(tag, cmd, rest):
                        return
            except (ConnectionError, ssl.SSLError, OSError):
                return

        def dispatch(self, tag, cmd, rest):
            if cmd == "CAPABILITY":
                self.w("* CAPABILITY " + self.caps())
                self.w(tag + " OK done")
            elif cmd == "STARTTLS" and mode == "starttls" and not self.secure:
                self.w(tag + " OK begin TLS")
                self.request = ctx.wrap_socket(self.request, server_side=True)
                self.rfile = self.request.makefile("rb")
                self.wfile = self.request.makefile("wb")
                self.secure = True
            elif cmd == "LOGIN":
                # Each argument an atom or a quoted string (RFC 3501).
                arg = r'("(?:[^"\\]|\\.)*"|[^\s"]+)'
                m = re.match(r'^' + arg + ' ' + arg + '$', rest)
                unq = lambda s: re.sub(r"\\(.)", r"\1", s[1:-1]) if s.startswith('"') else s
                if self.secure and m and unq(m.group(1)) == USER and unq(m.group(2)) == PASSWORD:
                    self.authed = True
                    self.w(tag + " OK logged in")
                else:
                    self.w(tag + " NO [AUTHENTICATIONFAILED] invalid credentials")
            elif cmd == "AUTHENTICATE":
                bits = rest.split(" ")
                if bits[0].upper() != "XOAUTH2" or len(bits) < 2:
                    self.w(tag + " NO unsupported")
                    return True
                raw = base64.b64decode(bits[1]).decode()
                ok = re.match(r"^user=([^\x01]+)\x01auth=Bearer ([^\x01]+)\x01\x01$", raw)
                if ok and ok.group(2) in (TOKEN, TOKEN2):
                    self.authed = True
                    self.w(tag + " OK authenticated")
                else:
                    self.w("+ " + b64(json.dumps({"status": "400", "schemes": "Bearer"})))
                    self.rfile.readline()
                    self.w(tag + " NO [AUTHENTICATIONFAILED] invalid token")
            elif cmd == "LOGOUT":
                self.w("* BYE logging out")
                self.w(tag + " OK bye")
                return False
            elif cmd == "NOOP":
                self.w(tag + " OK")
            elif not self.authed:
                self.w(tag + " NO sign in first")
            elif cmd == "LIST":
                for name in box.folders:
                    flags = box.special.get(name, "")
                    flags = ("\\HasNoChildren " + flags).strip()
                    self.w('* LIST (%s) "/" "%s"' % (flags, name))
                self.w(tag + " OK listed")
            elif cmd in ("SELECT", "EXAMINE"):
                name = rest.strip('"')
                if name not in box.folders:
                    self.w(tag + " NO no such folder")
                    return True
                self.folder = name
                self.w("* %d EXISTS" % len(box.folders[name]))
                self.w("* FLAGS (\\Seen \\Answered \\Flagged \\Deleted \\Draft)")
                self.w("* OK [UIDNEXT %d] next" % box.next_uid[name])
                self.w(tag + " OK [READ-WRITE] selected")
            elif cmd == "STATUS":
                m = re.match(r'^"?([^"(]+?)"? \(', rest)
                name = m.group(1) if m else ""
                msgs = box.folders.get(name, [])
                unseen = len([x for x in msgs if "\\Seen" not in x[1]])
                self.w('* STATUS "%s" (MESSAGES %d UNSEEN %d)' % (name, len(msgs), unseen))
                self.w(tag + " OK")
            elif self.folder is None:
                self.w(tag + " BAD select a folder first")
            elif cmd == "UID SEARCH":
                msgs = box.folders[self.folder]
                crit = rest.strip().upper()
                if crit == "ALL":
                    hit = msgs
                elif crit == "UNSEEN":
                    hit = [x for x in msgs if "\\Seen" not in x[1]]
                else:
                    m = re.match(r'^FROM "([^"]*)"$', rest.strip(), re.I)
                    if not m:
                        self.w(tag + " BAD unsupported search")
                        return True
                    needle = m.group(1).lower().encode()
                    hit = [x for x in msgs if needle in header_fields(x[2], ("FROM",)).lower()]
                self.w("* SEARCH" + "".join(" %d" % x[0] for x in hit))
                self.w(tag + " OK searched")
            elif cmd == "UID FETCH":
                uidset, items = rest.split(" ", 1)
                for uid, flags, data in self.pick(uidset):
                    flagtxt = " ".join(sorted(flags))
                    if "HEADER.FIELDS" in items.upper():
                        names = re.search(r"HEADER\.FIELDS \(([^)]*)\)", items, re.I).group(1).upper().split()
                        body = header_fields(data, names)
                        key = "BODY[HEADER.FIELDS (%s)]" % " ".join(names)
                        head = "* %d FETCH (UID %d FLAGS (%s) RFC822.SIZE %d %s {%d}" % (
                            uid, uid, flagtxt, len(data), key, len(body))
                    else:
                        body = data
                        head = "* %d FETCH (UID %d BODY[] {%d}" % (uid, uid, len(body))
                    self.wfile.write(head.encode() + b"\r\n" + body + b")\r\n")
                    self.wfile.flush()
                self.w(tag + " OK fetched")
            elif cmd == "UID STORE":
                m = re.match(r"^(\S+) ([+-])FLAGS(\.SILENT)? \(([^)]*)\)$", rest, re.I)
                if not m:
                    self.w(tag + " BAD store syntax")
                    return True
                for item in self.pick(m.group(1)):
                    for f in m.group(4).split():
                        if m.group(2) == "+":
                            item[1].add(f)
                        else:
                            item[1].discard(f)
                self.w(tag + " OK stored")
            elif cmd == "UID MOVE":
                uidset, target = rest.split(" ", 1)
                target = target.strip('"')
                if target not in box.folders:
                    self.w(tag + " NO [TRYCREATE] no such folder")
                    return True
                moving = self.pick(uidset)
                for item in moving:
                    box.folders[self.folder].remove(item)
                    box.add(target, item[2], item[1])
                self.w(tag + " OK moved")
            else:
                self.w(tag + " BAD unknown command " + cmd)
            return True

        def pick(self, uidset):
            msgs = box.folders[self.folder]
            want = set()
            top = max([x[0] for x in msgs] or [0])
            for piece in uidset.split(","):
                if ":" in piece:
                    a, b = piece.split(":")
                    a = top if a == "*" else int(a)
                    b = top if b == "*" else int(b)
                    want.update(range(min(a, b), max(a, b) + 1))
                else:
                    want.add(top if piece == "*" else int(piece))
            return [x for x in msgs if x[0] in want]

    return H


# --------------------------------------------------------------------------
# OAuth2: the sign-in page (plain HTTP) and the token endpoint (TLS)
# --------------------------------------------------------------------------

class OAuthState(object):
    def __init__(self):
        self.challenges = {}     # code -> (challenge, redirect_uri, client_id)
        self.auth_requests = []  # the query of every sign-in page request
        self.token_requests = []
        self.deny = False        # the person says no
        self.lock = threading.Lock()


def auth_handler(state):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            q = dict(urllib.parse.parse_qsl(urllib.parse.urlsplit(self.path).query))
            with state.lock:
                state.auth_requests.append(q)
            redirect = q.get("redirect_uri", "")
            if not redirect.startswith("http://127.0.0.1:"):
                self.send_response(400)
                self.end_headers()
                return
            if state.deny:
                loc = redirect + "?" + urllib.parse.urlencode(
                    {"error": "access_denied", "error_description": "The person said no", "state": q.get("state", "")})
            else:
                code = "code-" + hashlib.sha256(os.urandom(8)).hexdigest()[:12]
                with state.lock:
                    state.challenges[code] = (q.get("code_challenge"), redirect, q.get("client_id"))
                # A forged answer first: the listener must ignore it.
                loc = redirect + "?" + urllib.parse.urlencode({"code": code, "state": q.get("state", "")})
            self.send_response(302)
            self.send_header("Location", loc)
            self.send_header("Content-Length", "0")
            self.end_headers()
    return H


def token_handler(state):
    class H(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a):
            pass

        def reply(self, code, obj, chunked):
            body = json.dumps(obj).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            if chunked:
                self.send_header("Transfer-Encoding", "chunked")
                self.end_headers()
                for i in range(0, len(body), 7):
                    piece = body[i:i + 7]
                    self.wfile.write(b"%x\r\n" % len(piece) + piece + b"\r\n")
                self.wfile.write(b"0\r\n\r\n")
            else:
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            self.close_connection = True

        def do_POST(self):
            n = int(self.headers.get("Content-Length", "0"))
            form = dict(urllib.parse.parse_qsl(self.rfile.read(n).decode()))
            with state.lock:
                state.token_requests.append(form)
            if form.get("client_id") != CLIENT_ID:
                return self.reply(401, {"error": "invalid_client"}, False)
            if form.get("grant_type") == "authorization_code":
                entry = state.challenges.pop(form.get("code", ""), None)
                if entry is None:
                    return self.reply(400, {"error": "invalid_grant", "error_description": "unknown code"}, False)
                challenge, redirect, client = entry
                verifier = form.get("code_verifier", "")
                calc = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
                if calc != challenge or form.get("redirect_uri") != redirect:
                    return self.reply(400, {"error": "invalid_grant", "error_description": "PKCE or redirect mismatch"}, False)
                return self.reply(200, {"access_token": TOKEN, "refresh_token": REFRESH, "expires_in": 3599,
                                        "token_type": "Bearer", "scope": "mail",
                                        "id_token_claims": {"nested": ["skip", {"me": 1}]}}, True)
            if form.get("grant_type") == "refresh_token":
                if form.get("refresh_token") != REFRESH:
                    return self.reply(400, {"error": "invalid_grant",
                                            "error_description": "Token has been expired or revoked."}, False)
                return self.reply(200, {"access_token": TOKEN2, "expires_in": 3600, "token_type": "Bearer"}, False)
            return self.reply(400, {"error": "unsupported_grant_type"}, False)
    return H


def serve(server):
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    return server


class TlsHTTPServer(HTTPServer):
    def __init__(self, addr, handler, ctx):
        HTTPServer.__init__(self, addr, handler)
        self.ctx = ctx

    def get_request(self):
        sock, addr = HTTPServer.get_request(self)
        return self.ctx.wrap_socket(sock, server_side=True), addr


# --------------------------------------------------------------------------
# Messages for the mailbox, written by Python's email package: a second
# implementation of the formats, so mailParse is checked against it.
# --------------------------------------------------------------------------

PDF_BYTES = b"%PDF-1.4\n" + bytes(range(256)) * 4 + b"\n%%EOF\n"


def seed_messages(box):
    m = EmailMessage()
    m["From"] = "Billing <billing@example.test>"
    m["To"] = "shop@example.test"
    m["Subject"] = "Plain hello"
    m["Date"] = "Mon, 30 Nov 2026 10:00:00 +0000"
    m["Message-ID"] = "<plain-1@example.test>"
    m.set_content("Hello from a plain message.\nSecond line.\n")
    box.add("INBOX", m.as_bytes(policy=policy.SMTP), ["\\Seen"])

    m = EmailMessage()
    m["From"] = "Jürgen Müller <juergen@example.test>"
    m["To"] = "shop@example.test"
    m["Subject"] = "Grüße aus Köln – Rechnung € 42 " + "x" * 60
    m["Date"] = "Mon, 30 Nov 2026 11:00:00 +0100"
    m.set_content("Grüße, das kostet 42 €.\n" + "lang " * 40 + "\n")
    m.add_alternative("<p>Grüße, das kostet <b>42 €</b>.</p>\n", subtype="html")
    m.add_attachment(PDF_BYTES, maintype="application", subtype="pdf", filename="Rechnung März.pdf")
    box.add("INBOX", m.as_bytes(policy=policy.SMTP))

    # Hand-written, the way older mailers write: Latin-1 and Windows-1252
    # bodies, a quoted-printable soft break, Q-encoded words.
    raw = (b"From: =?iso-8859-1?Q?Ren=E9?= <rene@example.test>\r\n"
           b"To: shop@example.test\r\n"
           b"Subject: =?windows-1252?Q?Quotes_=93here=94?= and =?iso-8859-1?B?Y2Fm6Q==?=\r\n"
           b"Date: Sun, 29 Nov 2026 09:00:00 -0500\r\n"
           b"MIME-Version: 1.0\r\n"
           b"Content-Type: multipart/mixed; boundary=\"XYZ\"\r\n\r\n"
           b"preamble\r\n--XYZ\r\n"
           b"Content-Type: text/plain; charset=windows-1252\r\n"
           b"Content-Transfer-Encoding: quoted-printable\r\n\r\n"
           b"Price: 5 =80, a long line that is =\r\nsoft-broken here.\r\n"
           b"--XYZ\r\n"
           b"Content-Type: text/plain; charset=iso-8859-1; name=\"note.txt\"\r\n"
           b"Content-Disposition: attachment; filename*=iso-8859-1''r%E9sum%E9.txt\r\n"
           b"Content-Transfer-Encoding: 8bit\r\n\r\n"
           b"caf\xe9\r\n"
           b"--XYZ--\r\nepilogue\r\n")
    box.add("INBOX", raw)
