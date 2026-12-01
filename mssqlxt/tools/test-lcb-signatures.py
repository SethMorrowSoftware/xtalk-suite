#!/usr/bin/env python3
"""test-lcb-signatures.py - prove tools/check-lcb-signatures.py FIRES.

A gate that cannot fail prints OK over anything (the suite root's "fixture
before gate"). Each case takes the REAL binding, shim and engine self-test,
breaks one of them one way in memory, and requires the gate to refuse the
result with a problem that names the break. The unbroken three must pass, so
a gate that refuses everything fails here too. A case whose `old` text is no
longer in the file fails as "the fixture is stale", never as a pass.
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location(
    "msx_lcb_signatures", os.path.join(HERE, "tools", "check-lcb-signatures.py"))
GATE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GATE)

BUILTIN = ('foreign handler MCStringCreateWithBytes(in pBytes as Pointer, in pByteCount as CUInt, '
           'in pEncoding as CUInt, in pIsExternalRep as CBool, out rString as String) returns CBool '
           'binds to "<builtin>"\n')

# (label, file, old, new, text one of the problems must contain)
CASES = [
    # (label, which file, old text, new text, a word the problem must contain)
    ("a parameter typed CDouble over a C int", "lcb",
     "_msx_result_value(in pResult as CInt, in pRow as CInt, in pColumn as CInt)",
     "_msx_result_value(in pResult as CInt, in pRow as CDouble, in pColumn as CInt)",
     "msx_result_value"),
    ("a parameter dropped", "lcb",
     "_msx_result_value(in pResult as CInt, in pRow as CInt, in pColumn as CInt)",
     "_msx_result_value(in pResult as CInt, in pRow as CInt)",
     "msx_result_value"),
    ("a return type that is not the shim's", "lcb",
     "_msx_result_row_count(in pResult as CInt) returns CDouble binds",
     "_msx_result_row_count(in pResult as CInt) returns CInt binds",
     "msx_result_row_count"),
    ("an export bound twice", "lcb",
     '"c:mssqlxt>msx_close!cdecl"', '"c:mssqlxt>msx_is_open!cdecl"',
     "msx_is_open is bound twice"),
    ("a foreign handler not named after its export", "lcb",
     "private foreign handler _msx_close(", "private foreign handler _msx_shut(",
     "_msx_close"),
    ("an export with no binding", "shim",
     "LC_API int msx_open_count(void)",
     "LC_API int msx_new_thing(void) { return 0; }\nLC_API int msx_open_count(void)",
     "msx_new_thing"),
    ("a text result returned as a ZString", "lcb",
     "_msx_library_version() returns Pointer", "_msx_library_version() returns ZStringNative",
     "msx_library_version"),
    ("text in as native text", "lcb",
     "_msx_connect(in pServer as ZStringNative,".replace("Native", "UTF8"), "_msx_connect(in pServer as ZStringNative,",
     "msx_connect"),
    ("a public handler renamed by hand", "lcb",
     "public handler mssqlResultRowCount(", "public handler mssqlRowCount(",
     "mssqlResultRowCount"),
    ("arguments passed out of order", "lcb",
     "_msx_result_value(pResult, pRow, pColumn)", "_msx_result_value(pResult, pColumn, pRow)",
     "mssqlResultValue"),
    ("a text result not copied by textOf", "lcb",
     "      put _msx_library_version() into tP\n   end unsafe\n   return textOf(tP)",
     "      put _msx_library_version() into tP\n   end unsafe\n   return tP",
     "mssqlLibraryVersion"),
    ("a Boolean result not compared", "lcb",
     "      put _msx_is_open(pConnection) into tR\n   end unsafe\n   return tR is not 0",
     "      put _msx_is_open(pConnection) into tR\n   end unsafe\n   return tR",
     "mssqlIsOpen"),
    ("a doc block without a Summary", "lcb",
     "Summary: Returns how many rows the selected result set has.\n", "",
     "mssqlResultRowCount"),
    ("a doc block that misses a parameter", "lcb",
     "pRow: A row number, from 1.\n\npColumn: A column number, from 1.\n\nReturns: True if the value is NULL.",
     "pRow: A row number, from 1.\n\nReturns: True if the value is NULL.",
     "pColumn"),
    ("an ABI bump in the shim only", "shim",
     "#define MSX_ABI_VERSION 1", "#define MSX_ABI_VERSION 2", "ABI"),
    ("an ABI bump in the binding's check only", "lcb",
     "   if tV is not 1 then", "   if tV is not 2 then", "ABI"),
    ("a handler missing from the engine self-test's sweep", "selftest",
     '      put "mssqlABIVersion" into tName\n      get mssqlABIVersion()\n', "",
     "sweep"),
]


def main():
    texts = {
        "lcb": open(GATE.LCB, encoding="utf-8").read(),
        "shim": open(GATE.SHIM, encoding="utf-8").read(),
        "selftest": open(GATE.SELFTEST, encoding="utf-8").read(),
    }
    failed = 0
    problems, _ = GATE.check(texts["lcb"], texts["shim"], texts["selftest"])
    if problems:
        print("FAIL the unbroken files must pass: %s" % problems[:3])
        failed += 1
    for label, which, old, new, want in CASES:
        if texts[which].count(old) < 1:
            print("FAIL %s: the fixture is stale (its text is not in the %s)" % (label, which))
            failed += 1
            continue
        mutated = dict(texts)
        mutated[which] = texts[which].replace(old, new, 1)
        problems, _ = GATE.check(mutated["lcb"], mutated["shim"], mutated["selftest"])
        if not problems:
            print("FAIL %s: the gate passed it" % label)
            failed += 1
        elif not any(want in p for p in problems):
            print("FAIL %s: refused, but no problem says %r: %s" % (label, want, problems[:3]))
            failed += 1
    if failed:
        print("test-lcb-signatures: FAILED (%d of %d)" % (failed, len(CASES) + 1))
        return 1
    print("test-lcb-signatures: OK (%d mutations each refused by name; the unbroken files pass)" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
