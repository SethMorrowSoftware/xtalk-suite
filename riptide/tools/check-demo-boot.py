#!/usr/bin/env python3
"""check-demo-boot.py - BOOT the shipped riptide-social stack, headlessly.

WHY THIS EXISTS, bluntly. On 2026-08-29 a phase-8 card shipped through a
fully green gate set, five commits, and a self-review, and broke the WHOLE
app at `openStack` on a real engine - twice, two different ways (a
non-literal constant that killed compilation of the one-unit script, then a
runtime `Chunk: no target found`). Both were invisible to every gate in
this repository for one reason: no gate here EXECUTES a stack script.
"All static gates passed" never meant "the window opens". The library rail
survived that day precisely because it has an execution gate
(tools/check-script-vectors.py) and the UI half did not. riptide/CLAUDE.md
now carries the operational rule this file exists to satisfy: DO NOT land
UI changes in this app without a way to RUN them.

WHAT IT DOES. It loads the SHIPPED examples/riptide-social.livecodescript -
the whole file, embedded libraries and all, exactly the text a maintainer
pastes - into the family's headless interpreter (nostrxt/tools/lcs-interp.py,
byte-identical with coinxt's copy, drift-gated), extended here with a model
of the ENGINE'S OBJECT WORLD: a stack, cards, fields/buttons/graphics with
properties, `create`/`set`/`go`/`there is`, delayed `send`s, a clipboard,
and a sandboxed filesystem for `url binfile:` and `specialFolderPath`. Then
it drives the app the way the engine does: `openStack`, the queued
self-check tick, card navigation clicks, and a scripted create/lock/close
session - under TWO capability profiles (a minimal SodiumXT-only machine,
and a full install), because the app promises to degrade per-feature and a
promise nobody executes is the exact failure shape this tree keeps paying
for.

WHAT IT IS NOT. A model of the engine, not the engine - the interpreter's
own header carries that contract and this file inherits it: if this gate
and the engine disagree, the engine is right, and nothing here promotes any
label past "verified statically + headless boot; needs an OXT pass". The
model REFUSES loudly (a Python error, a failed check) rather than guessing
at a construct it does not know, because a silent mis-parse would make this
gate the next thing that "looks like it checks something and does not".

NAMED MODELING DECISIONS, so the divergences are read rather than
discovered:
  - A MISSING HANDLER CALL raises a catchable script error (Thrown), which
    is what the engine does and what every capability probe in this app
    depends on. The minimal profile is nothing more than "the bt*/ox*/dc*/
    en*/cx* natives are not installed".
  - An unqualified control reference (`field "x"`) resolves against the
    CURRENT CARD of the defaultStack. SETTLED 2026-08-29, and in the
    model's favour: the maintainer's real five-card boot reported all 63
    off-card controls "missing" from a stack where every one existed -
    now engine notes 5.6, and the reason the carried self-check's
    scMissing walks every card with qualified `there is` since the same
    day. The boot self-check must therefore report ZERO failures here,
    and the gate asserts exactly that. The GATE's own control checks are
    world-level - the control exists on some card - independent of the
    resolution rule.
  - `set the height` keeps the control's vertical center (the engine rule);
    `set the top` moves it. `the formattedHeight` returns a fixed sane
    number (14) - text metrics are the engine's, and every kit use of the
    measurement is guarded for that.
  - `go to card` to a missing card sets `the result` and stays put; a chunk
    write into a missing control THROWS - both the engine's behaviours.
  - `put X into URL "binfile:..."` ANSWERS THROUGH `the result` (2026-09-24):
    empty on a write that landed, and, for a path a gate has planted in
    World.url_write_refuse, the planted text with NOTHING written - the way
    the engine reports a full disk or a read-only volume: as a value, never
    a throw (the premise every write guard in the family is written on; no
    engine note records the exact text, so the model plants the gate's text
    rather than guessing the engine's). An UNPLANTED missing parent folder
    is still created, not refused - looser than the engine, named at the
    site. Until then
    the model raised on its own refusals and never set `the result` at all,
    so coinxt's waSaveWallet guard - "a write that failed is not a backup" -
    had no way to be seen firing, and a check on it could never fail.
    Planted refusals only: a refusal the MODEL raises (an unmodelled scheme,
    a path outside the sandbox) still raises, because that is the model
    refusing a construct, not the engine refusing a write.
  - Timers do not exist: `send ... in N milliseconds` queues, and queued
    messages are delivered in order after the driving handler returns, each
    advancing the modeled clock. A handler that re-arms itself is delivered
    a bounded number of times.
  - A NUMERIC comparison is refused where the engine answers it differently
    from IEEE (2026-09-25, the base's header): the numeric branch of this
    file's `<`, `<=`, `>`, `>=` and `<>` calls the base's _decided, and `is`
    goes through the base's _eq, which does the same.
  - So is a comparison whose OPERANDS the engine reads differently (the
    same day, engine note 2.11; the base's header, its third 2026-09-25
    section): the engine turns text into a number with MCU_strtor8, which
    reads "1e5", "+3" and "3." and not "1_0", and this file chooses numbers
    or text by Python's float() (_py_numeric). The numeric branch refuses
    what _n refuses (text the engine reads otherwise) plus a Boolean and an
    empty operand under `<>` (_ordered_alike); the text branch refuses where
    the engine would read both as numbers and order them otherwise, or
    cannot be told (_text_order_alike: "0x10" < "20"). Text against text is
    untouched. A refused comparison is held back as the base's _Undecided,
    so an `and` / `or` whose other operand settles the answer drops it, and
    the base's p_or raises it where nothing does.
  - An EMPTY operand orders as 0 against a number, as the base's `<` family
    and the engine's MCLogicCompareTo read it (DOCUMENTED; `<>`, the
    engine's `is not`, never converts one). Until 2026-09-25 it ordered as
    TEXT here, so `"" > -1` was false and `"" < 0` true: the census that
    measured the 2.11 refusal found coin-wallet's cwSatToBtc printing an
    empty amount as "-0.00000000" in the boot (an engine prints
    "0.00000000"), and two house guards over an empty value (waCpfpBuild,
    waHttpFeed) refused inside an `and` that settles them.
  - `case` matches as TEXT (_switch_matches), the engine's way
    (engine/src/exec-keywords.cpp, MCKeywordsExecSwitch, DOCUMENTED, never
    run here). Until 2026-09-25 it went through the base's _eq, the numeric
    reading, so "1.0" and "1" were one case here and two on an engine.

THREE MEMBERS DRIVE THIS RUNNER NOW, AND THE THIRD FOUND THREE MODEL DEFECTS
(2026-09-11). coinxt's wallet gate was the second stack through it; nocloud's
helper gate and holde-em's harness gate are the third and fourth, and the
spellings they write beyond riptide's were promoted here rather than modelled
per gate: `repeat for each char|word|element`, a bare `repeat`, single-chunk
deletes, `split ... by`, `sort` with its options and `by EXPR`, the
first/last-chunk forms, `the number of X in`, `the round of`, `^`, `is in`,
`there is not a`, a scrollbar in `there is`, text ORDERING under `<` and `>`,
and the engine functions in install_engine_functions (toUpper/toLower,
urlDecode, byteOffset, min/max/abs, round, baseConvert, numToCodepoint, a
SEEDED random). What holde-em's harness - engine-proven at 543/0 - found
wrong in the model itself, each a silent wrong answer rather than a refusal:
  - `break` was honoured only at a case arm's top level; nested inside an
    `if` it fell to the unknown-call path, became a CATCHABLE error, and the
    script's own try swallowed it, so the rest of the arm ran (four redial
    attempts in eight ticks). `break` raises _Break from any depth now, and
    `exit repeat` inside a switch is no longer caught by the switch.
  - The millisecond clock started at 1,000,000 beside a 1.7e9 `the
    seconds`, so a turn stamped in milliseconds and judged in seconds was
    1.7 billion seconds old: every play context timed itself out. The two
    clocks are one clock now (World.ms seeds from LCS.SECONDS; `the seconds`
    is ms div 1000).
  - In the base interpreter, `put X into item N of VAR` silently created a
    variable named after the chunk expression (a tampered wire still
    verified), and `the number of lines of X & Y` folded `& Y` into the
    target (the engine counts X alone - root engine notes 2.6). Both are
    fixed in the base, whose header carries the record.

THE SOURCE REWRITES are shared with tools/check-script-vectors.py (imported
from it, not copied), for the same reason with the same discipline: each is
named, counted, and must fire, so a rewrite that stops applying fails the
gate instead of leaving it testing a file nobody ships.

Usage:
  python3 tools/check-demo-boot.py             # per-check detail
  python3 tools/check-demo-boot.py --check     # terse (the gate set)
  python3 tools/check-demo-boot.py --file F    # boot an alternate file
                                               # (the mutation fixtures)
"""
import importlib.util
import math
import os
import re
import shutil
import sys
import tempfile

# COMPILED ONCE, LOOKED UP BY THE LITERAL (2026-09-11). A profile of a wallet
# boot put over five hundred million `re.match(pattern, s, re.I)` calls at a
# third of the runtime, and almost none of that was matching: the module-level
# function re-resolves the compiled pattern through re's own cache on every
# call and pays the RegexFlag enum descriptor for the `re.I` beside it. These
# two return the compiled pattern for a literal, so a call site reads the same
# and costs one dict lookup. The patterns stay inline where the code is.
_RX_CACHE = {}
_RXI_CACHE = {}


def _rx(pattern):
    p = _RX_CACHE.get(pattern)
    if p is None:
        p = _RX_CACHE[pattern] = re.compile(pattern)
    return p


def _rxi(pattern):
    p = _RXI_CACHE.get(pattern)
    if p is None:
        p = _RXI_CACHE[pattern] = re.compile(pattern, re.I)
    return p

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(HERE)
DEMO = os.path.join(MEMBER, "examples", "riptide-social.livecodescript")


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# The execution gate for the library layer: reused for its REWRITES list,
# its native installers, and the oracle it already loaded and self-checked.
CSV = _load("check_script_vectors", os.path.join(HERE,
                                                 "check-script-vectors.py"))
# ONE interpreter module instance, shared with the installers above. Loading
# a second copy here would give this file its own HASHES table and leave
# every native the reused installers register invisible to it - which is
# exactly how the first run of this gate reported canCrypto false on a
# machine whose natives were all installed.
LCS = CSV.LCS

Thrown = LCS.Thrown


# ==========================================================================
# the engine world
# ==========================================================================

class Control:
    def __init__(self, ctype, name):
        self.ctype = ctype              # "field" | "button" | "graphic"
        self.name = name
        self.props = {}
        self.content = ""
        self.rect = None                # [l, t, r, b] once set


class Card:
    def __init__(self, name):
        self.name = name
        self.controls = []              # creation order

    def find(self, ctype, name):
        low = str(name).lower()
        for c in self.controls:
            if c.ctype == ctype and c.name.lower() == low:
                return c
        return None


class World:
    def __init__(self, sandbox):
        self.stack_name = "Untitled 2"  # the paste ritual's fresh mainstack
        self.stack_props = {}
        self.cards = [Card("card1")]    # a new mainstack has one unnamed card
        self.cur = 0
        self.default_stack = self.stack_name
        self.last_created = {}          # ctype -> Control
        self.sends = []                 # (message-string, delay-ms)
        self.clipboard = {}
        self.result = ""
        self.target = None              # (ctype, name) while a click drives
        self.locked = 0
        # The modeled clock, advanced on ticks. It starts at `the seconds`
        # times 1000 so the two clocks the engine keeps in step ARE in step
        # here: holde-em's liveness layer stamps a turn in milliseconds and
        # judges it in seconds, and with the old 1,000,000 start beside a
        # 1.7e9 `the seconds` every turn was 1.7 billion seconds old - the
        # play context timed itself out the moment a refused timeout arrived
        # (found by holde-em's execution gate, 2026-09-11).
        self.ms = LCS.SECONDS[0] * 1000
        self.sandbox = sandbox
        self.log = []                   # what the model DID (diagnostics)
        # PLANTED WRITE REFUSALS (2026-09-24): absolute path -> the text
        # `the result` answers when a `put ... into URL` targets it. Empty by
        # default, so no boot sees a refusal it did not plant; a gate that
        # plants one removes it again (see DemoInterp.url_write).
        self.url_write_refuse = {}

    # -- cards -------------------------------------------------------------
    def card_named(self, name):
        s = str(name).strip()
        # numeric card addressing (`of card 1`), the engine-proven form the
        # demo's cross-card feed writes use
        if _rx(r"\d+").fullmatch(s):
            n = int(s)
            return self.cards[n - 1] if 1 <= n <= len(self.cards) else None
        low = s.lower()
        for c in self.cards:
            if c.name.lower() == low:
                return c
        return None

    def current(self):
        return self.cards[self.cur]

    def go_to(self, spec):
        s = str(spec).strip().strip('"')
        if _rx(r"\d+").fullmatch(s):
            n = int(s)
            if 1 <= n <= len(self.cards):
                self.cur = n - 1
                self.result = ""
                return
            self.result = "No such card"
            return
        c = self.card_named(s)
        if c is None:
            self.result = "No such card"
            return
        self.cur = self.cards.index(c)
        self.result = ""

    # -- controls ----------------------------------------------------------
    def create(self, ctype):
        c = Control(ctype, "")
        self.current().controls.append(c)
        self.last_created[ctype] = c
        return c

    def resolve(self, ctype, name, cardspec=None):
        """None when absent. Unqualified = the CURRENT card (the modeled
        engine rule; see the header)."""
        if cardspec is None:
            return self.current().find(ctype, name)
        card = self.card_named(str(cardspec).strip().strip('"'))
        if card is None:
            return None
        return card.find(ctype, name)

    def anywhere(self, name):
        low = str(name).lower()
        for card in self.cards:
            for c in card.controls:
                if c.name.lower() == low:
                    return c
        return None

    # -- files (sandboxed) -------------------------------------------------
    def path_ok(self, path):
        return os.path.abspath(path).startswith(self.sandbox)

    def special_folder(self, label):
        p = os.path.join(self.sandbox, re.sub(r"\W+", "_", str(label)))
        os.makedirs(p, exist_ok=True)
        return p


# rect helpers: LiveCode rules - `set the top` moves, `set the height`
# resizes around the vertical center, `the bottom` reads the live geometry.
def _rect_set(ctl, prop, value):
    if prop == "rect":
        parts = [int(float(x)) for x in str(value).split(",")]
        if len(parts) == 4:
            ctl.rect = parts
        return
    if ctl.rect is None:
        ctl.rect = [0, 0, 100, 20]
    l, t, r, b = ctl.rect
    v = int(float(value))
    if prop == "top":
        h = b - t
        ctl.rect = [l, v, r, v + h]
    elif prop == "bottom":
        h = b - t
        ctl.rect = [l, v - h, r, v]
    elif prop == "left":
        w = r - l
        ctl.rect = [v, t, v + w, b]
    elif prop == "height":
        c = (t + b) // 2
        ctl.rect = [l, c - v // 2, r, c - v // 2 + v]
    elif prop == "width":
        c = (l + r) // 2
        ctl.rect = [c - v // 2, t, c - v // 2 + v, b]


def _rect_get(ctl, prop):
    if ctl.rect is None:
        return ""
    l, t, r, b = ctl.rect
    return {"rect": "%d,%d,%d,%d" % (l, t, r, b), "left": l, "top": t,
            "right": r, "bottom": b, "width": r - l,
            "height": b - t}.get(prop, "")


RECT_PROPS = ("rect", "left", "top", "right", "bottom", "width", "height")

_OBJ_RE = (r'(?:(field|button|graphic|card)\s+'
           r'("(?:[^"]*)"|\([^)]*\)|[A-Za-z_]\w*)'
           r'(?:\s+of\s+card\s+("(?:[^"]*)"|\([^)]*\)|[A-Za-z_]\w*|\d+))?'
           r'|(this\s+stack|this\s+card|me|the\s+target|'
           r'the\s+last\s+(?:field|button|graphic)))')


# ==========================================================================
# the interpreter subclass
# ==========================================================================

class DemoExpr(LCS._Expr):
    """Adds the engine-expression surface the demo reads."""

    def p_mul(self):
        # `div` and `mod` are real xTalk operators the kit uses; the base
        # models only * and /. Same precedence tier.
        v = self.p_unary()
        while True:
            self.ws()
            if self.i < len(self.s) and self.s[self.i] in "*/":
                op = self.s[self.i]
                self.i += 1
                r = self.p_unary()
                v = LCS._n(v) * LCS._n(r) if op == "*" else LCS._n(v) / LCS._n(r)
                continue
            m = _rxi(r'(div|mod)\b').match(self.s[self.i:])
            if m:
                self.i += len(m.group(1))
                r = self.p_unary()
                a, b = LCS._n(v), LCS._n(r)
                v = int(a // b) if m.group(1).lower() == "div" else a - b * int(a // b)
                continue
            return v

    def p_cmp(self):
        # The base's comparator, restated with ONE extension: `is [not]
        # among the ITEMS|LINES of` beside the base's keys-of (the demo's
        # persona guard tests a comma list; the LAN layer, lines). Restated
        # rather than delegated because the operand is consumed before the
        # operator is seen, so a partial override cannot hand the tail back
        # to super() without re-parsing a spent operand.
        v = self.p_concat()
        while True:
            save = self.i
            if self.kw("contains"):
                r = self.p_concat()
                v = str(LCS._disp(r)) in str(LCS._disp(v))
                continue
            if self.kw("begins"):
                assert self.kw("with"), "expected `with` in %r" % self.s
                r = self.p_concat()
                v = str(LCS._disp(v)).startswith(str(LCS._disp(r)))
                continue
            if self.kw("ends"):
                assert self.kw("with"), "expected `with` in %r" % self.s
                r = self.p_concat()
                v = str(LCS._disp(v)).endswith(str(LCS._disp(r)))
                continue
            if self.kw("is"):
                neg = bool(self.kw("not"))
                if self.kw("among"):
                    assert self.kw("the"), "expected `the` in %r" % self.s
                    word = self.kw("keys", "items", "lines")
                    assert word and self.kw("of"), \
                        "expected keys/items/lines `of` in %r" % self.s
                    target = self.p_concat()
                    if word == "keys":
                        # through the base's key fold (engine notes 2.7),
                        # never python's exact-spelling `in`
                        hit = (isinstance(target, dict)
                               and LCS._arr_has(target, str(LCS._disp(v))))
                    else:
                        delim = (LCS.ITEM_DELIMITER[0] if word == "items"
                                 else LCS.LINE_DELIMITER[0])
                        parts = LCS._split_chunks(str(LCS._disp(target)),
                                                  delim)
                        hit = str(LCS._disp(v)) in parts
                    v = (not hit) if neg else hit
                    continue
                # `X is [not] in Y` - the engine's string membership, the
                # mirror of `Y contains X` (holde-em's onion whitespace test)
                if self.kw("in"):
                    r = self.p_concat()
                    hit = str(LCS._disp(v)) in str(LCS._disp(r))
                    v = (not hit) if neg else hit
                    continue
                save2 = self.i
                if self.kw("an", "a"):
                    word = self.kw("integer", "number", "array")
                    if word == "array":
                        hit = isinstance(v, dict)
                        v = (not hit) if neg else hit
                        continue
                    if word:
                        try:
                            hit = LCS._is_numeric(v, word == "integer")
                            v = (not hit) if neg else hit
                        except LCS.Indistinct as exc:
                            # held back for an `and` / `or` to settle, as
                            # the base's p_cmp does (its _Undecided)
                            v = LCS._Undecided("in `%s`: %s" % (self.s, exc))
                        continue
                    self.i = save2
                r = self.p_concat()
                try:
                    hit = LCS._eq(v, r)
                    v = (not hit) if neg else hit
                except LCS.Indistinct as exc:
                    v = LCS._Undecided("in `%s`: %s" % (self.s, exc))
                continue
            self.ws()
            for op in (">=", "<=", "<>", ">", "<"):
                if self.s[self.i:self.i + len(op)] == op:
                    self.i += len(op)
                    r = self.p_concat()
                    # operands that are not BOTH numbers order as TEXT,
                    # case-insensitively (the engine's default; the base
                    # refuses with a ValueError out of _n, which is stricter
                    # than the engine). holde-em breaks a tie on two route
                    # keys with `<`, nocloud on two 64-hex lines (2026-09-11).
                    # "Both numbers" is Python's float() reading
                    # (_py_numeric), as it always was; the ENGINE's is
                    # MCU_strtor8's, and wherever the two would give
                    # different answers the base refuses (engine note 2.11;
                    # lcs-interp.py's header, the third 2026-09-25 section).
                    # An EMPTY operand is a number here too, 0, as it is to
                    # the base's `<` family (its _n) and to the engine's
                    # orderings (MCLogicCompareTo converts an empty operand
                    # to 0; DOCUMENTED, engine note 2.11) - but not to `<>`,
                    # the engine's `is not`, which never converts one. Until
                    # 2026-09-25 this runner ordered empty as TEXT, so
                    # `"" < 0` was true here and false there: the wallet's
                    # cwSatToBtc formatted an empty amount as "-0.00000000"
                    # in the boot where an engine prints "0.00000000" (the
                    # census that measured the 2.11 refusal found it).
                    # A refused comparison is held back for an `and` / `or`
                    # to settle (the base's _Undecided; its p_or raises it
                    # when nothing does), exactly as in the base's p_cmp.
                    empty_is_zero = op != "<>"
                    try:
                        if ((LCS._py_numeric(v, False)
                             or (empty_is_zero and _is_empty_text(v)))
                                and (LCS._py_numeric(r, False)
                                     or (empty_is_zero
                                         and _is_empty_text(r)))):
                            # _n refuses a text the engine reads otherwise
                            a, b = LCS._n(v), LCS._n(r)
                            # the base's refusal, not a copy of it: a numeric
                            # pair the engine's tolerant comparison answers
                            # differently from IEEE is REFUSED here exactly
                            # as in lcs-interp.py's own p_cmp (its header,
                            # 2026-09-25) - this restatement would otherwise
                            # be the one comparison site in the family that
                            # still answered such a pair the IEEE way
                            LCS._decided(a, b, op, self.s)
                            LCS._ordered_alike(v, r, a, b, op, self.s)
                        else:
                            # ordered as text: refused where the engine reads
                            # both as numbers (empty is 0 to the orderings)
                            # and orders them otherwise, or cannot be told
                            LCS._text_order_alike(v, r, op, self.s)
                            a, b = (str(LCS._disp(v)).lower(),
                                    str(LCS._disp(r)).lower())
                        v = {">=": a >= b, "<=": a <= b, ">": a > b,
                             "<": a < b, "<>": a != b}[op]
                    except LCS.Indistinct as exc:
                        v = LCS._Undecided("in `%s` (`%s`): %s"
                                           % (self.s, op, exc))
                    break
            else:
                self.i = save
                return v

    def p_unary(self):
        # `^` - exponentiation, one tier above `*`; the base does not model
        # it because coinxt's layer avoids the operator (some OXT parsers
        # reject it inside a compound expression). nocloud writes it
        # parenthesised, `(2 ^ tExp)`, in its login backoff (2026-09-11).
        v = super().p_unary()
        while True:
            self.ws()
            if self.i < len(self.s) and self.s[self.i] == "^":
                self.i += 1
                r = super().p_unary()
                v = LCS._exact(LCS._n(v) ** LCS._n(r))
                continue
            return v

    def p_atom(self):
        world = self.ip.world
        # SKIP LEADING WHITESPACE FIRST. Every branch below matches against
        # `rest` with an anchored regex, so a single leading space makes all
        # of them miss - and the base's own p_atom calls ws() before it looks,
        # so the miss lands as "unsupported `the` expression" about a form
        # this class models perfectly well. It bit on `word 1 of the name of
        # the target`: the word branch's `self.kw("of")` leaves the cursor on
        # the space, and the recursive p_atom then failed to see `the name
        # of ...`. Found 2026-08-31 by coinxt's boot gate on the wallet's
        # click router, which is the first body in this tree to write that
        # combination.
        self.ws()
        rest = self.s[self.i:]

        # `the last|first item|char|line|word of X` - the engine's end-chunk forms
        # (nocloud's leaf and MIME helpers, holde-em's helpers; promoted from
        # nocloud's gate 2026-09-11 when holde-em became the second writer).
        # The target binds tightly - an atom - so `the last char of X is Y`
        # leaves `is Y` to the comparator. `the last <objtype>` (a control
        # reference) is a different form and does not match this regex.
        m = _rxi(r'the\s+(last|first)\s+(item|char|line|word)\s+of\s+').match(rest)
        if m:
            self.i += m.end()
            last = m.group(1).lower() == "last"
            unit = m.group(2).lower()
            s = str(LCS._disp(self.p_atom()))
            if unit == "char":
                return s[-1:] if last else s[:1]
            if unit == "word":
                w = s.split()
                return (w[-1] if last else w[0]) if w else ""
            delim = (LCS.ITEM_DELIMITER[0] if unit == "item"
                     else LCS.LINE_DELIMITER[0])
            parts = LCS._split_chunks(s, delim)
            return (parts[-1] if last else parts[0]) if parts else ""
        # `the number of bytes IN X` - the base models only `of`; the engine
        # accepts either preposition and the count is the same. `words` is
        # new in both spellings (holde-em's onion section counts them).
        m = (_rxi(r'the\s+number\s+of\s+(bytes|chars|characters|items|'
                      r'lines|words)\s+in\s+').match(rest)
             or _rxi(r'the\s+number\s+of\s+(words)\s+of\s+').match(rest))
        if m:
            self.i += m.end()
            unit = m.group(1).lower()
            # a FACTOR, as the base's `of` form binds it (see the base)
            s = str(LCS._disp(self.p_unary()))
            if unit in ("bytes", "chars", "characters"):
                return len(s)
            if unit == "words":
                return len(s.split())
            if unit == "items":
                return len(LCS._split_chunks(s, LCS.ITEM_DELIMITER[0]))
            return len(LCS._split_chunks(s, LCS.LINE_DELIMITER[0]))
        # `the round of X` - half AWAY from zero, the engine's rule (python's
        # round() is banker's and would answer 2 for 2.5). Binds to the atom.
        m = _rxi(r'the\s+round\s+of\s+').match(rest)
        if m:
            self.i += m.end()
            x = LCS._n(self.p_atom())
            r = math.floor(x + 0.5) if x >= 0 else math.ceil(x - 0.5)
            return LCS._exact(int(r))

        # `there is a|an|no <thing> <expr>` - never throws, answers a boolean
        # IMAGE joined the list on 2026-08-31, with the carried self-check
        # block: scMissing asks about it now, because a demo may build a
        # control the KIT does not (coinxt's wallet paints a QR into one).
        # Without it here every adopter's scMissing walk would die on an
        # unmodelled expression rather than answer.
        # scrollbar joined 2026-09-11 (holde-em's bet slider): no runner
        # builds one, so the answer is "absent", which is what a headless
        # harness run needs to hear
        m = _rxi(r'there\s+is\s+(a|an|no|not\s+a|not\s+an)\s+'
                     r'(field|button|graphic|image|scrollbar|card|file|folder)\s+').match(rest)
        if m:
            self.i += m.end()
            # `there is no X` and `there is not a X` are the same question
            want_missing = m.group(1).lower() in ("no", "not a", "not an")
            kind = m.group(2).lower()
            # the object-name expression binds tighter than `and`/`of card`
            name = LCS._disp(self.p_concat())
            cardspec = None
            m2 = _rxi(r'\s*of\s+card\s+').match(self.s[self.i:])
            if m2 and kind in ("field", "button", "graphic", "image"):
                self.i += m2.end()
                cardspec = LCS._disp(self.p_concat())
            if kind == "card":
                exists = world.card_named(name) is not None
            elif kind == "file":
                exists = world.path_ok(name) and os.path.isfile(name)
            elif kind == "folder":
                exists = world.path_ok(name) and os.path.isdir(name)
            else:
                exists = world.resolve(kind, name, cardspec) is not None
            return (not exists) if want_missing else exists

        # `the number of controls of this card` and `the short name of
        # control N of this card`: raBuildResetCard's walk by index (the
        # social UI, 2026-10-21, sheds an older version's controls by name
        # prefix rather than from a list)
        m = _rxi(r'the\s+number\s+of\s+controls\s+of\s+this\s+card\b').match(rest)
        if m:
            self.i += m.end()
            return len(world.current().controls)
        m = _rxi(r'the\s+short\s+name\s+of\s+control\s+(\w+)\s+of\s+this\s+card\b').match(rest)
        if m:
            self.i += m.end()
            n = int(LCS._n(self.ip.eval_expr(m.group(1), self.env)))
            ctls = world.current().controls
            if not 1 <= n <= len(ctls):
                raise Thrown("Chunk: no such object (control %d)" % n)
            return ctls[n - 1].name

        # `the <adjective>? <prop> of <object>`
        m = _rxi(r'the\s+(?:(short|long|abbreviated)\s+)?(\w+)\s+of\s+'
                     + _OBJ_RE).match(rest)
        if m:
            self.i += m.end()
            return self.ip.obj_prop_get(m, self)

        # `the number of cards of this stack` (scMissing's card walk)
        m = _rxi(r'the\s+number\s+of\s+cards\s+of\s+this\s+stack\b').match(rest)
        if m:
            self.i += m.end()
            return len(world.cards)

        # bare engine `the` constants the demo reads
        m = _rxi(r'the\s+(platform|milliseconds|millisecs|seconds|result|'
                     r'target|fontNames)\b').match(rest)
        if m:
            word = m.group(1).lower()
            self.i += m.end()
            if word == "platform":
                return "Win32"
            if word == "fontnames":
                # a short list the way an engine answers it (one per line);
                # riptide's raUiFont picks the first of its wishes present
                return "Arial\nSegoe UI\nTahoma"
            if word in ("milliseconds", "millisecs"):
                return world.ms
            if word == "seconds":
                # derived from the same clock as the milliseconds (see
                # World.__init__), never the base's fixed constant alone
                return world.ms // 1000
            if word == "result":
                return world.result
            # `the target` bare: the long-ish reference of the clicked control
            if world.target is None:
                raise Thrown("Chunk: no target found")
            return '%s "%s"' % world.target

        # `field <expr> [of card <expr>]` as a VALUE (content read)
        m = _rxi(r'(field|button)\s+').match(rest)
        if m:
            save = self.i
            self.i += m.end()
            kind = m.group(1).lower()
            try:
                name = LCS._disp(self.p_concat())
            except Exception:
                self.i = save
                return super().p_atom()
            cardspec = None
            m2 = _rxi(r'\s*of\s+card\s+').match(self.s[self.i:])
            if m2:
                self.i += m2.end()
                cardspec = LCS._disp(self.p_concat())
            ctl = world.resolve(kind, name, cardspec)
            if ctl is None:
                raise Thrown('Chunk: no such object (%s "%s")' % (kind, name))
            return ctl.content if kind == "field" else ctl.props.get("label", "")

        # bare engine globals read as `the <name>`
        m = _rxi(r'the\s+defaultStack\b').match(rest)
        if m:
            self.i += m.end()
            return world.default_stack

        # the WORD chunk, which the base does not model (its corpus never
        # uses it; this demo splits relay urls and pasted keys with it).
        # Engine rule: words are runs separated by spaces/tabs/returns.
        unit = self.kw("word", "words")
        if unit:
            a = self.p_add()
            b = None
            if self.kw("to"):
                b = self.p_add()
            assert self.kw("of"), "expected `of` in %r" % self.s
            target = self.p_atom()
            words = str(LCS._disp(target)).split()
            n = len(words)
            ai = int(LCS._n(a))
            ai = n + 1 + ai if ai < 0 else ai
            if b is None:
                return words[ai - 1] if 1 <= ai <= n else ""
            bi = int(LCS._n(b))
            bi = n + 1 + bi if bi < 0 else bi
            return " ".join(words[max(ai, 1) - 1:bi])

        # `url ("binfile:" & ...)` as a VALUE
        m = _rxi(r'url\s+').match(rest)
        if m:
            self.i += m.end()
            spec = str(LCS._disp(self.p_concat()))
            return self.ip.url_read(spec)

        try:
            return super().p_atom()
        except NameError as e:
            # engine-faithful: calling a MISSING handler is a catchable
            # script error, and it is exactly what the capability probes
            # catch on a machine without an extension
            raise Thrown("Handler: can't find handler (%s)" % e)


class _Break(Exception):
    """`break`: leave the enclosing switch. Not a Thrown, so a script's own
    try/catch cannot swallow it (the engine's break is control flow, not an
    error), and not an _Exit, so a repeat around the switch keeps looping."""


def _is_empty_text(v):
    """An EMPTY operand: the text "" (a Bytes one too), never a number, a
    Boolean or an array."""
    return isinstance(v, str) and v == ""


def _switch_matches(subject, value):
    """Does a `case` value match the `switch` subject? AS TEXT, the engine's
    way (engine/src/exec-keywords.cpp, MCKeywordsExecSwitch: both sides go
    through ConvertToString and MCStringIsEqualTo; DOCUMENTED, never run
    here), never as numbers: "1.0" and "1" are two cases, and so are "1e5"
    and "100000", where `is` would call each pair one number (engine note
    2.11). Until 2026-09-25 this runner matched through the base's _eq, the
    numeric reading, so a switch over a number-like value could take an arm
    the engine never takes. Case-SENSITIVE, like the base's `is` (the base's
    header, its first named divergence; the engine folds case unless `the
    caseSensitive` is set). A non-integral number is spelled by the engine's
    `numberFormat`, which the model does not reproduce, and an array has no
    text form, so either is refused rather than matched."""
    for x in (subject, value):
        if isinstance(x, dict) or (isinstance(x, float) and x != int(x)):
            raise SyntaxError(
                "switch/case over %r: the engine matches cases as TEXT, and "
                "the runner does not model this value's text form (the "
                "numberFormat, or an array's)" % (x,))
    return str(LCS._disp(subject)) == str(LCS._disp(value))


class DemoInterp(LCS.Interp):
    def __init__(self, src, world):
        self.world = world
        super().__init__(src)

    def eval_expr(self, expr, env):
        return DemoExpr(self, env).parse(expr)

    # -- object property access -------------------------------------------
    def _objref(self, m, exprobj):
        """Resolve the _OBJ_RE groups of a matched object reference. The
        name group may be a quoted literal, a parenthesised expression, or
        an identifier - evaluate it like the engine does."""
        world = self.world
        def ev(tok):
            return str(LCS._disp(exprobj.ip.eval_expr(tok, exprobj.env)))
        kind, name, cardspec, special = m.group(3), m.group(4), m.group(5), m.group(6)
        if special is not None:
            s = re.sub(r'\s+', ' ', special.lower())
            if s == "this stack":
                return ("stack", None)
            if s == "this card":
                return ("card", world.current())
            if s == "me":
                return ("stack", None)      # a stack script: me IS the stack
            if s == "the target":
                if world.target is None:
                    raise Thrown("Chunk: no target found")
                ctl = world.anywhere(world.target[1])
                return ("control", ctl)
            if s.startswith("the last "):
                ctype = s.rsplit(" ", 1)[1]
                ctl = world.last_created.get(ctype)
                if ctl is None:
                    raise Thrown("Chunk: no such object (last %s)" % ctype)
                return ("control", ctl)
        name_v = ev(name)
        if kind.lower() == "card":
            card = world.card_named(name_v)
            if card is None:
                raise Thrown('Chunk: no such object (card "%s")' % name_v)
            return ("card", card)
        cs = ev(cardspec) if cardspec else None
        ctl = world.resolve(kind.lower(), name_v, cs)
        if ctl is None:
            raise Thrown('Chunk: no such object (%s "%s")'
                         % (kind.lower(), name_v))
        return ("control", ctl)

    def obj_prop_get(self, m, exprobj):
        world = self.world
        adjective, prop = (m.group(1) or "").lower(), m.group(2).lower()
        kind, obj = self._objref(m, exprobj)
        if kind == "stack":
            if prop == "name":
                return ("stack " + world.stack_name if adjective == "long"
                        else world.stack_name)
            if prop == "id":
                return 'stack "%s"' % world.stack_name
            return world.stack_props.get(prop, "")
        if kind == "card":
            if prop == "name":
                return obj.name
            if prop == "number":
                # its position in the stack (riptide's raScRun and sync pill)
                return world.cards.index(obj) + 1
            return ""
        # control
        if prop == "name":
            # THE ADJECTIVE DECIDES. `the SHORT name` of a control is its bare
            # name; `the name` (and `the long name`, and `the abbreviated
            # name`) begin with the control's TYPE - `button "nv_wl"` - which
            # is what lets a click router ask `word 1 of the name of the
            # target` whether a button or a field was clicked. Modelled as the
            # short name in every case, that router silently answered "not a
            # button" for every click and passed the message on, so a gate
            # driving clicks would have reported a green routing pass over a
            # stack where nothing routed. coinxt's wallet is the first body in
            # this tree to write the unqualified form.
            if adjective == "short":
                return obj.name
            if adjective == "long":
                return '%s "%s" of card "%s" of stack "%s"' % (
                    obj.ctype, obj.name, world.current().name,
                    world.stack_name)
            return '%s "%s"' % (obj.ctype, obj.name)
        if prop == "id":
            return '%s "%s"' % (obj.ctype, obj.name)
        if prop == "formattedheight":
            return 14
        if prop in RECT_PROPS:
            return _rect_get(obj, prop)
        return obj.props.get(prop, "")

    def obj_prop_set(self, m, value, env):
        world = self.world
        prop = m.group(1).lower()
        fake = DemoExpr(self, env)
        kind, obj = self._objref(_reshift(m), fake)
        if kind == "stack":
            world.stack_props[prop] = value
            return
        if kind == "card":
            if prop == "name":
                obj.name = str(value)
            return
        if prop == "name":
            obj.name = str(value)
            return
        if prop in RECT_PROPS:
            _rect_set(obj, prop, value)
            return
        obj.props[prop] = value

    # -- url + sends --------------------------------------------------------
    def url_read(self, spec):
        m = _rx(r'(?:binfile|file):(.*)$').match(spec)
        if not m:
            raise Thrown("url: unmodeled scheme " + spec)
        path = m.group(1)
        if not self.world.path_ok(path):
            raise Thrown("url: path outside the sandbox " + path)
        if not os.path.isfile(path):
            return ""
        with open(path, "rb") as fh:
            return fh.read().decode("latin-1")

    def url_write(self, spec, data):
        m = _rx(r'(?:binfile|file):(.*)$').match(spec)
        if not m:
            raise Thrown("url: unmodeled scheme " + spec)
        path = m.group(1)
        if not self.world.path_ok(path):
            raise Thrown("url: path outside the sandbox " + path)
        # A PLANTED REFUSAL IS A VALUE, NOT A THROW (see the header): the
        # script goes on to its next line with `the result` set and the file
        # untouched - which is exactly the state a write guard exists to
        # read. Looked up by the absolute path, so a gate plants it with the
        # same path it typed into the stack. Nothing is written, not even a
        # truncated file: a refused write that left an empty file behind
        # would let a check on "no file" pass for the wrong reason.
        refused = self.world.url_write_refuse.get(os.path.abspath(path))
        if refused is not None:
            self.world.log.append("url write refused (planted): " + path)
            self.world.result = str(refused)
            return
        # LOOSER THAN THE ENGINE, KNOWINGLY, and left standing: a missing
        # parent folder is CREATED here, where the engine's write is expected
        # to refuse (unevidenced in this tree - no engine note records it).
        # Changing it would move every boot that writes under a folder it
        # never made; a gate that needs the refusal plants it above.
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as fh:
            fh.write(str(data).encode("latin-1"))
        # and a write that landed leaves `the result` EMPTY, as the engine's
        # does, so a stale value from an earlier command (a missing card's
        # "No such card") can never read as this write's refusal
        self.world.result = ""

    def deliver_sends(self, rounds=6):
        """Deliver queued `send ... in N ms` messages. Bounded: a message
        that re-arms itself (raPoll) is delivered at most `rounds` times."""
        delivered = []
        for _ in range(rounds):
            if not self.world.sends:
                break
            batch, self.world.sends = self.world.sends, []
            for msg, delay in batch:
                self.world.ms += max(1, int(delay))
                name = msg.split()[0]
                rest = msg[len(name):].strip()
                args = []
                if rest:
                    p = DemoExpr(self, {})
                    p.s, p.i = rest, 0
                    while True:
                        args.append(p.p_or())
                        p.ws()
                        if p.i < len(p.s) and p.s[p.i] == ",":
                            p.i += 1
                            continue
                        break
                delivered.append(name)
                self.call(name, args)
        return delivered

    # -- statements ---------------------------------------------------------
    def _exec_stmt(self, body, i, env):
        line = body[i].strip()
        low = line.lower()
        world = self.world

        # ---- switch (absent from the base; mouseUp and raAppLoad use it)
        if low.startswith("switch"):
            return self._exec_switch(body, i, env)
        # `break` leaves the ENCLOSING switch from any depth - inside an `if`
        # in a case arm as much as at the arm's top level. Until 2026-09-11
        # only a top-level `break` was honoured: a nested one fell through
        # to the unknown-call path, became a CATCHABLE script error, and
        # holde-em's onion tick (`if wait > 0 then break end if`) swallowed
        # it in its own try and ran the rest of the arm - four redial
        # attempts in eight ticks instead of one. Found by holde-em's
        # execution gate.
        if low == "break":
            raise _Break()

        # ---- repeat for each key/element/line/char/word (absent from the
        # base, which models `item` alone). The engine iterates a SNAPSHOT
        # of the container, so the list is built before the first pass.
        # char and word joined 2026-09-11 (nocloud's sanitisers, holde-em's
        # evaluator harness), element the same day (holde-em). A key comes
        # back in its STORED spelling, the first one written (the base's
        # key fold, engine notes 2.7), exactly as `the keys of` answers it.
        # codepoint joined 2026-12-24 (nocloud's qlSafePath). This model's
        # char IS a codepoint; the engine's is a grapheme, so a script that
        # tests codepoints one by one has to say so there.
        m = _rxi(r'repeat\s+for\s+each\s+(key|element|line|char|codepoint|word)'
                     r'\s+(\w+)\s+in\s+(.+)$').match(line)
        if m:
            kind, var = m.group(1).lower(), m.group(2).lower()
            inner, after = self._block(body, i, None, None)
            src = self.eval_expr(m.group(3), env)
            if kind == "key":
                items = list(src.keys()) if isinstance(src, dict) else []
            elif kind == "element":
                items = ([LCS._copy(x) for x in src.values()]
                         if isinstance(src, dict) else [])
            elif kind in ("char", "codepoint"):
                items = list(str(LCS._disp(src)))
            elif kind == "word":
                items = str(LCS._disp(src)).split()
            else:
                items = LCS._split_chunks(str(LCS._disp(src)),
                                          LCS.LINE_DELIMITER[0])
            for it in items:
                env[var] = it
                try:
                    self._exec(inner, env)
                except LCS._Next:
                    pass
                except LCS._Exit:
                    break
            return after

        # ---- a bare `repeat` is the engine's `repeat forever`; the base's
        # runaway guard applies, because an interpreter that can hang is one
        # whose failures nobody reads (nocloud's template renderer, 2026-09-11)
        if low == "repeat":
            inner, after = self._block(body, i, None, None)
            guard = 0
            while True:
                guard += 1
                if guard > 2_000_000:
                    raise RuntimeError("repeat did not terminate")
                try:
                    self._exec(inner, env)
                except LCS._Next:
                    pass
                except LCS._Exit:
                    break
            return after

        # ---- single-chunk deletes: `delete [the] last char|item|line|word
        # of X`, `delete char|item|line N of X` (N may be negative, counted
        # from the end). The base models only `delete char A to B of X`.
        # Deleting an item or a line takes ONE adjacent delimiter with it,
        # which is what makes `delete line 1 of sQueue` a queue pop; the
        # engine's one-ignored-trailing-delimiter rule is applied when the
        # index is resolved, as the base's chunk reader applies it.
        m = (_rxi(r'delete\s+(?:the\s+)?last\s+(char|item|line|word)'
                      r'\s+of\s+(\w+)$').match(line)
             or _rxi(r'delete\s+(char|item|line)\s+(.+?)\s+of\s+(\w+)$').match(line))
        if m and not _rx(r'\s+to\s+').search(m.group(2) if m.lastindex == 3
                                else ""):
            if m.lastindex == 2:
                unit, n_expr, tgt = m.group(1).lower(), None, m.group(2)
            else:
                unit, n_expr, tgt = (m.group(1).lower(), m.group(2),
                                     m.group(3))
            s = str(LCS._disp(self.eval_expr(tgt, env)))
            if unit == "char":
                n = -1 if n_expr is None else int(LCS._n(self.eval_expr(n_expr, env)))
                if n < 0:
                    n = len(s) + 1 + n
                if 1 <= n <= len(s):
                    s = s[:n - 1] + s[n:]
            elif unit == "word":
                w = s.split()
                if w:
                    w.pop()
                s = " ".join(w)
            else:
                d = (LCS.ITEM_DELIMITER[0] if unit == "item"
                     else LCS.LINE_DELIMITER[0])
                raw = s.split(d)
                trailing = len(raw) > 1 and raw[-1] == ""
                count = len(raw) - (1 if trailing else 0)
                n = -1 if n_expr is None else int(LCS._n(self.eval_expr(n_expr, env)))
                if n < 0:
                    n = count + 1 + n
                if 1 <= n <= count:
                    del raw[n - 1]
                    s = d.join(raw)
            self.assign(tgt, s, env)
            return i + 1

        # ---- sort lines|items of VAR [ascending|descending] [numeric|text]
        # [by EXPR]: the base models the bare `sort lines of VAR` only.
        # The option words come in any order (holde-em writes both `numeric
        # descending` and `ascending numeric`); `by EXPR` evaluates EXPR once
        # per element with `each` bound to it. Stable, as the engine's is;
        # text keys fold case (the engine default); international collation
        # is not modelled (every sorted list in the corpus is ASCII).
        m = _rxi(r'sort\s+(lines|items)\s+of\s+(\w+)((?:\s+(?:ascending|'
                     r'descending|numeric|text|international|datetime))*)'
                     r'(?:\s+by\s+(.+))?$').match(line)
        if m:
            unit, tgt = m.group(1).lower(), m.group(2)
            opts = m.group(3).lower().split()
            by = m.group(4)
            d = (LCS.ITEM_DELIMITER[0] if unit == "items"
                 else LCS.LINE_DELIMITER[0])
            s = str(LCS._disp(self.eval_expr(tgt, env)))
            parts = LCS._split_chunks(s, d)
            numeric = "numeric" in opts

            def key_of(part):
                if by is None:
                    k = part
                else:
                    env["each"] = part
                    k = LCS._disp(self.eval_expr(by, env))
                if numeric:
                    return LCS._n(k) if LCS._is_numeric(k, False) else 0
                return str(k).lower()
            parts.sort(key=key_of, reverse="descending" in opts)
            env.pop("each", None)
            self.assign(tgt, d.join(parts), env)
            return i + 1

        # ---- split VAR by A [and B]: the container becomes an array. With
        # one delimiter the keys are 1..n; with two, each A-part is split at
        # its first B into key and value (holde-em's wire bodies, 2026-09-11)
        # and stored through the base's key fold (engine notes 2.7): "a=1&A=2"
        # is ONE element, spelled "a", holding "2". That the later part wins
        # the value is modelled (it is what a store in that order does), not
        # observed; the fold itself is the observed rule.
        m = _rxi(r'split\s+(\w+)\s+by\s+(.+?)(?:\s+and\s+(.+))?$').match(line)
        if m:
            tgt = m.group(1)
            s = str(LCS._disp(self.eval_expr(tgt, env)))
            a = str(LCS._disp(self.eval_expr(m.group(2), env)))
            out = LCS.LcsArray()
            if s != "":
                parts = s.split(a) if a else [s]
                if m.group(3) is None:
                    for k, part in enumerate(parts):
                        out[str(k + 1)] = part
                else:
                    b = str(LCS._disp(self.eval_expr(m.group(3), env)))
                    for part in parts:
                        k, _sep, val = part.partition(b)
                        LCS._arr_set(out, k, val)
            self.assign(tgt, out, env)
            return i + 1

        # ---- repeat N times (absent from the base; the base32 layer uses it)
        m = _rxi(r'repeat\s+(.+?)\s+times$').match(line)
        if m:
            inner, after = self._block(body, i, None, None)
            count = int(LCS._n(self.eval_expr(m.group(1), env)))
            for _ in range(max(0, count)):
                try:
                    self._exec(inner, env)
                except LCS._Next:
                    pass
                except LCS._Exit:
                    break
            return after

        # ---- create / go / lock / screen furniture
        if low == "create card":
            world.cards.append(Card("card%d" % (len(world.cards) + 1)))
            world.cur = len(world.cards) - 1
            return i + 1
        m = _rxi(r'create\s+(field|button|graphic)\s*$').match(line)
        if m:
            world.create(m.group(1).lower())
            return i + 1
        m = _rxi(r'create\s+folder\s+(.+)$').match(line)
        if m:
            path = str(LCS._disp(self.eval_expr(m.group(1), env)))
            if not world.path_ok(path):
                raise Thrown("create folder: outside the sandbox " + path)
            os.makedirs(path, exist_ok=True)
            return i + 1
        m = _rxi(r'go\s+to\s+card\s+(.+)$').match(line)
        if m:
            world.go_to(LCS._disp(self.eval_expr(m.group(1), env)))
            return i + 1
        if low in ("lock screen", "unlock screen"):
            world.locked += 1 if low == "lock screen" else -1
            return i + 1
        m = _rxi(r'(hide|show)\s+(field|button|graphic)\s+(.+)$').match(line)
        if m:
            name = str(LCS._disp(self.eval_expr(m.group(3), env)))
            ctl = world.resolve(m.group(2).lower(), name)
            if ctl is None:
                raise Thrown('Chunk: no such object (%s "%s")'
                             % (m.group(2).lower(), name))
            ctl.props["visible"] = m.group(1).lower() == "show"
            return i + 1

        # ---- `set the caseSensitive to X` is the BASE's since 2026-09-24:
        # it governs array KEYS there (engine notes 2.7; a local property,
        # reset per handler call), and `is` keeps its case-sensitive named
        # divergence. Until then this runner swallowed the statement into a
        # stack property nothing read, which was harmless only while no key
        # folded.

        # ---- set the <prop> of <obj> / defaultStack / clipboard
        m = _rxi(r'set\s+the\s+defaultStack\s+to\s+(.+)$').match(line)
        if m:
            world.default_stack = str(LCS._disp(self.eval_expr(m.group(1),
                                                               env)))
            return i + 1
        m = _rxi(r'set\s+the\s+clipboardData\[(.+?)\]\s+to\s+(.+)$').match(line)
        if m:
            key = str(LCS._disp(self.eval_expr(m.group(1), env)))
            world.clipboard[key] = self.eval_expr(m.group(2), env)
            return i + 1
        m = _rxi(r'set\s+the\s+(\w+)\s+of\s+' + _OBJ_RE + r'\s+to\s+(.+)$').match(line)
        if m and m.group(1).lower() not in ("itemdelimiter", "linedelimiter"):
            # groups: 1 prop, 2-5 the object reference, 6 the value
            value = self.eval_expr(m.group(6), env)
            self.obj_prop_set(m, value, env)
            return i + 1

        # ---- put into engine containers (fields, url, msg)
        # STRING-AWARE (2026-08-31), through the interpreter's own helper:
        # a non-greedy regex splits inside a literal that happens to contain
        # the word `into`, which leaves an unterminated string as the value
        # expression. See LCS.split_outside_strings for the case that found it.
        parts = (LCS.split_outside_strings(line[4:],
                                           ("into", "after", "before"))
                 if _rxi(r'put\s').match(line) else None)
        if parts and _rxi(r'(field\s+.+|url\s*\(.+\)|url\s+.+|msg)$').match(parts[2].strip()):
            value = self.eval_expr(parts[0], env)
            prep, tgt = parts[1], parts[2].strip()
            if tgt.lower() == "msg":
                world.log.append("msg: " + str(LCS._disp(value)))
                return i + 1
            if tgt.lower().startswith("url"):
                spec = str(LCS._disp(self.eval_expr(tgt[3:].strip(), env)))
                if prep != "into":
                    raise Thrown("url: only `into` is modeled")
                self.url_write(spec, LCS._disp(value))
                return i + 1
            # field target
            m2 = _rxi(r'field\s+(.+?)(?:\s+of\s+card\s+(.+))?$').match(tgt)
            name = str(LCS._disp(self.eval_expr(m2.group(1), env)))
            cardspec = None
            if m2.group(2):
                cardspec = str(LCS._disp(self.eval_expr(m2.group(2), env)))
            ctl = world.resolve("field", name, cardspec)
            if ctl is None:
                raise Thrown('Chunk: no such object (field "%s")' % name)
            v = str(LCS._disp(value))
            if prep == "into":
                ctl.content = v
            elif prep == "after":
                ctl.content = ctl.content + v
            else:
                ctl.content = v + ctl.content
            return i + 1

        # ---- send ... to me in N <unit>
        m = _rxi(r'send\s+(.+?)\s+to\s+me\s+in\s+(.+?)\s*'
                     r'(milliseconds|millisecs|ms|seconds|ticks)$').match(line)
        if m:
            msg = str(LCS._disp(self.eval_expr(m.group(1), env)))
            delay = LCS._n(self.eval_expr(m.group(2), env))
            unit = m.group(3).lower()
            if unit == "seconds":
                delay *= 1000
            elif unit == "ticks":
                delay *= 1000 / 60.0
            world.sends.append((msg, delay))
            return i + 1

        # ---- focus on <control>: keyboard focus, nothing a headless world
        # can see (riptide's reply and chat open the compose box with it)
        if _rxi(r'focus\s+on\s+.+$').match(line):
            return i + 1

        # ---- delete control N of this card (raBuildResetCard's walk)
        m = _rxi(r'delete\s+control\s+(\w+)\s+of\s+this\s+card$').match(line)
        if m:
            n = int(LCS._n(self.eval_expr(m.group(1), env)))
            ctls = world.current().controls
            if not 1 <= n <= len(ctls):
                raise Thrown("Chunk: no such object (control %d)" % n)
            del ctls[n - 1]
            return i + 1

        # ---- delete a control (the upgrade path's raBuildResetCard)
        m = _rxi(r'delete\s+(field|button|graphic)\s+(.+)$').match(line)
        if m:
            name = str(LCS._disp(self.eval_expr(m.group(2), env)))
            ctl = world.resolve(m.group(1).lower(), name)
            if ctl is None:
                raise Thrown('Chunk: no such object (%s "%s")'
                             % (m.group(1).lower(), name))
            world.current().controls.remove(ctl)
            return i + 1

        # ---- delete variable (array-element teardown), a subscript CHAIN of
        # any depth (nostr-relay's `delete variable sNxrRelays[pRelay]["subs"]
        # [pSubId]`, which the old one-bracket regex read as ONE key named
        # `pRelay]["subs"][pSubId`), each step through the base's key fold
        # (engine notes 2.7). A missing element at any depth is a no-op.
        m = _rxi(r'delete\s+variable\s+(\w+\s*\[.+\])$').match(line)
        if m:
            name, keys = self.subscript_chain(m.group(1), env)
            store = env if name in env else self.globals
            node = store.get(name)
            for k in keys[:-1]:
                node = LCS._arr_get(node, k) if isinstance(node, dict) else ""
            if isinstance(node, dict):
                LCS._arr_del(node, keys[-1])
            return i + 1

        # ---- pass <message> (the model does not re-dispatch)
        m = _rxi(r'pass\s+\w+$').match(line)
        if m:
            raise LCS._Return("")

        # ---- the two SodiumXT keypair COMMANDS, which return through OUT
        # parameters - a shape no expression-position native can model, and
        # the reason check-script-vectors ships a shim for rsIdentityKeys.
        # Here the engine statement is modeled instead, oracle-backed, and
        # the modeled secret is the 32-byte SEED (the named divergence: every
        # in-model consumer hands it back to natives that expect the seed).
        # The seed is an EXPRESSION (holde-em passes `heHash32(...)` inline;
        # riptide passes a variable), the two out-parameters are names.
        m = _rxi(r'(sxSignKeypairFromSeed|sxKeyExchangeKeypairFromSeed)'
                     r'\s+(.+?)\s*,\s*(\w+)\s*,\s*(\w+)\s*$').match(line)
        if m:
            seed = str(LCS._disp(self.eval_expr(m.group(2), env))
                       ).encode("latin-1")
            if len(seed) != 32:
                raise Thrown("SodiumXT: the seed must be 32 bytes")
            if m.group(1).lower().startswith("sxsign"):
                pub = CSV.REF["ed25519_publickey"](seed)
            else:
                pub, _sk = CSV.REF["kx_seed_keypair"](seed)
            self.assign(m.group(3), pub.decode("latin-1"), env)
            self.assign(m.group(4), seed.decode("latin-1"), env)
            return i + 1

        # ---- statement-position handler calls, with THIS class's expression
        # parser. The base handles these too, but builds its own _Expr for
        # the arguments - which cannot see the engine expressions this file
        # adds, so `nxrInit the long id of me` would die on the argument.
        m = _rx(r'([A-Za-z_]\w*)\s*(.*)$').match(line)
        if m and m.group(1).lower() in self.handlers:
            args = []
            rest = m.group(2).strip()
            if rest:
                p = DemoExpr(self, env)
                p.s, p.i = rest, 0
                while True:
                    args.append(p.p_or())
                    p.ws()
                    if p.i < len(p.s) and p.s[p.i] == ",":
                        p.i += 1
                        continue
                    break
                if p.i < len(p.s):
                    raise SyntaxError("trailing input in call %r" % line)
            self.call(m.group(1), args)
            return i + 1

        # ---- wait (never legitimate on the paths this gate drives)
        if low.startswith("wait "):
            raise Thrown("wait: the boot model refuses blocking waits")

        try:
            return super()._exec_stmt(body, i, env)
        except SyntaxError as e:
            # A statement-shaped call to a handler that does not exist is a
            # CATCHABLE script error on the engine, and the capability
            # probes depend on that. Only convert clean call shapes; a
            # genuinely unmodeled construct stays a loud harness failure.
            # The array commands this model does not have (union, intersect,
            # combine, split in a form the branch above does not match) are
            # named here since 2026-09-24: before, `union tA with tB` inside
            # a try became a caught "can't find handler" and the rest of the
            # handler ran on an array nobody had merged.
            m = _rx(r'^([A-Za-z]\w*)(\s+.*)?$').match(line)
            if (m and "unsupported statement" in str(e)
                    and m.group(1).lower() not in self.handlers
                    and not _rxi(r'(if|else|end|repeat|switch|case|'
                                     r'default|break|try|catch|return|exit|'
                                     r'next|put|set|get|add|delete|create|'
                                     r'go|send|local|constant|global|throw|'
                                     r'pass|hide|show|lock|unlock|sort|'
                                     r'replace|multiply|subtract|divide|'
                                     r'wait|answer|ask|do|union|intersect|'
                                     r'combine|split)$').match(m.group(1))):
                raise Thrown("Handler: can't find handler: " + m.group(1))
            raise

    def _exec_switch(self, body, i, env):
        header = body[i].strip()
        m = _rxi(r'switch\s*(.*)$').match(header)
        subject_expr = m.group(1).strip()
        # collect to the matching `end switch`, counting nested switches
        depth, j, inner = 0, i + 1, []
        while j < len(body):
            s = body[j].strip().lower()
            if s.startswith("switch"):
                depth += 1
            elif _rx(r'^end\s+switch\b').match(s):
                if depth == 0:
                    break
                depth -= 1
            inner.append(body[j])
            j += 1
        else:
            raise SyntaxError("unterminated switch")
        after = j + 1
        subject = (self.eval_expr(subject_expr, env)
                   if subject_expr else None)
        # split the top level into (case-exprs, stmts) arms; nested blocks
        # keep their own case-free structure by depth tracking
        arms, cur_conds, cur_stmts, depth = [], [], [], 0
        for ln in inner:
            s = ln.strip()
            slow = s.lower()
            if _rx(r'^(if\b.*\bthen$|repeat\b|try\b|switch\b)').match(slow):
                depth += 1
            elif _rx(r'^end\s+(if|repeat|try|switch)\b').match(slow):
                depth -= 1
            if depth == 0 and slow.startswith("case "):
                if cur_stmts:
                    arms.append((cur_conds, cur_stmts))
                    cur_conds, cur_stmts = [], []
                cur_conds.append(s[5:].strip())
                continue
            if depth == 0 and slow == "default":
                if cur_stmts or cur_conds:
                    arms.append((cur_conds, cur_stmts))
                cur_conds, cur_stmts = [None], []
                continue
            cur_stmts.append(ln)
        if cur_conds or cur_stmts:
            arms.append((cur_conds, cur_stmts))
        # find the matching arm, then run with FALLTHROUGH until break
        start = None
        for idx, (conds, _stmts) in enumerate(arms):
            for c in conds:
                if c is None:
                    start = idx if start is None else start
                    continue
                v = self.eval_expr(c, env)
                if subject is None:
                    if self.truth(v):
                        start = idx
                        break
                elif _switch_matches(subject, v):
                    start = idx
                    break
            if start == idx:
                break
        if start is None:
            # no case matched and no default
            return after
        # Arms fall through until a `break` is RAISED (from any depth); an
        # `exit repeat` inside an arm belongs to the enclosing repeat and is
        # deliberately NOT caught here (it used to be, which turned an exit
        # from a loop into an exit from the switch alone).
        try:
            for _conds, stmts in arms[start:]:
                self._exec(stmts, env)
        except _Break:
            pass
        return after


def _reshift(m):
    """obj_prop_set matched `set the PROP of <OBJ> to ...` where _OBJ_RE's
    groups start at index 2; obj_prop_get / _objref expect them starting at
    index 3 (after adjective+prop). Reindex via a tiny shim object."""
    class Shim:
        def group(self, n):
            return m.group(n - 1)
    return Shim()


# ==========================================================================
# natives and profiles
# ==========================================================================

def install_engine_functions(world):
    """Engine FUNCTIONS the base does not model, for every stack this
    runner drives (promoted from nocloud's gate 2026-09-11, when holde-em
    became the second writer of most of them). `random(n)` is the engine's
    1..n draw over a SEEDED generator on the world, so a run is reproducible
    and a gate that reads it cannot flake; min/max take numbers or one
    comma list, as the engine does."""
    import random as _random
    from urllib.parse import unquote_to_bytes
    world.rng = _random.Random(20260911)

    def _s(a):
        return str(LCS._disp(a[0]))

    def _nums(a):
        if len(a) == 1 and not isinstance(a[0], (int, float)):
            return [LCS._n(x) for x in LCS._split_chunks(_s(a), LCS.ITEM_DELIMITER[0])]
        return [LCS._n(x) for x in a]

    def _codepoint_to_num(a):
        # one codepoint only: the engine throws on "e" & a combining accent,
        # one char of two codepoints (OBSERVED 2026-12-24, OXT-Beyond 0.2.9
        # on Linux). Until that day this answered the first one's number.
        text = _s(a)
        if len(text) > 1:
            raise Thrown("codepointToNum: %r is more than one codepoint" % text)
        return ord(text) if text else ""

    def _match_text(a):
        # matchText(text, pattern), the two-parameter form alone: the engine
        # writes captures into further parameters, which a function here
        # cannot, so those are refused. PCRE and Python's re agree on the
        # plain classes and anchors the corpus uses, and in both `$` also
        # stands before one last line break (OBSERVED on the engine the same
        # day: matchText("12" & return, "^[0-9]+$") is true).
        if len(a) != 2:
            raise RuntimeError("matchText with captures is not modelled")
        return re.search(str(LCS._disp(a[1])), _s(a)) is not None

    LCS.HASHES.update({
        "toupper": lambda a: _s(a).upper(),
        "tolower": lambda a: _s(a).lower(),
        # the engine's urlDecode turns '+' into a space as well as %xx, and
        # answers BYTES, one char each: "%C3%BC" is two chars, not one
        # (OBSERVED 2026-12-24, OXT-Beyond 0.2.9 on Linux). Until that day
        # this decoded UTF-8 as well, and hid that nocloud's file server
        # never found a name with an umlaut in it.
        "urldecode": lambda a: unquote_to_bytes(
            _s(a).replace("+", " ")).decode("latin-1"),
        "byteoffset": lambda a: str(LCS._disp(a[1])).find(_s(a)) + 1,
        "min": lambda a: LCS._exact(min(_nums(a))),
        "max": lambda a: LCS._exact(max(_nums(a))),
        "abs": lambda a: LCS._exact(abs(LCS._n(a[0]))),
        "numtocodepoint": lambda a: chr(int(LCS._n(a[0]))),
        "codepointtonum": _codepoint_to_num,
        "matchtext": _match_text,
        "random": lambda a: world.rng.randint(1, max(1, int(LCS._n(a[0])))),
        # round(x[, digits]) - half AWAY from zero, like `the round of`
        "round": lambda a: _round_away(LCS._n(a[0]),
                                       int(LCS._n(a[1])) if len(a) > 1 else 0),
        # baseConvert(n, from, to): the engine answers hex digits UPPERCASE
        "baseconvert": lambda a: _base_convert(_s(a), int(LCS._n(a[1])),
                                               int(LCS._n(a[2]))),
    })


def _round_away(x, digits):
    scale = 10 ** digits
    y = x * scale
    r = math.floor(y + 0.5) if y >= 0 else math.ceil(y - 0.5)
    return LCS._exact(int(r)) if digits == 0 else r / scale


_BASE_DIGITS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def _base_convert(text, base_from, base_to):
    """baseConvert as the engine's SOURCE writes it (DOCUMENTED, read
    2026-09-26 from livecode develop-9.6; never run here):
    engine/src/exec-math.cpp's MCMathEvalBaseConvert refuses a base outside
    2..36, and libfoundation/src/foundation-math.cpp's MCMathConvertToBase10
    reads the source text: EMPTY is an error, one leading `+` or `-`, then
    every character (uppercased) a digit or letter below the source base,
    anything else - a space, `0x`, `_` - an error, into a uint32_t
    accumulator; MCMathConvertFromBase10 writes the digits, uppercase, a `-`
    before them for a negative source ("-0" included). Each error is a
    LegacyThrow (EE_BASECONVERT_BADSOURCEBASE, _BADDESTBASE, _CANTCONVERT):
    a SCRIPT error, which a script `try` catches, so each is a Thrown here.
    Until 2026-09-26 this read the text with Python's int(text.strip(),
    base): empty text raised a ValueError past every script `try` (a
    holde-em mutant met it), and edge spaces, "0x" and "1_0" were READ where
    the engine throws. The accumulator wraps silently past 2^32 - 1 on the
    engine; that is REFUSED (Imprecise, the 2^53 stop's class: not a
    Thrown, so no script `try` eats it) rather than emulated, because no
    run has shown the wrap and nothing in the tree converts past 32 bits."""
    if not 2 <= base_from <= 36:
        raise Thrown("baseConvert: source base %d is not between 2 and 36 "
                     "(EE_BASECONVERT_BADSOURCEBASE)" % base_from)
    if not 2 <= base_to <= 36:
        raise Thrown("baseConvert: destination base %d is not between 2 and "
                     "36 (EE_BASECONVERT_BADDESTBASE)" % base_to)
    src = str(text)
    cant = Thrown("baseConvert: %r is not a number in base %d "
                  "(EE_BASECONVERT_CANTCONVERT)" % (src, base_from))
    if src == "":
        raise cant
    neg = src[0] == "-"
    value = 0
    for ch in src[1:] if src[0] in "+-" else src:
        up = ch.upper() if ch.isascii() else ch
        if "0" <= up <= "9" and ord(up) - 48 < base_from:
            digit = ord(up) - 48
        elif "A" <= up < chr(ord("A") + base_from - 10):
            digit = ord(up) - 55
        else:
            raise cant
        value = value * base_from + digit
        if value > 0xFFFFFFFF:
            raise LCS.Imprecise(
                "baseConvert(%r, %d, %d): the engine reads the source into "
                "a uint32_t (libfoundation's MCMathConvertToBase10) and "
                "WRAPS past 4294967295 without an error, so on OXT this "
                "answers a different number (the engine source, DOCUMENTED; "
                "refused like the 2^53 stop). Convert 32 bits or fewer at a "
                "time." % (src, base_from, base_to))
    if neg and value == 0:
        return "-0"
    if base_to == 10:
        return LCS._exact(-value if neg else value)
    out = ""
    while True:
        out = _BASE_DIGITS[value % base_to] + out
        value //= base_to
        if not value:
            break
    return ("-" if neg else "") + out


def install_common(world):
    CSV.install_pure_natives()
    install_engine_functions(world)
    import hashlib

    def to_str(b):
        return b.decode("latin-1")

    def to_bytes(s):
        return str(s).encode("latin-1")

    LCS.HASHES.update({
        "specialfolderpath":
            lambda a: world.special_folder(LCS._disp(a[0])),
        "sxsha3_256":
            lambda a: to_str(hashlib.sha3_256(to_bytes(a[0])).digest()),
        "sha1digest":
            lambda a: to_str(hashlib.sha1(to_bytes(a[0])).digest()),
        "sxpwhash":
            lambda a: to_str(hashlib.blake2b(
                to_bytes(a[0]) + to_bytes(a[1]), digest_size=int(LCS._n(a[2]))
            ).digest()),
        "sxpwmeminteractive": lambda a: 33554432,
    })


ABSENT = "the extension is not installed on this modeled machine"


def install_profile(profile):
    """MIN = a SodiumXT-only machine (CoinXT absent, so the Nostr rail and
    the coin-backed SHA3 fallback are both off; sxSha3_256 still serves).
    FULL = every extension present but INERT - version probes answer,
    nothing else is modeled, so any deeper call is a loud failure instead
    of a silent fake success."""
    for name in ("btlasterror", "oxversion", "dclibraryversion",
                 "enlibraryversion", "cxsha3_256len", "btstartsession"):
        LCS.HASHES.pop(name, None)
    if profile == "FULL":
        if not CSV.install_coin_natives():
            # FULL means every extension present. Without the committed
            # CoinXT the Nostr checks below fail on an empty npub, which
            # reads like an app defect; name the real cause first, in the
            # vector gate's own words (the sibling to clone, the overrides).
            print("check-demo-boot: " +
                  CSV.sibling_missing("coinxt", CSV.COIN_SO))
        LCS.HASHES.update({
            "btlasterror": lambda a: "",
            "oxversion": lambda a: "OnionXT 1.0",
            "dclibraryversion": lambda a: "0.24.5",
            "enlibraryversion": lambda a: "1.3.18",
            "cxsha3_256len": lambda a: 32,
        })
    else:
        for name in list(LCS.HASHES):
            if name.startswith("cx"):
                del LCS.HASHES[name]


# ==========================================================================
# the checks
# ==========================================================================

class Checker:
    def __init__(self, terse):
        self.terse = terse
        self.n = 0
        self.failed = 0

    def note(self, text):
        if not self.terse:
            print("-- %s" % text)

    def info(self, text):
        print("  info %s" % text)

    def ck(self, label, ok, detail=""):
        self.n += 1
        if ok:
            if not self.terse:
                print("  ok   %s" % label)
        else:
            self.failed += 1
            # str(): a detail is whatever the caller had to hand, and a
            # tuple or a list here used to raise INSIDE the report of a
            # failing check - so the one thing that had gone wrong was
            # replaced by a traceback about printing it. Found by coinxt's
            # Core block, 2026-09-04.
            print("  FAIL %s%s" % (label, ("\n       " + str(detail)) if detail
                                   else ""))


_CONST_LIT = re.compile(r'^(?:"[^"]*"|[-+]?\d+(?:\.\d+)?|true|false|empty)$',
                        re.I)


def _refuse_nonliteral_constants(src, fail):
    """The ENGINE's rule, applied before parsing: a constant takes a
    LITERAL, and one expression value kills the whole one-unit compile.
    The interpreter underneath is LOOSER - it happily evaluates the
    expression - so without this the boot gate would greenlight the exact
    2026-08-29 compile-killer. Mirrors the family checker's rule 22
    (string-aware comma split and all), because a boot gate that models
    compilation must refuse what the compiler refuses."""
    for lineno, line in enumerate(src.split("\n"), 1):
        code = line.split("--", 1)[0]
        m = _rx(r'^\s*constant\s+(.+)$').match(code)
        if not m:
            continue
        parts, buf, instr = [], "", False
        for ch in m.group(1):
            if ch == '"':
                instr = not instr
                buf += ch
            elif ch == "," and not instr:
                parts.append(buf)
                buf = ""
            else:
                buf += ch
        parts.append(buf)
        for part in parts:
            part = part.strip()
            if "=" not in part:
                continue
            name, _, value = part.partition("=")
            if not _CONST_LIT.match(value.strip()):
                fail("line %d: constant `%s` has a non-literal value %r - "
                     "the engine refuses to COMPILE this, and a "
                     ".livecodescript is one unit, so the whole stack goes "
                     "dark" % (lineno, name.strip(), value.strip()[:60]))


def build_source(path, fail):
    with open(path, "r", encoding="utf-8") as fh:
        src = fh.read()
    src = re.sub(r'^script\s+"[^"]*"[^\n]*\n', '', src, count=1)
    _refuse_nonliteral_constants(src, fail)
    if re.search(r'^\s*if .+ then .+ else ', src, re.M):
        fail("a one-line `if ... then ... else ...` appeared; the one-line "
             "rewrite would drop its else branch")
    hits = dict((name, 0) for name, _w, _f in CSV.REWRITES)
    out = []
    for line in src.split("\n"):
        for name, _w, fn in CSV.REWRITES:
            new = fn(line)
            if new != line:
                hits[name] += 1
                line = new
        out.append(line)
    for name, why, _f in CSV.REWRITES:
        if hits[name] == 0:
            fail("the shared rewrite %r matched nothing (%s) - it has gone "
                 "stale against this file" % (name, why))
    return "\n".join(out), hits


def _bool(v):
    """The modeled `enabled` value as a Python bool, or None when unset."""
    if isinstance(v, bool):
        return v
    if str(v).lower() in ("true", "false"):
        return str(v).lower() == "true"
    return None


def expected_cards(src):
    """The named cards the source itself builds - self-deriving, so a new
    card enters the expectation the day its builder lands."""
    return sorted(set(re.findall(
        r'set the name of this card to "(\w+)"', src)))


def boot(c, path, profile, drive=True):
    sandbox = tempfile.mkdtemp(prefix="riptide-boot-")
    world = World(sandbox)
    failures_before = c.failed

    def fail(msg):
        print("check-demo-boot: %s" % msg)
        sys.exit(1)

    try:
        src, _hits = build_source(path, fail)
        try:
            ip = DemoInterp(src, world)
        except Exception as exc:                        # noqa: BLE001
            c.ck("[%s] the stack script parses" % profile, False,
                 "%s: %s" % (type(exc).__name__, exc))
            return
        c.ck("[%s] the stack script parses (%d handlers)"
             % (profile, len(ip.handlers)), True)

        install_common(world)
        install_profile(profile)

        # ---- THE BOOT
        try:
            ip.call("openStack", [])
            c.ck("[%s] openStack ran to completion" % profile, True)
        except Exception as exc:                        # noqa: BLE001
            c.ck("[%s] openStack ran to completion" % profile, False,
                 "%s: %s" % (type(exc).__name__, exc))
            return

        cards = expected_cards(src)
        have = sorted(cd.name for cd in world.cards if cd.name in cards)
        c.ck("[%s] every named card was built (%s)"
             % (profile, ",".join(cards)), have == cards,
             "built: %s" % ",".join(have))
        # since the social UI (2026-10-21) a locked boot lands on the
        # welcome card: create or unlock is the only thing a locked app does
        welcome = world.card_named("raWelcome")
        c.ck("[%s] the boot lands on the welcome card" % profile,
             welcome is not None and world.cur == world.cards.index(welcome),
             "on %s" % world.current().name)
        c.ck("[%s] the screen lock is balanced" % profile,
             world.locked == 0, "depth %d" % world.locked)

        # every control the demo's own registry names exists SOMEWHERE
        # (the world-level check; current-card resolution is a separate,
        # unsettled engine question - see the header)
        reg = str(ip.constants.get("kRaScControls", ""))
        missing = [n for n in reg.split(",")
                   if n and world.anywhere(n) is None]
        c.ck("[%s] all %d registered controls exist in the built world"
             % (profile, len(reg.split(","))), not missing,
             "missing: %s" % ",".join(missing[:8]))

        status = world.anywhere("uiStatus")
        c.ck("[%s] the status line says something" % profile,
             status is not None and status.content != "",
             repr(status.content if status else None))

        # ---- the queued self-check tick (and anything else armed at boot)
        try:
            delivered = ip.deliver_sends()
            c.ck("[%s] queued boot messages deliver (%s)"
                 % (profile, ",".join(delivered) or "none"), True)
        except Exception as exc:                        # noqa: BLE001
            c.ck("[%s] queued boot messages deliver" % profile, False,
                 "%s: %s" % (type(exc).__name__, exc))

        # The boot self-check must be GREEN in the model. This was an info
        # line until 2026-08-29, when a real engine run showed the check's
        # own cross-card defect (engine notes 5.6) as the one red line on a
        # working app: scMissing walks every card now, so a modeled failure
        # here is a real regression, not an open question.
        sc_failed = ip.globals.get("sscfailed", "")
        sc_passed = ip.globals.get("sscpassed", "")
        c.ck("[%s] the boot self-check reports zero failures (%s passed)"
             % (profile, sc_passed), str(sc_failed) == "0",
             "%s failed" % sc_failed)

        if not drive:
            return

        # ---- the identity gate starts LOCKED (affordance: a fresh boot's
        # seed-needing buttons are disabled, not click-to-refuse)
        post = world.anywhere("raPost")
        c.ck("[%s] identity-gated buttons start disabled" % profile,
             post is not None and _bool(post.props.get("enabled")) is False,
             repr(post.props.get("enabled") if post else None))

        # ---- the upgrade path: a stack stamped with an OLDER uUiVersion
        # sheds retired furniture and rebuilds clean. Planted: a legacy
        # raGo* hub button, exactly what a pre-v11 stack would carry.
        world.cards[0].controls.append(Control("button", "raGoDm"))
        world.stack_props["uuiversion"] = "ra-ui-720p-10"
        try:
            ip.call("raBuild", [])
            gone = world.anywhere("raGoDm") is None
            still = [n for n in reg.split(",")
                     if n and world.anywhere(n) is None]
            c.ck("[%s] a version-bump rebuild sheds retired controls and "
                 "rebuilds every registered one" % profile,
                 gone and not still and world.locked == 0 and world.cur == 0,
                 "raGoDm gone=%s missing=%s locked=%d cur=%d"
                 % (gone, ",".join(still[:5]), world.locked, world.cur))
        except Exception as exc:                        # noqa: BLE001
            c.ck("[%s] a version-bump rebuild sheds retired controls"
                 % profile, False, "%s: %s" % (type(exc).__name__, exc))

        # ---- drive the navigation clicks (every raNav* tab, on every card)
        for card in list(world.cards):
            for ctl in list(card.controls):
                if ctl.ctype == "button" and ctl.name.startswith("raNav"):
                    world.target = ("button", ctl.name)
                    try:
                        ip.call("mouseUp", [])
                    except Exception as exc:            # noqa: BLE001
                        c.ck("[%s] click %s navigates"
                             % (profile, ctl.name), False,
                             "%s: %s" % (type(exc).__name__, exc))
                        world.target = None
                        break
            else:
                continue
            break
        else:
            c.ck("[%s] every navigation button clicks without error"
                 % profile, True)
        world.target = None
        world.go_to("1")

        # ---- a full identity session: create, lock, close
        keyfield = world.anywhere("raKeyFile")
        passfield = world.anywhere("raPassphrase")
        if keyfield is not None and passfield is not None:
            keyfield.content = os.path.join(sandbox, "id.riptkey")
            passfield.content = "boot-harness-passphrase"
            try:
                ip.call("raCreate", [])
                created = os.path.isfile(keyfield.content)
                c.ck("[%s] raCreate seals a key file and survives its "
                     "degraded paths" % profile, created,
                     world.anywhere("raIdOut").content[-200:])
                c.ck("[%s] creating an identity enables the gated buttons"
                     % profile,
                     _bool(world.anywhere("raPost").props.get("enabled"))
                     is True,
                     repr(world.anywhere("raPost").props.get("enabled")))
            except Exception as exc:                    # noqa: BLE001
                c.ck("[%s] raCreate runs" % profile, False,
                     "%s: %s" % (type(exc).__name__, exc))
            ip.deliver_sends()
            drive_nostr(c, ip, world, profile)
            drive_lan_keys(c, ip, world, profile)
            drive_seq_order(c, ip, world, profile)
            drive_draft_change(c, ip, world, profile)
            drive_inbox_match(c, ip, world, profile)
            drive_profile_line(c, ip, world, profile)
            drive_social(c, ip, world, profile)
            try:
                ip.call("raLock", [])
                c.ck("[%s] raLock tears down cleanly" % profile, True)
            except Exception as exc:                    # noqa: BLE001
                c.ck("[%s] raLock tears down cleanly" % profile, False,
                     "%s: %s" % (type(exc).__name__, exc))
        try:
            ip.call("closeStack", [])
            c.ck("[%s] closeStack tears down cleanly" % profile, True)
        except Exception as exc:                        # noqa: BLE001
            c.ck("[%s] closeStack tears down cleanly" % profile, False,
                 "%s: %s" % (type(exc).__name__, exc))

        if c.failed == failures_before:
            c.note("[%s] boot green" % profile)
    finally:
        shutil.rmtree(sandbox, ignore_errors=True)


def drive_nostr(c, ip, world, profile):
    """Exercise the phase-8 card the way a person would, offline: identity,
    a follow, a post with no relay open, the bridge, the sealed app-state
    round trip, and the clipboard copy. Skipped quietly on a build that has
    no Nostr card (the pre-phase-8 app), so the gate holds for both."""
    if world.card_named("raNostr") is None:
        return
    npub_field = world.anywhere("raNxNpub")

    if profile == "MIN":
        # CoinXT absent: the rail must disable itself and NOTHING else -
        # the raCreate/raLock/closeStack checks around this are the proof
        # of "nothing else", and this is the proof of "itself".
        try:
            world.target = ("button", "raNxFollowBtn")
            ip.call("mouseUp", [])
            world.target = None
            status = world.anywhere("raNxStatus")
            c.ck("[MIN] without CoinXT the Nostr card refuses with the "
                 "install line", "coinxt" in status.content.lower(),
                 repr(status.content[:120]))
            c.ck("[MIN] and the npub field stays empty",
                 npub_field.content == "")
        except Exception as exc:                        # noqa: BLE001
            c.ck("[MIN] without CoinXT the Nostr card refuses cleanly",
                 False, "%s: %s" % (type(exc).__name__, exc))
        return

    # FULL: real libsecp256k1 under the natives, so this is a genuine
    # derivation driven through the app's own click paths.
    c.ck("[FULL] unlocking derived a real npub into the card",
         npub_field.content.startswith("npub1"),
         repr(npub_field.content[:40]))
    try:
        ip.call("raNxCopyNpub", [])
        c.ck("[FULL] Copy puts the npub on the clipboard",
             world.clipboard.get("text", "") == npub_field.content)
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] Copy puts the npub on the clipboard", False,
             "%s: %s" % (type(exc).__name__, exc))

    # follow a foreign key (the oracle's, so it is valid), by the click path
    other = CSV.REF["nostr_npub"](CSV.REF["nostr_pubkey"](b"\x43" * 32))
    world.anywhere("raNxFollowTo").content = other
    try:
        world.target = ("button", "raNxFollowBtn")
        ip.call("mouseUp", [])
        world.target = None
        follows = world.anywhere("raNxFollows")
        c.ck("[FULL] a pasted npub becomes a follow",
             "..." in follows.content and follows.content != "",
             repr(follows.content[:80]))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] a pasted npub becomes a follow", False,
             "%s: %s" % (type(exc).__name__, exc))

    # post with no relay open: signed, and honestly NOT sent
    world.anywhere("raNxCompose").content = "boot-harness note"
    try:
        ip.call("raNxPost", [])
        status = world.anywhere("raNxStatus")
        c.ck("[FULL] a post with no relay open says NOT sent",
             "not sent" in status.content.lower(),
             repr(status.content[:120]))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] a post with no relay open says NOT sent", False,
             "%s: %s" % (type(exc).__name__, exc))

    # the bridge: built and self-verifying even with no session and no relay
    try:
        ip.call("raNxBridge", [])
        bridge = ip.globals.get("snxpendingbridge", "")
        ok = bridge != "" and ip.call("rsVerifyBridge",
                                      [bridge, "", ""]) != ""
        c.ck("[FULL] the bridge the app built verifies under both keys", ok)
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] the bridge the app built verifies under both keys",
             False, "%s: %s" % (type(exc).__name__, exc))

    # the sealed app-state round trip, through the app's own save/load
    try:
        ip.call("raAppSave", [])
        follows_before = dict(ip.globals.get("sappfollows", {}))
        ip.globals["sappfollows"] = {}
        ip.call("raAppLoad", [])
        follows_after = ip.globals.get("sappfollows", {})
        c.ck("[FULL] follows survive the sealed save/load round trip",
             follows_before != {} and follows_after == follows_before,
             "before %d after %d" % (len(follows_before),
                                     len(follows_after)))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] follows survive the sealed save/load round trip",
             False, "%s: %s" % (type(exc).__name__, exc))

    # The READER WATERMARKS across the same round trip (2026-09-08). This is
    # the check that would have caught the bug it was written for: raAppSave
    # had emitted `headseq` since it was written and raAppLoad's switch had no
    # case for it, so our own head sequence was persisted every save and read
    # back never. A write with no reader is invisible to every other gate in
    # this tree - it is not a parse error, not a name the checker can miss, and
    # not a vector anything pins - so it can only be caught by round-tripping
    # the value and looking. rsIngestHead's rollback gate is only as good as
    # these surviving a restart: at 0 every launch would accept the oldest head
    # a DHT node still holds.
    try:
        handle = "ab" * 32
        ip.globals["sheadseen"] = {handle: 42}
        ip.globals["sseq"] = 7
        ip.call("raAppSave", [])
        ip.globals["sheadseen"] = {}
        ip.globals["sseq"] = ""
        ip.call("raAppLoad", [])
        seen = ip.globals.get("sheadseen", {})
        seq = ip.globals.get("sseq", "")
        c.ck("[FULL] the reader watermarks survive the save/load round trip",
             seen.get(handle) in (42, "42"),
             "got %r" % (seen,))
        c.ck("[FULL] our own head seq survives it too (headseq had no reader)",
             str(seq) == "7", "got %r" % (seq,))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] the reader watermarks survive the save/load round trip",
             False, "%s: %s" % (type(exc).__name__, exc))

    # Surviving a round trip is not the same as REACHING one. raAppSave only
    # runs when sAppDirty is "true" (the debounced tick and raNxTeardown both
    # gate on it), so a session that accepts a head and changes nothing else
    # would quit with the new watermark still in memory - and the next launch
    # would start from 0 and accept the same stale head again. Reported by
    # review on PR #132; the round-trip check above could not see it, because
    # it calls raAppSave directly.
    try:
        # NOTE the signature: this file's ck() is (label, OK_BOOLEAN, detail),
        # not the (label, got, want) that riptide's check-script-vectors.py
        # uses. Passing got/want here makes every non-empty "got" truthy and
        # the check pass vacuously - which is exactly what the first draft of
        # these two lines did.
        ip.globals["sappdirty"] = ""
        ip.call("raHeadAccepted", ["cd" * 32, 9])
        got_new = str(ip.globals.get("sappdirty", ""))
        c.ck("[FULL] accepting a newer head marks the app state dirty",
             got_new == "true", "sAppDirty = %r" % (got_new,))
        ip.globals["sappdirty"] = ""
        ip.call("raHeadAccepted", ["cd" * 32, 4])
        got_stale = str(ip.globals.get("sappdirty", ""))
        c.ck("[FULL] a STALE head does not mark it dirty (no pointless save)",
             got_stale == "", "sAppDirty = %r" % (got_stale,))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[FULL] accepting a newer head marks the app state dirty",
             False, "%s: %s" % (type(exc).__name__, exc))


def _fold_distinct(keys):
    """True when no two of these array keys are ONE element on the engine.
    Engine note 2.7 (root docs/OXT-ENGINE-NOTES.md, OBSERVED 2026-09-15):
    array keys fold case while `the caseSensitive` is false. This model's
    arrays are Python dicts, which do not fold, so asking the MODEL whether
    two keys collided answers "no" for the very keys the engine merges;
    asking the key SET the script produced is what sees it here."""
    keys = [str(k) for k in keys]
    return len(set(k.lower() for k in keys)) == len(keys)


def drive_lan_keys(c, ip, world, profile):
    """C6's per-device keying under the engine's array-key fold (fixed
    2026-09-24; riptide/CLAUDE.md, the decision after C6).

    WHY THIS EXISTS. raLanSyncReceive keeps per-DEVICE state (the draft
    seq, the draft, the presence tick, the handoff seq; riptide/CLAUDE.md
    decision C6), and it keyed those arrays by the device NAME STRING. The
    engine folds case on array keys, so devices "Phone" and "phone" - two
    devices on the wire, where a name is compared by its bytes - shared one
    slot, and since each device seeds its counter from its own clock, the
    lower one was dropped by the replay guard's deliberately SILENT exit.
    The demo now keys by raLanDevKey (the name's lowercase hex). A plain
    "both drafts applied" check cannot see the old defect in this model
    (dicts do not fold), so there are two halves: the drafts must both
    APPLY (what the engine, or a folding model, breaks), and every
    per-device array's key SET must stay distinct under the fold (what this
    model sees today). test-demo-boot.py seeds the old keying back in and
    requires this drive to fire.

    It drives the receive handler directly with records the SHIPPED
    library signs under the unlocked master: admission and enet are not
    what is under test (they need two engines). A joiner's view - one
    admitted peer that every device's record arrives over, the C6 shape -
    and not the server, so nothing is relayed onward (enSend is not
    modelled). Everything it sets is restored before raLock runs."""
    seed = ip.globals.get("smasterseed", "")
    if not seed:
        c.ck("[%s] LAN keys: an unlocked master to sign the records with"
             % profile, False, "sMasterSeed is empty after raCreate")
        return
    peer = "7"
    per_device = ("slanpeerseq", "slanpeerdraft", "slanpeertick",
                  "slanpeertyping", "slanpeerseen", "slanpeerlabel",
                  "slanpeermediaseq")
    saved = dict((k, ip.globals.get(k, "")) for k in
                 ("slandevices", "slanhost", "slanisserver"))

    def signed(builder, *args):
        out = ip.call(builder, list(args) + [seed])
        if not out:
            raise RuntimeError("%s refused: %s"
                               % (builder, ip.call("rsLastError", [])))
        return out

    def receive(kind, record):
        ip.call("raLanSyncReceive", [peer, kind, record])

    def content(name):
        # the two LAN painters write `set the text of field ...`, which this
        # model keeps as the `text` PROPERTY (a `put ... into field` is the
        # control's content) - read what the painters wrote
        ctl = world.anywhere(name)
        if ctl is None:
            return ""
        return str(ctl.props.get("text", ctl.content))

    try:
        ip.globals["slandevices"] = {peer: "hub"}
        ip.globals["slanhost"] = 1          # any non-empty handle: rows paint
        ip.globals["slanisserver"] = ""
        ip.call("raLanSyncReset", [])

        # The UPPER-case device holds the HIGHER counter, so under a folded
        # key the lower-case device's first draft is the one the silent
        # replay path would swallow.
        receive("D", signed("rsLanBuildDraft", "Phone", 1000,
                            "draft typed on Phone"))
        receive("D", signed("rsLanBuildDraft", "phone", 900,
                            "draft typed on phone"))
        text = content("raLanDrafts")
        c.ck("[%s] LAN: two devices whose names differ only by case each "
             "get their draft applied and labelled" % profile,
             "-- Phone (seq 1000) --" in text
             and "draft typed on Phone" in text
             and "-- phone (seq 900) --" in text
             and "draft typed on phone" in text, repr(text[:300]))

        # and the replay guard still holds, per device: a stale seq for one,
        # an equal seq for the other
        receive("D", signed("rsLanBuildDraft", "phone", 899,
                            "a STALE phone draft"))
        receive("D", signed("rsLanBuildDraft", "Phone", 1000,
                            "a REPLAYED Phone seq"))
        text = content("raLanDrafts")
        c.ck("[%s] LAN: the replay guard still refuses a stale or equal seq "
             "for that device" % profile,
             "STALE" not in text and "REPLAYED" not in text,
             repr(text[:300]))

        # presence (the lower tick again on the lower-case device) paints a
        # row per device; the handoff keeps a replay counter per device
        receive("P", signed("rsLanBuildPresence", "Phone", "true", 50))
        receive("P", signed("rsLanBuildPresence", "phone", "false", 40))
        rows = content("raLanDevices").split("\n")
        c.ck("[%s] LAN: the Devices panel paints a row for each "
             "case-variant device" % profile,
             any(r.startswith("Phone  [typing]") for r in rows)
             and any(r == "phone" for r in rows), repr(rows))
        receive("M", signed("rsLanBuildHandoff", "Phone", 10, "ab" * 20,
                            "a.mp4", 1000))
        receive("M", signed("rsLanBuildHandoff", "phone", 5, "cd" * 20,
                            "b.mp4", 2000))
        c.ck("[%s] LAN: a media offer from each case-variant device is "
             "applied" % profile,
             str(ip.globals.get("slanmediafrom", "")) == "phone"
             and str(ip.globals.get("slanmediahash", "")) == "cd" * 20,
             "from %r hash %r" % (ip.globals.get("slanmediafrom"),
                                  ip.globals.get("slanmediahash")))

        bad = []
        for name in per_device:
            arr = ip.globals.get(name, "")
            if isinstance(arr, dict) and not _fold_distinct(arr):
                bad.append("%s %r" % (name, sorted(arr)))
        links = ip.globals.get("slanpeernames", "")
        if isinstance(links, dict):
            for link, arr in links.items():
                if isinstance(arr, dict) and not _fold_distinct(arr):
                    bad.append("slanpeernames[%s] %r" % (link, sorted(arr)))
        seqs = ip.globals.get("slanpeerseq", "")
        c.ck("[%s] LAN: every per-device array keeps the two devices apart "
             "under the engine's case fold (engine note 2.7)" % profile,
             not bad and isinstance(seqs, dict) and len(seqs) == 2,
             "; ".join(bad) or repr(seqs))

        # the disconnect half drops what the link fed us: both devices
        ip.call("raLanDropPeerNames", [peer])
        ip.call("raLanPaintDrafts", [])
        left = [n for n in per_device
                if isinstance(ip.globals.get(n), dict) and ip.globals.get(n)]
        c.ck("[%s] LAN: a disconnect drops both case-variant devices' state"
             % profile,
             not left and content("raLanDrafts").startswith("No drafts"),
             "left: %s; drafts %r" % (", ".join(left),
                                     content("raLanDrafts")[:80]))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[%s] LAN: case-variant device names key apart" % profile,
             False, "%s: %s" % (type(exc).__name__, exc))
    finally:
        for k, v in saved.items():
            ip.globals[k] = v
        try:
            ip.call("raLanSyncReset", [])
        except Exception:                               # noqa: BLE001
            pass


def drive_seq_order(c, ip, world, profile):
    """The demo's OWN wire-integer orderings near 2^53, under the ENGINE'S
    comparison rule (riptide/CLAUDE.md trap 9; 2026-09-25).

    WHY THIS EXISTS. The engine calls two numbers equal when they differ by
    less than 10 DBL_EPSILON of the smaller (suite engine note 2.10), so
    integers one apart compare EQUAL from about 4.5e14. The demo's LAN
    replay guards were `tRec["seq"] <= tLast` and `tRec["tick"] <= tLast`,
    its feed-state MAX `tRec["feedSeq"] > sSeq`, its head watermarks
    `pSeq > tSeen` and `tSeen > tFloor`: near 2^53 each read a newer value
    as "not newer". The guards' refusal is SILENT by design, so a dropped
    record said nothing, and this model's own comparisons were IEEE, so the
    boot saw nothing either (since 2026-09-25 the plain interpreter REFUSES
    such a pair instead, the base's Indistinct; this drive answers under the
    engine's rule, whose operands the refusal leaves to the model, so it
    still sees a wrong ANSWER, not a stop). They all order through the library's
    rsSeqCompare now (the demo's raLanIsNewer for the three replay guards).

    It drives them the way drive_lan_keys drives the keying: the receive
    handler directly, with records the SHIPPED library signs under the
    unlocked master (built under IEEE, before the model is switched on;
    the builders are check-script-vectors' tier 1d), then the watermark
    handlers. Every call that decides runs under the engine's rule from
    check-script-vectors (CSV.ENGINE_MODELS[0]), and the hook must reach a
    comparison site. test-demo-boot.py seeds the old `<=` guard back and
    requires this drive to fire. Everything it sets is restored."""
    seed = ip.globals.get("smasterseed", "")
    if not seed:
        c.ck("[%s] seq order: an unlocked master to sign the records with"
             % profile, False, "sMasterSeed is empty after raCreate")
        return
    t53 = 2 ** 53
    peer = "7"
    engine_name, engine_rule = CSV.ENGINE_MODELS[0]
    saved = dict((k, ip.globals.get(k, "")) for k in
                 ("slandevices", "slanhost", "slanisserver", "sseq",
                  "slanfeedlast", "sheadseen", "sappdirty", "slanname",
                  "slanpresenceat", "slanseq", "slantick", "slandraftlast",
                  "slandraftseen", "slandraftnextok", "slantypinguntil"))

    def signed(builder, *args):
        out = ip.call(builder, list(args) + [seed])
        if not out:
            raise RuntimeError("%s refused: %s"
                               % (builder, ip.call("rsLastError", [])))
        return out

    def receive(kind, record):
        ip.call("raLanSyncReceive", [peer, kind, record])

    def slot(name, key):
        arr = ip.globals.get(name, "")
        return (str(LCS._disp(LCS._arr_get(arr, key)))
                if isinstance(arr, dict) else "")

    try:
        ip.globals["slandevices"] = {peer: "hub"}
        ip.globals["slanhost"] = 1
        ip.globals["slanisserver"] = ""
        ip.call("raLanSyncReset", [])
        dev = str(ip.call("raLanDevKey", ["Tablet"]))
        recs = {
            "d1": signed("rsLanBuildDraft", "Tablet", t53 - 2, "draft A"),
            "d2": signed("rsLanBuildDraft", "Tablet", t53 - 1, "draft B"),
            "d0": signed("rsLanBuildDraft", "Tablet", t53 - 2, "STALE"),
            "p1": signed("rsLanBuildPresence", "Tablet", "true", t53 - 2),
            "p2": signed("rsLanBuildPresence", "Tablet", "false", t53 - 1),
            "m1": signed("rsLanBuildHandoff", "Tablet", t53 - 2, "ab" * 20,
                         "a.mp4", 1000),
            "m2": signed("rsLanBuildHandoff", "Tablet", t53 - 1, "cd" * 20,
                         "b.mp4", 2000),
            "f1": signed("rsLanBuildFeedState", "Tablet", t53 - 1, "", 0),
        }
        got = {}
        handle, other = "ab" * 32, "cd" * 32
        with CSV.engine_model(engine_rule) as hook:
            receive("D", recs["d1"])
            receive("D", recs["d2"])
            got["draft"] = [slot("slanpeerseq", dev),
                            slot("slanpeerdraft", dev)]
            receive("D", recs["d0"])
            got["stale"] = slot("slanpeerdraft", dev)
            receive("P", recs["p1"])
            receive("P", recs["p2"])
            got["tick"] = slot("slanpeertick", dev)
            receive("M", recs["m1"])
            receive("M", recs["m2"])
            got["media"] = str(ip.globals.get("slanmediahash", ""))
            ip.globals["sseq"] = t53 - 2
            receive("F", recs["f1"])
            got["feed"] = str(LCS._disp(ip.globals.get("sseq", "")))
            ip.globals["sheadseen"] = {}
            ip.globals["sappdirty"] = ""
            ip.call("raHeadAccepted", [handle, t53 - 2])
            ip.call("raHeadAccepted", [handle, t53 - 1])
            got["seen"] = [slot("sheadseen", handle),
                           str(ip.globals.get("sappdirty", ""))]
            ip.call("raHeadAccepted", [other, t53 - 2])
            got["wm"] = [str(LCS._disp(ip.call("raHeadWatermark",
                                               [handle, t53 - 2]))),
                         str(LCS._disp(ip.call("raHeadWatermark",
                                               [other, t53 - 1])))]
            # the feed claim's change detection, on the SEND side: one tick
            # with nothing else due (the draft is what was last sent, the
            # presence cadence far off), and a seq one above the last one
            # broadcast. A detected change rebuilds the record and records
            # it as sent; enSend itself sits in the demo's try.
            ip.globals["slanname"] = "Tablet"
            ip.globals["slanpresenceat"] = world.ms + 10 ** 9
            ip.globals["slanfeedlast"] = t53 - 2
            ip.globals["sseq"] = t53 - 1
            ip.call("raLanSyncTick", [])
            got["claim"] = str(LCS._disp(ip.globals.get("slanfeedlast", "")))
        c.ck("[%s] seq order: a draft one seq newer near 2^53 is APPLIED "
             "under %s" % (profile, engine_name),
             got["draft"] == [str(t53 - 1), "draft B"], repr(got["draft"]))
        c.ck("[%s] seq order: a replayed older draft is still dropped"
             % profile, got["stale"] == "draft B", repr(got["stale"]))
        c.ck("[%s] seq order: a presence tick one newer is applied"
             % profile, got["tick"] == str(t53 - 1), repr(got["tick"]))
        c.ck("[%s] seq order: a media offer one seq newer is applied"
             % profile, got["media"] == "cd" * 20, repr(got["media"]))
        c.ck("[%s] seq order: a feed seq one above ours is adopted (MAX)"
             % profile, got["feed"] == str(t53 - 1), repr(got["feed"]))
        c.ck("[%s] seq order: a head one newer raises the watermark and "
             "marks the state dirty" % profile,
             got["seen"] == [str(t53 - 1), "true"], repr(got["seen"]))
        c.ck("[%s] seq order: the watermark is the HIGHER of seen and floor, "
             "both ways round" % profile,
             got["wm"] == [str(t53 - 1), str(t53 - 1)], repr(got["wm"]))
        c.ck("[%s] seq order: a feed seq one above the last broadcast is "
             "SENT (the tick sees the change)" % profile,
             got["claim"] == str(t53 - 1), repr(got["claim"]))
        c.ck("[%s] seq order: the engine model reached the comparison sites"
             % profile, hook.fired > 0, "fired %d" % hook.fired)
    except Exception as exc:                            # noqa: BLE001
        c.ck("[%s] seq order: the demo orders wire integers exactly"
             % profile, False, "%s: %s" % (type(exc).__name__, exc))
    finally:
        for k, v in saved.items():
            ip.globals[k] = v
        try:
            ip.call("raLanSyncReset", [])
        except Exception:                               # noqa: BLE001
            pass


# (previous text, edited text, what the pair is): each edit a person can
# make that a bare `is` reads as NO change, because the engine reads both
# spellings as one number (suite engine note 2.11; the exponent form
# OBSERVED there 2026-09-25, "0x10" is "16" and "inf" the C library's
# number on Linux 2026-09-26).
DRAFT_EDITS = [
    ("12", "0012", "leading zeros"),
    ("1", "1.0", "a trailing .0"),
    ("100000", "1e5", "the exponent form"),
    ("16", "0x10", "a hex spelling"),
    ("inf", "Infinity", "two spellings of infinity"),
    # the PREFIX traps (2026-09-27 review): the three sites' own comment
    # says never an i or n, and until these rows a fix spelled ("i" & x) or
    # ("n" & x) passed this drive green. "i" & "nf" is inf and "i" &
    # "nfinity" is infinity, one number (the edit is missed); "n" & "an" is
    # nan (DRAFT_HELD below: never equal to itself, re-sent every tick)
    ("nf", "nfinity", "a word an i prefix turns into infinity"),
]
# (text, what): an unedited draft the tick must leave alone once sent
DRAFT_HELD = [
    ("nan", "nan"),
    ("an", "an (an n prefix makes it nan)"),
]


def drive_draft_change(c, ip, world, profile):
    """The demo's draft CHANGE detection, which decides what is re-sent
    (work plan riptide #12; 2026-09-26).

    WHY THIS EXISTS. raLanSyncTick re-sends the LAN draft only when the
    field differs from the last text broadcast (`sLanDraftLast`) and
    refreshes the typing window when it differs from the last text seen
    (`sLanDraftSeen`); raDmTypingTick does the same for the DM compose field
    (`sDcTypingSeen`). All three were a bare `is not`, which compares two
    number-like texts as NUMBERS (suite engine note 2.11): an edit from 12
    to 0012 was no change, never re-sent, and the peer kept the old draft,
    while a draft reading "nan" never equalled its own broadcast and went
    out again on every debounce. They compare with a letter on both sides
    now. The model's own `is` reads two plain decimals as numbers and
    REFUSES a pair the engine reads otherwise (the base's Indistinct), so
    each old line fails here as a missed edit or a refusal.

    It drives the two ticks directly: the draft field's text set, the
    debounce opened, one tick, and what the tick recorded as sent and
    seen. test-demo-boot.py seeds the three old lines back and requires
    every deciding check here to fail. Everything it sets is restored."""
    seed = ip.globals.get("smasterseed", "")
    if not seed:
        c.ck("[%s] draft change: an unlocked master to sign the drafts with"
             % profile, False, "sMasterSeed is empty after raCreate")
        return
    peer = "7"
    names = ("slandevices", "slanhost", "slanisserver", "sseq", "slanname",
             "slanpresenceat", "slanseq", "slandraftlast", "slandraftseen",
             "slandraftnextok", "slantypinguntil", "sdctypingchan",
             "sdctypingseen", "sdctypinguntil", "sdctypingsent",
             "sdctypingsentat")
    saved = dict((k, ip.globals.get(k, "")) for k in names)
    draft = world.resolve("field", "raLanDraft", "raDevices")
    compose = world.resolve("field", "raDmMsg", "raMessages")
    saved_text = [None if f is None else f.props.get("text")
                  for f in (draft, compose)]

    def glob(name):
        return str(LCS._disp(ip.globals.get(name, "")))

    def lan_tick(text):
        """One sync tick over TEXT with the debounce open: (sent, seen,
        typing window renewed), each read off what the tick recorded."""
        draft.props["text"] = text
        ip.globals["slandraftnextok"] = 0
        ip.globals["slantypinguntil"] = 0
        seq = glob("slanseq")
        ip.call("raLanSyncTick", [])
        return (glob("slanseq") != seq and glob("slandraftlast") == text,
                glob("slandraftseen") == text,
                glob("slantypinguntil") not in ("", "0"))

    def dm_tick(text):
        """One typing tick over TEXT: (seen, typing window renewed)."""
        compose.props["text"] = text
        ip.globals["sdctypinguntil"] = 0
        ip.call("raDmTypingTick", [])
        return (glob("sdctypingseen") == text,
                glob("sdctypinguntil") not in ("", "0"))

    def attempt(fn, *args):
        try:
            return fn(*args)
        except LCS.Indistinct as exc:
            return "refused: " + str(exc)[:100]

    if draft is None or compose is None:
        c.ck("[%s] draft change: the draft and compose fields exist"
             % profile, False, "raLanDraft %r, raDmMsg %r" % (draft, compose))
        return
    try:
        ip.globals["slandevices"] = {peer: "hub"}
        ip.globals["slanhost"] = 1
        ip.globals["slanisserver"] = ""
        ip.globals["slanname"] = "Tablet"
        ip.globals["sseq"] = 0
        ip.globals["slanpresenceat"] = world.ms + 10 ** 9
        # each pair from a reset mesh, so the tick that broadcasts BEFORE
        # compares it with empty (text on every reading) and only the edit
        # meets the comparison under test
        for before, after, what in DRAFT_EDITS:
            ip.call("raLanSyncReset", [])
            lan_tick(before)
            got = attempt(lan_tick, after)
            c.ck("[%s] draft change: an edit from %s to %s (%s) is SENT, "
                 "seen and renews the typing window"
                 % (profile, before, after, what),
                 got == (True, True, True), repr(got))
        for text, what in DRAFT_HELD:
            ip.call("raLanSyncReset", [])
            lan_tick(text)
            got = attempt(lan_tick, text)
            c.ck("[%s] draft change: a draft reading %s is sent ONCE, then "
                 "left alone (no re-send, no typing renewal)"
                 % (profile, what), got == (False, True, False), repr(got))
        # ...and the RECEIVING device applies a draft reading nan. Its verify
        # runs the library's UTF-8 round trip, whose bare `is` never called
        # a nan equal to itself (suite engine note 2.11; the 2026-09-27
        # review), so the draft this tick sends once was refused there as
        # "not valid UTF-8": the edit reached the wire and never the peer
        ip.call("raLanSyncReset", [])
        dev = str(ip.call("raLanDevKey", ["Phone"]))
        rec = ip.call("rsLanBuildDraft", ["Phone", 3, "nan", seed])
        try:
            ip.call("raLanSyncReceive", [peer, "D", rec])
            arr = ip.globals.get("slanpeerdraft", "")
            got = (str(LCS._disp(LCS._arr_get(arr, dev)))
                   if isinstance(arr, dict) else repr(arr))
        except LCS.Indistinct as exc:
            got = "refused: " + str(exc)[:100]
        c.ck("[%s] draft change: a draft reading nan from another device "
             "is APPLIED by the receiver (its UTF-8 round trip compares "
             "bytes)" % profile, got == "nan", repr(got))
        ip.globals["sdctypingchan"] = "1"
        ip.globals["sdctypingsent"] = ""
        ip.globals["sdctypingsentat"] = world.ms + 10 ** 9
        for before, after, what in DRAFT_EDITS:
            ip.globals["sdctypingseen"] = ""
            dm_tick(before)
            got = attempt(dm_tick, after)
            c.ck("[%s] draft change: a DM compose edit from %s to %s (%s) "
                 "renews the typing window" % (profile, before, after, what),
                 got == (True, True), repr(got))
        for text, what in DRAFT_HELD:
            ip.globals["sdctypingseen"] = ""
            dm_tick(text)
            got = attempt(dm_tick, text)
            c.ck("[%s] draft change: an unedited DM compose reading %s does "
                 "not renew the typing window" % (profile, what),
                 got == (True, False), repr(got))
    except Exception as exc:                            # noqa: BLE001
        c.ck("[%s] draft change: the ticks compare the draft as text"
             % profile, False, "%s: %s" % (type(exc).__name__, exc))
    finally:
        for k, v in saved.items():
            ip.globals[k] = v
        for f, t in zip((draft, compose), saved_text):
            if f is not None:
                if t is None:
                    f.props.pop("text", None)
                else:
                    f.props["text"] = t
        try:
            ip.call("raLanSyncReset", [])
        except Exception:                               # noqa: BLE001
            pass


# A handle whose INBOX ID a number parse reads (2026-09-27): the first i
# from 0 for which BLAKE2b-20(sha256("riptide-inbox-grind-<i>") ||
# "riptide-inbox") is digits, one e, digits (i = 7791809, about 30 s of
# hashing). Its inbox id is 22e3876373832010822666586673841400846628, a
# number past a double's range, so +inf to the engine (suite engine note
# 2.11: "1e999" is "2e999", OBSERVED); INBOX_OTHER_SWARM is another 40-hex
# id that overflows too. drive_inbox_match re-derives the id through the
# oracle, so a stale constant fails by name.
INBOX_NUM_HANDLE = ("06f54bd0383cf832b0beea6a62a8476b"
                    "6e49e04a87778ca593a4972a2b4ed70d")
INBOX_NUM_ID = "22e3876373832010822666586673841400846628"
INBOX_OTHER_SWARM = "9e" + "9" * 38


def drive_inbox_match(c, ip, world, profile):
    """raHandleRp1's outbound match: a capable peer in the TARGET's inbox
    swarm is sent my sealed intro and stream header (2026-09-27 review).

    WHY THIS EXISTS. The match was `pEvent["infoHashV1"] is
    rsInboxId(sDmTarget)`, two 40-hex ids under bare `is`, which compares two
    number-like spellings as NUMBERS (suite engine note 2.11); no name in it
    says hex, so check 23 and the 0.13.0 sweep passed it. Where the target's
    inbox id overflows (INBOX_NUM_HANDLE's does), a peer in ANY other swarm
    whose id overflows as well was introduced to. It compares ("h" & each
    side) now, the event's side lowered. raDmIntroduceTo is SPIED, not run
    (its send path is the phase-4 code the harness and the two-machine pass
    hold): the question is only who is introduced to. The old line fails
    here as a refusal (the base's Indistinct), test-demo-boot's fixture 8."""
    want = CSV.REF["inbox_id"](INBOX_NUM_HANDLE)
    c.ck("[%s] inbox match: the ground handle's inbox id is the oracle's "
         "(number-like, so the rows below mean what they say)" % profile,
         want == INBOX_NUM_ID, "oracle %r" % want)
    names = ("sdmtarget", "sdmtargetkx")
    saved = dict((k, ip.globals.get(k, "")) for k in names)
    introduced = []
    had_call = "call" in ip.__dict__
    real_call = ip.call

    def spy(name, args):
        # every script-to-script call goes through the instance's `call`
        # (the base's statement-position dispatch), so this sees the one
        # the match makes
        if name.lower() == "radmintroduceto":
            introduced.append(list(args))
            return ""
        return real_call(name, args)

    rows = [
        (INBOX_NUM_ID, True, "the target's own inbox swarm is introduced to"),
        (INBOX_NUM_ID.upper(), True, "...spelled in upper case too"),
        (INBOX_OTHER_SWARM, False, "a peer in ANOTHER swarm whose id also "
         "overflows is NOT introduced to"),
        ("ab" * 20, False, "a peer in a plain other swarm is not"),
    ]
    try:
        ip.call = spy
        ip.globals["sdmtarget"] = INBOX_NUM_HANDLE
        ip.globals["sdmtargetkx"] = "cd" * 32
        for swarm, should, label in rows:
            del introduced[:]
            event = LCS.LcsArray({"name": "rp1Handshake", "peer": "5",
                                  "supportsRp1": "1", "infoHashV1": swarm})
            try:
                ip.call("raHandleRp1", [event])
                got = bool(introduced)
            except LCS.Indistinct as exc:
                got = "refused: " + str(exc)[:100]
            c.ck("[%s] inbox match: %s" % (profile, label), got is should,
                 repr(got))
    finally:
        if had_call:
            ip.call = real_call
        else:
            ip.__dict__.pop("call", None)
        for k, v in saved.items():
            ip.globals[k] = v


def drive_social(c, ip, world, profile):
    """The social layer (ra-ui-social-12, 2026-10-21) driven offline: no
    session exists in the boot, so these are the parts that never touch the
    network - following, the cache, the rendered timeline, the reply
    convention, the profile, the conversations list, and the sealed social
    cache's round trip. The sync's network half (raSyncTick's lookups) stays
    inert here; it is verified statically; needs an OXT pass."""
    other = "b" * 64
    me = str(LCS._disp(ip.globals.get("shandle", "")))
    if len(me) != 64:
        c.ck("[%s] social: an identity is unlocked to drive" % profile, False,
             "handle %r" % me)
        return

    def html(card, name):
        cd = world.card_named(card)
        ctl = cd.find("field", name) if cd else None
        return "" if ctl is None else str(LCS._disp(ctl.props.get("urahtml", "")))

    def post(target, author, ts, text, prev="0" * 40):
        rec = LCS.LcsArray({"timestamp": ts, "prevPostTarget": prev,
                            "kind": "D", "text": text, "chunkTargets": "",
                            "mediaTargets": ""})
        ip.call("raStorePost", [target, author, rec])

    try:
        got = str(LCS._disp(ip.call("raFollowHandle", ["riptide:" + other.upper(), "raFollowing"])))
        c.ck("[%s] social: a pasted riptide: handle (any case) becomes a follow"
             % profile, got == "true" and LCS._arr_has(ip.globals["sfollows"], other),
             got)
        got = str(LCS._disp(ip.call("raFollowHandle", [me, "raFollowing"])))
        c.ck("[%s] social: following yourself is refused" % profile,
             got == "false", got)
        now = world.ms // 1000
        t1, t2 = "1" * 40, "2" * 40
        post(t1, other, now - 120, "hello <b>world</b> & co")
        post(t2, me, now - 30, "re: riptide:%s/%s\nyes indeed" % (other, t1))
        ip.call("raPaintAll", [])
        tl = html("1", "raTimeline")
        c.ck("[%s] social: the timeline draws both authors, newest first"
             % profile, 0 <= tl.find("r:" + t2) < tl.find("r:" + t1),
             tl[:160])
        c.ck("[%s] social: post text is escaped, never read as markup"
             % profile, "hello &lt;b&gt;world&lt;/b&gt; &amp; co" in tl
             and "<b>world</b>" not in tl, tl[:200])
        c.ck("[%s] social: a reply is drawn as a reply with its quote"
             % profile, "Replying to" in tl and "re: riptide:" not in tl, tl[:200])
        fl = html("raFollowing", "raFollowList")
        c.ck("[%s] social: the Following list names who you follow" % profile,
             ("p:" + other) in fl and ("u:" + other) in fl, fl[:160])
        ip.call("raShowProfile", [other])
        pf = html("raProfile", "raPfFeed")
        c.ck("[%s] social: a profile shows only its author's posts" % profile,
             "hello" in pf and "yes indeed" not in pf, pf[:160])
        ip.call("raOpenChat", [other])
        ip.call("raChatAdd", [other, "them", "hi there"])
        ip.call("raChatAdd", [other, "me", "hey"])
        ch = html("raMessages", "raDmChat")
        c.ck("[%s] social: a conversation draws both sides" % profile,
             "hi there" in ch and "hey" in ch, ch[:160])
        # the sealed social cache: save, forget, load
        ip.call("raSocialSave", [])
        ip.call("raSocialForget", [])
        ip.call("raSocialLoad", [])
        posts = ip.globals.get("sposts", "")
        c.ck("[%s] social: follows and posts survive the sealed cache round trip"
             % profile, LCS._arr_has(ip.globals.get("sfollows", ""), other)
             and isinstance(posts, dict) and LCS._arr_has(posts, t1)
             and LCS._arr_has(posts, t2), "")
        # a refused write keeps the cache dirty, so a later tick saves it
        # (the 2026-10-22 review: clearing first lost follows on Lock)
        path = os.path.abspath(str(LCS._disp(ip.call("raSocialPath", []))))
        world.url_write_refuse[path] = "can't open file"
        ip.call("raSocialMark", [])
        ip.call("raSocialSave", [])
        dirty = str(LCS._disp(ip.globals.get("ssocialdirty", "")))
        del world.url_write_refuse[path]
        ip.call("raSocialSave", [])
        after = str(LCS._disp(ip.globals.get("ssocialdirty", "")))
        c.ck("[%s] social: a refused cache write stays dirty until a save lands"
             % profile, dirty == "true" and after == "", "%r then %r" % (dirty, after))
        ip.call("linkClicked", ["u:" + other])
        c.ck("[%s] social: Unfollow from a link removes the follow" % profile,
             not LCS._arr_has(ip.globals.get("sfollows", "") or LCS.LcsArray({}), other), "")
    except Exception as exc:                                # noqa: BLE001
        c.ck("[%s] social: the offline drive ran" % profile, False,
             "%s: %s" % (type(exc).__name__, exc))


def drive_profile_line(c, ip, world, profile):
    """raProfileLine's UTF-8 round trip over a fetched profile-name blob
    (2026-09-27 review): the demo restates the library's rsBytesAreUtf8
    idiom, and both ended in a bare `is`, which never calls a name reading
    nan equal to itself (suite engine note 2.11). Both compare ("b" & each
    side) under the caseSensitive now; the library's half is
    check-script-vectors tier 1g. test-demo-boot's fixture 8 plants the old
    line and requires the nan rows to fail."""
    def line(value):
        target = CSV.REF["immutable_target"](CSV.to_bytes(value))
        event = LCS.LcsArray({"target": target, "value": value})
        try:
            return str(LCS._disp(ip.call("raProfileLine", [event, target])))
        except LCS.Indistinct as exc:
            return "refused: " + str(exc)[:100]

    shown = "profile name (spec 4.1, content-verified): "
    for value in ("nan", "NaN"):
        got = line(value)
        c.ck("[%s] profile line: a profile name reading %s is SHOWN, not "
             "refused as not UTF-8" % (profile, value),
             got == shown + value, repr(got))
    got = line("Ada")
    c.ck("[%s] profile line: a plain name is shown" % profile,
         got == shown + "Ada", repr(got))
    got = line("\xc3")
    c.ck("[%s] profile line: malformed UTF-8 is still REFUSED" % profile,
         "not valid UTF-8" in got, repr(got))


# The array forms THIS runner adds to the base, pinned against the base's
# key fold (lcs-interp.py header; engine notes 2.7). The base's own fold is
# pinned in coinxt's check-script-vectors tier 0; these are the four places
# the runner touched an array itself, each once a plain-dict operation that
# would have kept testing the case-sensitive world after the base moved.
_RUNNER_MODEL_SRC = """
function rmSplitPairs
   local tA
   put "a=1&A=2" into tA
   split tA by "&" and "="
   return (the keys of tA) & "|" & tA["a"]
end rmSplitPairs
function rmDeleteChain
   local tA
   put 1 into tA["X"]["y"]
   put 2 into tA["X"]["z"]
   delete variable tA["x"]["Y"]
   return the keys of tA["X"]
end rmDeleteChain
function rmEachKey
   local tA, tK, tOut
   put 1 into tA["Dev"]
   put 2 into tA["DEV"]
   repeat for each key tK in tA
      put tK & "=" & tA[tK] & ";" after tOut
   end repeat
   return tOut
end rmEachKey
function rmAmong
   local tA
   put 1 into tA["phone"]
   return "Phone" is among the keys of tA
end rmAmong
function rmSensitive
   local tA
   set the caseSensitive to true
   put 1 into tA["phone"]
   put 2 into tA["Phone"]
   return the keys of tA
end rmSensitive
function rmUnion
   local tA, tB, tErr
   put 1 into tA["a"]
   put 2 into tB["b"]
   try
      union tA with tB
   catch tErr
      return "caught"
   end try
   return "ran"
end rmUnion
function rmNearOrder
   return 2097152 > (9007199254740992 - 1) / 4294967296
end rmNearOrder
function rmNearIs
   return 0.1 + 0.2 is 0.3
end rmNearIs
function rmTextIs
   return "1e5" is "100000"
end rmTextIs
function rmEmptyOrder
   return empty > -1
end rmEmptyOrder
function rmEmptyBelowZero
   return empty < 0
end rmEmptyBelowZero
function rmEmptyOrderAgrees
   return empty < 5
end rmEmptyOrderAgrees
function rmHexOrder
   return "0x10" < "20"
end rmHexOrder
function rmExpOrder
   return "1e5" > 99999
end rmExpOrder
function rmGuardAnd pX
   if pX is an integer and pX >= 0 then
      return "counted"
   end if
   return "refused"
end rmGuardAnd
function rmGuardOr pX
   if pX is not an integer or pX < 0 then
      return "refused"
   end if
   return "counted"
end rmGuardOr
function rmSettleAnd pN
   if pN > 0 and "12e4" is "120000" then
      return "same"
   end if
   return "not"
end rmSettleAnd
function rmSettleOr pN
   if pN < 1 or "12e4" is "120000" then
      return "short"
   end if
   return "long"
end rmSettleOr
function rmCase pSubject
   switch pSubject
      case "1"
         return "one"
      case 100000
         return "hundred thousand"
      default
         return "no case"
   end switch
end rmCase
function rmFarOrder
   return 1700000000 < 1700000001
end rmFarOrder
function rmBaseConvert pText, pFrom, pTo
   local tOut
   try
      put baseConvert(pText, pFrom, pTo) into tOut
   catch tErr
      return "thrown: " & tErr
   end try
   return tOut
end rmBaseConvert
"""


def check_runner_model(c):
    """The runner's own array statements under the key fold, and a refusal:
    an array command the model does not have must stop the run, never turn
    into a caught `can't find handler`."""
    sandbox = tempfile.mkdtemp(prefix="riptide-model-")
    try:
        ip = DemoInterp(_RUNNER_MODEL_SRC, World(sandbox))

        def run(name):
            return ip.call(name, [])

        got = run("rmSplitPairs")
        c.ck("[MODEL] split by A and B folds keys: one element, first "
             "spelling, the later value", got == "a|2", repr(got))
        got = run("rmDeleteChain")
        c.ck("[MODEL] delete variable walks a subscript chain, folded",
             got == "z", repr(got))
        got = run("rmEachKey")
        c.ck("[MODEL] repeat for each key yields the stored spelling once",
             got == "Dev=2;", repr(got))
        got = run("rmAmong")
        c.ck("[MODEL] is among the keys of folds in the runner's comparator",
             got is True, repr(got))
        got = run("rmSensitive")
        c.ck("[MODEL] set the caseSensitive reaches the base (keys exact)",
             got == "phone\nPhone", repr(got))
        try:
            got = run("rmUnion")
            c.ck("[MODEL] an unmodelled array command stops the run",
                 False, "the handler answered %r" % (got,))
        except Thrown as exc:
            c.ck("[MODEL] an unmodelled array command stops the run",
                 False, "it became a catchable script error: %s" % exc)
        except Exception:                                # noqa: BLE001
            c.ck("[MODEL] an unmodelled array command stops the run", True)
        # A NUMERIC comparison the engine answers differently from IEEE is
        # refused through THIS runner's comparator as through the base's
        # (lcs-interp.py header, 2026-09-25). The `<` family here is a
        # restatement of the base's, not a call into it, so without this pin
        # a tidy-up could drop the refusal from the comparator every stack
        # gate in the family runs through, and nothing would say so.
        for name, what in (("rmNearOrder", "riptide's old u64 bound at "
                            "2^53 + 1, through `>`"),
                           ("rmNearIs", "0.1 + 0.2 against 0.3, through "
                            "`is`")):
            label = "[MODEL] a pair the engine calls equal is refused: " + what
            try:
                got = run(name)
                c.ck(label, False, "it answered %r" % (got,))
            except LCS.Indistinct:
                c.ck(label, True)
        got = run("rmFarOrder")
        c.ck("[MODEL] ... and a clearly separated pair still orders "
             "(timestamps a second apart)", got is True, repr(got))
        # OPERANDS the engine reads differently (engine note 2.11; the base's
        # header, its third 2026-09-25 section), through THIS comparator:
        # `is` over two texts the engine reads as one number, and an ordering
        # whose text reading the note does not establish (hex). Each fails
        # against the runner before 2026-09-25.
        for name, what in (("rmTextIs", '"1e5" is "100000" (true on the '
                            "engine, OBSERVED on Linux and Windows "
                            "2026-09-25; false by the text), through `is`"),
                           ("rmHexOrder", '"0x10" < "20" (hex: not '
                            "established), through `<`")):
            label = ("[MODEL] an operand the engine reads differently is "
                     "refused: " + what)
            try:
                got = run(name)
                c.ck(label, False, "it answered %r" % (got,))
            except LCS.Indistinct:
                c.ck(label, True)
        # An EMPTY operand orders as 0 against a number, as the base's `<`
        # family and the engine's MCLogicCompareTo read it; until 2026-09-25
        # this runner ordered it as text, so the first two answered false and
        # true here (the wallet's cwSatToBtc printed an empty amount as
        # "-0.00000000" in the boot).
        for name, want in (("rmEmptyOrder", True), ("rmEmptyBelowZero", False),
                           ("rmEmptyOrderAgrees", True)):
            got = run(name)
            c.ck("[MODEL] %s: empty orders as 0 against a number (%r)"
                 % (name, want), got is want, repr(got))
        got = run("rmExpOrder")
        c.ck('[MODEL] ... and "1e5" > 99999, a number to both, still '
             "orders as one", got is True, repr(got))
        # The house guards around an EMPTY value answer as on the engine
        # (coin-wallet's waCpfpBuild and waHttpFeed meet one in the boot);
        # and where an `and` / `or` holds a refused comparison, the half that
        # settles the answer decides it: a comparison gives a Boolean, so the
        # refused one is dropped (the base's _Undecided), and raised where
        # nothing settles it. (A first half that decides leaves the second
        # unread: `and` / `or` short-circuit, engine note 2.5, and the base
        # has since 2026-12-05.)
        for name, arg, want in (("rmGuardAnd", "", "refused"),
                                ("rmGuardOr", "", "refused"),
                                ("rmGuardAnd", "7", "counted"),
                                ("rmGuardOr", "7", "counted"),
                                ("rmSettleAnd", 0, "not"),
                                ("rmSettleOr", 0, "short")):
            try:
                got = ip.call(name, [arg])
            except LCS.Indistinct as exc:
                got = "Indistinct: %s" % str(exc)[:60]
            c.ck("[MODEL] %s(%r) is answered %r (and / or settle it)"
                 % (name, arg, want), got == want, repr(got))
        for name in ("rmSettleAnd", "rmSettleOr"):
            label = ("[MODEL] %s(1): nothing settles the refused half, so "
                     "it is refused" % name)
            try:
                got = ip.call(name, [1])
                c.ck(label, False, "it answered %r" % (got,))
            except LCS.Indistinct:
                c.ck(label, True)
        # `case` matches as TEXT (MCKeywordsExecSwitch): "1.0" is not the
        # case "1", and "1e5" is not the case 100000 - both were, through
        # the base's _eq, until 2026-09-25
        for subject, want in (("1", "one"), ("1.0", "no case"),
                              ("100000", "hundred thousand"),
                              ("1e5", "no case")):
            got = ip.call("rmCase", [subject])
            c.ck("[MODEL] switch %r takes %r (cases match as text)"
                 % (subject, want), got == want, repr(got))
        # baseConvert as MCMathConvertToBase10 reads its source (the engine
        # source, DOCUMENTED): each error a SCRIPT error the script's `try`
        # catches ("thrown", and only baseConvert's own: a handler the runner
        # cannot find is a Thrown too), never a Python error past it (empty
        # text raised a ValueError until 2026-09-26), and nothing read that
        # the engine refuses (Python's int() stripped spaces and read "0x"
        # and "_"). The engine functions are the boot's; installed here too
        # so this tier runs first and alone.
        install_engine_functions(World(sandbox))
        for args, want in ((("", 16, 10), "thrown"),
                           (("ff", 16, 10), "255"), (("FF", 16, 10), "255"),
                           (("-ff", 16, 10), "-255"), (("+7", 10, 16), "7"),
                           (("255", 10, 16), "FF"), (("0", 10, 2), "0"),
                           (("-", 10, 16), "-0"),
                           (("ffffffff", 16, 10), "4294967295"),
                           ((" ff", 16, 10), "thrown"),
                           (("ff ", 16, 10), "thrown"),
                           (("0x1f", 16, 10), "thrown"),
                           (("1_0", 10, 16), "thrown"),
                           (("g", 16, 10), "thrown"), (("12", 2, 10), "thrown"),
                           (("7", 1, 10), "thrown"), (("0", 1, 10), "thrown"),
                           (("7", 37, 10), "thrown"), (("7", 10, 37), "thrown")):
            try:
                got = str(LCS._disp(ip.call("rmBaseConvert", list(args))))
            except Exception as exc:                     # noqa: BLE001
                got = "escaped the script's try: %s" % type(exc).__name__
            if got.startswith("thrown: baseConvert: "):
                got = "thrown"
            c.ck("[MODEL] baseConvert%r answers %r (the engine source)"
                 % (args, want), got == want, repr(got))
        # past the uint32_t accumulator the engine wraps without an error:
        # refused, never a wrapped or an exact answer, and no `try` eats it
        try:
            got = ip.call("rmBaseConvert", ["100000000", 16, 10])
            c.ck("[MODEL] baseConvert past 2^32 - 1 is refused (Imprecise)",
                 False, "it answered %r" % (got,))
        except LCS.Imprecise:
            c.ck("[MODEL] baseConvert past 2^32 - 1 is refused (Imprecise)",
                 True)
    finally:
        shutil.rmtree(sandbox, ignore_errors=True)


def main(argv):
    terse = "--check" in argv
    path = DEMO
    if "--file" in argv:
        path = argv[argv.index("--file") + 1]
    c = Checker(terse)
    check_runner_model(c)
    for profile in ("MIN", "FULL"):
        c.note("profile %s" % profile)
        boot(c, path, profile)
    if c.failed:
        print("check-demo-boot: %d of %d check(s) FAILED" % (c.failed, c.n))
        return 1
    print("check-demo-boot: OK (%d checks; the shipped stack booted, "
          "navigated, created an identity, locked and closed under both "
          "capability profiles)" % c.n)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
