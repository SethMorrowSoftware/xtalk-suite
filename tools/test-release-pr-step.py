#!/usr/bin/env python3
"""test-release-pr-step.py - release-binaries.yml's "Open a pull request
instead" step, run for real with a stand-in git and gh.

The step pushes the libraries to a branch and then asks gh for a pull
request. In a repository that does not let Actions open one, gh fails, and
until 2026-12-09 that turned a finished release build red (four dispatches
in a row from main, each with its libraries already on the branch). The
step now ends green there, with the link to open it by hand, and still
fails for any other failure of gh or of the push. This holds all four.
"""

import os
import re
import stat
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
WORKFLOW = os.path.join(os.path.dirname(HERE), ".github", "workflows",
                        "release-binaries.yml")
REFUSAL = ("pull request create failed: GraphQL: GitHub Actions is not "
           "permitted to create or approve pull requests (createPullRequest)")

CONTEXT = {
    "github.run_id": "123", "github.sha": "abc", "github.ref_name": "main",
    "github.server_url": "https://github.com", "github.repository": "o/r",
}


def block():
    text = open(WORKFLOW, encoding="utf-8").read()
    found = re.findall(r"^( *)# >>> pr\n(.*?)^ *# <<< pr\n", text, re.S | re.M)
    if len(found) != 1:
        sys.exit("FAIL: release-binaries.yml has %d '# >>> pr' blocks, not 1"
                 % len(found))
    indent, body = found[0]
    body = "".join(line[len(indent):] if line.startswith(indent) else line
                   for line in body.splitlines(True))

    def fill(m):
        return CONTEXT[m.group(1).strip()]
    body = re.sub(r"\$\{\{([^}]*)\}\}", fill, body)
    return body


def tool(folder, name, script):
    path = os.path.join(folder, name)
    with open(path, "w") as f:
        f.write("#!/bin/sh\n" + script + "\n")
    os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR)


def run(script, gh, git="exit 0"):
    with tempfile.TemporaryDirectory() as tmp:
        tool(tmp, "gh", gh)
        tool(tmp, "git", git)
        summary = os.path.join(tmp, "summary")
        env = dict(os.environ, PATH=tmp + os.pathsep + os.environ["PATH"],
                   GITHUB_STEP_SUMMARY=summary)
        done = subprocess.run(["bash", "-c", script], env=env, cwd=tmp,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said = open(summary).read() if os.path.exists(summary) else ""
        return done.returncode, done.stdout.decode(), said


def main():
    script = block()
    failures = []

    def expect(what, ok, detail=""):
        print("%s %s" % ("ok  " if ok else "FAIL", what))
        if not ok:
            failures.append(what + ": " + detail[-600:])

    status, out, said = run(script, "echo https://github.com/o/r/pull/9")
    expect("a pull request that opens: green, no warning",
           status == 0 and "::warning::" not in out and said == "", out)

    status, out, said = run(script, 'echo "%s" >&2; exit 1' % REFUSAL)
    link = "https://github.com/o/r/compare/main...release-binaries/123?expand=1"
    expect("Actions may not open one: green", status == 0, out)
    expect("and the warning carries the link to open it by hand",
           "::warning::" in out and link in out, out)
    expect("and so does the summary", link in said, said)
    expect("and gh's own words are still in the log", REFUSAL in out, out)

    status, out, said = run(script, 'echo "HTTP 502: Bad Gateway" >&2; exit 1')
    expect("gh failing for any other reason: red, and its words shown",
           status != 0 and "502" in out and "::warning::" not in out, out)

    status, out, said = run(script, "echo should-not-run; exit 0",
                            git='[ "$1" = push ] && exit 1; exit 0')
    expect("a push that fails: red, and gh is never asked",
           status != 0 and "should-not-run" not in out, out)

    if failures:
        print("\ntest-release-pr-step: %d FAILED" % len(failures))
        for f in failures:
            print("  " + f)
        return 1
    print("\ntest-release-pr-step: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
