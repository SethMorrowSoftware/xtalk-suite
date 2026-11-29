#!/usr/bin/env python3
"""test-script-vectors.py - prove tools/check-script-vectors.py FIRES.

Each case breaks one behaviour of the shipped tsNet, liburlHttp or helpers layer in a
COPY, runs the execution gate over the copy with --source, and requires it
to fail; the unbroken files must pass. Needs what the gate needs (a built
library); without one the gate SKIPs, and so does this, saying so - unless
CURLXT_REQUIRE_LIB=1, where both fail.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GATE = os.path.join(HERE, "tools", "check-script-vectors.py")

# (label, file, old, new)
CASES = [
    ("callback parameters out of order", "tsnet.livecodescript",
     'with tID, cuInfo(pReq, "responseCode"), tBytes, tsnxCurlCode(pReq)',
     'with tID, tBytes, cuInfo(pReq, "responseCode"), tsnxCurlCode(pReq)'),
    ("redirects no longer followed", "tsnet.livecodescript",
     'put 1 into tOpts["followRedirects"]', 'put 0 into tOpts["followRedirects"]'),
    ("tsnet settings username ignored", "tsnet.livecodescript",
     'put pSettings["username"] into tOpts["username"]', 'get pSettings["username"]'),
    ("a 404 reported as a failure", "tsnet.livecodescript",
     "   if tResult is 0 then\n      return empty\n   end if\n   return tsnxErr(",
     "   if tResult is 0 and cuInfo(pReq, \"responseCode\") < 400 then\n      return empty\n   end if\n   return tsnxErr("),
    ("the timer never stops", "curl-helpers.livecodescript",
     "   if cuWaitingCount() is 0 and cuWsWatchedCount() is 0 then\n      put \"false\" into sCuPolling\n      exit cuPollOnce\n   end if\n",
     ""),
    ("the timer stops while a socket is watched", "curl-helpers.livecodescript",
     "   if cuWaitingCount() is 0 and cuWsWatchedCount() is 0 then", "   if cuWaitingCount() is 0 then"),
    ("open sent to a socket that never opened", "curl-helpers.livecodescript",
     "            if tWasOpen and tState >= 2 and sCuWsOpened", "            if tState >= 2 and sCuWsOpened"),
    ("open sent on every pass", "curl-helpers.livecodescript",
     '               put "true" into sCuWsOpened[tSock]\n', ""),
    ("closed never sent", "curl-helpers.livecodescript",
     'if cuInfo(tSock, "wsState") is 4 and cuInfo(tSock, "wsMessages") < 1 then',
     'if cuInfo(tSock, "wsState") is 5 and cuInfo(tSock, "wsMessages") < 1 then'),
    ("closed sent before the last messages", "curl-helpers.livecodescript",
     'if cuInfo(tSock, "wsState") is 4 and cuInfo(tSock, "wsMessages") < 1 then',
     'if cuInfo(tSock, "wsState") is 4 then'),
    ("a text message handed over as binary", "curl-helpers.livecodescript",
     "               if tKind is 1 then", "               if tKind is 9 then"),
    ("a socket still watched after closed", "curl-helpers.livecodescript",
     "   delete variable sCuWsWatch[pSocket]\n   set the itemDelimiter to tab", "   set the itemDelimiter to tab"),
    ("wsCloseTimeout not an integer option", "curl-helpers.livecodescript",
     "createDirs,wsCloseTimeout", "createDirs"),
    ("cuWsOpenSync returns a socket that is not open", "curl-helpers.livecodescript",
     '   if cuInfo(tSock, "wsState") is not 2 then', '   if false then'),
    ("integer options not validated", "curl-helpers.livecodescript",
     "            if tValue is not an integer then", "            if false then"),
    # LiveCode 11's liburlHttpRequest calls (2026-11-29).
    ("liburlHttp callback parameters out of order", "liburlhttp.livecodescript",
     'with tUrl, tID, tA["status"], tA["status-code"]', 'with tID, tUrl, tA["status"], tA["status-code"]'),
    ("liburlHttp a 404 not complete", "liburlhttp.livecodescript",
     '   if tResult is 0 then\n      return "complete"', '   if tResult is 0 and cuInfo(pReq, "responseCode") < 400 then\n      return "complete"'),
    ("liburlHttp abort sends no callback", "liburlhttp.livecodescript",
     "   get cuCancel(tReq)\n   return empty for value", "   lhrxForget pRequestId\n   return empty for value"),
    ("liburlHttp is-binary ignored", "liburlhttp.livecodescript",
     "      if pBinary is true then", "      if false then"),
    ("liburlHttp timeout ignored", "liburlhttp.livecodescript",
     '      put tWait into tPlan["options"]["timeout"]', '      get tWait'),
    ("liburlHttp request kept after a progress throw", "liburlhttp.livecodescript",
     "      get cuCancel(tReq)\n      get cuFree(tReq)\n      throw tThrown", "      throw tThrown"),
    ("liburlHttp sync result put into the result", "liburlhttp.livecodescript",
     "      return tOut for value", "      return tOut"),
]


def run(extra):
    p = subprocess.run([sys.executable, GATE] + extra, capture_output=True, text=True, timeout=600)
    return p.returncode, (p.stdout + p.stderr).strip().splitlines()[-1:] or [""]


def main():
    code, last = run([])
    if "SKIP" in last[0]:
        print("test-script-vectors: SKIP - " + last[0])
        return 1 if os.environ.get("CURLXT_REQUIRE_LIB") == "1" else 0
    bad = []
    if code != 0:
        bad.append("the shipped files fail: " + last[0])
    for label, name, old, new in CASES:
        src = open(os.path.join(HERE, "src", name), encoding="utf-8").read()
        if old not in src:
            bad.append("%s: the fixture's anchor is gone" % label)
            continue
        with tempfile.NamedTemporaryFile("w", suffix=".livecodescript", delete=False,
                                         encoding="utf-8") as fh:
            fh.write(src.replace(old, new, 1))
            path = fh.name
        try:
            code, last = run(["--fail-fast", "--source", name, path])
        finally:
            os.unlink(path)
        if code == 0:
            bad.append("%s: the gate passed the broken copy" % label)
    if bad:
        print("test-script-vectors: FAIL\n  " + "\n  ".join(bad))
        return 1
    print("test-script-vectors: OK (%d mutations each caught; the shipped files pass)" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
