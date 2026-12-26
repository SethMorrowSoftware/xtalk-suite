#!/usr/bin/env python3
"""build-api-docs.py - writes docs/api-reference.md from the library's
own /** */ doc blocks, so the reference cannot disagree with the code.

    python3 tools/build-api-docs.py           # rewrite the file
    python3 tools/build-api-docs.py --check   # the gate: fail when stale

The gate also fails when

  * a public handler (a `function`, `command` or `on` that is not
    `private`) has no doc block of its own with a Summary line. An IDE's
    docs parser hands a block to the NEXT entry it recognises, so a missing
    block shifts every later one onto the wrong handler. The handlers of
    NOT_API are the exception, each with its reason: they are messages the
    engine or the library itself sends, declared `on`, and a doc block on
    one fails too;
  * a line of a doc block starts, at any indent, with a word that opens or
    closes a handler or a declaration (on, command, function, end, local,
    constant, ...). The engine skips a block comment; the xTalk Suite's
    line-based tools do not (the ones that carry this library into a demo
    and hold every library's names apart read `--` comments only), so an
    example written with its `on closeStack` line was read as a second
    closeStack (2026-12-26). An example shows a handler's body, in single
    lines;
  * a line of a doc block opens with one word and a colon that is not an
    element of the docs format or one of the handler's parameters. An
    IDE's docs parser starts a new element at any such line, which cuts
    the description there. Rewrap, so that another word leads the line;
  * the messages this file documents (MESSAGES) are not exactly the ones
    the library sends. They are not handlers, so no doc block can carry
    them: they are written here, and held to the code by name.

Pure Python 3, standard library only.
"""

import os
import re
import sys

MEMBER = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(MEMBER, "src", "mqttxt.livecodescript")
OUT = os.path.join(MEMBER, "docs", "api-reference.md")

# The engine's own socket messages: the library catches them for its own
# sockets and passes every other on (each asks the documented
# mqttSocketClosed, mqttSocketError or mqttSocketTimeout). They are the
# engine's names, documented in the engine's dictionary, not this library's.
ENGINE_MESSAGES = {"socketClosed", "socketError", "socketTimeout"}

# Public only because the engine, or a `send` of the library's own, must
# reach them: nobody calls these, so no dictionary lists them.
NOT_API = {
    "mqttOnSocketOpen": "the message of the library's `open socket`; the engine sends it",
    "mqttOnSocketWritten": "the message of the library's `write to socket`; the engine sends it",
    "mqttOnSocketData": "the message of the library's `read from socket`; the engine sends it",
    "mqttOnTick": "the library's housekeeping timer, sent to itself with `send ... in`",
    "mqttOnDeliver": "the library's delivery loop, sent to itself with `send ... in`",
}

# The messages the library sends an app: name -> (parameters, text). Held
# to the names the source hands to __mqttEmit (messages_sent below).
MESSAGES = [
    ("mqttConnected", "pClient, pSessionPresent",
     "The broker has accepted the connection: the first time, and again after every reconnect. "
     "pSessionPresent is true when the broker kept a session for this clientId (cleanSession false), "
     "so the messages missed while away are on their way."),
    ("mqttMessage", "pClient, pTopic, pMessage, pInfo",
     "A message arrived on a subscription that names no handler of its own (a subscription that "
     "names one is sent that message instead, with the same four parameters). pMessage is the "
     "message as text when its bytes are UTF-8, otherwise the bytes. pInfo is an array: `data` "
     "(the bytes, always), `qos`, `retained` (true when the broker kept the message from before "
     "the subscription), `duplicate` and `filter` (the subscription that matched; empty when "
     "the broker sent a message no subscription asked for)."),
    ("mqttDisconnected", "pClient, pReason",
     "A connection that was up has ended, or the client has finished disconnecting. pReason is "
     "empty after [`mqttDisconnect`](#mqttdisconnect), and that message is the client's last: its "
     "number then names nothing. Otherwise pReason is one line that says why, beginning "
     "\"mqttxt:\", and unless reconnect is false the client is already waiting to try again."),
    ("mqttError", "pClient, pError",
     "Something failed: a try at connecting, a subscription the broker refused, a message that "
     "could not be handed over. pError is one line beginning \"mqttxt:\". After a failed try the "
     "client tries again by itself, unless [`mqttState`](#mqttstate) says \"closed\"."),
    ("mqttSubscribed", "pClient, pFilter, pGrantedQos",
     "The broker has confirmed a subscription, with the quality of service it granted (which may "
     "be lower than the one asked for). Sent again when a reconnect makes the subscription again, "
     "which it does unless the broker kept the client's session."),
    ("mqttUnsubscribed", "pClient, pFilter",
     "The subscription is gone: the broker has confirmed it, or there was nothing at the broker "
     "to take away (the client was not connected, or came back to a broker that kept no session)."),
    ("mqttPublished", "pClient, pNumber",
     "The message [`mqttPublish`](#mqttpublish) numbered pNumber is delivered: for quality of "
     "service 0 it has been handed to the connection, for 1 and 2 the broker has acknowledged it."),
]

HANDLER = re.compile(r"^(function|command|on)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(.*)$")
SECTION = re.compile(r"^-- ([A-Z][A-Za-z0-9 ,/&()-]+?)(?::.*)?$")
# What the suite's line-based tools take for code (its
# tools/check-dictionary-docs.py, check 6, by the same expression).
CODE_SHAPE = re.compile(r"^\s*(on|command|function|getProp|setProp|private|end|"
                        r"local|constant|global|script)\b", re.I)
# OXT-Beyond's revdocsparser __elementRegex, verbatim: a line it matches
# starts a new element named by its first group (the same gate's check 7).
ELEMENT_LINE = re.compile(r"^ *([tT]he [rR]esult|\w+) *(?:\(( *(?:optional |in |out |inout )?<?\w*>?)"
                          r" *\))? *: *(.*)")
LIBRARY_ELEMENTS = {"Title", "Author", "Summary", "Description", "Tags"}
ENTRY_ELEMENTS = {"Summary", "Description", "Returns", "The result", "It", "Example", "References", "Tags"}
FIELD = re.compile(r"^(Title|Author|Version|Summary|Description|Returns|Example|References|Tags|"
                   r"The result|It|p[A-Z][A-Za-z0-9]*(?: \([a-z ]+\))?):\s?(.*)$")
EMIT = re.compile(r"\b__mqttEmit\s+\w+,\s*\"(mqtt[A-Za-z]+)\"")
RENAMED = {
    "When a connection ends": "For a script that handles the engine's socket messages itself",
    "Waiting, for scripts that want to go step by step": "Waiting",
    "Version, log, small helpers": "Version, log and errors",
}


def parse(text):
    """Returns (library_block, [(group, kind, name, params, block)], problems)."""
    lines = text.split("\n")
    entries, problems = [], []
    library = None
    block = None
    group = "General"
    seen_not_api = set()
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("/**"):
            body = []
            i += 1
            first = i + 1
            while i < len(lines) and not lines[i].startswith("*/"):
                if CODE_SHAPE.match(lines[i]):
                    problems.append("line %d: a doc block's line reads as code to line-based tools "
                                    "(write the example without it): %s" % (i + 1, lines[i].strip()[:50]))
                body.append(lines[i])
                i += 1
            if library is None:
                library = "\n".join(body)
                problems += stray_elements(first, body, LIBRARY_ELEMENTS, [], "the library block")
            else:
                if block is not None:
                    problems.append("a doc block before line %d belongs to no handler" % (i + 1))
                block = "\n".join(body)
            i += 1
            continue
        # Section rulers in the source name the groups:
        #   ------
        #   -- Topics
        #   ------
        if line.startswith("-----") and i + 2 < len(lines) and lines[i + 2].startswith("-----"):
            m = SECTION.match(lines[i + 1])
            if m:
                group = m.group(1).strip()
                group = RENAMED.get(group, group)
        m = HANDLER.match(line)
        if m:
            kind, name, params = m.groups()
            if kind == "on" and name in ENGINE_MESSAGES:
                if block is not None:
                    problems.append("line %d: a doc block sits on the engine's %s" % (i + 1, name))
            elif name in NOT_API:
                seen_not_api.add(name)
                if kind != "on":
                    problems.append("line %d: %s is in NOT_API and must be declared `on` "
                                    "(a docs parser asks a block of every command and function)" % (i + 1, name))
                if block is not None:
                    problems.append("line %d: a doc block sits on %s, which NOT_API says nobody calls"
                                    % (i + 1, name))
            elif name.startswith("__"):
                problems.append("line %d: %s is public but named as private" % (i + 1, name))
            elif block is None or not re.search(r"^Summary:", block, re.M):
                problems.append("line %d: public %s %s has no doc block with a Summary" % (i + 1, kind, name))
            else:
                problem = params_differ(name, params, block)
                if problem:
                    problems.append("line %d: %s" % (i + 1, problem))
                have = [q.strip().lstrip("@") for q in params.split(",") if q.strip()]
                body = block.split("\n")
                problems += stray_elements(i - len(body), body, ENTRY_ELEMENTS, have, "the block of " + name)
                entries.append((group, kind, name, params.strip(), block))
            block = None
        elif line.startswith("private "):
            if block is not None:
                problems.append("line %d: a doc block sits on a private handler" % (i + 1))
            block = None
        i += 1
    for name in sorted(set(NOT_API) - seen_not_api):
        problems.append("NOT_API names %s, which the library no longer has" % name)
    return library, entries, problems


def params_differ(name, params, block):
    """A handler's parameters and the ones its block describes, in order."""
    have = [p.strip().lstrip("@") for p in params.split(",") if p.strip()]
    told = [k.split(" ")[0] for k, _ in fields(block) if re.match(r"^p[A-Z]", k)]
    if have != told:
        return "%s takes (%s) and its doc block describes (%s)" % (name, ", ".join(have), ", ".join(told))
    return None


def stray_elements(first, body, allowed, params, what):
    """The lines a docs parser reads as an element that is none."""
    out, seen = [], set()
    for k, line in enumerate(body):
        m = ELEMENT_LINE.match(line)
        if not m or m.group(1) in params:
            continue
        el = m.group(1)
        if el not in allowed:
            out.append("line %d: a docs parser reads this line of %s as a new element named %r, which cuts "
                       "the text above it (rewrap so another word leads the line): %s"
                       % (first + k, what, el, line.strip()[:50]))
        elif el in seen and el != "Example":
            out.append("line %d: %s has a second %s: line; a docs parser keeps only one" % (first + k, what, el))
        seen.add(el)
    return out


def messages_sent(text):
    """The message names the library queues for an app, by literal."""
    return set(EMIT.findall(text))


def fields(block):
    """Splits a block into its 'Name:' fields, keeping order."""
    out, key = [], None
    for raw in block.split("\n"):
        m = FIELD.match(raw)
        if m:
            key = m.group(1)
            out.append([key, [m.group(2)] if m.group(2) else []])
        elif key is not None:
            out[-1][1].append(raw)
    return [(k, "\n".join(v).strip("\n").rstrip()) for k, v in out]


def links(text):
    return re.sub(r"<(mqtt[A-Za-z0-9]+)>", lambda m: "[`%s`](#%s)" % (m.group(1), m.group(1).lower()), text)


def render(library, entries):
    out = ["# mqttxt API reference", "",
           "Generated by `tools/build-api-docs.py` from the doc blocks in",
           "`src/mqttxt.livecodescript`; edit those, then run it. Do not edit this file.", ""]
    lib = dict(fields(library))
    if lib.get("Description"):
        out += [links(lib["Description"]), ""]
    out += ["## The messages your object is sent", "",
            "These are not handlers of mqttxt's. They are messages it sends, to the object whose",
            "script called `mqttConnect` (or to the `target` option): write a handler for the ones",
            "you want. They are sent from the engine's own message loop, in the order things",
            "happened, never from inside a socket message, so an error in a handler of yours is",
            "yours to see and leaves no connection half handled.", ""]
    for name, params, text in MESSAGES:
        out += ["### %s" % name, "", "```livecodescript", "on %s %s" % (name, params), "```", "", text, ""]
    current = None
    for group, kind, name, params, block in entries:
        if group != current:
            out += ["## " + group, ""]
            current = group
        f = fields(block)
        sig = "%s %s%s" % (kind, name, (" " + params) if params else "")
        if kind == "function":
            sig = "%s(%s)" % (name, ", ".join(p.strip().lstrip("@") for p in params.split(",") if p.strip()))
        out += ["### %s" % name, "", "```livecodescript", sig, "```", ""]
        for key, value in f:
            if key in ("Summary", "Example", "Description", "Returns", "The result", "It") and out[-1] != "":
                out.append("")
            if key == "Summary":
                out += [links(value), ""]
            elif key == "Example":
                out += ["Example:", "", "```livecodescript", value, "```", ""]
            elif key == "Description":
                out += [links(value), ""]
            elif key == "Returns":
                out += ["**Returns:** " + links(value), ""]
            elif key == "The result":
                out += ["**The result:** " + links(value), ""]
            elif key == "It":
                out += ["**It:** " + links(value), ""]
            elif key in ("References", "Tags"):
                continue
            else:
                out += ["- `%s`: %s" % (key, links(value).replace("\n", "\n  "))]
        if out[-1] != "":
            out.append("")
    return "\n".join(out).rstrip("\n") + "\n"


def main():
    check = "--check" in sys.argv[1:]
    with open(SRC, encoding="ascii") as f:
        text = f.read()
    library, entries, problems = parse(text)
    if library is None or "Title:" not in library:
        problems.append("the first doc block is not the library's (no Title:)")
    sent = messages_sent(text)
    told = set(name for name, _, _ in MESSAGES)
    for name in sorted(sent - told):
        problems.append("the library sends %s, which MESSAGES does not describe" % name)
    for name in sorted(told - sent):
        problems.append("MESSAGES describes %s, which the library never sends" % name)
    for p in problems:
        print("build-api-docs: " + p)
    if problems:
        return 1
    doc = render(library, entries)
    if check:
        try:
            with open(OUT, encoding="utf-8") as f:
                have = f.read()
        except OSError:
            have = None
        if have != doc:
            print("build-api-docs: docs/api-reference.md is stale; run tools/build-api-docs.py")
            return 1
        print("build-api-docs: OK (%d public handlers and %d messages documented)" % (len(entries), len(MESSAGES)))
        return 0
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(doc)
    print("build-api-docs: wrote docs/api-reference.md (%d handlers, %d messages)" % (len(entries), len(MESSAGES)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
