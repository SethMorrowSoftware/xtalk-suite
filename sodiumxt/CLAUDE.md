# CLAUDE.md

Guidance for Claude Code in the SodiumXT member of the xtalk-suite monorepo (`sodiumxt/`).
Where anything else disagrees, the code, `docs/api-reference.md` and this file win; the
original design plan is in git history, and what still matters from it is below.

## What this is

**SodiumXT** brings modern cryptography to OpenXTalk (OXT) and LiveCode 9.6.3+:
authenticated encryption, Argon2id, streaming AEAD for big files, X25519 boxes, ed25519
signatures, BLAKE2b, ristretto255 group arithmetic and a real CSPRNG. Layers: libsodium
(ISC, static-linked; pinned 1.0.22 since 2026-11-06, vcpkg's on Windows) -> the C shim `src/sodium_shim.c` (exports `sxt_*`,
marshals bytes, adds no cryptography) -> ONE library `sodiumxt.{so,dll,dylib}` -> the LCB
binding `src/sodium.lcb` (library `org.openxtalk.library.sodium`, public `sx*`) -> the
examples. 73 public `sx*` handlers over 124 `sxt_*` exports, at **ABI 10**
(`SXT_ABI_VERSION` in `src/sodium_shim.h` equals `kSXTABIVersion` in `src/sodium.lcb`).

- `src/` - shim, binding, `code/` (bundled libraries + `MANIFEST.sha256`), `vendor/` (SHA3).
- `tests/sodium_smoke_test.c` - KATs, round trips, tamper, wrong-key and firewall checks.
- `examples/` - the kit-look demo and the `sxSelfTest()` harness.
- `tools/` - `run-gates.sh` (the gate list), `check-livecodescript.py`,
  `check-docs-style.py`, `package-extension.py`.
- `docs/` - getting-started, api-reference, recipes, security, building.

The library ships under `src/code/<arch>-<platform>/sodiumxt.*` (bare token, no `lib`
prefix; ids architecture first, `-win32` for both Windows bitnesses); the engine resolves
`c:sodiumxt>` through `the revLibraryMapping`, with no loose library, `sudo`, `/usr/lib`,
`LD_LIBRARY_PATH` or rename.

**Unlike TorrentXT (do not cargo-cult):** no threads, alert queue, polling or session
(every `sxt_*` call is synchronous bytes-in/bytes-out); payload DOES cross the FFI, so big
files go through secretstream and the C-side file helpers; and there is no C++ exception
firewall (libsodium is C), only the length-and-pointer firewall of rule 1.

## The rules that make this safe

The shim cites these by number; keep the numbering.

1. **Validate every length and pointer at the boundary.** A too-small out buffer returns
   `-needed`, never a partial write; a null pointer or bad handle is a defined no-op or
   error, never a crash. The smoke test feeds short buffers and bad handles to every entry.
2. **`sodium_init()` exactly once, first**, behind a static guard (`ensure_init()`); until
   it runs the CSPRNG and CPU feature detection are not ready. Safe to repeat, not to skip.
3. **Never reuse a nonce with a key.** One-shot calls draw a fresh random nonce and prepend
   it; secretstream derives per-chunk nonces from a random header. No bring-your-own-nonce
   entry without a very loud reason, given ONCE (2026-08-23): `sxChaCha20IetfXor` (ABI 10),
   the NIP-44 building block whose nonce is an HKDF slice derived inside the construction.
   The argument is in `docs/security.md` and at its declaration in `src/sodium_shim.h`.
4. **Authenticate everything; compare in constant time.** AEAD, `_easy`, secretbox and
   secretstream, never a raw stream cipher, with the same single exception
   (`sxChaCha20IetfXor`: NIP-44 v2 authenticates one layer up with HMAC-SHA256, and an AEAD
   would break interop; a construction over it verifies its MAC BEFORE the cipher runs).
   Compare tags with `sodium_memcmp` or libsodium's verify calls, never `is` (timing leak).
5. **Zero secrets C-side, and be honest about the rest.** `sodium_memzero` transient key
   and scratch buffers. A key in a LiveCode `Data` cannot be `mlock`ed or reliably zeroed:
   secure-memory guarantees stop at the FFI line.

## Working rules

6. **Script is done when `python3 tools/check-livecodescript.py` passes** (the family's
   unified checker; fix it in every copy at once), and stays "verified statically; needs an
   OXT pass" until an engine runs it.
7. **A shim change is done when `sodium_smoke_test.c` passes under ASan/UBSan**; an ABI
   change bumps `SXT_ABI_VERSION` and `kSXTABIVersion` together.
8. **A native-library change is done when the binary AND its `MANIFEST.sha256` entry are
   refreshed in one change**, by `tools/package-extension.py` or the suite's hand-dispatched
   `release-binaries.yml`. `native-sodiumxt.yml` never commits (it fires on every push).
9. **Naming:** `t`/`p`/`s`/`k` prefixes; public `sxPascalCase`; C ABI `sxt_snake_case`. A
   prefix rename is one pass that keeps the `binds to "c:sodiumxt>sxt_..."` strings in step.
10. **No em dashes, en dashes or curly quotes** in any `.md` here (`tools/check-docs-style.py`).
11. **Engine behaviour goes to the suite's `docs/OXT-ENGINE-NOTES.md`**
    (https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/docs/OXT-ENGINE-NOTES.md).
12. Comment the why, densely. Per-task branch and a draft PR; never push to `main` unasked.

## FFI / C-ABI conventions

The most expensive lessons in the family. Change nothing here without a very good reason.

- **An LCB `Data` does NOT auto-bridge to `void*`** ("No automatic bridging from Data or
  String to Pointer exists"; it cost TorrentXT an `expected type pointer`). OUT buffer: a
  `<builtin>` `MCMemoryAllocate` block passed as `Pointer`; the shim returns bytes written
  or `-needed`; the LCB reallocates, retries once, copies back with
  `MCDataCreateWithBytes`. IN buffer: `MCDataGetBytePtr(theData)` plus its length.
  `<builtin>` handlers resolve by NAME (no leading `_`); our foreign handlers keep `_sxt_*`.
- **Error returns** (also in `sodium_shim.h`): `>= 0` bytes written; between `SXT_ERR_BASE`
  and 0, too small, need `-ret`, nothing written; `<= SXT_ERR_BASE` a hard error with text
  in the thread-local `sxt_last_error()` (`sxLastError()`). `SXT_MAX_BUFFER` (2000000000)
  caps an in-memory buffer; never widen it without moving `SXT_ERR_BASE` in lockstep.
- **There is no 64-bit foreign int**: `opslimit`, `memlimit` and file sizes cross as
  decimal `ZStringUTF8`. Reals are `double`, booleans `int` 0/1, short strings `ZStringUTF8`.
- **Never return a library-owned `const char*`** of unknown lifetime: fill a caller buffer.
  Return `""`, never `NULL`, on error. Never rename a shipped `sxt_` symbol.
- **Bump `SXT_ABI_VERSION` on any ABI change**, with `kSXTABIVersion`, so the private
  `sPrepare()` guard throws a clear error on skew instead of corrupting memory.
- **Expose every length constant from the shim** (`sxt_secretbox_keybytes()` ...); the LCB
  never hardcodes 24/32/16.

## Handles for the stateful primitives

secretstream, multipart generichash and multipart sign keep their state C-side, in a
generation-tagged handle table (positive 32-bit ints, `0` invalid), so a stale handle is a
harmless no-op or error. The free (`sxFreeStream`, `sxFreeHash`) is explicit, idempotent
and zeroes the state. There is no LCB unload hook: apps free what they open (`closeStack`).

## Gotchas and traps

1. **The ABI-mismatch footgun.** Symptom: `"SodiumXT ABI mismatch: the native sodiumxt
   library does not match this extension. Reinstall the packaged extension."` from the
   FIRST `sx*` call. Cause: `sPrepare()` compares `_sxt_abi_version()` with `kSXTABIVersion`
   on every call, and the package's `.lcb` and binary disagree (built from a tree whose
   binary for that platform was stale). It takes out the SodiumXT section and every
   composer: riptide entirely; onionxt's SAFECOOKIE, deterministic-onion and offline-address
   paths. Fix: repackage from the current tree.
2. **Smart quotes fail compilation, comments included** (suite engine note 1.4).
3. **A prefixed name spelled like a token IS the token** (`tExt` is `text`; engine note 1.5).
4. **Constants are literal and declared before first use** (engine note 1.3).
5. **LCB: `unsafe` around each foreign call; declarations at a handler's TOP**
   (suite engine notes section 4).
6. **Set `itemDelimiter` / `lineDelimiter` before use** (engine note 2.3): the itemDelimiter is
   handler-local (OBSERVED on Windows and Linux; no Mac run), the lineDelimiter unprobed.
7. **Commands report via `the result`, functions return**; `is a <type>` accepts only
   number, integer, boolean, point, rect, date and color (no `is a string`).
8. **Crypto in script:** `sxRandomBytes`, never `random()`; `sxMemEqual`, never `is`/`=`;
   `textEncode(...,"UTF-8")` a passphrase so it derives the same key everywhere.
9. **A plain CMake build re-bundles `x86_64-linux/sodiumxt.so`** with different bytes, so the
   MANIFEST gate fails until you `git checkout` it or refresh binary and manifest together.

## Performance and crypto correctness

- One FFI round trip per logical operation (the `-needed` retry adds at most one); reuse a
  persistent out-buffer in hot paths. Anything that does not fit in memory twice uses
  `sxEncryptFile` / `sxDecryptFile` / `sxHashFile`, so the bytes never enter a `Data`.
- The crypto blocks the one interpreted thread: the INTERACTIVE/MODERATE/SENSITIVE preset
  is the latency knob; keep status updates at or below about 4 Hz.
- Passwords: Argon2id, never a fast hash; store opslimit, memlimit and salt with the
  ciphertext (or use `pwhash_str`) so the cost can rise later. Reject a tag failure as
  "wrong key or tampered", never garbage; secretstream's FINAL tag makes truncation
  detectable, which hand-rolled chunk framing does not.

## Design decisions (from the original plan)

- **libsodium**: hard-to-misuse primitives, C ABI, audited NaCl lineage, ISC. Rejected
  OpenSSL EVP (heavy, easy to misuse), Tink/BoringSSL (too heavy) and monocypher (no
  Argon2id `pwhash_str`, hex/base64 or secretstream). The C ABI is engine-agnostic:
  monocypher or raw OpenSSL could replace libsodium behind `sxt_*` without touching the LCB.
- **KATs are mandatory**: round trips hide byte mangling (mangled-then-unmangled still
  matches). Negative tests: tamper fails, short buffer returns `-needed`, stale handle is a
  clean no-op, wrong-length key is a clean error.
- Settled: prefix `sx*`, library id `org.openxtalk.library.sodium`, URL-safe base64 without
  padding, `sxSeal` exposed, multi-value returns through out parameters. SHA3-256 (ABI 7)
  is vendored from trezor-crypto (`src/vendor/VENDOR.md`) because libsodium has none.

## Committed binaries

| platform id | ABI | built from | engine record |
|---|---|---|---|
| `x86_64-linux` | **10** | release run 42338859619 (2026-11-07), pinned 1.0.22 source | none yet for this file. The 1.0.20 file it replaced had: 106/106 on 2026-09-25 (the maintainer's account: 64-bit Kubuntu 24.04, the latest committed builds), this file's first RECORDED engine load (the 2026-08-27 paste recorded no platform or package, so it may have been earlier: the suite work plan's sodiumxt coding #6); `sxVersion()` not recorded. Linux before it: ABI 9 (2026-08-18). The 2026-09-26 preflight (presumably the same machine) LOADED it at 10 and read `SodiumXT 0.1.0 (libsodium 1.0.20)`, the pin |
| `x86-linux` | **10** | release run 42338859619 (2026-11-07), pinned 1.0.22 source (`-m32`) | none recorded (runbook row 47; a 32-bit OXT) |
| `x86_64-win32` | **10** | MSVC + vcpkg libsodium 1.0.22 (D-08); last re-committed 2026-11-07 (release run 42338859619) | none yet for the 2026-11-07 DLL. Earlier DLLs of this row had: 106/106 in each of the 2026-09-24 runs, their first engine load, and again 2026-09-25: 64-bit OXT by the maintainer's account (given 2026-09-26), so this DLL, the 2026-09-12 build on 2026-09-24 by the same account (on 2026-09-25 INFERRED: the same machine, and no Windows DLL committed since). LOADED at ABI 10 (the ChaCha20 section runs only past the `.lcb`'s exact guard) with SHA3, ristretto and ChaCha20 green; `sxVersion()` not recorded then; on 2026-09-26 (106/106 twice in one launch, the same machine by the maintainer's account) that evening's preflight read `SodiumXT 0.1.0 (libsodium 1.0.22)` from it, D-08's version, so runbook row 23's x86_64 half is met whole. The 2026-08-24 106/106 ran on a mingw DLL that no longer ships |
| `x86-win32` | **10** | as the x64 row | none recorded: every Windows run since 2026-09-12 was 64-bit by the maintainer's account (runbook row 23; a 32-bit OXT) |
| `universal-mac` | **10** | release run 42338859619 (2026-11-07), pinned 1.0.22 source; both slices in one pass, `lipo -archs` asserted, arm64 tested natively, x86_64 under Rosetta 2 | no OXT load recorded |

The suite's `tools/build-preflight.py` parses the `universal-mac` row and needs exactly one;
`tools/check-binary-freshness.py` decodes ABI 10 from every row, both mac slices included.
`sxVersion()` reports libsodium 1.0.22 on every committed native file since 2026-11-07 (read
from the files' strings, and by OXT-Beyond 0.2.10's IDE on 2026-12-27 from the 64-bit
Windows, 64-bit Linux, ARM Linux and mac ones, the suite's run 52034978284; before, the Linux
and mac files were 1.0.20, and the Linux 1.0.20 and `x86_64-win32` 1.0.22 readings are on
record from 2026-09-26, the ledger). The experimental `wasm32-emscripten` archive is still a
1.0.20 build.

**CI executes the committed library (since 2026-08-16).** The build-matrix step "Execute
the COMMITTED library's ristretto and ChaCha20 vectors" in `native-sodiumxt.yml` dlopen()s
the committed Linux `.so` BEFORE the build overwrites it: RFC 9496 A.1 [1]B/[2]B/[3]B, the
group law, scalarmult against scalarmult_base, batch against single, a refused bad point,
and (since 2026-09-24) the RFC 8439 A.2 #1 ChaCha20 keystream and its inverse. It reads the
expected ABI from `src/sodium_shim.h`, never a literal (coinxt's literal turned its lane red
at a 4 -> 5 bump). Linux only; the mac dylib is driven in `release-binaries.yml`'s mac lane.

**The proven mingw fallback when no MSVC is available** (71/71 on 2026-08-12 with an ABI-7
DLL; 106/106 on 2026-08-24 with an ABI-10 DLL): member CMake with
`-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc
"-DSODIUMXT_LIBSODIUM_CONFIGURE_EXTRA=--host=x86_64-w64-mingw32"
-DCMAKE_SHARED_LINKER_FLAGS=-static-libgcc` (`i686-w64-mingw32` twins for x86), tests OFF;
without `-static-libgcc` the DLL imports `libgcc_s_seh-1.dll` / `libgcc_s_dw2-1.dll`. By
hand: libsodium `--host=... --enable-static --disable-shared`, shim with `-DSODIUM_STATIC`.
A DLL nobody can run here passes three checks: (1) exports match the Linux build exactly
(124/124 `sxt_*`); (2) `sxt_abi_version` disassembles to `mov $imm,%eax ; ret` (32-bit:
`_sxt_abi_version`); (3) imports are only KERNEL32, ADVAPI32 and msvcrt (it caught libgcc).
`--exclude-libs,ALL` plus `__declspec(dllexport)` on `SXT_API` keep libsodium from leaking.

## Engine evidence ledger

| Date | Engine / platform | What ran | Result |
|---|---|---|---|
| pre-suite (undated; `src/sodium.lcb` header) | OXT, Windows x64 | `sxSelfTest()`, core surface | 35/35 |
| 2026-08-08 | OXT, suite paste, all members | the suite sampler: headline paths and cross-member seams | green; `sxSignSeedToExpandedKey`'s expanded key equals libtorrent's DHT secret key from the same seed |
| 2026-08-10 | OXT, suite paste (folded) | the complete `sxSelfTest()` | 68/68, twice |
| 2026-08-12 | OXT, Windows x64, mingw64 ABI-7 DLL | `sxSelfTest()` incl. FIPS 202 SHA3-256 and the Argon2id KAT | 71/71; riptide 89/89 over it |
| 2026-08-15 | C, ASan/UBSan | ristretto255 ABI 8/9 KATs vs an independent RFC 9496 reference (`holde-em/tools/protocol-kat.py`) | green |
| 2026-08-16 | CI, no engine | committed Linux `.so` first executed (the step above) | in every Linux lane since |
| 2026-08-17 | OXT 9.6.3, Windows x86_64, NT 10.0, ABI 9 | suite paste (preflight: SodiumXT LOADED at 9) | sodiumxt 99 green incl. ristretto ABI 8+9 and the batch naming index 2 of 3; paste 1,836 folded, 0 failed, 7 skipped |
| 2026-08-18 | OXT, Linux, ABI 9 | suite paste | sodiumxt green, ristretto included (the one failure was box2dxt's) |
| 2026-08-20 | OXT, Windows | suite paste, sodiumxt inside it | 1981 passed / 0 failed / 1 skipped |
| 2026-08-23 | C, ASan/UBSan | ABI 10 ChaCha20 KATs | green; three implementations agree on RFC 8439 vectors |
| 2026-08-24 | OXT 9.6.3, Windows x86_64, mingw64 ABI-10 DLL (since replaced) | suite paste (preflight accepted ABI 10) | `sxSelfTest()` 106/106 incl. 7-check ChaCha20; paste 2,373 / 0 / 3 skipped |
| 2026-08-27 | CI, no engine | `release-binaries.yml` run 12 (GitHub run 33025459610, cec1e85) | all five rows at ABI 10; mac universal, both slices tested |
| 2026-08-27 | OXT, two-machine session (platform and package not recorded) | suite paste | 2440 passed / 2 failed / 3 skipped; every folded member green, sodiumxt included (both failures were the live loopbacks, UDP to 127.0.0.1 blocked on that machine) |
| 2026-08-27, 2026-09-12 | CI, no engine | runs 33100007529 (b9e1c1b) and 34657390798 (421bab3) | Windows DLLs re-committed (MSVC + vcpkg, 1.0.22); the 09-12 pair ships |
| 2026-09-24 | OXT, Windows (the engine reports Win32), the 2026-09-12 MSVC DLLs by the maintainer's account (their first engine load), 64-bit by the same account (given 2026-09-26, after this row said "bitness not recorded"), so the `x86_64-win32` one; OXT version, OS build and `sxVersion()` not recorded | the D-23 suite paste (built from 9aa62c8; this member as at 6401e43) | `sxSelfTest()` 106/106, every group incl. ristretto ABI 8+9 and the 7-check ChaCha20; sampler 17/17; the CROSS seams green (one identity with libtorrent, the BEP44 item TorrentXT accepts, one sealed payload, OnionXT's SodiumXT-backed capabilities); board row 125/0/0, no skips; paste 2620 passed / 5 failed / 3 skipped, the failures riptide's three and the two live loopbacks. The day's second and third runs read the same for sodiumxt (the suite runbook's section 8) |
| 2026-09-25 | OXT, Linux (box2dxt's lines print `the platform` as Linux); by the maintainer's account 64-bit Kubuntu 24.04 with the latest committed builds, so the `x86_64-linux` row (release run 12's file), the latest OXT (no version recorded), no preflight, and the report the launch's SECOND Run all (the first ran on open; that account given 2026-09-26); `sxVersion()` not recorded | the D-23 suite paste as regenerated at f1346e0 (the tree at cba3130, PR #145; this member's folded code as on 2026-09-24, comments aside) | `sxSelfTest()` 106/106, every group incl. ristretto ABI 8+9 and the 7-check ChaCha20 with its RFC 8439 A.2 #1 keystream: the first RECORDED ChaCha20 run on Linux, and Linux's first record at ABI 10 (the section runs only past the `.lcb`'s exact ABI guard, which agrees with the account); sampler 17/17; the CROSS seams green (one identity with libtorrent, the BEP44 item TorrentXT accepts, OnionXT's SodiumXT-backed capabilities, and one sealed payload that this time crossed BOTH live loopbacks and opened to the exact plaintext on each); board row 125/0/0, no skips; paste 2672 passed / 0 failed / 10 skipped |
| 2026-09-25 (Windows; the Kit report's clock 10:54 PM local) | OXT, Windows (the engine reports Win32), by the maintainer's account the machine of the 2026-09-24 runs and 64-bit, so the `x86_64-win32` DLL, INFERRED to be the 2026-09-12 MSVC build (no Windows DLL committed since); no preflight (the same account: none on either machine); the OXT build, `sxVersion()` and whether the report is a launch's first or second Run all not recorded | the same D-23 suite paste as the Linux run (INFERRED from the version lines both reports print: the board stamp `suite-board-1`, holde-em's "stack v0.25.5 harness v47" and riptide's third probe line) | `sxSelfTest()` 106/106 ("PASSED: 106   FAILED: 0"), every group green, the ABI-10 ChaCha20 section included; board row 125/0/0, no skips (the sampler green again); the cross-member row 20/0/0, so the CROSS seams green, the payload sealed but not delivered: that waits on the live loopbacks, and both stalled (the enetxt and datachannelxt rows' FAILs); paste 2653 passed / 2 failed / 10 skipped (2665), the two FAILs the loopbacks' deadlines |
| 2026-09-26 (Linux; the Kit report's clock "Saturday, September 26, 2026 4:23 PM") | OXT, Linux (box2dxt's lines print `the platform` as Linux); by the maintainer's account the machine of the 2026-09-25 Linux run (64-bit Kubuntu 24.04, the latest committed builds, "the latest" OXT; no OXT version recorded, and whether it was the 2026-09-25 build not stated); a fresh stack, no preflight, and the report the launch's second Run all, taken with Copy results (the same account, given 2026-09-26), so the `x86_64-linux` row (release run 12's file) again; `sxVersion()` not recorded | PR #147's D-23 suite paste (INFERRED from the version lines the report prints, which exist together only in that batch: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line; its head `2ec9594` carries the paste as last regenerated at `986769f`; this member's folded code as on 2026-09-25, comments aside) | `sxSelfTest()` 106/106 ("PASSED: 106   FAILED: 0"), every group incl. ristretto ABI 8+9 and the 7-check ChaCha20; board row 125/0/0, no skips; the CROSS seams green, the sealed payload crossing both live loopbacks again and opening to the exact plaintext on each; paste 2876 passed / 0 failed / 10 skipped |
| 2026-09-26 (Linux; the suite's engine preflight, and the Kit report's clock "Saturday, September 26, 2026 5:11 PM") | OXT 9.7.0-dp-1 on Linux (OBSERVED in the preflight's engine block, with systemVersion `Linux 6.8.0-139-generic` and processor `x86_64`; INFERRED for the paste run reported with it); presumably the machine of the 4:23 PM run, so the `x86_64-linux` row (release run 12's file) again (not stated for these two reports); for the paste run, its launch's on-open Run all and the only one in that launch, by the maintainer's account (given later that day: "5:11 was the on open run only"), and Copy results not stated | the suite's `tests/preflight.livecodescript`, its first Linux run; and the batch paste a second time (INFERRED from its version lines, the 4:23 PM run's) | Preflight: "SodiumXT loads; its ABI guard accepted the installed library (expects ABI 10)" PASS, the table's LOADED at 10 by the guard's strict equality (an INFERENCE, as the report says: the guard is private and did not throw). Its details line, OBSERVED: `SodiumXT 0.1.0 (libsodium 1.0.20)`, the first `sxVersion()` on record, the libsodium half from `sodium_version_string()` of the static-linked library: 1.0.20 is what `CMakeLists.txt` pins for every non-Windows build, so the reading agrees with the pin (the Windows DLLs' 1.0.22, D-08, unread then: that evening's Windows preflight read it, the next row). The paste: 2876 / 0 / 10, line for line the 4:23 PM report bar the Kit's clock line, four box2dxt joint handles and an image id, so `sxSelfTest()` 106/106 and the CROSS seams again |
| 2026-09-26 (Windows; the suite's engine preflight, and the Kit report's clocks "Saturday, September 26, 2026 7:24 PM" and "7:28 PM", two paste runs) | OXT 9.6.3 on Win32 (OBSERVED in the preflight's engine block, with systemVersion `NT 10.0` and processor `x86_64`; INFERRED for the paste runs, whether they shared its launch not stated); by the maintainer's account (given after the pass) the machine of 2026-09-24 and 2026-09-25, a fresh stack, and the two paste runs ONE launch's on-open Run all and its second; so the `x86_64-win32` DLL, presumably the 2026-09-12 file (INFERRED: none committed since, and torrentxt's 997-byte refusals pass); Copy results not stated | the suite's `tests/preflight.livecodescript` (its first Windows run at the current ABIs), and the batch paste twice (INFERRED from its version lines: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line; presumably main's at `a812580`; 2857 passed / 2 failed / 10 skipped each time, the 2 the live loopbacks) | Preflight: "SodiumXT loads; its ABI guard accepted the installed library (expects ABI 10)" PASS, LOADED at 10 by the guard's strict equality (an INFERENCE, as the report says). Its details line, OBSERVED: `SodiumXT 0.1.0 (libsodium 1.0.22)`, the first `sxVersion()` recorded from a Windows DLL: the libsodium D-08 accepted for the MSVC builds, now read on an engine and not only pinned. The paste, both runs: `sxSelfTest()` 106/106 ("PASSED: 106   FAILED: 0"), every group incl. ristretto ABI 8+9 and the 7-check ChaCha20; board row 125/0/0, no skips; the cross-member row 20/0/0, so the CROSS seams green, the sealed payload not delivered: that waits on the live loopbacks, which stalled both times (the enetxt and datachannelxt rows' FAILs) |
| 2026-11-14 (Windows; OXT-Beyond 0.2.8-dp.1, the suite pass) | Windows 11 Home 10.0.26200 (`systemVersion` NT 11.0), `platform` Win32, `processor` x86_64, OXT-Beyond 0.2.8-dp.1 (its installed `.version`, build 202611122022), engine `9.7.1-BeyondEngine` build 25923, all OBSERVED; Seth's PC (the machine of 2026-10-21), driven by Claude through OXT-Beyond's xTalk MCP Bridge, sound muted; every extension OXT-Beyond's BUILT-IN copy, nothing installed by hand, the six `x86_64-win32` DLLs hashed on the machine (SHA-256, OBSERVED): sodiumxt, torrentxt, enetxt, datachannelxt and box2dxt byte-identical to the 2026-11-07 dispatch's (059adc7), coinxt's to the 2026-10-16 dispatch's (e7300f5), the build OXT-Beyond's pin carries | the preflight, then the suite paste at d859d3d (board stamp `suite-board-0961bb91e5ee`) as the stack script of a fresh `xTalkSuiteSelfTest`, closed and reopened, OXT quit and relaunched between the two; its on-open Run all and a second Run all in the same launch, each report read whole through the bridge | preflight LOADED at ABI 10 (`SodiumXT 0.1.0 (libsodium 1.0.22)`); the folded harness 125/0/0 in both runs; whole paste 2983/0/8 twice. The 2026-11-07 rebuild's first engine record |

## Status

The whole `sx*` surface is engine-proven through ABI 10 (every section, ChaCha20 included,
green on Windows x64 2026-08-24, on Windows x86_64 again 2026-09-24, and on Linux x86_64 and
Windows x86_64 2026-09-25, 106/106 each time; ristretto also on Linux 2026-08-18). The current
BINARIES are proven in part: the 2026-09-25 and 2026-09-26 Linux pastes loaded the
`x86_64-linux` file, and the 2026-09-24 to 2026-09-26 Windows pastes the `x86_64-win32` DLL
of 2026-09-12, its first
engine load on 2026-09-24 (the maintainer's account: 64-bit OXT on both machines, the latest
builds; the 2026-09-25 Windows DLL INFERRED the same, the ledger), the two rows of the
committed-binaries table a record names (`sxVersion()` recorded for both by the 2026-09-26
preflights: libsodium 1.0.20 on Linux, its pin, and 1.0.22 on Windows, D-08's); `x86-linux`,
`x86-win32` and the mac build have no record (the 2026-08-27 paste did not record its
platform or package). The demo's UI (unified onto the
suite kit 2026-08-14) is "verified statically; needs an OXT re-pass". Open work is tracked
in the suite's docs/WORK-PLAN.md.

## Build and gates

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSODIUMXT_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build --output-on-failure     # sodium_smoke_test.c, KATs included
bash tools/run-gates.sh                        # this member's gate list (what CI runs)
# iterate the shim under sanitizers with gcc (clang's ASan runtime is not installed);
# -isystem keeps libsodium's warnings out of our -Wall -Wextra (/W3 on MSVC):
gcc -std=c11 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Isrc -isystem <libsodium-include> \
  src/sodium_shim.c tests/sodium_smoke_test.c <path-to>/libsodium.a -o /tmp/sx && /tmp/sx
```
Windows/MSVC commands, the pin and packaging: `docs/building.md`.
