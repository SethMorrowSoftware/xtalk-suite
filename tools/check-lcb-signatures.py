#!/usr/bin/env python3
"""check-lcb-signatures.py - hold every foreign bind to its C definition.

WHAT WAS UNCHECKED
    A `.lcb` foreign handler declares a C signature; the shim defines one. Until
    2026-08-19 only ONE member checked that the two agree - box2dxt, whose own
    tools/check-lcb-signatures.py this is modelled on. The other five bindings
    (266 binds between them) had their EXISTENCE gated by
    tools/check-binary-freshness.py, which resolves every bind against an
    exported symbol, and nothing at all checking the SHAPE.

    Existence is the cheap half. A bind that names a real symbol with the wrong
    arity, or `CInt` where the shim wrote `double`, links and loads and then
    reads whatever the ABI happens to put in that register - on a GUI engine,
    with no diagnostic, which is the failure mode this whole tree is arranged to
    keep away from an engine session.

WHY A TABLE AND NOT FIVE COPIES
    The family's other per-member tools are carried byte-identical with a drift
    gate (check-livecodescript.py, ten copies). That shape earns its keep when
    a member must stay self-contained on its own mirror. This one reads FIVE
    trees at once by design - the point is that no binding is left out - so a
    table beats five copies that could drift into five different opinions about
    the same question. box2dxt keeps its own: it additionally checks the
    name bijection (`_X` -> `b2lc_X`) and would have to be reduced to be folded
    in here, which trades a stronger check for a tidier file.

THE TYPE MAP IS DELIBERATELY NOT PERMISSIVE
    An LCB type this file does not know is an ERROR, not a skip. Otherwise "the
    checker did not know that type" reads exactly like "the signatures agree" -
    the failure this repository has recorded from gates that reported what they
    had parsed as what they had checked.

USAGE
    python3 tools/check-lcb-signatures.py
    Exit 0 when clean, 1 on any mismatch.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (member, .lcb, [shim sources], library token, symbol prefix, export macro)
# The export macro is None where the shim declares plain C (coinxt).
BINDINGS = [
    ("sodiumxt", "sodiumxt/src/sodium.lcb", ["sodiumxt/src/sodium_shim.c"],
     "sodiumxt", "sxt_", "SXT_API"),
    ("torrentxt", "torrentxt/src/torrent.lcb", ["torrentxt/src/torrent_shim.cpp"],
     "torrentxt", "btx_", "BTX_API"),
    ("enetxt", "enetxt/src/enet.lcb", ["enetxt/src/enet_shim.cpp"],
     "enetxt", "enx_", "ENX_API"),
    ("datachannelxt", "datachannelxt/src/datachannel.lcb",
     ["datachannelxt/src/datachannel_shim.cpp"],
     "datachannelxt", "dcx_", "DCX_API"),
    # The web shim (EXPERIMENTAL, 2026-10-21): the same binds, implemented
    # over the browser's WebRTC for OXT-Beyond's web IDE, so it answers to the
    # same .lcb on its own row
    ("datachannelxt (web)", "datachannelxt/src/datachannel.lcb",
     ["datachannelxt/src/datachannel_web.cpp"],
     "datachannelxt", "dcx_", "DCX_API"),
    ("coinxt", "coinxt/src/coinxt.lcb", ["coinxt/native/coinxt.c"],
     "coinxt", "cnx_", None),
    # Joined 2026-11-20. box3dxt is not here: its own gate holds its binds.
    ("webpxt", "webpxt/src/webpxt.lcb", ["webpxt/src/webp_shim.c"],
     "webpxt", "wpx_", "WPX_API"),
    ("barcodext", "barcodext/src/barcodext.lcb", ["barcodext/src/barcode_shim.cpp"],
     "barcodext", "bcx_", "BCX_API"),
    # ShowControl's two native bindings (2026-11-21). ShowControl itself had
    # no shape check: only its own lc-run tests, which call every bind.
    ("oscxt", "oscxt/src/osc.lcb", ["oscxt/src/osc_shim.c"],
     "oscxt", "osc_", "OSC_API"),
    ("midixt", "midixt/src/midi.lcb", ["midixt/src/midi_shim.c"],
     "midixt", "midi_", "MIDI_API"),
    # The mock RtMidi's test hooks, bound by the LCB suite under the shipped
    # library's name (midixt/tests/lcb/_midimock.lcb): a wrong shape there
    # would make the tests drive the mock into a state it never reports.
    ("midixt (mock)", "midixt/tests/lcb/_midimock.lcb",
     ["midixt/tests/mock/rtmidi_mock.c"],
     "midixt", "midimock_", "MIDIMOCK_API"),
    # aixt (2026-11-30): one C++ shim over llama.cpp and whisper.cpp.
    ("aixt", "aixt/src/aixt.lcb", ["aixt/src/aix_shim.cpp"],
     "aixt", "aix_", "AIX_API"),
    # jsxt (2026-12-06): a C shim over QuickJS-ng.
    ("jsxt", "jsxt/src/jsxt.lcb", ["jsxt/src/js_shim.c"],
     "jsxt", "jsx_", "JSX_API"),
    # lanxt (2026-12-06): a C shim over mjansson/mdns.
    ("lanxt", "lanxt/src/lanxt.lcb", ["lanxt/src/lan_shim.c"],
     "lanxt", "lnx_", "LNX_API"),
    # gpioxt (2026-12-06): a C shim over joan2937/lg, and a simulator.
    ("gpioxt", "gpioxt/src/gpioxt.lcb", ["gpioxt/src/gpio_shim.c"],
     "gpioxt", "gpx_", "GPX_API"),
    # camxt (2026-12-06): a C++ shim over openpnp-capture, and a simulated
    # camera.
    ("camxt", "camxt/src/camxt.lcb", ["camxt/src/cam_shim.cpp"],
     "camxt", "cmx_", "CMX_API"),
    # serialxt (2026-12-26): a C shim over the operating system's own serial
    # calls (one backend file per system beside it, which exports nothing),
    # and simulated ports.
    ("serialxt", "serialxt/src/serialxt.lcb", ["serialxt/src/serial_shim.c"],
     "serialxt", "srx_", "SRX_API"),
    # spellxt (2026-12-26): a C++ shim over Hunspell.
    ("spellxt", "spellxt/src/spellxt.lcb", ["spellxt/src/spell_shim.cpp"],
     "spellxt", "spx_", "SPX_API"),
]

# Every LCB type these five bindings use, and the C spelling(s) each may take.
# `Pointer` is the family's buffer convention (an LCB Data does not bridge to a
# void*), so it is any pointer; the width-specific ints are listed exactly.
# uint32_t is listed for CUInt because coinxt's shim spells its iteration count
# that way and LCB has no fixed-width unsigned; they are the same C type on
# every platform this suite builds for. It is listed EXPLICITLY rather than
# matched by a pattern, so the next fixed-width spelling has to be a decision.
LCB_TO_C = {
    "CInt": {"int", "int32_t"},
    "CUInt": {"unsigned int", "unsigned", "uint32_t"},
    "CBool": {"int", "bool"},
    "CDouble": {"double"},
    # oscxt passes an OSC float (`f`, 32 bits on the wire) as C float.
    "CFloat": {"float"},
    "UIntSize": {"size_t"},
    "ZStringUTF8": {"char *"},
    "nothing": {"void"},
}

# `Pointer` is the family's raw-buffer convention (an LCB Data does not bridge
# to a void*) and it accepts ANY pointer, char* included. Excluding char* was
# the first rule here and it was wrong in the direction that produces noise
# rather than findings: the OUT-buffer handlers - enx_last_error,
# dcx_local_description, dcx_channel_label and 20 more - pass an
# MCMemoryAllocate block as Pointer into a C parameter the shim quite correctly
# spells `char *`, because it writes text into it. Twenty-three of those, none
# a defect.
#
# The asymmetry is deliberate and is where the real check lives: ZStringUTF8
# accepts ONLY char*, so a ZStringUTF8 bind against a non-char pointer is still
# refused. That is the direction that carries the NUL-termination bet
# (datachannelxt gotcha 9: ZStringUTF8 measures with strlen), and it is the one
# that can be wrong in a way that compiles and then truncates.
def pointer_ok(c_type):
    return c_type.endswith("*")

# The type name may contain DIGITS - ZStringUTF8 is the one that matters, and
# an [A-Za-z]+ class silently stopped at the 8, leaving "8" to fail the anchor
# and every such parameter reported as a type this gate does not know.
#
# The MODE is kept since 2026-11-21, when oscxt brought the first `out`
# parameter (`out pOk as CInt`, which LCB passes as a pointer to a C int):
# read as `in`, it is a CInt against `int32_t *` and a false mismatch, and
# skipping it would pass `in pOk as CInt` against the same pointer, which
# hands the shim an integer to write through.
PARAM_RE = re.compile(
    r'^\s*(in|out|inout)\s+\w+\s+as\s+(?:optional\s+)?([A-Za-z][A-Za-z0-9_]*)\s*$')


def bind_re(token, prefix):
    return re.compile(
        r'^\s*(?:private\s+)?foreign\s+handler\s+(\w+)\s*\((.*?)\)\s*'
        r'(?:returns\s+([A-Za-z][A-Za-z0-9_]*)\s+)?binds\s+to\s+"c:' + re.escape(token) +
        r'>(' + re.escape(prefix) + r'\w+)(?:!cdecl)?"\s*$')


# C type words, so a trailing PARAMETER NAME can be told from part of a type.
# `int cap` is a type plus a name; `unsigned int` is two type words. Without
# this the gate reported every named parameter as a mismatch - 274 of them,
# none real.
C_TYPE_WORDS = {"void", "int", "char", "short", "long", "float", "double",
                "unsigned", "signed", "bool", "size_t", "uint8_t", "uint16_t",
                "uint32_t", "uint64_t", "int8_t", "int16_t", "int32_t",
                "int64_t", "const"}


def norm_c(decl):
    """A C parameter or return type, normalised for comparison.

    POINTERS KEEP THEIR POINTEE. Collapsing every pointer to a bare "*" made
    the gate simpler and weaker in the same stroke: `Pointer` and
    `ZStringUTF8` would have become indistinguishable, and telling a raw buffer
    from a NUL-terminated string is one of the few things this boundary can
    actually get wrong in a way that compiles.
    """
    d = " ".join(decl.replace("*", " * ").split())
    star = "*" in d
    toks = [t for t in d.split() if t not in ("const", "*")]
    if len(toks) > 1 and toks[-1] not in C_TYPE_WORDS:
        toks = toks[:-1]                  # drop the parameter name
    elif star and len(toks) == 1 and toks[0] not in C_TYPE_WORDS:
        toks = []                         # `dcx_t *handle` - name only
    base = " ".join(toks).strip()
    return (base + " *").strip() if star else base


def parse_lcb(path, token, prefix):
    """[(lineno, handler, [lcb param types], lcb return, c symbol)]"""
    rx = bind_re(token, prefix)
    out, buf, start = [], "", 0
    for i, raw in enumerate(open(os.path.join(ROOT, path), encoding="utf-8"), 1):
        line = raw.rstrip("\n")
        if not buf:
            start = i
        s = buf + line.strip() if buf else line
        if s.rstrip().endswith("\\"):
            buf = s.rstrip()[:-1] + " "
            continue
        buf = ""
        m = rx.match(s)
        if m:
            params = [p for p in (x.strip() for x in m.group(2).split(",")) if p]
            types = []
            for p in params:
                pm = PARAM_RE.match(" " + p)
                types.append((pm.group(1), pm.group(2)) if pm else ("in", "?" + p))
            out.append((start, m.group(1), types, m.group(3) or "nothing", m.group(4)))
    return out


def parse_shim(paths, prefix, macro):
    """symbol -> (c return, [c param types])"""
    if macro:
        rx = re.compile(re.escape(macro) + r'\s+([A-Za-z_][\w \*]*?)\s*(?:[A-Z]+_CALL\s+)?'
                        r'(' + re.escape(prefix) + r'\w+)\s*\(([^)]*)\)', re.S)
    else:
        rx = re.compile(r'^\s*([A-Za-z_][\w \*]*?)\s*(' + re.escape(prefix) +
                        r'\w+)\s*\(([^)]*)\)\s*\{', re.M | re.S)
    defs = {}
    for p in paths:
        text = open(os.path.join(ROOT, p), encoding="utf-8", errors="replace").read()
        for m in rx.finditer(text):
            args = [a.strip() for a in m.group(3).split(",") if a.strip()]
            if args == ["void"]:
                args = []
            defs[m.group(2)] = (norm_c(m.group(1)), [norm_c(a) for a in args])
    return defs


def c_ok(lcb_type, c_type, mode="in"):
    if mode != "in":
        # `out` and `inout` pass the address of the value: the C side must
        # be a pointer to what the LCB type allows by value. A pointer to a
        # pointer is not modelled (norm_c keeps one level), so an `out ...
        # as Pointer` is refused here rather than passed on a guess.
        if not c_type.endswith(" *"):
            return False
        pointee = c_type[:-2]
        if lcb_type == "Pointer" or lcb_type.startswith("?"):
            return False if lcb_type == "Pointer" else None
        return c_ok(lcb_type, pointee)
    if lcb_type == "Pointer":
        return pointer_ok(c_type)
    allowed = LCB_TO_C.get(lcb_type)
    if allowed is None:
        return None                      # unknown LCB type -> caller reports it
    return c_type in allowed


def main(argv):
    problems, n_binds, n_params, n_defs = [], 0, 0, 0
    for member, lcb, shim, token, prefix, macro in BINDINGS:
        binds = parse_lcb(lcb, token, prefix)
        defs = parse_shim(shim, prefix, macro)
        n_binds += len(binds)
        n_defs += len(defs)
        if not binds:
            problems.append(f"{member}: parsed ZERO foreign binds from {lcb} - the "
                            "regex no longer matches this file, and a clean report "
                            "would be a lie")
            continue
        for lineno, handler, ptypes, rtype, sym in binds:
            if sym not in defs:
                problems.append(f"{lcb}:{lineno}: {handler} binds {sym}, which no "
                                f"{macro or 'plain-C'} definition in {member} provides")
                continue
            cret, cargs = defs[sym]
            verdict = c_ok(rtype, cret)
            if verdict is None:
                problems.append(f"{lcb}:{lineno}: {handler} returns LCB type "
                                f"{rtype!r}, which this gate does not know - add it "
                                "to LCB_TO_C on purpose")
            elif not verdict:
                problems.append(f"{lcb}:{lineno}: {handler} returns {rtype} but "
                                f"{sym} returns C {cret!r}")
            if len(ptypes) != len(cargs):
                problems.append(f"{lcb}:{lineno}: {handler} declares {len(ptypes)} "
                                f"parameter(s) but {sym} takes {len(cargs)}")
                continue
            for i, ((mode, lt), ct) in enumerate(zip(ptypes, cargs), 1):
                n_params += 1
                v = c_ok(lt, ct, mode)
                if v is None:
                    problems.append(f"{lcb}:{lineno}: {handler} parameter {i} is LCB "
                                    f"type {lt!r}, which this gate does not know - add "
                                    "it to LCB_TO_C on purpose")
                elif not v:
                    problems.append(f"{lcb}:{lineno}: {handler} parameter {i} is "
                                    f"{'' if mode == 'in' else mode + ' '}{lt} "
                                    f"but {sym} takes C {ct!r}")
    for p in problems:
        print("check-lcb-signatures: " + p)
    if problems:
        print(f"check-lcb-signatures: {len(problems)} mismatch(es)")
        return 1
    print(f"check-lcb-signatures: OK ({len(BINDINGS)} bindings, {n_binds} foreign "
          f"binds against {n_defs} shim definitions; {n_params} parameters + "
          f"{n_binds} return types matched)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
