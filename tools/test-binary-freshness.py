#!/usr/bin/env python3
"""test-binary-freshness.py - prove the ABI decoders in check-binary-freshness.py
read exactly what the committed code returns, and refuse everything else.

WHY IT EXISTS. The gate's fourth leg DECODES `x_abi_version()`'s return value
from each committed library's machine code, and on 2026-09-25 it learned a
second PE shape: the frame MSVC keeps around the shim's exception-firewall
try/catch (`decode_msvc_guarded`), which turned the six Windows ABI SKIPs of
torrentxt, enetxt and datachannelxt into six decoded constants. A decoder that
reads more shapes is a decoder that can read a WRONG number with confidence,
which the gate's own header calls worse than no number. The gate cannot tell
you it has started doing that; its summary line would still say OK. Hence this
file, run before the gate (root CLAUDE.md, "fixture before gate").

WHAT IT PROVES, in five legs:

  1. RECORDED VECTORS. The six guarded functions' bytes (and, for x64, the
     __security_check_cookie each one calls) are recorded here from the
     2026-09-12 DLLs (release run 34657390798), with the section ranges and
     load-config cookie the decoder checks them against. They decode to 11, 2
     and 1. Recorded, not read from the tree, so a future rebuild that moves
     every address cannot silently retire the mutation battery below: leg 4
     repeats it on whatever the tree holds. One SYNTHESIZED vector joins them:
     the longest shape the gate's table accepts (imm32 frame, five-byte
     continuation), which no committed DLL has, so the gate's read length is
     held to it.
  2. NAMED MUTANTS on those vectors, each refused for its own stated reason:
     one fixed byte changed; the `mov`'s immediate sent to ecx instead of eax;
     eax overwritten after the `mov`; the x64 jmp no longer skipping the catch
     continuation (the CPU then returns 0 or -6: leg 5 executes it); the call
     target moved; a __security_check_cookie comparing another address or
     returning differently; the cookie slot outside the frame (on the return
     address, or below rsp through a negative disp8); the frame released
     differently than allocated (a different size, or an imm32 against an
     equal-looking imm8, which sign-extends); a negative frame in either
     encoding; the cookie not the load config's; no cookie on record; the EH
     handler, the call target or the check's failure jmp outside executable
     code. The mutants that change two places at once are the ones leg 3's
     single-byte flips cannot reach.
  3. EVERY BYTE FLIPPED. For each byte of each recorded shape, three flips
     (^0x01, ^0x80, ^0xFF): a value byte must decode to the flipped value; a
     FREE byte (the x86 EH handler, the x64 catch value, the check's failure
     jmp - the gate's header says why each is off the returning path) must
     either be refused or leave the value unchanged; every other byte must be
     refused. The byte classes come from this file's OWN layout arithmetic,
     not from the gate's shape tables, and are held against the recorded bytes.
  4. THE LIVE TREE, through the gate's own functions: every committed library
     (ELF, PE, both slices of each fat dylib) decodes to its header's define
     wherever it decodes; every library the leaf decoder read before this
     change reads the same value through `decode_abi`; the gate's check_member
     skips exactly the libraries that do not decode and counts exactly those
     that do; a guarded DLL whose value disagrees with its header is a gate
     FAILURE, not a skip; the load-config refusals on a real image; and the
     leg-3 sweep again on each committed guarded function's real bytes.
     Because the gate may SKIP what it cannot read, a reader defect that made
     every guarded DLL unreadable would pass all of that; so while a committed
     DLL is still the RECORDED build (its file SHA-256, decided without the
     reader under test), it must read back every recorded fact - export VA,
     function and check bytes, cookie VA, section classes, value. A rebuild
     lapses that anchor with a NOTE, never a failure: a release must not be
     blocked by a recording.
  5. INDEPENDENT READINGS, where this host allows (each prints a SKIP naming
     why when it does not): GNU objdump's disassembly must agree with the
     decoder's instruction boundaries, mnemonics and value; and on an x86-64
     Linux host each x64 guarded function is EXECUTED from a mapped copy of
     its DLL's sections and must return the decoded value, while its `eb 00`
     mutant must return the catch value - the refused mutant is a different
     function, not a harmless variant. Only a host that is not x86-64 Linux,
     or refuses this file an RWX mapping, SKIPs; once it has granted one, a
     function that is entered and crashes or hangs FAILS, a child that ends
     any other way FAILS, and an int3 planted at an entry proves the harness
     tells a crash inside the function apart from the rest. (The x86 DLLs are
     not executed here: that would need a 32-bit code segment and FS:[0], so
     objdump is their only independent reader.)

  6. THE WEB ARCHIVES (wasm32-emscripten, 2026-10-21): the wasm constant
     decoder on synthesized bodies, each committed archive green through the
     gate and red when its table misses a bind, its ABI moved or its table
     function is gone, and the ar container refusals.
  7. THE .lcb FILES THAT ARE NOT A BINDING (2026-11-21): BINDLESS_LCB and
     TEST_LCB on files written here, each way an entry can lie refused by
     name, the live tables clean, and the coverage guard naming an entry of
     either that is left out.

None of this is an engine result: it settles what the committed bytes do on a
CPU, which is what the gate claims, and nothing about an OXT engine.

USAGE
    python3 tools/test-binary-freshness.py
"""

import hashlib
import importlib.util
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TAG = "test-binary-freshness"

spec = importlib.util.spec_from_file_location(
    "cbf", os.path.join(HERE, "check-binary-freshness.py"))
GATE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GATE)

FAILURES = []
SKIPS = []


def check(ok, label):
    if not ok:
        FAILURES.append(label)
    return ok


# --------------------------------------------------------------------------
# Leg 1: the recorded vectors.
# --------------------------------------------------------------------------

# Recorded 2026-09-25 from the committed 2026-09-12 DLLs by this file's
# author, through the gate's PE reader, and confirmed instruction by
# instruction against `objdump -d -M intel` (binutils 2.42). `exec` and
# `write` are the [start, end) VA ranges of the executable and writable
# sections the decoder asks about; `cookie` is the load config's
# SecurityCookie. `sha256` is the whole DLL's (the same digest its member's
# MANIFEST.sha256 lists): it is how leg 4's anchor knows the committed file IS
# the recorded build without asking the reader under test (see there).
VECTORS = [
    {"label": "torrentxt x86-win32", "machine": "x86", "value": 11,
     "sha256": "05b9b9e12c1016271f0d3b276c77453d"
               "db1d68b84bf0068001a1c797b6d0dd8e",
     "fn_va": 0x1006e6f0,
     "fn": "55 8b ec 6a ff 68 50 46 68 10 64 a1 00 00 00 00 50 a1 00 ff 8a "
           "10 33 c5 50 8d 45 f4 64 a3 00 00 00 00 b8 0b 00 00 00 8b 4d f4 "
           "64 89 0d 00 00 00 00 59 8b e5 5d c3",
     "cookie": 0x108aff00,
     "exec": [(0x10001000, 0x106c0a00)],
     "write": [(0x108aa000, 0x108e8024), (0x108e9000, 0x108e9200)]},
    {"label": "torrentxt x86_64-win32", "machine": "x64", "value": 11,
     "sha256": "b0082af2842d2a81e77a2ecaa9f11d70"
               "b85599114705cf8e542f8ca9c0d28e1e",
     "fn_va": 0x18013ae20,
     "fn": "48 81 ec 88 00 00 00 48 8b 05 92 7f 9c 00 48 33 c4 48 89 44 24 "
           "70 b8 0b 00 00 00 eb 02 33 c0 48 8b 4c 24 70 48 33 cc e8 14 e7 "
           "6b 00 48 81 c4 88 00 00 00 c3",
     "check_va": 0x1807f9560,
     "check": "48 3b 0d 59 98 30 00 75 10 48 c1 c1 10 66 f7 c1 ff ff 75 01 "
              "c3 48 c1 c9 10 e9 f2 fc ff ff",
     "cookie": 0x180b02dc0,
     "exec": [(0x180001000, 0x180854400)],
     "write": [(0x180afa000, 0x180b4268c), (0x180b9c000, 0x180b9c200)]},
    {"label": "enetxt x86-win32", "machine": "x86", "value": 2,
     "sha256": "a7e9f2b1f67c51bc6a2aaa7f3eccef02"
               "4ac6a82ab465c7ca149ee135ec0ed7a4",
     "fn_va": 0x10002e10,
     "fn": "55 8b ec 6a ff 68 30 be 00 10 64 a1 00 00 00 00 50 a1 40 00 01 "
           "10 33 c5 50 8d 45 f4 64 a3 00 00 00 00 b8 02 00 00 00 8b 4d f4 "
           "64 89 0d 00 00 00 00 59 8b e5 5d c3",
     "cookie": 0x10010040,
     "exec": [(0x10001000, 0x1000c600)],
     "write": [(0x10010000, 0x1001021c)]},
    {"label": "enetxt x86_64-win32", "machine": "x64", "value": 2,
     "sha256": "a79418631c21349994a1c81785d5f992"
               "d09bbea4ab6c9c802a69c71dac2192e1",
     "fn_va": 0x1800032e0,
     "fn": "48 83 ec 68 48 8b 05 55 dd 00 00 48 33 c4 48 89 44 24 50 b8 02 "
           "00 00 00 eb 05 b8 fa ff ff ff 48 8b 4c 24 50 48 33 cc e8 94 88 "
           "00 00 48 83 c4 68 c3",
     "check_va": 0x18000bba0,
     "check": "48 3b 0d 99 54 00 00 75 10 48 c1 c1 10 66 f7 c1 ff ff 75 01 "
              "c3 48 c1 c9 10 e9 52 fd ff ff",
     "cookie": 0x180011040,
     "exec": [(0x180001000, 0x18000d000)],
     "write": [(0x180011000, 0x1800112e0)]},
    {"label": "datachannelxt x86-win32", "machine": "x86", "value": 1,
     "sha256": "58c763971bfdab746e31a82fafe2abd4"
               "55b6f198ff2da7b775c1264eb5a6b541",
     "fn_va": 0x10053dd0,
     "fn": "55 8b ec 6a ff 68 d0 b3 34 10 64 a1 00 00 00 00 50 a1 00 96 43 "
           "10 33 c5 50 8d 45 f4 64 a3 00 00 00 00 b8 01 00 00 00 8b 4d f4 "
           "64 89 0d 00 00 00 00 59 8b e5 5d c3",
     "cookie": 0x10439600,
     "exec": [(0x10001000, 0x10357200)],
     "write": [(0x10434000, 0x10443714), (0x10444000, 0x10444200)]},
    {"label": "datachannelxt x86_64-win32", "machine": "x64", "value": 1,
     "sha256": "05bf16b5861c34c37045f248d428de32"
               "a7695f4c497558724036ea67c6f8a22e",
     "fn_va": 0x1801183e0,
     "fn": "48 81 ec 88 00 00 00 48 8b 05 92 8a 50 00 48 33 c4 48 89 44 24 "
           "70 b8 01 00 00 00 eb 02 33 c0 48 8b 4c 24 70 48 33 cc e8 c4 3b "
           "34 00 48 81 c4 88 00 00 00 c3",
     "check_va": 0x18045bfd0,
     "check": "48 3b 0d a9 4e 1c 00 75 10 48 c1 c1 10 66 f7 c1 ff ff 75 01 "
              "c3 48 c1 c9 10 e9 52 fd ff ff",
     "cookie": 0x180620e80,
     "exec": [(0x180001000, 0x18049d200)],
     "write": [(0x180619000, 0x18062daac), (0x180664000, 0x180664200)]},
]

# The shapes the gate decoded BEFORE the guarded one, one recorded vector per
# class, all from committed libraries on 2026-09-25: (label, decoder, hex,
# value). "Still decodes everything it decoded before" is leg 4's job on the
# live tree; these pin the classes themselves.
LEAF_VECTORS = [
    ("mov eax ; ret (x86 ELF, MinGW and MSVC leaf DLLs)", "x86",
     "b8 0a 00 00 00 c3", 10),
    ("endbr64 ; mov eax ; ret (x86_64 ELF)", "x86",
     "f3 0f 1e fa b8 02 00 00 00 c3", 2),
    ("push rbp ; mov rbp,rsp ; mov eax ; pop rbp ; ret (mac x86_64)", "x86",
     "55 48 89 e5 b8 0b 00 00 00 5d c3", 11),
    ("MOVZ w0 ; RET (mac arm64)", "arm64", "20 00 80 52 c0 03 5f d6", 1),
    # The Android classes (2026-11-18), recorded from tools/build-android.sh
    # builds with the pinned NDK: sodiumxt's x86 and armv7 (the NDK's CMake
    # toolchain: a kept frame, Thumb-2) and coinxt's armv7 (its own build.sh:
    # ARM). arm64-android and x86_64-android are the two-instruction leaves
    # above, and coinxt's x86-android the first one.
    ("push ebp ; mov ebp,esp ; and esp,-4 ; mov eax ; mov esp,ebp ; pop ebp "
     "; ret (x86 Android)", "x86",
     "55 89 e5 83 e4 fc b8 0a 00 00 00 89 ec 5d c3", 10),
    ("push {r7,lr} ; mov r7,sp ; movs r0 ; pop {r7,pc} (armv7 Android, "
     "Thumb)", "thumb", "80 b5 6f 46 0a 20 80 bd", 10),
    ("push {r11,lr} ; mov r11,sp ; mov r0 ; pop {r11,pc} (armv7 Android, "
     "ARM)", "arm", "00 48 2d e9 0d b0 a0 e1 07 00 a0 e3 00 88 bd e8", 7),
]

# Near misses of the Android shapes: (label, kind, hex). Each differs from a
# recorded vector in one instruction that could change what r0 / eax holds at
# the return (or in which instruction set the bytes are read), so each must
# read None: these decoders have no "close enough".
LEAF_REFUSALS = [
    ("x86 Android with a 16-byte realignment (and esp,-16)", "x86",
     "55 89 e5 83 e4 f0 b8 0a 00 00 00 89 ec 5d c3"),
    ("x86 Android with no `mov esp, ebp` before the pop", "x86",
     "55 89 e5 83 e4 fc b8 0a 00 00 00 90 90 5d c3"),
    ("x86 Android returning through `ret 4`", "x86",
     "55 89 e5 83 e4 fc b8 0a 00 00 00 89 ec 5d c2 04 00"),
    ("Thumb bytes read as ARM", "arm", "80 b5 6f 46 0a 20 80 bd"),
    ("ARM bytes read as Thumb", "thumb",
     "00 48 2d e9 0d b0 a0 e1 07 00 a0 e3 00 88 bd e8"),
    ("Thumb `movs r1, #10` (the wrong register)", "thumb",
     "80 b5 6f 46 0a 21 80 bd"),
    ("Thumb with an instruction between the movs and the pop", "thumb",
     "80 b5 6f 46 0a 20 01 30 80 bd"),
    ("Thumb with no frame (movs r0 ; bx lr)", "thumb", "0a 20 70 47"),
    ("ARM `mov r0, #7` with a rotation (so not 7)", "arm",
     "00 48 2d e9 0d b0 a0 e1 07 04 a0 e3 00 88 bd e8"),
    ("ARM `mvn r0, #7`", "arm",
     "00 48 2d e9 0d b0 a0 e1 07 00 e0 e3 00 88 bd e8"),
    ("ARM popping {r11, lr} and not returning", "arm",
     "00 48 2d e9 0d b0 a0 e1 07 00 a0 e3 00 48 bd e8"),
]


def decode_leaf(kind, code):
    """One leaf decoder, called directly (never through decode_abi)."""
    if kind == "arm64":
        return GATE.decode_return_constant_arm64(code)
    if kind in ("thumb", "arm"):
        return GATE.decode_return_constant_armv7(code, kind == "thumb")
    return GATE.decode_return_constant(code)


def armv7_elf(code, thumb, symbol="t_abi_version"):
    """A 32-bit ARM ELF read_elf can walk, exporting `symbol` over `code`.

    The smallest file with what read_elf reads: one PT_LOAD over the whole
    file (so an address is its offset), .dynsym, .dynstr and .shstrtab. The
    symbol's value is the code's EVEN address with bit 0 set when `thumb`,
    which is how a 32-bit ARM symbol says which instruction set it is in; a
    reader that leaves the bit on reads the function one byte late."""
    ehsize, phsize, shsize = 52, 32, 40
    code_off = ehsize + phsize                       # 84: even
    dynstr = b"\0" + symbol.encode("ascii") + b"\0"
    dynstr_off = code_off + len(code) + (-len(code) % 4)
    dynsym_off = dynstr_off + len(dynstr) + (-len(dynstr) % 4)
    # STB_GLOBAL << 4 | STT_FUNC, defined in section 1.
    dynsym = bytes(16) + struct.pack("<IIIBBH", 1, code_off | (1 if thumb else 0),
                                     len(code), 0x12, 0, 1)
    shstr = b"\0.dynsym\0.dynstr\0.shstrtab\0"
    shstr_off = dynsym_off + len(dynsym)
    sh_off = shstr_off + len(shstr) + (-len(shstr) % 4)

    def shdr(name, sh_type, offset, size, link=0, entsize=0):
        return struct.pack("<IIIIIIIIII", name, sh_type, 2, offset, offset,
                           size, link, 0, 4, entsize)

    sections = (bytes(shsize)
                + shdr(1, 11, dynsym_off, len(dynsym), link=2, entsize=16)
                + shdr(9, 3, dynstr_off, len(dynstr))
                + shdr(17, 3, shstr_off, len(shstr)))
    total = sh_off + len(sections)
    head = bytearray(ehsize)
    head[0:4] = b"\x7fELF"
    head[4], head[5], head[6] = 1, 1, 1
    struct.pack_into("<HH", head, 16, 3, 0x28)       # ET_DYN, EM_ARM
    struct.pack_into("<II", head, 28, ehsize, sh_off)
    struct.pack_into("<HHHHHH", head, 40, ehsize, phsize, 1, shsize, 4, 3)
    phdr = struct.pack("<IIIIIIII", 1, 0, 0, 0, total, total, 5, 4096)
    image = bytearray(total)
    image[0:ehsize] = head
    image[ehsize:ehsize + phsize] = phdr
    image[code_off:code_off + len(code)] = code
    image[dynstr_off:dynstr_off + len(dynstr)] = dynstr
    image[dynsym_off:dynsym_off + len(dynsym)] = dynsym
    image[shstr_off:shstr_off + len(shstr)] = shstr
    image[sh_off:] = sections
    return bytes(image)


class VectorMemory:
    """The five-member view decode_msvc_guarded reads (the same one PeImage
    provides), over recorded chunks instead of a file."""

    def __init__(self, vec):
        self.machine = vec["machine"]
        self.chunks = {vec["fn_va"]: bytearray.fromhex(vec["fn"])}
        if "check" in vec:
            self.chunks[vec["check_va"]] = bytearray.fromhex(vec["check"])
        self.cookie = vec["cookie"]
        self.exec_ranges = vec["exec"]
        self.write_ranges = vec["write"]

    def read_va(self, va, count):
        for base, blob in self.chunks.items():
            if base <= va < base + len(blob):
                return bytes(blob[va - base:va - base + count])
        return b""

    def is_exec_va(self, va):
        return any(lo <= va < hi for lo, hi in self.exec_ranges)

    def is_writable_va(self, va):
        return any(lo <= va < hi for lo, hi in self.write_ranges)

    def security_cookie_va(self):
        if self.cookie is None:
            return None, "the image has no load-config directory"
        return self.cookie, None


# --------------------------------------------------------------------------
# The byte classes, from this file's own reading of the two shapes. Offsets
# are into the function (or the check), computed from instruction lengths
# written out here, NOT taken from the gate's MSVC_GUARDED_* tables - so a
# table that declared an operand in the wrong place would disagree with this.
# --------------------------------------------------------------------------

def layout_x86():
    # push ebp(1) mov ebp,esp(2) push -1(2) | push imm32 at +5: handler +6..+9
    # mov eax,fs:0(6) push(1) mov eax,[m32](5) xor(2) push(1) lea(3)
    # mov fs:0,eax(6) = +34 | b8 at +34: value +35..+38 | the rest is 15
    # bytes: mov ecx(3) mov fs:0,ecx(7) pop(1) mov esp(2) pop(1) ret(1).
    return {"length": 54, "value": (35, 4), "free": [(6, 4)],
            "opcode_before_value": 34}


def layout_x64(frame32, cont5):
    f = 4 if frame32 else 1
    c = 5 if cont5 else 2
    value = 3 + f + 7 + 3 + 5 + 1           # sub, mov rax, xor, mov [rsp]
    cont = value + 4 + 2                    # past the imm32 and the jmp
    call = cont + c + 5 + 3                 # past mov rcx and xor rcx
    # skip_at is the jmp's rel8 byte; slot and reload are the disp8 bytes of
    # the cookie's store and reload.
    return {"length": call + 5 + 3 + f + 1, "value": (value, 4),
            "free": [(cont + 1, 4)] if cont5 else [],
            "opcode_before_value": value - 1, "skip_at": cont - 1,
            "slot": value - 2, "reload": call - 4,
            "call_rel": call + 1, "call_next": call + 5}


def layout_check():
    # cmp(7) jne(2) rol(4) test(5) jne(2) ret(1) ror(4) | e9 at +25, its
    # rel32 +26..+29 is the failure jmp's target: FREE.
    return {"length": 30, "free": [(26, 4)]}


def layout_for(fn_bytes, machine):
    """The layout for real or recorded bytes, or None for a variant this
    file does not know (the caller then has nothing to classify)."""
    if machine == "x86":
        return layout_x86()
    if bytes(fn_bytes[:3]) == b"\x48\x83\xec":
        frame32 = False
    elif bytes(fn_bytes[:3]) == b"\x48\x81\xec":
        frame32 = True
    else:
        return None
    probe = layout_x64(frame32, False)
    cont = probe["skip_at"] + 1
    return layout_x64(frame32, fn_bytes[cont] == 0xB8)


def in_spans(offset, spans):
    return any(lo <= offset < lo + n for lo, n in spans)


def decode(mem, fn_va):
    return GATE.decode_msvc_guarded(mem, fn_va)


# --------------------------------------------------------------------------
# Leg 2: named mutants.
# --------------------------------------------------------------------------

def mutant(vec, fn=None, check_=None, cookie="keep", exec_=None):
    """A VectorMemory for `vec` with edits: fn/check are {offset: byte}."""
    mem = VectorMemory(vec)
    for off, byte in (fn or {}).items():
        mem.chunks[vec["fn_va"]][off] = byte
    for off, byte in (check_ or {}).items():
        mem.chunks[vec["check_va"]][off] = byte
    if cookie != "keep":
        mem.cookie = cookie
    if exec_ is not None:
        mem.exec_ranges = exec_
    return mem


def rel32_edit(offset, value):
    return {offset + i: b for i, b in enumerate(struct.pack("<i", value))}


def rebuilt(vec, fn_bytes):
    """A VectorMemory for `vec` whose function bytes are replaced WHOLE: for a
    mutant, or a synthesized vector, whose length differs from the recording
    (the offset edits of mutant() cannot insert or delete a byte)."""
    mem = VectorMemory(vec)
    mem.chunks[vec["fn_va"]] = bytearray(fn_bytes)
    return mem


def longest_x64(vec):
    """`vec` (an imm32-frame x64 recording with the two-byte `xor eax, eax`
    continuation) rewritten to the LONGEST shape the gate's table accepts:
    the same function with the five-byte `mov eax, -1` continuation, the jmp
    widened to skip it and the call's rel32 moved back by the three bytes the
    call itself moved on, so it still reaches the same check. 55 bytes, which
    is what GUARDED_READ has to cover; no committed DLL has this combination,
    so without it nothing would notice a read cut below it."""
    fn = bytearray.fromhex(vec["fn"])
    short, long_ = layout_x64(True, False), layout_x64(True, True)
    cont = short["skip_at"] + 1
    rel = struct.unpack_from("<i", fn, short["call_rel"])[0]
    out = (fn[:short["skip_at"]] + bytes([5]) + bytes.fromhex("b8 ff ff ff ff")
           + fn[cont + 2:])
    struct.pack_into("<i", out, long_["call_rel"], rel - 3)
    return out


def named_mutants():
    by_label = {v["label"]: v for v in VECTORS}
    x86 = by_label["torrentxt x86-win32"]
    x64 = by_label["torrentxt x86_64-win32"]         # imm32 frame, xor cont
    x64b = by_label["enetxt x86_64-win32"]           # imm8 frame, mov cont
    lay = layout_x64(True, False)
    layb = layout_x64(False, True)
    call_rel = struct.unpack_from("<i", bytes.fromhex(x64["fn"]),
                                  lay["call_rel"])[0]
    cases = [
        # -- one fixed byte changed
        ("x86: EH state push -2 instead of -1 (one fixed byte)", x86,
         mutant(x86, fn={4: 0xFE}), "expected `6a ff`"),
        ("x64: xor rcx, rsp becomes xor rcx, rcx (one fixed byte)", x64,
         mutant(x64, fn={lay["call_rel"] - 2: 0xC9}), "expected `48 33 cc`"),
        # -- the immediate does not go to eax, or does not stay there
        ("x86: mov ecx, imm32 where mov eax, imm32 stood", x86,
         mutant(x86, fn={34: 0xB9}), "expected `b8`"),
        ("x64: mov ecx, imm32 where mov eax, imm32 stood", x64,
         mutant(x64, fn={lay["opcode_before_value"]: 0xB9}), "expected `b8`"),
        ("x86: eax reloaded from [ebp-0Ch] after the mov (8b 45 f4)", x86,
         mutant(x86, fn={40: 0x45}), "expected `8b 4d f4`"),
        ("x64: jmp +0 falls into the catch continuation (returns 0)", x64,
         mutant(x64, fn={lay["skip_at"]: 0x00}), "jmp skips 0 byte"),
        ("x64: jmp +0 falls into mov eax, -6 (enetxt's catch value)", x64b,
         mutant(x64b, fn={layb["skip_at"]: 0x00}), "jmp skips 0 byte"),
        # -- the call target
        ("x64: call target moved one byte on", x64,
         mutant(x64, fn=rel32_edit(lay["call_rel"], call_rel + 1)),
         "not __security_check_cookie's shape"),
        ("x64: call target moved into the function itself", x64,
         mutant(x64, fn=rel32_edit(lay["call_rel"], -lay["call_next"])),
         "not __security_check_cookie's shape"),
        ("x64: the check compares a different address", x64,
         mutant(x64, check_={3: 0x5A}), "compares against"),
        ("x64: the check's ret becomes retf (cb)", x64,
         mutant(x64, check_={20: 0xCB}), "expected `c3`"),
        ("x64: the check's jne +0x10 becomes jne +0x0f", x64,
         mutant(x64, check_={8: 0x0F}), "expected `75 10`"),
        # -- the frame
        ("x64: cookie reloaded from a different slot", x64,
         mutant(x64, fn={lay["reload"]: 0x68}), "reloaded from"),
        ("x64: cookie slot on the return address (store and reload +0x68)",
         x64b, mutant(x64b, fn={layb["slot"]: 0x68, layb["reload"]: 0x68}),
         "return address"),
        ("x64: epilogue releases 0x78, prologue allocates 0x88", x64,
         mutant(x64, fn={lay["length"] - 5: 0x78}),
         "releases a different frame"),
        ("x64 (imm8): a negative frame, sub rsp, -0x18", x64b,
         mutant(x64b, fn={3: 0xE8, 47: 0xE8}), "negative immediate"),
        # The four below change TWO places consistently, which no single-byte
        # flip in leg 3 can do; each check they pin survived removal from the
        # gate until they were added (review, 2026-09-26).
        ("x64 (imm32): a negative frame, sub and add rsp, 0x80000088", x64,
         mutant(x64, fn={6: 0x80, lay["length"] - 2: 0x80}),
         "negative immediate"),
        # imm32 0x88 against imm8 0x88: equal raw immediates, but the imm8 is
        # sign-extended, so the epilogue is add rsp, -0x78 and `ret` pops from
        # 0x100 bytes below the return address. The encoding comparison is
        # the only thing that refuses it.
        ("x64: sub rsp, 0x88 (imm32) released by add rsp, 0x88 as an imm8 "
         "(add rsp, -0x78)", x64,
         rebuilt(x64, bytes.fromhex(x64["fn"])[:lay["length"] - 8]
                 + bytes.fromhex("48 83 c4 88 c3")),
         "add rsp, -0x78 (imm8)"),
        # A disp8 is sign-extended too: 0xf8 is [rsp-8], BELOW rsp, which an
        # unsigned reading placed inside a 0x100-byte frame.
        ("x64: cookie slot disp8 0xf8 (= [rsp-8]) in a 0x100-byte frame", x64,
         mutant(x64, fn={3: 0x00, 4: 0x01, lay["length"] - 5: 0x00,
                         lay["length"] - 4: 0x01, lay["slot"]: 0xF8,
                         lay["reload"]: 0xF8}),
         "is negative, so the store is [rsp-0x8]"),
        ("x64: the check's failure jmp moved outside every executable section",
         x64, mutant(x64, check_=rel32_edit(26, 0x100000)),
         "the check's failure jmp"),
        # -- the cookie and the image's records
        ("x86: cookie read from 4 bytes past SecurityCookie", x86,
         mutant(x86, fn={18: 0x04}), "not the load config's"),
        ("x64: cookie rip-relative displacement off by 8", x64,
         mutant(x64, fn={10: 0x9a}), "not the load config's"),
        ("x86: the image records no /GS cookie", x86,
         mutant(x86, cookie=None), "no load-config"),
        ("x64: the image records no /GS cookie", x64,
         mutant(x64, cookie=None), "no load-config"),
        ("x64: SecurityCookie is not in a writable section", x64,
         mutant(x64, cookie=0x180001000), "not in a writable section"),
        ("x86: the EH handler outside every executable section", x86,
         mutant(x86, exec_=[(0x10001000, 0x10600000)]), "EH handler"),
        # The reason names the CALL TARGET: with the failure jmp's target also
        # outside this range, "not in an executable section" alone was
        # satisfied by the check below it, so removing the call-target check
        # from the gate left this mutant green (review, 2026-09-26).
        ("x64: the call target outside every executable section", x64,
         mutant(x64, exec_=[(0x180001000, 0x180200000)]),
         "the call target %#x is not in an executable section"
         % x64["check_va"]),
    ]
    return cases


# --------------------------------------------------------------------------
# Leg 3: every byte flipped.
# --------------------------------------------------------------------------

FLIPS = (0x01, 0x80, 0xFF)


def sweep(mem, fn_va, fn_blob, check_va, check_blob, value, label):
    """Flip every byte of the function (and its check); see leg 3 above.

    `fn_blob` / `check_blob` are the MUTABLE buffers `mem` reads through, so
    each flip is one in-place write and one restore. Returns the tallies."""
    layout = layout_for(fn_blob, mem.machine)
    if not check(layout is not None, f"{label}: no layout for these bytes"):
        return None
    tallies = {"refused": 0, "value": 0, "free": 0, "free_refused": 0,
               "bytes": 0}
    # The layout is held against the bytes before anything relies on it.
    check(layout["length"] <= len(fn_blob)
          and fn_blob[layout["opcode_before_value"]] == 0xB8
          and struct.unpack_from("<I", bytes(fn_blob), layout["value"][0])[0]
          == value,
          f"{label}: this file's layout does not fit the bytes")
    spans = [(fn_blob, fn_va, layout, "fn")]
    if check_blob is not None:
        spans.append((check_blob, check_va, layout_check(), "check"))
    for blob, _base, lay, part in spans:
        for off in range(lay["length"]):
            tallies["bytes"] += 1
            for flip in FLIPS:
                old = blob[off]
                blob[off] = old ^ flip
                got, why = decode(mem, fn_va)
                if part == "fn" and in_spans(off, [lay["value"]]):
                    want = struct.unpack_from("<I", bytes(blob),
                                              lay["value"][0])[0]
                    if check(got == want, f"{label}: value byte +{off:#x} "
                             f"^{flip:#x} read {got}, not {want} ({why})"):
                        tallies["value"] += 1
                elif in_spans(off, lay["free"]):
                    if check(got in (None, value), f"{label}: free byte "
                             f"{part}+{off:#x} ^{flip:#x} changed the value "
                             f"to {got}"):
                        tallies["free"] += 1
                        if got is None:
                            tallies["free_refused"] += 1
                else:
                    if check(got is None, f"{label}: {part}+{off:#x} "
                             f"^{flip:#x} ({old:02x} -> {old ^ flip:02x}) "
                             f"was ACCEPTED as {got} - the decoder took a "
                             f"deviation"):
                        tallies["refused"] += 1
                blob[off] = old
    got, _ = decode(mem, fn_va)
    check(got == value, f"{label}: the sweep did not restore the bytes")
    return tallies


# --------------------------------------------------------------------------
# Leg 4 helpers: the live tree.
# --------------------------------------------------------------------------

def committed_libraries():
    """(member, platform, fmt, path) for every committed ELF and PE.

    The fat dylibs and the web archives have their own legs (main, leg 6)."""
    out = []
    for member in GATE.MEMBERS:
        for plat, (suffix, fmt) in sorted(GATE.PLATFORMS.items()):
            path = os.path.join(ROOT, member["name"], "src", "code", plat,
                                f"{member['lib']}.{suffix}")
            # The fat dylibs are per-slice pairs, walked separately in main.
            if fmt not in ("macho", "wasm") and os.path.isfile(path):
                out.append((member, plat, fmt, path))
    return out


def objdump_listing(path, lo, hi):
    tool = shutil.which("objdump")
    out = subprocess.run([tool, "-d", "-M", "intel",
                          f"--start-address={lo:#x}", f"--stop-address={hi:#x}",
                          path], capture_output=True, text=True,
                         timeout=120).stdout
    rows = []
    for line in out.splitlines():
        m = re.match(r"^\s*([0-9a-f]+):\t([0-9a-f ]+?)\s*(?:\t(\S+)\s*(.*))?$",
                     line)
        if not m:
            continue
        nbytes = len(m.group(2).split())
        if m.group(3) is None:            # a continuation line of bytes
            if rows:
                rows[-1][1] += nbytes
            continue
        rows.append([int(m.group(1), 16), nbytes, m.group(3),
                     m.group(4).strip()])
    return rows


def objdump_supports_pe():
    tool = shutil.which("objdump")
    if tool is None:
        return "objdump is not installed"
    try:
        targets = subprocess.run([tool, "-i"], capture_output=True, text=True,
                                 timeout=60).stdout
    except (OSError, subprocess.TimeoutExpired) as exc:
        return f"objdump -i did not run ({exc})"
    missing = [t for t in ("pei-i386", "pei-x86-64") if t not in targets]
    return f"this objdump lacks {missing}" if missing else None


# The x64 execution leg's child. It maps every section of the DLL at its RVA
# inside one anonymous read-write-execute mapping (no imports, no
# relocations: the guarded x64 path is RIP-relative throughout and calls
# nothing outside the image), optionally patches one byte, and calls the
# function with no arguments. A child process, so a crash is a report.
#
# Its output separates the ways it can end, and none of them is a SKIP: the
# leg's one SKIP is exec_host_reason(), which asks the host for the same
# mapping first. `NOMAP <why>` with exit 3: the child was refused the
# read-write-execute mapping the parent was just granted. `MAPPED` (flushed
# after the mapping, before the call) then the value: the answer.
# `MAPPED` and then anything else - a signal, a hang, no value - is the
# function the decoder accepted being ENTERED and not returning, which
# contradicts the decoder's claim "this path returns N": a FAILURE. Any other
# ending is the harness itself broken: a FAILURE too, so a lost marker cannot
# quietly turn the leg into a SKIP. The first version made every child failure
# a SKIP, and three x64 functions that all crashed left the leg green with
# three SKIP lines (review, 2026-09-26); main() now also proves the split on
# every run with an int3 planted at an entry, which must come back "entered".
EXEC_CHILD = r"""
import ctypes, mmap, struct, sys
path, rva, patch_off, patch_byte = sys.argv[1], int(sys.argv[2], 16), \
    int(sys.argv[3]), int(sys.argv[4])
data = open(path, "rb").read()
coff = struct.unpack_from("<I", data, 0x3c)[0] + 4
nsec, optsz = struct.unpack_from("<HH", data, coff + 2)[0], \
    struct.unpack_from("<H", data, coff + 16)[0]
opt = coff + 20
size = struct.unpack_from("<I", data, opt + 56)[0]
try:
    buf = mmap.mmap(-1, size, flags=mmap.MAP_PRIVATE | mmap.MAP_ANONYMOUS,
                    prot=mmap.PROT_READ | mmap.PROT_WRITE | mmap.PROT_EXEC)
except (OSError, ValueError) as exc:
    print("NOMAP %s" % exc)
    sys.exit(3)
for i in range(nsec):
    b = opt + optsz + 40 * i
    vsize, va, rsize, rptr = struct.unpack_from("<IIII", data, b + 8)
    n = min(rsize, vsize) if vsize else rsize
    buf[va:va + n] = data[rptr:rptr + n]
if patch_off >= 0:
    buf[rva + patch_off] = patch_byte
base = ctypes.addressof(ctypes.c_char.from_buffer(buf))
fn = ctypes.CFUNCTYPE(ctypes.c_int)(base + rva)
sys.stdout.write("MAPPED\n")
sys.stdout.flush()
print(fn())
"""


def execute_x64(path, rva, patch=None):
    """Run the function natively in a child: (value, why, kind).

    kind "value": it returned `value`. "host": the child was refused the
    mapping. "entered": the function was entered and returned no value (a
    crash or a hang inside it). "harness": the child ended any other way.
    The caller has already asked the host for the mapping itself
    (exec_host_reason), so none of the last three is a SKIP there."""
    off, byte = patch if patch else (-1, 0)
    try:
        done = subprocess.run([sys.executable, "-c", EXEC_CHILD, path,
                               f"{rva:x}", str(off), str(byte)],
                              capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired as exc:
        partial = exc.stdout or b""
        if isinstance(partial, bytes):
            partial = partial.decode("ascii", "replace")
        entered = partial.splitlines()[:1] == ["MAPPED"]
        return (None, f"the child did not complete ({exc})",
                "entered" if entered else "harness")
    except OSError as exc:
        return None, f"the child did not start ({exc})", "harness"
    lines = done.stdout.strip().splitlines()
    if done.returncode == 3 and len(lines) == 1 and lines[0].startswith("NOMAP"):
        return None, f"the host refused an RWX mapping ({lines[0][6:]})", "host"
    tail = (done.stderr.strip().splitlines()
            or [f"exit status {done.returncode}, no diagnostic"])[-1]
    if lines[:1] != ["MAPPED"]:
        return (None, f"the child ended before the call ({tail}; stdout "
                f"{done.stdout.strip()!r})", "harness")
    if done.returncode != 0:
        return None, f"the child failed inside the call ({tail})", "entered"
    if len(lines) == 2 and re.fullmatch(r"-?\d+", lines[1]):
        return int(lines[1]), None, "value"
    return None, f"the call printed {done.stdout.strip()!r}", "entered"


def exec_host_reason():
    """Why this host cannot run the execution leg, or None. The ONLY source
    of that leg's SKIP: it asks the host for an RWX mapping itself, so a
    child that reports one refused on a host that just granted it is a
    harness failure, not a second way to skip."""
    if not sys.platform.startswith("linux"):
        return f"the host is {sys.platform}, not Linux"
    if platform.machine() not in ("x86_64", "AMD64"):
        return f"the host CPU is {platform.machine()}, not x86-64"
    try:
        import mmap
        mmap.mmap(-1, 4096, flags=mmap.MAP_PRIVATE | mmap.MAP_ANONYMOUS,
                  prot=mmap.PROT_READ | mmap.PROT_WRITE
                  | mmap.PROT_EXEC).close()
    except (OSError, ValueError, AttributeError) as exc:
        return f"the host refuses a read-write-execute mapping ({exc})"
    return None


# --------------------------------------------------------------------------

def ar_archive(members):
    """A GNU ar image of (name, bytes) members, for leg 6's refusals."""
    out = bytearray(b"!<arch>\n")
    for name, body in members:
        header = (f"{name}/".ljust(16) + "0".ljust(12) + "0".ljust(6)
                  + "0".ljust(6) + "644".ljust(8) + str(len(body)).ljust(10)
                  + "`\n").encode("ascii")
        out += header + body + (b"\n" if len(body) & 1 else b"")
    return bytes(out)


def leg6():
    """The web archives (wasm32-emscripten, 2026-10-21).

    The constant decoder on synthesized bodies; each committed archive's
    legs through the gate's own check_wasm_archive, green as committed and
    red for a table that misses a bind, an ABI that moved, and a missing
    table function; the reader's data strings shown to be the DATA, not the
    symbol table; and the archive container refusals."""
    counted = 0
    for label, body, value in (
            ("i32.const 11", b"\x00\x41\x0b\x0b", 11),
            ("i32.const 300 (two LEB bytes)", b"\x00\x41\xac\x02\x0b", 300),
            ("i32.const -1", b"\x00\x41\x7f\x0b", -1),
            ("a local declared", b"\x01\x01\x7f\x41\x0b\x0b", None),
            ("a second instruction", b"\x00\x41\x0b\x1a\x41\x0b\x0b", None),
            ("i64.const", b"\x00\x42\x0b\x0b", None),
            ("no end", b"\x00\x41\x0b", None),
            ("empty", b"", None)):
        got = GATE.decode_wasm_constant(body)
        check(got == value, f"wasm constant {label}: decodes to {got}, not "
              f"{value}")
    for member in GATE.MEMBERS:
        if "wasm32-emscripten" not in member["ships"]:
            continue
        path = os.path.join(ROOT, member["name"], "src", "code",
                            "wasm32-emscripten", member["lib"] + ".a")
        if not check(os.path.isfile(path), f"{path}: declared, not there"):
            continue
        binds, _ = GATE.binds_from_lcb(member["lcb"], member["lib"])
        defs = GATE.shim_definitions(member["shim"], member["prefix"])
        want = GATE.shim_abi(member["abi_header"], member["abi_define"])
        where = f"{member['name']} wasm32-emscripten"

        def run(binds_=binds, want_=want, reader=None):
            problems, skips = [], []
            stats = {"libs": 0, "binds": 0, "abi": 0, "wasm": 0}
            saved = GATE.read_wasm_archive
            if reader:
                GATE.read_wasm_archive = reader
            try:
                GATE.check_wasm_archive(member, path, where, binds_, defs,
                                        want_, problems, skips, stats)
            finally:
                GATE.read_wasm_archive = saved
            return problems, skips, stats

        problems, skips, stats = run()
        check(not problems and stats["abi"] == 1,
              f"{where}: as committed, {problems[:2]}, {stats['abi']} ABI")
        exports, strings, body_of = GATE.read_wasm_archive(path)
        table = member["lib"] + "_web_exports"
        check(table in exports and table not in strings,
              f"{where}: the table function should be a symbol and not a "
              f"data string (the strings are read from the symbol table?)")
        check(binds <= strings, f"{where}: binds missing from the table")
        problems, _, _ = run(binds_=binds | {"zz_not_in_the_table"})
        check(any("_web_exports()'s table does not name" in p
                  for p in problems), f"{where}: a bind missing from the "
              f"table was not refused: {problems[:2]}")
        problems, _, _ = run(want_=want + 1)
        check(any("predates an ABI change" in p for p in problems),
              f"{where}: an ABI that moved was not refused")
        problems, _, _ = run(reader=lambda p_: (exports - {table}, strings,
                                                 body_of))
        check(any(f"defines no global {table}()" in p for p in problems),
              f"{where}: a missing table function was not refused")
        counted += 1
    obj = GATE.ar_objects(open(path, "rb").read())[0]
    for label, image, reason in (
            ("two objects", ar_archive([obj, ("b.o", obj[1])]),
             "2 WebAssembly objects"),
            ("no object", ar_archive([("x.o", b"\x7fELF" + b"\0" * 12)]),
             "0 WebAssembly objects"),
            ("cut short", ar_archive([obj])[:-100], "past the end")):
        fd, tmp = tempfile.mkstemp(suffix=".a")
        os.close(fd)
        try:
            with open(tmp, "wb") as fh:
                fh.write(image)
            try:
                GATE.read_wasm_archive(tmp)
                check(False, f"web archive with {label}: accepted")
            except GATE.ReadError as exc:
                check(reason in str(exc), f"web archive with {label}: "
                      f"refused for {exc}, not {reason!r}")
        finally:
            os.remove(tmp)
    print(f"{TAG}: leg 6 - {counted} committed web archives pass the gate's "
          f"legs and are refused with a table missing a bind, a moved ABI "
          f"or no table function; the constant decoder and the container "
          f"refusals hold")


# --------------------------------------------------------------------------
# Leg 7: the .lcb files that are not a member's binding (2026-11-21).
# --------------------------------------------------------------------------

def leg7():
    """BINDLESS_LCB and TEST_LCB, on files written here: a clean pair of each
    passes, and each way an entry can lie is refused by name. Then the live
    tables, which must be clean, and the coverage guard, which must know
    every entry of both."""
    good_lcb = "module t\nhandler T()\nend handler\nend module\n"
    bind = ('private foreign handler _r() returns nothing '
            'binds to "c:lib>tm_reset!cdecl"\n')
    with tempfile.TemporaryDirectory(prefix="test-binary-freshness-7-") as root:
        def put(rel, text):
            path = os.path.join(root, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8") as fh:
                fh.write(text)
        put("m/a.lcb", good_lcb)
        put("m/b.lcb", "module b\n" + bind + "end module\n")
        put("m/c.lcb", "module c\n" + bind.replace("tm_reset", "tm_gone")
            + "end module\n")
        put("m/d.lcb", "module d\n" + bind.replace("c:lib>", "c:other>")
            + "end module\n")
        put("m/e.lcb", "module e\n" + bind.replace("tm_reset", "tm_declared")
            + "end module\n")
        put("m/mock.c", "/* int tm_gone(void) is named in a comment only */\n"
            "int tm_declared(void);\n"
            "int tm_reset(void) { return 0; }\n"
            "static int tm_hidden(void) { return 1; }\n")
        cases = [
            ("a bindless module with no bind is clean",
             {"m/a.lcb": "x"}, {}, None),
            ("a bindless module that binds is refused",
             {"m/b.lcb": "x"}, {}, "BINDLESS_LCB says it binds nothing"),
            ("a stale bindless entry is refused",
             {"m/gone.lcb": "x"}, {}, "BINDLESS_LCB names m/gone.lcb"),
            ("a test module whose binds its source defines is clean",
             {}, {"m/b.lcb": ("lib", "m/mock.c", "tm_", "x")}, None),
            ("a test bind its source names only in a comment is refused",
             {}, {"m/c.lcb": ("lib", "m/mock.c", "tm_", "x")},
             "does not define"),
            ("a test bind its source only declares (a prototype) is "
             "refused", {}, {"m/e.lcb": ("lib", "m/mock.c", "tm_", "x")},
             "does not define"),
            ("a test bind into another library is refused",
             {}, {"m/d.lcb": ("lib", "m/mock.c", "tm_", "x")},
             "TEST_LCB says its binds name lib"),
            ("a test module that binds nothing is refused",
             {}, {"m/a.lcb": ("lib", "m/mock.c", "tm_", "x")},
             "parsed 0 binds"),
            ("a test module whose source is missing is refused",
             {}, {"m/b.lcb": ("lib", "m/none.c", "tm_", "x")},
             "does not exist"),
            ("a stale test entry is refused",
             {}, {"m/gone.lcb": ("lib", "m/mock.c", "tm_", "x")},
             "TEST_LCB names m/gone.lcb"),
        ]
        for label, bindless, test_lcb, want in cases:
            problems, stats = [], {}
            GATE.check_non_binding_lcb(problems, stats, root=root,
                                       bindless=bindless, test_lcb=test_lcb)
            if want is None:
                check(not problems, f"leg 7: {label}: {problems[:2]}")
            else:
                check(any(want in p for p in problems),
                      f"leg 7: {label}: not refused for it ({problems[:2]})")
    # A declaration is not a definition (release run 46571526482, 2026-12-01:
    # aixt's shim declares two helpers aix_audio.c defines hidden, and the
    # source oracle demanded them as exports). A prototype alone is left out,
    # single-line or wrapped, `extern "C"` or not; a prototype followed by its
    # definition still counts once; a definition whose parameter list holds a
    # function pointer, or whose `)` is followed by something other than `;`,
    # still counts; static stays out.
    shim = ('extern "C" int tm_helper(const char *path, float **out);\n'
            'extern "C" void tm_free(float *samples);\n'
            'int tm_wrapped(int a,\n'
            '               int b);\n'
            'int tm_both(void);\n'
            'int tm_both(void) { return 0; }\n'
            'extern "C" TM_API int TM_CALL tm_api(int a)\n{\n    return a;\n}\n'
            'int tm_cb(void (*cb)(int), int n) { return n; }\n'
            'int tm_attr(void) __attribute__((used));\n'
            'int tm_attr(void) { return 1; }\n'
            'int tm_noexcept(void) noexcept { return 2; }\n'
            'static int tm_static(void) { return 3; }\n')
    got = GATE.definitions_in(shim, "tm_")
    want = {"tm_both", "tm_api", "tm_cb", "tm_attr", "tm_noexcept"}
    check(got == want, f"leg 7: definitions_in read {sorted(got)}, not "
          f"{sorted(want)} (a prototype is not a definition; a definition is)")
    # And the live shim that taught it: aixt's two hidden helpers are not read
    # as definitions, and every function its .lcb binds still is.
    aixt = next((m for m in GATE.MEMBERS if m["name"] == "aixt"), None)
    if check(aixt is not None, "leg 7: no aixt row in MEMBERS"):
        defs = GATE.shim_definitions(aixt["shim"], aixt["prefix"])
        binds, _ = GATE.binds_from_lcb(aixt["lcb"], aixt["lib"])
        check(not ({"aix_audio_decode_16k", "aix_audio_free"} & defs),
              "leg 7: aixt's hidden helpers read as shim definitions again")
        check(binds and binds <= defs,
              f"leg 7: aixt binds {sorted(binds - defs)[:4]} its shim no "
              f"longer reads as defined")
    problems, stats = [], {}
    GATE.check_non_binding_lcb(problems, stats)
    check(not problems, f"leg 7: the live tables are not clean: {problems[:3]}")
    check(stats.get("bindless", 0) == len(GATE.BINDLESS_LCB),
          f"leg 7: the gate held {stats.get('bindless', 0)} bindless modules, "
          f"the table names {len(GATE.BINDLESS_LCB)}")
    # The coverage guard must know both tables: drop one entry of each and it
    # must name the file it no longer knows.
    for table in ("BINDLESS_LCB", "TEST_LCB"):
        live = getattr(GATE, table)
        if not live:
            continue
        dropped = sorted(live)[0]
        setattr(GATE, table, {k: v for k, v in live.items() if k != dropped})
        try:
            problems = []
            GATE.assert_table_covers_tree(problems)
        finally:
            setattr(GATE, table, live)
        check(any(dropped in p and "no MEMBERS row names" in p
                  for p in problems),
              f"leg 7: with {dropped} left out of {table}, the coverage guard "
              f"did not name it")
    print(f"{TAG}: leg 7 - {len(cases)} cases of BINDLESS_LCB and TEST_LCB on "
          f"files written here, a prototype never read as a definition, the "
          f"live tables clean, and the coverage guard naming an entry of each "
          f"that is left out")


def leg8():
    """The BUILT companion (mssqlxt's freetds, 2026-11-30): both or neither,
    and the platform's format, on files written here."""
    import tempfile
    row = next(m for m in GATE.MEMBERS if m["name"] == "mssqlxt")
    elf = b"\x7fELF" + b"\0" * 60
    pe = b"MZ" + b"\0" * 62
    cases = [
        ("both, both ELF", {"mssqlxt.so": elf, "freetds.so": elf}, None),
        ("the shim alone", {"mssqlxt.so": elf}, "freetds.so is missing"),
        ("the companion alone", {"freetds.so": elf}, "here without mssqlxt.so"),
        ("a PE where an ELF belongs", {"mssqlxt.so": elf, "freetds.so": pe}, "promises ELF"),
    ]
    with tempfile.TemporaryDirectory() as tmp:
        for label, files, want in cases:
            pdir = os.path.join(tmp, label.replace(" ", "-").replace(",", ""))
            os.makedirs(pdir)
            for fn, data in files.items():
                with open(os.path.join(pdir, fn), "wb") as fh:
                    fh.write(data)
            got = GATE.built_companion_problems(row, "x86_64-linux", pdir, "so", "elf")
            if want is None:
                check(got == [], f"built companion, {label}: refused {got}")
            else:
                check(any(want in g for g in got),
                      f"built companion, {label}: no problem says {want!r} ({got})")
    print(f"{TAG}: leg 8 - {len(cases)} cases of a built companion on files written here")


def main():
    # Leg 1 + the leaf classes.
    for vec in VECTORS:
        got, why = decode(VectorMemory(vec), vec["fn_va"])
        check(got == vec["value"],
              f"{vec['label']}: recorded vector decodes to {got}, not "
              f"{vec['value']} ({why})")
    # The longest accepted shape, synthesized (see longest_x64): it must fit
    # the gate's GUARDED_READ and decode, and it must be the length the gate's
    # comment and this file's layout both say.
    tx64 = next(v for v in VECTORS if v["label"] == "torrentxt x86_64-win32")
    longest = longest_x64(tx64)
    check(len(longest) == layout_x64(True, True)["length"] == 55,
          f"the longest x64 shape is {len(longest)} bytes, not 55")
    got, why = decode(rebuilt(tx64, longest), tx64["fn_va"])
    check(got == tx64["value"], f"the longest accepted x64 shape (imm32 "
          f"frame, five-byte continuation) decodes to {got}, not "
          f"{tx64['value']} ({why})")
    for label, kind, hexs, value in LEAF_VECTORS:
        code = bytes.fromhex(hexs) + b"\xcc" * 16
        got = decode_leaf(kind, code)
        check(got == value, f"leaf class {label}: decodes to {got}, not "
              f"{value}")
        # The guarded decoder must refuse a leaf outright: the gate tries the
        # leaf first, and this pins that the order is not what saves it.
        mem = VectorMemory({"machine": "x64", "fn_va": 0x1000, "fn": hexs,
                            "cookie": 0x9000, "exec": [(0x1000, 0x2000)],
                            "write": [(0x9000, 0xA000)]})
        check(decode(mem, 0x1000)[0] is None,
              f"leaf class {label}: the guarded decoder accepted a leaf")
    for label, kind, hexs in LEAF_REFUSALS:
        got = decode_leaf(kind, bytes.fromhex(hexs) + b"\xcc" * 16)
        check(got is None, f"NEAR MISS ACCEPTED: {label} -> {got}")
    # The instruction set of a 32-bit ARM function is its SYMBOL's bit 0, so
    # the two armv7 vectors go through the real reader too: a Thumb symbol
    # reads from the even address and decodes, and the same bytes under the
    # other set's symbol are refused by name, never read as the other shape.
    armv7 = [(k, bytes.fromhex(h), v) for _l, k, h, v in LEAF_VECTORS
             if k in ("thumb", "arm")]
    check(len(armv7) == 2, "LEAF_VECTORS no longer holds one Thumb and one "
          "ARM vector, so the armv7 reader check below checks nothing")
    with tempfile.TemporaryDirectory(prefix="test-binary-freshness-") as tmp:
        for kind, code, value in armv7:
            for as_thumb in (True, False):
                path = os.path.join(tmp, f"{kind}-{as_thumb}.so")
                with open(path, "wb") as fh:
                    fh.write(armv7_elf(code, as_thumb))
                _exports, code_at = GATE.read_elf(path)
                check(code_at.machine == "armv7" and
                      code_at.thumb("t_abi_version") == as_thumb and
                      code_at("t_abi_version", len(code)) == code,
                      f"armv7 {kind} vector under a "
                      f"{'Thumb' if as_thumb else 'ARM'} symbol: read_elf "
                      f"did not return the function's own bytes (the Thumb "
                      f"bit must be cleared from the address, and reported)")
                got, shape, why = GATE.decode_abi("elf", code_at,
                                                  "t_abi_version")
                if as_thumb == (kind == "thumb"):
                    check(got == value and shape == "leaf",
                          f"armv7 {kind} vector through read_elf and "
                          f"decode_abi: {got} ({shape}, {why}), not {value}")
                else:
                    check(got is None and
                          ("Thumb" if as_thumb else "ARM") in (why or ""),
                          f"armv7 {kind} vector under the OTHER instruction "
                          f"set's symbol was not refused by name: {got} "
                          f"({why})")
    print(f"{TAG}: leg 1 - {len(VECTORS)} recorded guarded vectors, the "
          f"synthesized longest x64 shape and {len(LEAF_VECTORS)} leaf "
          f"classes decode to their recorded values; {len(LEAF_REFUSALS)} "
          f"near misses of the Android shapes read nothing; the armv7 pair "
          f"read through the ELF reader under each instruction set's symbol")

    # Leg 2.
    cases = named_mutants()
    for label, vec, mem, reason in cases:
        got, why = decode(mem, vec["fn_va"])
        if check(got is None, f"MUTANT ACCEPTED: {label} -> {got}"):
            check(reason in (why or ""),
                  f"mutant {label}: refused, but for the wrong reason "
                  f"({why!r}; expected it to say {reason!r})")
    print(f"{TAG}: leg 2 - {len(cases)} named mutants, each refused for its "
          f"stated reason")

    # Leg 3, on the recorded vectors.
    total = {"refused": 0, "value": 0, "free": 0, "free_refused": 0,
             "bytes": 0}
    for vec in VECTORS:
        mem = VectorMemory(vec)
        fn_blob = mem.chunks[vec["fn_va"]]
        check_blob = mem.chunks.get(vec.get("check_va"))
        tallies = sweep(mem, vec["fn_va"], fn_blob, vec.get("check_va"),
                        check_blob, vec["value"], vec["label"])
        for key in total:
            total[key] += (tallies or {}).get(key, 0)
    print(f"{TAG}: leg 3 - {total['bytes']} recorded bytes x {len(FLIPS)} "
          f"flips: {total['refused']} refused, {total['value']} value flips "
          f"read back exactly, {total['free']} free-byte flips never changed "
          f"the value ({total['free_refused']} of them refused: an address "
          f"moved out of its section)")

    # Leg 4: the live tree through the gate's own functions.
    decoded_files, guarded_live = {}, []
    leaf_before, undecoded = 0, []
    for member, plat, fmt, path in committed_libraries():
        want = GATE.shim_abi(member["abi_header"], member["abi_define"])
        _exports, code_at = GATE.read_container(path, fmt)
        where = f"{member['name']}/src/code/{plat}"
        # This file's OWN expectation, from the two decoders called directly:
        # the leaf decoder (unchanged since the gate landed, so what it reads
        # is what the gate read before 2026-09-25), else, for a PE, the
        # guarded decoder. The gate's decode_abi must say exactly the same;
        # comparing decode_abi with itself would pass a gate whose wiring
        # never reached the guarded decoder at all (it did, as a mutant).
        # An AArch64 ELF (arm64-linux, 2026-10-06) is a leaf in its own
        # instruction set, so its expectation comes from the arm64 leaf
        # decoder: the x86 one reads None there, and a None expectation
        # against the gate's 10 is a false "does not reach the decoder".
        if fmt == "elf" and getattr(code_at, "machine", None) == "arm64":
            before = GATE.decode_return_constant_arm64(
                code_at(member["abi_symbol"], 24))
        elif fmt == "elf" and getattr(code_at, "machine", None) == "armv7":
            # armv7-android (2026-11-18): the same reasoning, with the
            # instruction set taken from the symbol.
            before = GATE.decode_return_constant_armv7(
                code_at(member["abi_symbol"], 24),
                code_at.thumb(member["abi_symbol"]))
        else:
            before = GATE.decode_return_constant(
                code_at(member["abi_symbol"], 24))
        expect, expect_shape = before, "leaf"
        if before is None and fmt == "pe":
            fn_va = code_at.export_va(member["abi_symbol"])
            expect = (GATE.decode_msvc_guarded(code_at, fn_va)[0]
                      if fn_va is not None else None)
            expect_shape = "guarded"
        value, shape, why = GATE.decode_abi(fmt, code_at, member["abi_symbol"])
        if before is not None:
            leaf_before += 1
        if expect is None:
            expect_shape = None
        check(value == expect and shape == expect_shape,
              f"{where}: the decoders read {expect} ({expect_shape}) but the "
              f"gate's decode_abi says {value} ({shape}) - "
              f"{'a regression of a leaf read' if before is not None else 'the gate does not reach the decoder'}")
        if value is None:
            undecoded.append(f"{where} ({why})")
            continue
        decoded_files[path] = value
        check(value == want, f"{where}: decodes {value} but "
              f"{member['abi_define']} is {want}")
        if shape == "guarded":
            guarded_live.append((member, plat, path, code_at, value))
    for member in GATE.MEMBERS:
        path = os.path.join(ROOT, member["name"], "src", "code",
                            "universal-mac", f"{member['lib']}.dylib")
        if not os.path.isfile(path):
            continue
        want = GATE.shim_abi(member["abi_header"], member["abi_define"])
        for arch, _exports, code_at in GATE.read_macho_fat(path):
            code = code_at(member["abi_symbol"], 24)
            value = (GATE.decode_return_constant(code) if arch == "x86_64"
                     else GATE.decode_return_constant_arm64(code))
            if value is None:
                undecoded.append(f"{member['name']} mac {arch}")
                continue
            decoded_files[f"{path}:{arch}"] = value
            check(value == want, f"{member['name']} mac {arch}: decodes "
                  f"{value} but {member['abi_define']} is {want}")

    # The web archives (leg 6 holds their legs; here only their count, so the
    # wiring check below compares like with like).
    for member in GATE.MEMBERS:
        path = os.path.join(ROOT, member["name"], "src", "code",
                            "wasm32-emscripten", member["lib"] + ".a")
        if not os.path.isfile(path):
            continue
        want = GATE.shim_abi(member["abi_header"], member["abi_define"])
        _e, _s, body_of = GATE.read_wasm_archive(path)
        value = GATE.decode_wasm_constant(body_of(member["abi_symbol"]) or b"")
        if value is not None:
            decoded_files[f"{path}:wasm"] = value
            check(value == want, f"{member['name']} wasm32-emscripten: "
                  f"decodes {value} but {member['abi_define']} is {want}")

    # The gate's wiring: check_member must skip exactly what does not decode
    # and count exactly what does. (The mac leg has its own stale-record
    # allowance; with MAC_KNOWN_STALE empty, it counts like the rest.)
    problems, skips, notes = [], [], []
    stats = {"libs": 0, "binds": 0, "distinct": 0, "abi": 0, "confirmed": 0,
             "mac": 0, "guarded": 0}
    for member in GATE.MEMBERS:
        GATE.check_member(member, problems, skips, notes, stats)
    abi_skips = [s for s in skips if "ABI pin" in s]
    # ABI problems only. The inventory, bind, source and closure legs are the
    # gate's own business on its own run, and one of them (a platform gained
    # ahead of its `ships` row) is legitimately tolerated there under
    # --installing, which this call does not pass: asserting "no problems"
    # here would fail the release job's post-install step on exactly the run
    # the gate lets through.
    abi_problems = [p for p in problems
                    if "_abi_version()" in p or "ABI DECODER" in p
                    or "DISAGREE about their own ABI" in p]
    check(not abi_problems, f"the gate reports ABI problems on the live "
          f"tree: {abi_problems[:3]}")
    check(stats["abi"] == len(decoded_files),
          f"the gate counted {stats['abi']} ABI decodes, this file "
          f"{len(decoded_files)}")
    check(stats["guarded"] == len(guarded_live),
          f"the gate counted {stats['guarded']} guarded decodes, this file "
          f"{len(guarded_live)}")
    check(len(abi_skips) == len(undecoded),
          f"the gate printed {len(abi_skips)} ABI-pin SKIPs for "
          f"{len(undecoded)} undecoded libraries: {abi_skips[:2]}")
    for _member, plat, path, _c, _v in guarded_live:
        rel = os.path.relpath(path, ROOT)
        check(not any(rel in s for s in abi_skips),
              f"{rel}: decoded here, but the gate SKIPs its ABI pin")

    # The not-yet-shipped allowance (2026-11-20) is the EMPTY row over an
    # EMPTY tree and nothing wider: a member that ships libraries, handed an
    # emptied `ships` row, must still fail for every platform it gained and
    # must never be excused as "ships no library yet".
    shipping = next(m for m in GATE.MEMBERS if m["ships"])
    emptied = dict(shipping, ships=[])
    problems, skips, notes = [], [], []
    stats = {"libs": 0, "binds": 0, "distinct": 0, "abi": 0, "confirmed": 0,
             "mac": 0, "guarded": 0}
    was_installing, GATE.INSTALLING = GATE.INSTALLING, False
    try:
        GATE.check_member(emptied, problems, skips, notes, stats)
    finally:
        GATE.INSTALLING = was_installing
    check(any("row does not declare" in p for p in problems),
          f"{shipping['name']} with an emptied `ships` row was not refused "
          f"for the libraries it holds: {problems[:2]}")
    check(not any("ships no library yet" in s for s in skips),
          f"{shipping['name']} holds libraries and was excused as not yet "
          f"shipping: {[s for s in skips if 'ships no library' in s]}")

    # THE COMPANION RULE (pdfxt, 2026-11-20), over a throwaway tree with a
    # pin of its own: the member's library and its prebuilt companion ship
    # together or not at all, and the companion is the pinned bytes.
    import hashlib
    comp = next(m for m in GATE.MEMBERS if m.get("companions"))
    bare, pin_rel = sorted(comp["companions"].items())[0]
    lib = comp["lib"]
    with tempfile.TemporaryDirectory(prefix="test-freshness-companion-") as croot:
        good, other = b"the pinned companion", b"some other file"
        os.makedirs(os.path.dirname(os.path.join(croot, pin_rel)))
        with open(os.path.join(croot, pin_rel), "w", encoding="utf-8") as fh:
            fh.write("release chromium/1\nx86_64-linux linux-x64 %s %s\n"
                     % ("0" * 64, hashlib.sha256(good).hexdigest()))

        def folder(tag, platform, files):
            pdir = os.path.join(croot, tag, platform)
            os.makedirs(pdir)
            for fn, data in files.items():
                with open(os.path.join(pdir, fn), "wb") as fh:
                    fh.write(data)
            return pdir

        saved_root, GATE.ROOT = GATE.ROOT, croot
        try:
            def said(tag, platform, files):
                return GATE.companion_problems(comp, platform,
                                               folder(tag, platform, files), "so")
            got = said("both", "x86_64-linux", {lib + ".so": b"x", bare + ".so": good})
            check(got == [], f"a library with its pinned companion passes: {got}")
            got = said("empty", "x86_64-linux", {})
            check(got == [], f"an empty platform folder says nothing: {got}")
            got = said("alone", "x86_64-linux", {lib + ".so": b"x"})
            check(any("is missing" in g for g in got),
                  f"a library without its companion is refused: {got}")
            got = said("orphan", "x86_64-linux", {bare + ".so": good})
            check(any("without " + lib + ".so" in g for g in got),
                  f"a companion without its library is refused: {got}")
            got = said("wrong", "x86_64-linux", {lib + ".so": b"x", bare + ".so": other})
            check(any("not the pinned file" in g for g in got),
                  f"a companion that is not the pinned bytes is refused: {got}")
            got = said("norow", "x86-linux", {lib + ".so": b"x", bare + ".so": good})
            check(any("no readable row for x86-linux" in g for g in got),
                  f"a platform the pin has no row for is refused: {got}")
            os.remove(os.path.join(croot, pin_rel))
            got = said("nopin", "x86_64-linux", {lib + ".so": b"x", bare + ".so": good})
            check(any("no readable row" in g for g in got),
                  f"a companion with no pin file is refused: {got}")
        finally:
            GATE.ROOT = saved_root
    # ...and a member WITHOUT the key gets no such tolerance: the same file
    # name in its folder stays "a binary nothing checks" (the row is the only
    # way in).
    check(GATE.companion_problems(shipping, "x86_64-linux", os.path.join(
              GATE.ROOT, shipping["name"], "src", "code", "x86_64-linux"), "so") == [],
          "a member with no companions has no companion problems")
    check("companions" not in shipping,
          "the shipping member used above declares no companion")

    # A guarded DLL whose value disagrees with its header is a FAILURE.
    if guarded_live:
        member, plat, path, code_at, value = guarded_live[0]
        fn_va = code_at.export_va(member["abi_symbol"])
        fn_off = code_at.rva_to_offset(fn_va - code_at.image_base)
        layout = layout_for(code_at.read_va(fn_va, GATE.GUARDED_READ),
                            code_at.machine)
        skewed = bytearray(code_at.data)
        struct.pack_into("<I", skewed, fn_off + layout["value"][0], value + 1)
        real_reader = GATE.read_container

        def skewed_reader(p, fmt, _path=path, _data=skewed):
            if p == _path:
                image = GATE.PeImage(_data)
                return image.exports, image
            return real_reader(p, fmt)

        GATE.read_container = skewed_reader
        try:
            problems, skips, notes = [], [], []
            stats = {"libs": 0, "binds": 0, "distinct": 0, "abi": 0,
                     "confirmed": 0, "mac": 0, "guarded": 0}
            GATE.check_member(member, problems, skips, notes, stats)
        finally:
            GATE.read_container = real_reader
        needle = (f"returns {value + 1} but {member['abi_header']} defines "
                  f"{member['abi_define']} {value}")
        check(any(needle in p for p in problems),
              f"{member['name']} {plat}: a guarded DLL answering "
              f"{value + 1} under a header saying {value} was not a gate "
              f"FAILURE (problems {problems[:2]}, skips "
              f"{[s for s in skips if 'ABI' in s][:2]})")

    # The recorded builds as an ANCHOR. Leg 4 above tolerates a library that
    # does not decode (the gate SKIPs it, by policy), so a PeImage defect that
    # made every guarded DLL undecodable - a wrong SecurityCookie offset, say
    # - would read as six SKIPs and pass here. It did, as a planted mutant.
    # So while a committed DLL still IS the recorded build (the same function
    # bytes at the same VA, and the same check bytes on x64), the live image
    # must yield the recorded facts exactly: cookie VA, section classes and
    # value. A rebuilt DLL lapses this anchor with a NOTE, never a failure: a
    # release that changes the bytes must not be blocked by a recording.
    #
    # "Still the recorded build" is decided by the FILE's SHA-256, never by
    # the reader under test. The first version asked the reader (the export's
    # VA and the bytes read there), so a reader defect that moved every VA -
    # a PE32+ ImageBase read without its high half - made all three x64 DLLs
    # look rebuilt: three NOTEs, three gate SKIPs, OK (review, 2026-09-26).
    anchored, lapsed = 0, []
    for vec in VECTORS:
        name, plat = vec["label"].split()
        member = next(m for m in GATE.MEMBERS if m["name"] == name)
        path = os.path.join(ROOT, name, "src", "code", plat,
                            f"{member['lib']}.dll")
        if not os.path.isfile(path):
            lapsed.append(f"{vec['label']} (no committed DLL)")
            continue
        with open(path, "rb") as fh:
            digest = hashlib.sha256(fh.read()).hexdigest()
        if digest != vec["sha256"]:
            lapsed.append(f"{vec['label']} (rebuilt since 2026-09-25)")
            continue
        _exports, image = GATE.read_pe(path)
        anchored += 1
        where = f"{vec['label']} (the recorded build)"
        fn = bytes.fromhex(vec["fn"])
        placed = image.export_va(member["abi_symbol"])
        check(placed == vec["fn_va"],
              f"{where}: the reader places {member['abi_symbol']} at "
              f"{placed if placed is None else hex(placed)}, recorded "
              f"{vec['fn_va']:#x}")
        check(image.read_va(vec["fn_va"], len(fn)) == fn,
              f"{where}: the reader's bytes at the recorded VA are not the "
              f"recorded function")
        if "check" in vec:
            chk = bytes.fromhex(vec["check"])
            check(image.read_va(vec["check_va"], len(chk)) == chk,
                  f"{where}: the reader's bytes at the recorded check VA are "
                  f"not the recorded __security_check_cookie")
        check(image.security_cookie_va() == (vec["cookie"], None),
              f"{where}: the load config reads "
              f"{image.security_cookie_va()}, recorded {vec['cookie']:#x}")
        check(image.is_writable_va(vec["cookie"])
              and not image.is_exec_va(vec["cookie"]),
              f"{where}: the cookie's section is not the recorded .data")
        check(image.is_exec_va(vec["fn_va"])
              and not image.is_writable_va(vec["fn_va"]),
              f"{where}: the function's section is not the recorded .text")
        check(image.machine == vec["machine"],
              f"{where}: machine {image.machine}, recorded {vec['machine']}")
        value, shape, why = GATE.decode_abi("pe", image, member["abi_symbol"])
        check((value, shape) == (vec["value"], "guarded"),
              f"{where}: the gate reads {value} ({shape}; {why}), the "
              f"recording {vec['value']} (guarded)")

    # The load-config refusals on a real image, and the sweep on real bytes.
    live_total = {"refused": 0, "value": 0, "free": 0, "free_refused": 0,
                  "bytes": 0}
    smallest = {}
    for member, plat, path, code_at, value in guarded_live:
        fn_va = code_at.export_va(member["abi_symbol"])
        mem = GATE.PeImage(bytearray(code_at.data))
        fn_off = mem.rva_to_offset(fn_va - mem.image_base)
        layout = layout_for(mem.read_va(fn_va, GATE.GUARDED_READ),
                            mem.machine)
        fn_blob = memoryview(mem.data)[fn_off:fn_off + layout["length"]]
        check_va = check_blob = None
        if mem.machine == "x64":
            rel = struct.unpack_from("<i", mem.data,
                                     fn_off + layout["call_rel"])[0]
            check_va = fn_va + layout["call_next"] + rel
            check_off = mem.rva_to_offset(check_va - mem.image_base)
            check_blob = memoryview(mem.data)[check_off:check_off + 30]
        tallies = sweep(mem, fn_va, fn_blob, check_va, check_blob, value,
                        f"{member['name']} {plat} (live)")
        for key in live_total:
            live_total[key] += (tallies or {}).get(key, 0)
        size = len(mem.data)
        if mem.machine not in smallest or size < smallest[mem.machine][0]:
            smallest[mem.machine] = (size, member, plat, path, fn_va)
    for machine, (_size, member, plat, path, fn_va) in sorted(
            smallest.items()):
        with open(path, "rb") as fh:
            original = fh.read()
        image = GATE.PeImage(original)
        lc_off = image.rva_to_offset(image.load_config[0])
        at, width = GATE.SECURITY_COOKIE_FIELD[machine]
        entry = None
        pe_off = struct.unpack_from("<I", original, 0x3c)[0]
        opt = pe_off + 24
        magic = struct.unpack_from("<H", original, opt)[0]
        entry = opt + (96 if magic == 0x10b else 112) + 8 * 10
        edits = [
            ("SecurityCookie zeroed", lc_off + at, b"\x00" * width,
             "records no /GS cookie"),
            ("the structure's Size below SecurityCookie", lc_off,
             struct.pack("<I", at), "too few to hold SecurityCookie"),
            ("the load-config directory entry zeroed", entry, b"\x00" * 8,
             "no load-config directory"),
            ("SecurityCookie pointed into code", lc_off + at,
             struct.pack("<I" if width == 4 else "<Q", fn_va),
             "not in a writable section"),
        ]
        for label, off, patch, reason in edits:
            data = bytearray(original)
            data[off:off + len(patch)] = patch
            got, why = decode(GATE.PeImage(data), fn_va)
            if check(got is None, f"{member['name']} {plat}: {label} was "
                     f"accepted as {got}"):
                check(reason in why, f"{member['name']} {plat}: {label} "
                      f"refused for the wrong reason ({why!r})")
    print(f"{TAG}: leg 4 - {len(decoded_files)} live ABI constants equal "
          f"their headers ({len(guarded_live)} guarded; {leaf_before} leaf "
          f"reads unchanged); the gate skips {len(abi_skips)} and counts "
          f"{len(decoded_files)}; a skewed guarded DLL fails the gate; "
          f"{4 * len(smallest)} load-config refusals; {live_total['bytes']} "
          f"live bytes x {len(FLIPS)} flips: {live_total['refused']} "
          f"refused, {live_total['value']} value, {live_total['free']} free "
          f"({live_total['free_refused']} refused)")
    print(f"{TAG}: leg 4 - {anchored} of {len(VECTORS)} committed DLLs are "
          f"still the recorded builds and read back every recorded fact")
    for item in undecoded:
        print(f"{TAG}: NOTE {item} does not decode; the gate prints its SKIP")
    for item in lapsed:
        print(f"{TAG}: NOTE {item}: the recorded-build anchor lapses for it")

    # Leg 5: independent readers.
    why_not = objdump_supports_pe()
    agreed = 0
    if why_not is not None:
        SKIPS.append(f"objdump cross-check - {why_not}")
    else:
        for member, plat, path, code_at, value in guarded_live:
            fn_va = code_at.export_va(member["abi_symbol"])
            trace = []
            decode_ok = GATE.decode_msvc_guarded(code_at, fn_va, trace)[0]
            # The function's part of the trace ends at its first `ret`; for
            # x64 the called check follows, wherever it sits in .text.
            rets = [i for i, t in enumerate(trace) if t[2] == "ret"]
            if not check(decode_ok is not None and rets,
                         f"{member['name']} {plat}: the decoder returned no "
                         f"instruction trace to hold objdump against"):
                continue
            first_ret = rets[0]
            rows = []
            for part in (trace[:first_ret + 1], trace[first_ret + 1:]):
                if part:
                    rows.extend(objdump_listing(path, part[0][0],
                                                part[-1][0] + part[-1][1]))
            theirs = [(r[0], r[1], r[2]) for r in rows]
            differ = [(a, b) for a, b in zip(theirs, trace) if a != b]
            if len(theirs) != len(trace) and not differ:
                differ = [("instruction count", len(theirs), len(trace))]
            if check(not differ, f"{member['name']} {plat}: objdump's "
                     f"instruction boundaries/mnemonics differ from the "
                     f"decoder's: first difference (objdump, decoder) "
                     f"{differ[:1]}"):
                movs = [r for r in rows if r[2] == "mov" and
                        r[3] == f"eax,{decode_ok:#x}"]
                if check(len(movs) == 1, f"{member['name']} {plat}: objdump "
                         f"shows {len(movs)} `mov eax,{decode_ok:#x}` lines"):
                    agreed += 1
    exec_why = exec_host_reason()
    executed, int3_caught = 0, False
    x64_live = [g for g in guarded_live if g[3].machine == "x64"]
    def ran(what, result):
        """An execute_x64 result's value, or None after reporting it as a
        FAILURE. There is no SKIP here: exec_host_reason() already asked this
        host for the mapping, so every other ending is the function or the
        harness misbehaving (EXEC_CHILD's comment says which is which)."""
        got, why, kind = result
        if kind == "value":
            return got
        if kind == "entered":
            check(False, f"{what}: the function the decoder accepted was "
                  f"ENTERED and returned no value ({why}) - the decoder's "
                  f"claim that this path returns is wrong")
        else:
            check(False, f"{what}: the execution harness broke ({why}, "
                  f"{kind}) on a host that granted the mapping; a broken "
                  f"harness must not decay into a SKIP")
        return None

    if exec_why is None and x64_live:
        # The harness's own negative vector: an int3 where the first decoded
        # function begins must come back "entered" (a crash inside the call,
        # which ran() FAILS) - never a value, a host refusal or a harness
        # break. Without it, a classifier that lost the MAPPED marker or
        # filed a crash as a refusal would pass the live runs by skipping.
        member, plat, path, code_at, _v = x64_live[0]
        result = execute_x64(
            path, code_at.export_rva_of(member["abi_symbol"]), (0, 0xCC))
        got, why, kind = result
        # ...and ran() must turn it, and each of the other two non-value
        # endings, into exactly one FAILURE and no SKIP. Each is withdrawn
        # once counted: these endings were planted, so reporting them is the
        # harness passing, not a finding.
        reported_ok = True
        for label, planted in (("the int3 probe", result),
                               ("a planted harness break",
                                (None, "planted", "harness")),
                               ("a planted refusal in the child",
                                (None, "planted", "host"))):
            failures, skips = len(FAILURES), len(SKIPS)
            ran(label, planted)
            reported = FAILURES[failures:]
            del FAILURES[failures:]
            reported_ok &= check(
                len(reported) == 1 and len(SKIPS) == skips,
                f"{label} ({planted[2]!r}) was reported as {len(reported)} "
                f"failure(s) and {len(SKIPS) - skips} SKIP(s), not one "
                f"failure")
        if (check(kind == "entered", f"{member['name']} {plat}: with an int3 "
                  f"at its entry the child came back {kind!r} ({got}; "
                  f"{why}), not 'entered' - the harness cannot tell a crash "
                  f"inside the function from anything else")
                and reported_ok):
            int3_caught = True
    if exec_why is not None:
        SKIPS.append(f"x64 execution cross-check - {exec_why}")
    else:
        for member, plat, path, code_at, value in x64_live:
            rva = code_at.export_rva_of(member["abi_symbol"])
            cookie, _ = code_at.security_cookie_va()
            stored = struct.unpack_from(
                "<Q", code_at.data,
                code_at.rva_to_offset(cookie - code_at.image_base))[0]
            if stored >> 48:
                # __security_check_cookie's `test cx, 0xffff` would send the
                # call to __report_gsfailure, which is not decoded: running
                # it here would execute code nothing has read.
                SKIPS.append(f"{member['name']} {plat} execution - the "
                             f"file's cookie {stored:#x} has high bits set")
                continue
            live = ran(f"{member['name']} {plat} execution",
                       execute_x64(path, rva))
            if live is None:
                continue
            if not check(live == value, f"{member['name']} {plat}: EXECUTING "
                         f"the function returns {live}, the decoder read "
                         f"{value} - the decoder is wrong"):
                continue
            layout = layout_for(code_at.read_va(rva + code_at.image_base,
                                                GATE.GUARDED_READ), "x64")
            cont = layout["skip_at"] + 1
            fn_off = code_at.rva_to_offset(rva)
            if code_at.data[fn_off + cont] == 0xB8:
                catch_value = struct.unpack_from("<i", code_at.data,
                                                 fn_off + cont + 1)[0]
            else:
                catch_value = 0
            mutated = ran(f"{member['name']} {plat} `eb 00` execution",
                          execute_x64(path, rva, (layout["skip_at"], 0)))
            if mutated is None:
                continue
            if check(mutated == catch_value and mutated != value,
                     f"{member['name']} {plat}: the `eb 00` mutant returns "
                     f"{mutated}, expected the catch value {catch_value}"):
                executed += 1
    print(f"{TAG}: leg 5 - objdump agrees with the decoder on {agreed} of "
          f"{len(guarded_live)} guarded functions; {executed} of "
          f"{len(x64_live)} x64 guarded functions EXECUTED here return the "
          f"decoded value, and their `eb 00` mutants the catch value"
          + ("; an int3 at an entry is caught as a crash inside the "
             "function, not a SKIP" if int3_caught else ""))

    leg6()
    leg7()
    leg8()

    for skip in SKIPS:
        print(f"{TAG}: SKIP {skip}")
    if FAILURES:
        for failure in FAILURES[:40]:
            print(f"{TAG}: FAIL {failure}")
        if len(FAILURES) > 40:
            print(f"{TAG}: ... and {len(FAILURES) - 40} more")
        print(f"{TAG}: FAILED with {len(FAILURES)} failure(s)")
        return 1
    print(f"{TAG}: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
