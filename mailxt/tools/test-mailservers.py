#!/usr/bin/env python3
"""test-mailservers.py - the test servers, checked with Python's own mail
clients, so an engine run's verdict rests on servers that behave.

tools/run-engine-tests.py judges mailxt against tools/mailservers.py. A
server that accepted anything, or refused the guard's outsiders by accident,
would turn that run into a green that proves nothing (the root CLAUDE.md's
"fixture before gate"). This drives each server with smtplib and imaplib,
which owe nothing to mailxt, and checks both what they allow and what they
refuse:

- SMTP over implicit TLS and STARTTLS, AUTH PLAIN, a message recorded
  exactly, a delivery to inbox@example.test reaching IMAP's INBOX;
- the guard: a recipient outside example.test is refused, and so is a
  wrong password;
- IMAP over TLS: LOGIN, the seeded INBOX, a header fetch;
- the injecting server really does send bytes after its go-ahead.

Needs Python 3 and an openssl command (MAILXT_OPENSSL to name one); no
engine. No mail leaves 127.0.0.1.
"""

import imaplib
import os
import shutil
import smtplib
import socket
import ssl
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mailservers as ms  # noqa: E402

FAILED = []


def check(cond, what):
    print(("ok - " if cond else "not ok - ") + what)
    if not cond:
        FAILED.append(what)


def main():
    work = tempfile.mkdtemp(prefix="mailxt-servers-")
    try:
        run(work)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if FAILED:
        print("test-mailservers: FAIL - %d check(s): %s" % (len(FAILED), "; ".join(FAILED)))
        return 1
    print("test-mailservers: OK")
    return 0


def start(handler):
    return ms.serve(ms.Threaded(("127.0.0.1", 0), handler))


def run(work):
    ctx, cert = ms.make_cert(work)
    client = ssl.create_default_context(cafile=cert)
    smtp = ms.SmtpState()
    box = ms.Mailbox()
    ms.seed_messages(box)
    tls = start(ms.smtp_handler(smtp, ctx, "tls", box))
    starttls = start(ms.smtp_handler(smtp, ctx, "starttls", box))
    inject = start(ms.smtp_handler(smtp, ctx, "inject", box))
    imap = start(ms.imap_handler(box, ctx, "tls"))
    servers = [tls, starttls, inject, imap]
    try:
        msg = (b"From: shop@example.test\r\nTo: inbox@example.test\r\n"
               b"Subject: servers self-test\r\n\r\nhello\r\n")
        with smtplib.SMTP_SSL("127.0.0.1", tls.server_address[1], context=client, timeout=10) as s:
            s.login(ms.USER, ms.PASSWORD)
            refused = s.sendmail("shop@example.test", ["inbox@example.test"], msg)
            check(refused == {}, "implicit TLS: PLAIN sign-in and a delivery")
        rec = smtp.messages[-1] if smtp.messages else {}
        check(rec.get("rcpts") == ["inbox@example.test"] and rec.get("secure") is True,
              "the server recorded the envelope, over TLS")
        check(rec.get("data", b"").replace(b"\r\n", b"\n").endswith(b"hello\n"), "and the data")

        with smtplib.SMTP("127.0.0.1", starttls.server_address[1], timeout=10) as s:
            s.starttls(context=client)
            s.login(ms.USER, ms.PASSWORD)
            try:
                s.sendmail("shop@example.test", ["someone@gmail.com"], msg)
                check(False, "the guard refuses a recipient outside example.test")
            except smtplib.SMTPRecipientsRefused:
                check(True, "the guard refuses a recipient outside example.test")
        check(all(r["rcpts"] != ["someone@gmail.com"] for r in smtp.messages), "and records nothing for it")

        with smtplib.SMTP_SSL("127.0.0.1", tls.server_address[1], context=client, timeout=10) as s:
            try:
                s.login(ms.USER, "wrong")
                check(False, "a wrong password is refused")
            except smtplib.SMTPAuthenticationError:
                check(True, "a wrong password is refused")

        # The injecting server sends a second line with its go-ahead.
        with socket.create_connection(("127.0.0.1", inject.server_address[1]), timeout=10) as raw:
            f = raw.makefile("rwb")
            f.readline()
            f.write(b"EHLO t\r\n")
            f.flush()
            while not f.readline().startswith(b"250 "):
                pass
            f.write(b"STARTTLS\r\n")
            f.flush()
            first = f.readline()
            raw.settimeout(2)
            try:
                extra = f.readline()
            except socket.timeout:
                extra = b""
            check(first.startswith(b"220") and extra != b"", "the injecting server sends bytes after its go-ahead")

        m = imaplib.IMAP4_SSL("127.0.0.1", imap.server_address[1], ssl_context=client)
        typ, _ = m.login(ms.USER, ms.PASSWORD)
        check(typ == "OK", "IMAP over TLS: LOGIN")
        typ, data = m.select("INBOX")
        check(typ == "OK" and int(data[0]) >= 4, "INBOX holds the seeded messages and the delivery")
        typ, data = m.uid("FETCH", "1", "(BODY.PEEK[HEADER.FIELDS (SUBJECT)])")
        check(typ == "OK" and b"Subject" in data[0][1], "a header fetch")
        m.logout()
    finally:
        for srv in servers:
            srv.shutdown()


if __name__ == "__main__":
    sys.exit(main())
