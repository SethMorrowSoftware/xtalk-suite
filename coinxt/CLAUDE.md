# CLAUDE.md - CoinXT

Guidance for Claude Code (claude.ai/code) in the CoinXT member. [SPEC.md](SPEC.md) is the source of truth for WHAT
CoinXT is (the C/script split, the ABI contract, the formats, the security model); this file is the operational record:
rules, traps with their reasons, and dated evidence. The portable xTalk/LCB lesson book is
[templates/CLAUDE.md](templates/CLAUDE.md) (byte-identical with onionxt's, by the suite's `check-checker-drift.py`).
Engine behaviour is in the suite's
[docs/OXT-ENGINE-NOTES.md](https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/docs/OXT-ENGINE-NOTES.md),
cited as "engine note N.N". Open work is tracked in the suite's docs/WORK-PLAN.md, not here.

House style: no em/en dashes and no curly quotes in any `.md` (`tools/check-docs-style.py`); ASCII only in `.lcb` /
`.livecodescript`, comments and strings included. Comment the *why*, densely; match the surrounding style.

## What this is

**CoinXT** is a Bitcoin and Ethereum cryptography layer for OpenXTalk (OXT): keys, BIP-39/32/44 HD wallets,
addresses, WIF, sighashes and transactions, and signing and verification for both chains, behind a thin C ABI and a
LiveCodeScript API. It implements no cryptography of its own and composes two vendored upstreams that do not overlap:

- **trezor-crypto** (MIT, plain C): every hash (SHA-2, SHA3-256, Keccak-256, RIPEMD-160, HMAC, PBKDF2), ECDSA,
  recoverable ECDSA, recovery, ECDH, and the two BIP-32 tweak steps.
- **upstream bitcoin-core/secp256k1** (MIT; added at ABI 6, 2026-08-16): BIP-340 Schnorr, x-only keys, the BIP-341
  tweak, and since ABI 7 (2026-09-10) the key sum behind `cnx_pubkey_combine`. Six `cnx_` entry points reach it.

Encodings, addresses, HD derivation and transaction byte work live in script. Today: **ABI 7, 44 `cnx_` exports,
95 public handlers** (44 in the `.lcb`, 51 in `src/coinxt.livecodescript`).

Layout:
- `src/coinxt.lcb` - the FFI seam: one private foreign handler per `cnx_` export, a public `cx*` wrapper for each.
- `src/coinxt.livecodescript` - the script layer; NOT part of the `.lcb`, it loads with `start using stack "coinxt"`.
- `src/code/<platform-id>/coinxt.<ext>` - the five committed libraries, pinned by `src/code/MANIFEST.sha256`.
- `native/` - `coinxt.c` (the shim), `build.sh`, `vendor/` (provenance: `native/vendor/VENDOR.md`), `MANIFEST.sha256`.
- `tests/` - `coin-selftest.livecodescript` (the pasteable OXT harness) and trimmed BIP-352 / BOLT11 vector files.
- `examples/` - `coinxt-demo`, `wallet-core` (the wallet's pure calculator layer), `coin-wallet` (the 13-screen
  wallet; its reader's document is [docs/wallet.md](docs/wallet.md)).
- `tools/` - the gates (`run-gates.sh` lists them), the oracles `coin_reference.py` / `wallet_reference.py`, and the
  interpreter `lcs-interp.py`. `docs/` - [api-reference.md](docs/api-reference.md) (every public handler),
  getting-started, wallet.md, bitcoin-core-plan.md.

**How CoinXT differs from its siblings (read before you assume).**
1. Unlike OnionXT it HAS a C shim, and the shim is central: the FFI law below applies from day one, every shim change
   builds under ASan + UBSan, and any ABI change bumps `CNX_ABI_VERSION` and `kABIVersion` together.
2. Like SodiumXT it is a stateless crypto wrap with no I/O and no lifecycle: every call is a pure, synchronous
   function, bytes in and bytes out. Its one long-lived object is the file-static `secp256k1_context` (process
   lifetime, never freed; LSan does not report it because it stays reachable).
3. It handles money. A wrong byte is lost funds, so every "fail closed" and "verify the checksum" counts double.

## The rules that make this safe and correct

Code cites these by number; keep the numbers.

1. **Add no cryptography. Wrap an audited upstream.** Every scalar multiply, signature and hash is upstream, audited
   code. A missing primitive is a new vendored file or an upstream request, never a hand-rolled curve op or hash.
   (Until 2026-08-16 this read "Wrap trezor-crypto". trezor-crypto's plain-C tree has no BIP-340, so the second
   library is the rule obeyed, not waived; SPEC.md section 2.1 has the reasoning.)
2. **The app owns key custody; CoinXT is a calculator.** It holds a key for one operation. Storage, backup and
   confirm-before-sign are the app's; say so wherever the boundary shows.
3. **Sign only the exact 32-byte digest the app hands you.** The transaction layer BUILDS digests; the app signs them
   (`cxSign`, `cxSignRecoverable`, `cxSchnorrSign`) after confirming the decoded human intent. No blind signing.
4. **Fail closed on every malformed input, and verify every checksum on decode.** A bad checksum, an out-of-range
   scalar, a wrong-length buffer or a non-canonical signature gets a clean `"CoinXT: <handler>: ..."` error, never a
   wrong-but-plausible key or address.
5. **Secret hygiene across the FFI** (the section below). Keys, seeds and chaincodes cross as `Data` / `Pointer`, are
   wiped after use, and are never returned as a bridged C string.
6. **Deterministic by design.** RFC 6979 nonces; fresh key material is the caller's (SodiumXT `sxRandomBytes`). Every
   operation is a pure, KAT-pinnable function of its inputs, except `cnx_schnorr_sign` with an absent aux (below).

### The C-vs-script split (hold this line)

Anything that touches a private key or a curve point is C, audited upstream code. Checksummed byte-shuffling with no
secret-dependent branch is script, pinned by a KAT. That keeps the trusted native surface to 44 buffer-in /
buffer-out functions (SPEC.md section 5.1) and the encodings where they are easy to read, diff and test. Never push an
encoding into the shim; never reimplement a curve op in script (point addition in script was costed for BIP-352 and
refused - minutes per input under the interpreter - and became `cnx_pubkey_combine`).

### FFI / C-ABI conventions

LAW here, not carried-for-later. Change nothing without a very good reason.

- **Buffers cross as `Pointer` + length; an LCB `Data` never auto-bridges to `void*`** (it marshals as an opaque
  `MCDataRef`). An in buffer is `MCDataGetBytePtr` + length; an out buffer is an `MCMemoryAllocate` block passed as a
  real `Pointer` and copied back with `MCDataCreateWithBytes`.
- **Every `cnx_` length is `size_t`, so it is `UIntSize` in the `.lcb`, never `CInt`**: a 4-byte int in an 8-byte
  slot corrupts the heap. The one genuinely 32-bit argument is the PBKDF2 iteration count (`uint32_t`, `CUInt`).
  `UIntSize` as a RETURN type was engine-proven 2026-08-08; do not "simplify" it to `CUInt`.
- **No SodiumXT-style `-needed` retry.** A `cnx_` entry returns a status and writes either the fixed size its
  `cnx_*_len` reports or exactly the requested length. Every length is a function; no size is hardcoded in LCB.
- There is no 64-bit foreign int. Reals cross as `double`, booleans as `int`. Never rename a shipped `cnx_` name (a
  silent bind failure at load). `<builtin>` handlers resolve by name, so no leading underscore.
- **Never RETURN a bridged C string** (`ZStringUTF8` / `NativeCString`): the engine frees the returned pointer.
- **Absent optional inputs cross as an EMPTY `Data`, read by LENGTH** (engine-proven in an optional slot 2026-08-17;
  as an empty input 2026-08-08). `optional Pointer` is legal LCB but unexercised on any engine here; do not use it.
- **No scalar `out` parameters**: parity and recovery id travel inside the output buffer (`cnx_taproot_tweak_pubkey`
  writes key plus parity byte, `cnx_ecdsa_sign_recoverable` signature plus recovery id).
- **`cxCheckABI` runs on EVERY call and is deliberately not memoized** (an unassigned module variable's default cannot
  be verified headlessly, and being wrong about the loaded binary is not acceptable). On skew it says reinstall CoinXT.
- No `textEncode` / `textDecode` in LCB (text <-> Data stays in script). Every foreign call inside `unsafe ... end
  unsafe`; locals at the top of the handler (a nested `local` has broken whole-script compilation);
  `use com.livecode.foreign` whenever a foreign type is named.
- **Errors throw as `"CoinXT: <handler>: ..."` without the status code** (an unknown status can only mean a newer
  library, which the ABI guard refuses). Status codes: `CNX_OK` 0, `ERR_NULL` -1, `ERR_BADLEN` -2, `ERR_RANGE` -3,
  `ERR_BADKEY` -4, `ERR_BADSIG` -5, `ERR_ENTROPY` -6, `ERR_BADDIGEST` -7 (an all-zero digest: forgeable),
  `ERR_INTERNAL` -8.

### Determinism and entropy

- **No KEY MATERIAL from an ambient RNG** - the phase-2 correction of a phase-0 rule that said "wire trezor's
  `random_buffer` to abort". `vendor/ecdsa.c` calls it on EVERY curve op (Z randomization, inversion blinding):
  side-channel countermeasures, not nonces. Abort kills the host at the first `cxPublicKey`; a constant hangs
  `generate_k_random` or deletes the countermeasure. The entropy comes from `getrandom` / `BCryptGenRandom` /
  `arc4random_buf` (macOS, and Android since 2026-11-18: bionic has no `getrandom` before API 28 and the library
  targets API 21) and fails closed (`CNX_ERR_ENTROPY`; `abort()` only where upstream's void signature leaves no
  choice; an unknown platform is a compile error). It cancels algebraically: `coin-kat.py` signs one input 32 times
  and requires one answer. Fresh keys are the caller's (`cxNewSeckey` validates 32 caller-supplied bytes).
- **The libsecp256k1 context is re-randomized before every secret-key operation**; one that cannot be randomized is
  destroyed. Public-only calls skip it, but CREATING the context needs entropy once. Only the script thread calls in;
  a multi-threaded host would need a lock around `cnx_secp_ready()` and nothing else.
- **A wrong libsecp256k1 answer never leaves the shim (2026-12-24).** The WebAssembly build was observed, in the
  WebKit Playwright ships for Linux, returning a wrong x-only key, signature or verdict now and then, and after one
  bad calculation inside `secp256k1_context_randomize` wrong ones for the rest of the page (31 of 277 page loads; the
  macOS build of that WebKit none; the hashes and trezor-crypto never). Why that engine miscalculates is not
  established. So: after every randomization the context must still answer G for the secret key 1, or it is destroyed
  and rebuilt; every key the libsecp256k1 section returns is computed twice and returned only when the runs agree;
  every signature is verified before it is returned; a verification's "no" is asked for twice. Three tries, then
  `CNX_ERR_INTERNAL`. No export, status or result changed, so the ABI stays 7. Held by the `asan` self-test's
  fault-injection cases (`-DCNX_FAULT_INJECTION`, compiled into no shipped build). It answers ONE fault: two runs
  wrong in the same way would agree. trezor-crypto's entry points are not covered. Verified natively under
  ASan/UBSan, and the web archive passes the self-test under node (without the fault cases, which it does not
  carry); verified statically otherwise; needs an OXT pass. All eleven committed libraries carry the checks
  (the release dispatch of 2026-12-25, "Committed binaries" below).
- **Schnorr aux: absent means FRESH, never all-zero.** `auxlen == 32` is deterministic (what the BIP-340 vectors pin);
  `auxlen == 0` draws 32 OS bytes and fails closed; anything else is `CNX_ERR_BADLEN`. The KAT asserts both ways: two
  absent-aux signatures differ, both verify, and neither equals the zero-aux one.

### Secret hygiene

- **The `.lcb` wipes EVERY out-buffer through `cnx_memzero`** (ABI 5, 2026-08-16; a wrap of `vendor/memzero.c`) before
  `MCMemoryDeallocate`, unconditionally: per-site classification fails open when it is wrong.
- **`sWipeFree` RETURNS its status; `sFinish` appends it in parentheses to a real error (`sWipeNote`) and throws it
  alone only on the success path**, so a wipe failure never displaces the primary error. The copy into the result is
  inline in `sFinish`, so a failed `Data` build still wipes and frees first.
- `cnx_memzero` has no `cx*` wrapper, on purpose: a script `Data` cannot be wiped in place.
- Honest limit, stated wherever it matters: OXT script variables are not locked memory, so a seed held in script can
  be paged to disk. This is not hardware-wallet isolation; the trust boundary is the machine. The script layer
  empties its key variables as soon as it is done. Never log a seckey or seed, or put one in an error string or a
  committed fixture (KATs use public vector keys).

### Encodings in script (the OnionXT base32 discipline)

- Build bytes with `numToByte` / `binaryEncode`, parse with `byteToNum` / `binaryDecode` (a function filling an out
  var), index with `byte x to y of`. Never `char` / `line` / `word` on binary.
- **No `^`, `div`, `mod`, `bitAnd`, `bitOr` or `bitXor`**: arithmetic helpers, including the 31-bit `cxBitXor` the
  bech32 checksum needs. Mask every accumulator well below 2^53 (engine note 2.4).
- **Decide a wide integer's bound on small exact integers, never against a quotient** (2026-09-24; the numeric model
  is engine note 2.4): OXT (Win32, the suite paste) ACCEPTED 2^53 + 1 through riptide's
  `tHi > (9007199254740992 - tLo) / 4294967296`, adjacent doubles that IEEE and `lcs-interp.py` both ordered
  (OBSERVED; the interpreter refuses that comparison since 2026-09-25, trap 20). The rule behind it, named by the same day's third run and the engine source: two unequal numbers
  within 10 DBL_EPSILON of the SMALLER are EQUAL (so integers one apart blur from 4.5e14; engine note 2.10).
  `cwLeRead` / `cwBeRead` had the form, safe only under an absolute tolerance, and now decide 2^53 as 32 times
  2^48 on the bytes; `check-wallet-vectors.py` tier 4 runs the bound under the engine's rule and two margin
  models. Verified statically; needs an OXT pass.
- **Bound an integer's digits before the arithmetic, and ask `is an integer`, never `is trunc()`** (2026-09-25,
  work-plan row #8; engine notes 2.4, 2.10). The engine source decides `is an integer` exactly
  (`MCMathEvalIsAnInteger`: a C `d == floor(d)` on the converted number, false for empty), while `X is trunc(X)`
  goes through the tolerant `is`: by that rule `cxBech32EncodeValues` let `3.0000000000000004` and
  `-0.000000000000001` through (what a non-whole value became after that was the engine's chunk-index rounding; the
  interpreter answered an EMPTY character, trap 16's fail-open). But `is an integer` says yes to "1e20", "3.0" and
  twenty nines, so a value headed for arithmetic is settled as TEXT first, digits only and a bounded count:
  `cwBtcToSat`'s whole part, `cwParseAmount`'s satoshi form, `cwBitsToInt` (BOLT11 `x` / `c`), `cwExpandExponent`'s
  exponent (three digits, 2026-09-26: it also COUNTED a padding loop, trap 41, from a backend's fee reply),
  coin-wallet's `waCheckedLength` (both HTTP transports) and `waHexToInt`, and every counter field of coinxt-demo
  through `cdWholeField` (the output index was missed first; `check-script-vectors.py` tier 1b now derives the fields
  from the build handlers). A SUM of amounts each under 2^53 is bounded as a sum (`cwAmountAdd`, on 32-bit halves:
  `cwTxDecode`'s outputs, `cwPsbtSummary`'s ins and outs), and the boot self-check's 2.1e15 round trip compares
  `div` / `mod` 100000000, where `is` was blind to 1 to 4 sats. Tier 4 of `check-wallet-vectors.py` replays both old
  lines under the engine's rule. coin-selftest's bech32 refusal lines pass the spec and assert the message: they had
  passed only two arguments, and the empty spec threw whatever the guard did, so none could fail.
  `cxBech32EncodeValues`'s guard and those lines ran green on an engine on 2026-09-26 (Linux; the ledger); the
  rest of this entry is verified statically; needs an OXT pass.
- **The rest of the class, closed 2026-09-26 (work-plan rows #9, #10, #11): what an encoder writes, what a backend
  reports, what the wallet sums, and mBTC.** (a) The LIBRARY's encoders took any number: `cxUIntToBytesLE` (every
  amount, vout, sequence, version and locktime), `cxVarInt` and `cxHexOfInt` (nonce, gas, chain id, recovery id)
  wrote digit text past 2^53 as the bytes of its rounded neighbour and `"1e3"`, `"3.0"`, `"+3"` or an empty value as
  a number. `cxCheckedWhole` settles each on its characters: a leading minus is the old "must not be negative"
  refusal word for word, anything else not a run of ASCII digits is "not written in digits", then the digits are
  compared with 2^53 (length, then byte for byte). `cxEthLegacyEncode` COMPUTES v = recid + 2 * chain id + 35, so it
  takes a recovery id of 0 or 1, EIP-155's two, and a chain id of at most 4503599627370478 (v at most 2^53): any
  larger id writes another chain's v, 2 on chain 1 being v = 39, chain 2's at id 0 byte for byte. The first bound
  (at most 3, secp256k1's ids) let 2 and 3 through to that; the same day's review narrowed it, and
  `check_row10_fires` plants the 3 back as a wrong fix that must fail. The review then read by value origin what
  the library USES as an index, still range-checked as a number and then used as given: `cxHdDeriveChild` took
  `"1e1"` as child 10, `"3.5"`, `" 3"` and `"+3"` as child 3 and an EMPTY index as child 0, and the three sighash
  builders took an input index of 1.5 through `pIndex < 1 or pIndex > tCount` to `item 1.5 of` (an input chosen by
  chunk rounding: BIP-143, and BIP-341 under ANYONECANPAY) or to `tI is 1.5` (the legacy preimage then carried no
  scriptCode at all). `cxCheckedIndex` (2026-09-28) settles each on its digits, and a minus or an out-of-range value
  keeps each handler's old refusal word for word; `check_row10_fires` plants each old range test back, and `is an
  integer` in front of one as a wrong fix. `cxEth1559Encode`'s y-parity took the legacy recovery id's rule the same
  day, 0 or 1 (a 2, or a legacy v of 27, was written into a transaction no node accepts). The family interpreter
  itself rounds
  `"9007199254740993"` to 2^53 without its stop firing: the old `cxVarInt` wrote `ff0000000000002000` for it
  headlessly (the suite's work plan, suite-wide #27). (b) A BACKEND's integers: `waCheckedCount` (one handler, trap
  37) reads a coin's value (at most 2^53) and vout (at most 4294967295) on every transport that lists coins, Core's
  included (Core's value after `cwBtcToSat` reads its BTC: until the review, Core's listunspent and scan took
  `cwBtcToSat`'s answer alone, and so a NEGATIVE coin the Electrum and Esplora paths refuse); `waCheckedHeight` takes
  a tip of digits at most 2^53 (`is an integer` made "1e20" a tip); `waIsWhole` now decides `waWholeAtLeast` /
  `waWholeInRange` on the digits, so no Core guard takes "1e20"; a history row's height, fee and weight and Core's
  confirmation counts are kept only as whole numbers held exactly (a history height that was no number was an
  engine error from inside the reply, `and` evaluating both sides); digits past 2^53 in a coin's or a transaction's
  height refuse the reply, a Core scan's included since the review. Core's listtransactions FEE had its minus taken
  off by arithmetic, `cwBtcToSat(cwExpandExponent(-tFee))`, which hands the parser a COMPUTED number, and the engine
  writes one as text through the default numberFormat, six decimals (0.00001410 BTC read as 1400 sat; INFERRED from
  the documented default, trap 21): the minus comes off as TEXT since 2026-09-28, held by `check-wallet-vectors.py`'s
  `_EngineNumberFormat`, a one-block model of that default under which the old line fails. (c) The wallet's SUMS:
  `waCoinTotal` refuses a merge whose coins would sum past 2^53 BEFORE it commits, and the merges take a broadcast
  mark off, and a scan moves the chain tip, only after that (trap 38; the scan moved its tip before reading a coin
  until the review); a coin typed on the offline Coins screen (`waAddManualCoin`) is appended without it (work-plan
  coinxt #13), so there the sums' own bound is the backstop; every other sum of coin values (coin selection's total and branch and
  bound's suffix sums, the balance, an address's and a leaf's holding, MAX and its fee plus fixed outputs, the
  payments, the review, the ticked total, CPFP, RBF) goes through `cwAmountAdd`. (d) mBTC:
  `cwParseAmount` read mBTC as BTC and divided by 1000, dropping a sixth to eighth decimal ("0.00012345" mBTC read
  as 12 sat) and stopping at a thousandth of the bound; `cwMbtcToSat` moves the point in text, refuses a nonzero
  digit past the fifth decimal by name and reads to 90071992547.40992 mBTC. Beside it, `cwFormatAmount` and
  coin-wallet's `waAmountBare` wrote mBTC as `cwSatToBtc(pSat * 1000)`, which rounded above about 90072 BTC and put
  that amount into the Send box: `cwSatToMbtc` re-points `cwSatToBtc`'s text. HOW EACH IS HELD: every fix's old
  spelling is planted back into the shipped text on every gate run and its vectors must fail
  (`check-script-vectors.py`'s `check_row10_fires`, `check-wallet-vectors.py`'s `check_bounds_fire`), coin-wallet's
  handlers lifted out of the shipped stack (`check_backend_numbers`, in the tier-4 and tier-5 re-runs) and the ones
  tangled with signing held by their source, every write to each of their sums (`put 0` or `cwAmountAdd` only, so
  many times): the source pin first read only `add ... to` and "a `cwAmountAdd(` somewhere in the body", which
  passed `put tTotalIn + tRec["value"] into tTotalIn` in any of `waBumpFee`'s three sums (the review), and that
  spelling is now planted into each pinned sum as a wrong fix that must fail. coin-selftest's fail-closed section
  carries row #10's lines for the next paste run, the review's recovery id of 2 among them. Verified statically;
  needs an OXT pass.
- Base58 is long division over the byte array (nothing exceeds 58 * 255), not a bit repack.
- **Look up alphabet characters by BYTE VALUE with `cxCharIndex`, never `offset()` or `is`**: `the caseSensitive`
  defaults to false, and in Base58 `a` and `A` are different digits - the file's "most dangerous line".
- **Compare checksums with `cxCompareBytes`, never `is`**, which compares numeric-looking hex as NUMBERS.
- **Compare hex with `cwSameHex` and order it with `cwHexCompare`, never bare `is` / `<`** (2026-09-26; engine
  note 2.11, whose exponent form was OBSERVED 2026-09-25): the engine reads both operands as numbers when both parse,
  so all-digit or digits-e-digits txids and keys tie (two overflows are both +inf; two 64-digit values agreeing in
  their leading digits sit inside note 2.10's tolerance) and a txid sort ordered some pairs by value. The family
  checker's check 23 found 27 bare compares (wallet-core's eight, carried into coin-wallet, and coin-wallet's
  eleven): the coin tie-break, the multisig, taproot-internal and PSBT key matches, the BOLT11 payee check, the
  broadcast marks, the pending-spender and own-broadcast lookups, the CPFP coins, the bump guard, the Core mempool
  record and the raw-tx check. One was a false positive by name (`cwXKeyDecode`'s `tPub` held a version NUMBER:
  renamed); `cwHexListHas`'s inner `is`, invisible to the checker, went the same way. `cwSameHex` is `("h" & a) is
  ("h" & b)` (case folds as `is` folds text). Tier 5 of `check-wallet-vectors.py` models the engine's parse, which
  the interpreter lacks (it reads exponent form and 64-digit values as TEXT): a port of the source's `MCU_strtol` /
  `MCU_strtor8` (the review's, the same day: the first model, a decimal regex, read `"0x" & hex` as text, where the
  source reads a base-16 int32 whose low 32 bits alone decide). It proves the model on riptide's two recorded parse
  answers and six the source documents, and fails every fix undone, coin-wallet's through its handlers lifted out of
  the shipped stack, and both helpers broken (a `0x` prefix; `cwHexCompare` comparing whole texts, which the boot
  line's "in hex order" half had been free to drop); a key or a txid the shim derives is planted to be number-like.
  The wallet's boot self-check reads the two helpers at such a pair at every open (`waSelfTestHexCompares`, pure
  script): the line an engine session will observe. The checker reads NAMES, so the same day a sweep by hand of every
  bare comparison in wallet-core, coin-wallet and coinxt-demo found 15 more, each now through `cwSameHex` with a tier-5
  vector that fails its old spelling under the modelled parse (and a control that passes): plain-named scripts, keys
  and transactions, which were the checker's known misses (`cwPsbtSign`'s three `... is not tSpk`, which SIGNED for a
  sender's all-digit script agreeing with ours in its leading digits; `cwBip322Verify`'s `cwScriptP2wpkh(tPub) is not
  tScript`, which ACCEPTED such a key's signature for the address; `cwPsbtCombine`'s unsigned transactions, which
  MERGED two all-digit ones a byte apart; `waStoreRawTx`'s inspect wait; `waSpAfterInspect`'s `... is waZeroTxid()`,
  which called a txid spelled `0e` and digits a coinbase and skipped the silent-payment check), and number-like
  literals and a constant, which the checker exempts with every literal (`cwScriptKind`'s `"0014"` and `"0020"`, to
  which `"14e0"`, `"20e0"`, `"2e01"` and `"02e1"` are equal; `cwTxDecode`'s segwit marker `"0001"`, which `"01e0"` is
  too, so a legacy one-input transaction whose previous txid ends in e0, one in 256, was misparsed as segwit;
  `kCwScalarZero` in `cwScalarNegate`, which left a `0e`-and-digits scalar un-negated, and `cwSpInputSum`;
  Electrum's `"100"` in `waSeedFormatOf`, which `"1e2"` is, one phrase in 4096; the empty parent fingerprint twice in
  `waValidateXKey`). So every hex compare in those three files at which two different hex values can meet goes through
  the two helpers now. Left bare on purpose, exact: a chunk of hex whose width a length check fixes against a literal
  no other hex of that width equals (`"02"`, `"87"`, `"5120"`, `"101"` ...), and `cwDerToCompact`'s `"02"` markers,
  whose width only its one caller's even-length hex fixes (an odd-length text can end in a lone `"2"`).
  `src/coinxt.livecodescript` has none (its checksum and EIP-55 compares are byte-value helpers). The same day's review
  swept again by value origin and found what that sweep had passed: coinxt-demo's `cdEthAddressHex` asked "did the
  caller write a checksum?" with `tPlain is not toLower(tPlain)`, which `is` answers false for EVERY address (it folds
  case), so the EIP-55 check never ran and a mixed-case recipient with one mistyped letter was encoded as typed. It
  decides mixed case by byte value now (`cdIsMixedCase`), and `check-script-vectors.py` tier 2b drives the shipped
  handlers with `is` folded the engine's way and with the old line planted back (which accepts the bad address). And
  coin-selftest asserted with bare `is` four `"0x"` Ethereum addresses (a base-16 number to the parse, so compared by
  their low 32 bits and never by the checksum's casing), the 32-zero BIP-39 entropy (any run of zeros ties), `"80"`,
  and every Base58, WIF and xprv constant (case-blind: trap 15); they go through `stSameText` (byte for byte) and
  `stSameHex`, and `check-selftest-vectors.py` refuses a bare comparison in the harness's own code of a literal or
  constant the engine may read as a number, a mixed-case constant or a `"0x"` address, with each old line planted
  back as its fixture. Verified statically; needs an OXT pass.
- Keccak-256 (Ethereum, `0x01` padding) is NOT SHA3-256 (FIPS-202, `0x06`): two shim functions, never aliased. The
  bech32 constant is 1, bech32m's `0x2bc830a3`. An encoder must never emit what its own decoder refuses.
- **`the itemDelimiter` is handler-LOCAL on Windows and Linux** (engine note 2.3, OBSERVED 2026-09-24 and 09-25,
  both directions; no Mac run; templates/CLAUDE.md rule 5). Nine public handlers wear a save/set/use/restore wrapper
  around an untouched `Inner` body (2026-08-08: under the family interpreter's GLOBAL delimiter a hostile one made
  `cxMnemonicValidate` answer FALSE to a valid phrase). The gate requires each to be indifferent to the delimiter and
  to restore it, throw path included. On those two engines a caller's delimiter never reaches them, so the wrappers
  are redundant there; they stay because they cost nothing, macOS has not run the probe, and the interpreter's
  global model is the reading the gate can check. The engine question was withdrawn on 2026-08-08 because the
  carried book (then "global mutable state") answered it; the 2026-09-24 probe answered it the other way. Read the
  book before filing an engine question, and treat its answer as a claim until a dated run backs it.

### Testing and conformance

- Pin every deterministic path to a PUBLIC vector, cross-checked against an independent implementation first. Never a
  vector generated by the library under test, never one from memory (two BIP-322 signatures and a hand-transcribed
  BIP-341 transaction were both wrong that way): transcribe mechanically.
- Add the vector for what a handler must REFUSE in the same change as the one for what it must produce (trap 16).
- The gold standard for signing: a CoinXT signature verifies in a mainstream external library, and a standard
  mnemonic reproduces a reference address byte for byte.
- **Handles:** none (the BIP-32 node crosses as bytes / an array). If C-side state is ever needed, use SodiumXT's
  generation-tagged handle table, never a raw pointer through script.

## Handler contracts

- `cxMnemonicNormalize` is not cosmetic: the seed is derived from the STRING. It does not apply NFKD (a non-ASCII
  passphrase is the caller's to normalize). `cxMnemonicToSeed` does not validate (BIP-39 seeds any string).
- A zero tweak is refused on BOTH tweak paths (upstream's public one accepts it), so private and public derivation
  agree about validity. `cnx_seckey_tweak_add` keeps the `bn_mod` after `bn_add`, which leaves a partly reduced value.
- `cxEcdh` returns the raw 65-byte point `0x04 || X || Y`; the caller composes its protocol's KDF.
- Every public key crosses as pointer + length (`cnx_pubkey_ok`): `ecdsa_read_pubkey` reads 65 bytes on a `0x04`
  prefix without being told the length, so a 33-byte key starting `0x04` would be overread. KAT and ASan both hold it.
- Upstream return conventions are inverted: `ecdsa_sign_digest` / `ecdsa_recover_pub_from_sig` return 0 for success,
  `ecdsa_read_pubkey` / `ecdsa_uncompress_pubkey` return 1; each call site says which. Low-s is upstream's.
- `size_t` lengths into upstream `uint32_t` / `int` parameters are range-checked (`CNX_ERR_RANGE`) rather than
  silently truncated; PBKDF2 refuses `iterations == 0` (upstream would return the one-iteration key) and `outlen == 0`.
- WIF: the key crosses as 64 hex both ways, range-checked through `cxSeckeyIsValid`; a trailing byte that is not
  `0x01` is refused (guessing the flag guesses an address); an xprv is refused on its payload LENGTH.
- Transactions: satoshi amounts and counters are integers (2.1e15 sat is under 2^53); Ethereum wei-scale fields are
  minimal big-endian HEX, RLP-encoded as bytes. Repeated fields cross as comma lists of hex behind the itemDelimiter
  wrapper. `scriptCode` is passed bare and the layer adds its length prefix.
- **Taproot.** `cxBtcAddressP2TR` encodes an output key it is GIVEN and never tweaks (tweaking would double-tweak every
  existing correct call). `cxBtcAddressP2TRFromInternal` is a separate NAME because an absent xTalk parameter is
  indistinguishable from an empty one; the gate asserts the two disagree on the same 32 bytes. **An empty merkle root
  means BIP-341's empty string, NOT 32 zero bytes** - a consensus rule, asserted in the ASan self-test, `coin-kat.py`
  and the script vectors. The tweak record is 33 bytes (key || parity).
- Schnorr signing takes a 32-byte message; verification takes any length. An off-curve x-only key answers FALSE on
  verify (BIP-340 vectors 5 and 14) and `BADKEY` on tweak. `cxTaprootTweak`'s length guard is asserted by its MESSAGE,
  because the shim refuses the same input and "it threw" would test the layer below.
- `cxBtcSighashTaproot` takes types 0-3 and `0x81`-`0x83`, refuses `0x80` and SINGLE past the last output, supports no
  OP_CODESEPARATOR and no annex, and builds, never signs. Leaf version `0x50` is refused (it reads as the annex); a
  control block holds at most 128 nodes; `cxTapLeafHash` refuses scripts of 253 bytes or more (wallet-core carries a
  real-varint leaf hash for inscriptions). Tree assembly above one fold is the app's loop over `cxTapBranchHash`.
- trezor's `tweak_add` must land on upstream's taproot tweak point: `coin-kat.py` checks the two libraries agree once
  per published vector, so BIP-341's `tweak` column is read, not just transcribed.

## Traps

Symptom -> cause -> fix. Engine behaviour gets one line and its engine note.

### Shim, vendoring, toolchain

1. **A vendored closure larger than it looks** (found by compile, read undefined symbols, add, repeat): `hasher.c`
   and blake/groestl come in through `HasherType`, `base58.c`/`address.c` through `ecdsa.c`. `bip32.c` and `bip39.c`
   are NOT vendored (bip32 drags in every curve trezor supports; BIP-32 needs only the two tweak steps). The wordlist
   IS vendored, crosses as one 16384-byte blob of 8-byte slots, and `coin-kat.py` requires BIP-39's published SHA-256
   `2f5eed53...b24dbda`, sorted and duplicate-free (the script binary-searches it).
2. **Basename collision.** `vendor/secp256k1.c` (trezor's curve parameters) and `vendor/libsecp256k1/src/secp256k1.c`
   (upstream's library) mapped to one object by basename; upstream's objects carry a `secp_` prefix.
3. **Scoped warnings.** Upstream's units get upstream's own `-Wall -Wextra -Wno-unused-function`; the `-Wno-` must
   not reach `native/coinxt.c`. `secp_cppflags` (module defines, window size, `SECP256K1_NO_API_VISIBILITY_ATTRIBUTES`)
   reach every unit; that define also stops MinGW dllexporting the whole libsecp256k1 API.
4. **`ECMULT_WINDOW_SIZE=12`**, a documented knob, not a patch: 128 KB of table per binary instead of 1 MB at no
   measurable verify cost. `precomputed_ecmult.c` is vendored verbatim (a generated table cannot be hash-pinned);
   `precomputed_ecmult_gen.c` stays at upstream's default comb (changing it means regenerating a vendored file).
5. **Upstream's default illegal-argument callback (abort) is kept**: a returning callback leaves outputs undefined.
   The firewall (non-NULL pointers, checked lengths) makes it unreachable.
6. **Pins**: trezor-crypto `230cfe37e4c5fefb6ca117725d261a7b3646a995`; libsecp256k1
   `439278a649d3099d62dde966a76dc04aaca7ccb3` (v0.8.0 plus 12 commits, one of them hardening fix `3d4340d` in a
   compiled file), every file verified by git blob id. `native/vendor/VENDOR.md` is the provenance; do not repeat it.
7. **Zig's Mach-O linker silently ignores `-exported_symbols_list`** (2026-09-10: 257 vendored names shipped; the
   suite freshness gate refused it). `tools/mac-cross-cc.sh` compiles with Zig and links with `ld64.lld`, and vendored
   units are compiled `-fvisibility=hidden` on every platform (trezor's `random_buffer` hook carries the attribute).
8. **The DLL export check was fail-open (2026-08-16, commit `55f9130`).** `package-extension.py` used `nm`, which on
   plain binutils lists only a DLL's import thunks; a filter emptied the set and an empty set meant "no opinion".
   `read_exports` now dispatches on the container MAGIC and parses PE with `struct` (an answer or `ExportReadError`);
   an unknown container is refused; only a Mach-O with no usable `nm` passes, with a loud WARNING. Proven to FAIL on a
   DLL with `cnx_memzero` surgically removed. **A gate green on the artifacts you look at is not evidence about the
   ones it protects.**
9. **The member's `check-binary-freshness.py` reads ELF only** and SKIPS PE and Mach-O loudly (the suite copy has read
   both since 2026-08-17). It compares exports and `cnx_abi_version()` with the source and never rebuilds-and-diffs.
10. **Cross builds must name the platform** (`pack x86-linux`): `uname` describes the host, and a `cc` wrapping
    `gcc -m32` still reports x86_64, which would file a 32-bit library over the 64-bit one.

### Script layer, and the engine under it

11. **"Hashes work but `cxBtcAddressP2PKH` is handler not found"**: the extension is installed and the script layer is
    not (`start using stack "coinxt"`, or a file that embeds it). Triage in that order.
12. **`repeat with ... step 2` walks by 1** (engine note 3.1; met 2026-08-09): `cxHexDecode` accused valid hex of a
    bad digit. Use `repeat while` plus an explicit `add`.
13. **A `throw` inside a `catch` is discarded** (engine note 3.2; met 2026-08-09): the nine itemDelimiter guards
    returned empty and `cxMnemonicValidate` answered TRUE for a mistyped backup. Capture, close the `try`, throw after
    `end try`. `return` inside a catch is fine and engine-proven; do not generalise to "avoid catch".
14. **The trailing-separator fail-open** (engine note 2.2; met 2026-08-10): the engine ignores ONE trailing delimiter
    when counting (`m,` is one item), so `cxHdDerivePath(node, "m/")` returned the node unchanged; refuse a trailing
    separator before splitting. The same rule made `cxBtcTxEncode` refuse the BIP-143 tx (a trailing EMPTY scriptSig):
    read lists BY INDEX and bound count guards to "too long" only; sequences stay strict.
15. **Case folds by default** (`the caseSensitive` is false for `is`, `offset()`, and array KEYS - engine note 2.7):
    never use an array as an exact-string index; compare through byte-value helpers. Setting it true does not travel:
    it is handler-local (the LiveCode dictionary; engine note 2.3 observed that scope for the itemDelimiter), and
    coin-selftest's `stRun` set it believing its sections byte-exact, which its Base58, WIF, xprv and EIP-55 asserts
    were not (2026-09-26, now `stSameText`).
16. **Every defect in the 2026-08-08 adversarial review FAILED OPEN**, and 87 green positive vectors saw none:
    `cxEthAddressIsChecksummed` compared a value with itself; `cxConvert5To8` signalled failure in-band as the bytes
    "ERROR" (now a separate status key); `cxBtcAddressP2PKH` validated nothing (the shared `cxCheckPubkey` checks length
    AND prefix now); bech32 values outside 0..31 emitted nothing; the encoder accepted a non-lowercase HRP.
17. **A handler reachable only indirectly is untested** (2026-08-09: `cxHash256`, `cxMnemonicNormalize`,
    `cxHdDeriveChild` and both tweaks had never been called by name). Pin a loop's single step before the loop, and
    both tweak paths to 2G rather than to each other. The suite's `check-suite-coverage.py` holds it now.
18. **Carried copies.** `src/coinxt.livecodescript` is embedded verbatim in the suite paste (`build-suite-selftest.py`,
    which `strip_spans` the coin-selftest copy) and between `sync-demo-embeds.py` sentinels in `coinxt-demo`,
    `coin-wallet` (with `wallet-core` and onionxt's layer) and `coin-selftest`. Never edit inside the sentinels; a
    script-layer edit is not done until both suite generators have re-run (this member's gates cannot see the drift).

### Interpreter and gate method

19. **`tools/lcs-interp.py` contract: stricter than the engine is acceptable, looser is a bug.** A byte-identical copy
    lives in nostrxt (drift-gated); `check-script-vectors.py` is the regression proof for every extension to it. Where
    the model cannot give the engine's answer it REFUSES, and says why (traps 20 and 21); it never guesses.
20. **2^53** (2026-09-08; engine note 2.4): Python ints made the model MORE capable than the engine, which fails
    silently. `_exact()` refuses any value past 2^53; `Imprecise` is not a `Thrown`, so a script `try` cannot eat it.
    Two twins since 2026-09-25, one class (`Indistinct`, not a `Thrown` either; every one raised through `_refuse`):
    (a) engine note 2.10: the engine calls two numbers EQUAL within 10 DBL_EPSILON of the smaller (a relative tolerance
    between 8 and 16 DBL_EPSILON, OBSERVED 2026-09-24; the 10, its source's, read to the digit on Linux and on Windows
    by riptide's third probe line, OBSERVED 2026-09-25), so the model refuses any
    comparison whose OPERATOR answers differently there than in IEEE - the `tValue > (9007199254740992 - tByte) / 256`
    class. An absolute 1e-6, or a tolerance applied whatever the operator, would also have refused riptide's VALID
    2^53 - 1. (b) engine note 2.11: the engine turns BOTH operands into numbers whenever both parse (`MCU_strtor8`,
    ported line for line as `_read_text`), so `"1e5" is "100000"` is true there; the model refuses wherever its own
    reading (text in `is`, Python's `float()` in the `<` family, `is a number` and arithmetic) and the engine's give
    different answers, and wherever the note does not establish the form (hex, `inf` / `nan`, a non-ASCII edge),
    rather than re-answer the engine's way (the interpreter's header has the table). Tier 0 of
    `check-script-vectors.py` holds (a) to the engine's readings of riptide's first two probe lines and (b) to that
    table and to the third line as the engine READ it (Linux and Windows, 2026-09-25: `"1e999" is "2e999"` and
    `"1e5" is "100000"` true, the source's prediction; its items 3-8 are (a) again). MEASURED before it landed (2026-09-25):
    a census build (the one refusal door, `_refuse`, logging and letting the old answer stand) over the run-gates.sh
    lists of coinxt, nostrxt, riptide, nocloud, holde-em and torrentxt and the suite's board-boot gates logged
    refusals only in the fixtures that ask for them (tier 0 here, riptide's runner-model tier and tier 1c, nostrxt's
    tier 0, tier 4's plain legs) and THREE comparisons in shipped code, all in the wallet boot and all an EMPTY
    operand ordered against a number, which the engine's orderings read as 0 and riptide's runner then ordered as
    TEXT: `waCpfpBuild`'s `pRec["fee"] is an integer and pRec["fee"] >= 0` and `waHttpFeed`'s `tLen is an integer
    and tLen >= 0`, each inside an `and` whose first half is false either way, and wallet-core's `cwSatToBtc`,
    `if tSat < 0` over an empty amount on the History screen, where the runner's text answer (true) printed
    "-0.00000000" and an engine prints "0.00000000". The fixes were the MODEL's: the runner orders empty as 0
    against a number, as this file's `<` family already did, and a refused comparison is held back (`_Undecided`)
    and dropped where the other operand of `and` / `or` settles the answer (engine note 2.5 then said both are
    evaluated, and each gives a Boolean; the engine short-circuits, OBSERVED 2026-12-05), raised where nothing does; text refused on its way into arithmetic is never held back
    (that throws on the engine). No shipped file needed a fix; whether History should show an unknown amount as
    0.00000000 is a wallet question the census raised, not answered here. The wide digit strings the Runes, LEB128
    and decimal helpers test with `is "0"` still answer, because the engine agrees there. RE-MEASURED 2026-09-26
    over the tree that merged the refusal with the 2026-09-25 batch and records (the same lists; the door logging
    AND raising, so every gate ran exactly as it does): no refusal in shipped script, this member's wallet boot and
    vector set included. Every NEW one was a fixture's, each now expecting the refusal: the batch's seeded old lines,
    which their fixtures had read through the plain interpreter as IEEE (tier 4's row #8 bech32 value guard and
    2.1e15 round trip here; riptide tier 1d's naive `rsSeqCompare`, old ingest lines and old `>=` bound), the
    records' probe 3 items 3-8 in tier 4's and tier 1c's plain legs, with IEEE REPLAYED as one more model where a
    fixture must show what IEEE answered; and nocloud's planted bare-`is` `qsSameText` mutant, refused at "1e2" /
    "100" before the row that names it printed (that gate now fails a refused call by name, on a row of its own:
    handed back as text, a refusal read as `false` had passed the row expecting false). A gate that catches
    `Indistinct` must FAIL on it, never convert it into a value a row's filter can read as an answer.
21. **What the model does.** Arrays are values (deep copy at every binding). The trailing-delimiter rule is modelled (a
    bare `split()` once made the "m/" negative vector test the model, not the script). `the number of chunks of X & Y`
    counts X alone (engine note 2.6, corrected 2026-09-11: the "binds into the target" reading was the runner's; the
    wallet's local-variable rewrites stay). `and` / `or` short-circuit on the engine (engine note
    2.5, OBSERVED 2026-12-05) and, since that day, in the model, which until then evaluated BOTH operands; a
    comparison against a non-number compares as text, and `+ 0` on one is a hard error: use `waWholeAtLeast` / `waWholeInRange` /
    `waNumAtLeast` / `waIsDigits` / `waIsInt` - a lesson repeated after being written down three times is a missing
    function. `the name` of a control is type-prefixed. `is` against an array compares as an array. Array KEYS fold
    case (engine note 2.7; modelled since 2026-09-24, the first spelling written is kept, tier 0 of
    `check-script-vectors.py` pins it). riptide's runner (which the wallet boot runs through) reads `baseConvert`'s
    source as the engine's `MCMathConvertToBase10` does since 2026-09-26: empty, an edge space, `0x` or `_` is a
    script error a `try` catches, and a value past 2^32 - 1 (the engine's uint32 wraps) is refused. Text reads as a
    number only where the model and the engine's `MCU_strtor8`
    agree (trap 20 (b)): `<>` is the engine's `is not`, so an EMPTY operand is not 0 to it (refused where that
    moves the answer; the orderings do read empty as 0); a Boolean is never a number to a comparison; `is an
    integer` is EXACT (`d == floor(d)`, no tolerance) on both. A Boolean in ARITHMETIC still reads as 1 or 0 here,
    where the engine throws (named, not changed). NOT modelled: `round()`, `repeat for each line`, the
    `numberFormat` (a non-integral number's text is Python's; `check-wallet-vectors.py`'s `_EngineNumberFormat` models
    its documented default, six decimals, for one block, the Core fee's, 2026-09-28). `ip.call` reaches natives only
    through script. Hot paths use `_rx` / `_rxi`.
22. **`is` is modelled case-SENSITIVELY whatever `the caseSensitive` says** (the property reaches array keys only,
    as a per-handler local), so `check-wallet-vectors.py` runs every vector twice, the second time with `is` and
    `offset()` folded, and `check-script-vectors.py` tier 2b runs coinxt-demo's EIP-55 handlers both ways (a demo
    no gate ran was where the fold's absence hid a defect, 2026-09-26). `contains`, `begins with`, `ends with` and
    `sort` are NOT folded; putting one on
    case-significant data needs a new tier, not a quiet widening. riptide's runner matches `switch` cases the same
    way: as TEXT (the engine's rule since 2026-09-25; until then through `is`, so `"1.0"` took `case "1"`), and
    case-sensitively.
23. **When a mutation survives, suspect the probe first, but check**: twice the probe was wrong (wrong direction; half
    a defect reverted), once the check was (an "it threw" assertion over a shim that refuses the same input).
24. **Reproduce, then fix: correct the model first**, see the engine's failure headlessly on the unmodified code, then
    change the code. A fix landed with the model correction proves only that the two agree.
25. **Drive the handler a person reaches; never set the state the handler under test was supposed to set.**
26. **Two Checker APIs.** riptide's `Checker.ck` is `(label, ok, detail)`; the vector gate's is `(label, got, want)`;
    eleven boot checks in the wrong shape passed for any value. The boot gate has `ck()` for booleans and `eq()` for
    values, and a scan refuses a value-shaped `ck()`.
27. **An oracle-based gate cannot see a rule both sides share** (2026-08-31 manual coin selection and change pricing;
    2026-09-10 the seven wallet-core findings). Move `wallet_reference.py` first; delete any oracle line that exists
    to make two implementations agree.
28. **A check that reads a running total must count from a mark** (a correct new block failed an old phrase count).
29. **When CI and a local run disagree, run `test-wallet-boot.py`'s prefill-2 clean copy first**, the way CI does.
30. **A model that answers "nothing happened" is worse than one that throws**: a pump that must dial writes nothing
    until `waSockOpened`, so the Core block's `core_pump()` delivers it, or checks read the previous request.
31. **A gate that overstates its coverage is worse than none.** `check-selftest-vectors.py` once printed "66
    re-derived" for constants it had PARSED; it now fails any `k*` constant neither re-derived nor listed as an input
    with a reason, its split must add up, and it checks PBKDF2's short output prefixes its long one and that the
    SHA3-256 and Keccak-256 constants differ.
32. **An offline gate is blind beyond the network boundary** (the 2026-08-31 Esplora root). A gate's cost is part of
    its value: a run indistinguishable from a hang gets killed.

### Wallet: architecture

33. **wallet-core is a calculator**: no script-level `local`, no `item` / `line` chunks, no UI, no I/O; lists are arrays
    keyed 1..n; `cwCharIndex` / `cwSameBytes` for case-significant data (2026-08-31: every exported descriptor
    checksum and the `Zpub` / `zpub` version were wrong under the engine's case rule).
34. **`kWaUiVersion` is a fingerprint** (`ui-` plus 12 hex of SHA-256 over every `command waBuild*` handler): a stored
    stack rebuilds only when it changes, so run `check-wallet-ui-version.py --fix` after any `waBuild*` edit. New
    features must be named in the About and Tools text.
35. **Dust thresholds 546/540/330/294 come from Core's witness-program branch alone** (P2SH-wrapped SegWit prices as
    legacy). Data outputs are kind `nulldata:N`, threshold 0, one per transaction.
36. **QR** has no published vector: checked module-for-module against an independent encoder over 261 payloads.
    Format bits are MSB-first, the format loop is `i < 7`, and masks are scored with the format area as the code says.
37. **Validation shared across transports lives in ONE handler** (`waCheckedHeight`, `waCheckedTxid`, `waCheckList`,
    `waSetSuggestedRate`): a check written inside one transport's branch is one the next transport does not inherit.
38. **Commit state only after the last check that can refuse** (`waOpenWallet`, `waDeriveAccount`, `waSetNetwork`,
    `waSetType`): a failed Open must change nothing.
39. **Price each coin by its own type** (`waRecordType`; `waSizingType` gives `p2pkh-uncompressed`; coins carry
    `inputtype` into `cwSelectCoins`). The wallet's type is not the coin's.
40. **Anything written into the Send box goes through `waAmountBare`**: the box is read back in the SELECTED unit
    (`cwParseAmount(text, sWaUnit)`), so a BIP-21 request for 1.5 BTC written as `1.5` came back as 1.5 mBTC, a
    thousandfold underpayment, silent (2026-09-01 audit). A fee RATE from a backend is the opposite case: it is cut to
    eight decimals BY CHARACTERS before `cwBtcToSat`, which rightly refuses a ninth decimal on an AMOUNT (electrs sent
    `0.0026374400000000004`, 2026-09-02); `cwExpandExponent` handles the other float artefact, `1e-05`.
41. **Never drive a loop from a count the input supplies**: `cwTxDecode` looped 268 million times on eighteen pasted
    characters (`01000000feffffff0f`), and an `0xff` count never ended, a frozen engine on the UI thread (2026-09-01).
    `cwNeedBytes` refuses a count the remaining bytes cannot satisfy, sized by the SMALLEST item so only the impossible
    is refused; a non-minimal varint is refused as Core's `ReadCompactSize` does, and the eight-byte form is read as two
    halves so a count past 2^32 is a refusal, not a value past 2^53 (2026-09-10). A chunk that runs past the end of a
    string ANSWERS with what is there rather than refusing, so framing is checked explicitly (`cwScriptCheck`, a second
    walk beside `cwScriptAsm`). Same frozen-window class: `lock screen` with an unguarded body (a throw skips the
    unlock; `waBuild` unlocks in its catch) and `shell()` (trap 66).
42. **One accessor for the derivation path** (`waAccountPath`): descriptors and `BIP32_DERIVATION` must follow an
    override. `waSelfTestAddress` deliberately stays on BIP-84's standard path; it is the boot check's anchor.
43. **Leaf records (inscription commits, timelocks, found silent-payment outputs) are unpaid address records on chain
    0**: `waNextUnused` skips them, and recipes are re-attached after every derivation. The address windows extend
    themselves (`waNextUnusedOrMore`, `waNextChangeOrMore`).
44. **A throw crosses every frame to its catcher**, and in a queue that is a whole sync: a refusal belongs to the
    request it is about (`waNetFail`, `waCliDrain`).
45. **Kit and object traps met here**: `uiCheckbox` has `autoHilite` false (app state drives it); `uiTable` takes
    ABSOLUTE tab stops; the boot self-check has its OWN field (the block appends, an app log replaces; `waScFresh`
    clears it before `scBegin`); a list field selects on button 1 only, so `mouseDown` sets the hilitedLine first.
46. **A menu item means what the button means**: items resolve through the click router (`waRouteKnows` /
    `waRouteClick` / `waMenuRoute`). "Names a real control" is not "does what the label says"; drive the row.
47. **Update from main**: the carry (`waSerializeWallet` text plus `update:*` rows) sits in a stack custom property,
    restored LAST by `waBoot` and cleared by `closeStack`. `waUpdateCheck` matches whole lines, because its own source
    carries the strings it looks for.

### Wallet: custody

48. **`waSerializeWallet` writes a secret only for the kind that owns one**, so a future leak cannot reach the file.
49. **`waSafeText` strips tab and newline at every label door**, and `waSerializeWallet` refuses them: a BIP-21 label
    carrying `%0A` / `%09` could replace the account key with a payer's (demonstrated end to end 2026-09-01).
50. **The watch-only box refuses private keys** through `cwXKeyIsPrivate` (an xprv there was stored as public).
51. **`waDropSeed` drops the account xprv and the derived address list** (every record carries its private key).
52. **`waSaveWallet` checks the write result on both branches, and both guards are held** (2026-09-24). Until then the
    boot model's `url_write` raised instead of setting `the result`, so a test could not fail. riptide's runner now
    answers a write through `the result` (empty when it landed; the planted text, nothing written, for a path in
    `world.url_write_refuse`), `check-wallet-boot.py` drives Save into a planted refusal on the sealed and the
    unencrypted branch, and `test-wallet-boot.py` removes each guard in turn and requires the gate to fail.
53. **Mainnet with the published test seed is allowed BY DECISION**; `waPublicSeedWarning` is recomputed every repaint.
54. **Every PSBT signing branch checks the script it is about to unlock** (the p2wsh branch did not, 2026-09-01: anyone
    could get a signature over a preimage of their choosing). Multisig keys parse strictly; SIGHASH 0 and 1 are honoured
    and others refused; duplicate keys are refused; signatures are capped at m; a final input is taken as it stands.
55. **A guard written correctly is dead if something above it throws for the case it allows** (an imported key).

### Wallet: transports and backends

56. **HTTPS over Tor is impossible in this engine** (no TLS upgrade on an open socket; `open secure socket` cannot do
    SOCKS): the Tor transports are plain HTTP / TCP to `.onion` hosts through OnionXT's SOCKS client, and the stack
    defines the three engine socket messages itself, dispatching to OnionXT's named functions (`DROP_HANDLERS`).
57. **esplora-clear uses `load URL`, a GET**: it cannot broadcast (refused by name), gets no status code (a refusal
    arrives as an empty body), and cannot be cancelled, so replies are correlated by the URL issued.
58. **`waBackendChainWhy` runs before any request**, recomputed when the backend or the network changes: an Electrum
    server answers a foreign-chain script hash with an EMPTY list, which reads as an empty wallet.
59. **Esplora roots differ per chain**: `/api`, `/testnet/api`, `/signet/api`, and `/testnet4` on mempool.space.
    **The Electrum port selects the chain**: the v3 onion uses 110 mainnet / 143 testnet (`waRetunePort`). A v2 onion
    is refused by name (`waOnionWhy`).
60. **Replies are correlated by JSON-RPC id**; a `headers.subscribe` push is dropped (`waIsNotification`), not failed.
61. **A failed request is requeued once, at the FRONT** (an unparseable reply is not); the deadline follows progress.
62. **`kWaBatchSize` is 22** (tip, fees and one chain's twenty addresses); a refused batch is halved (`sWaBatchCap`)
    down to singles, and the cap is forgotten on a backend change.
63. **Tor streams are kept open for a sync**; Esplora-Tor speaks HTTP/1.1 keep-alive through `waHttpFeed` (with a
    close-delimited fallback). Buffers grow with `put pData after`, never by concatenation.
64. **`waEnsurePolling` re-arms the pump** before anything is queued (a re-pasted script leaves it stopped and every
    transport silent). A non-empty queue is a running sync: Refresh reports it, Sync refuses a second.
65. **Coins are marked spent when a broadcast is QUEUED** (`waNoteBroadcast`) and released on its final failure; the
    backend outranks that memory (`waMergeUtxos` un-marks a coin it still lists). A Core scan is NOT mempool evidence.
66. **Bitcoin Core**: one parameter builder (`waCoreParams`) for RPC and cli; the allowlist is `kWaCoreMethods`; POSIX
    single-quoting (`waCliQuoteFor`), a structured argument REFUSED on Windows. `shell()` blocks, so cli requests run
    from the press, never the poll tick. The node's `getblockchaininfo` outranks the port table. One `addr()` per
    address; the birth date is never guessed.
67. **core-tor never inherits a public onion as the node host** (`sWaCoreOnion`): it once pointed node RPC credentials
    at a public explorer.
68. **`waSockOpened` captures `the result` before any other command runs** (`set` clears it).

## As-built notes

The dated evidence, newest last; the narrative is in git history. Interpreter-versus-engine disagreements are traps.

### ABI history

| ABI | Date | Change | `cnx_` exports |
|---|---|---|---|
| 1 | 2026-07-02 | phase 1 hash slice: Keccak-256, SHA3-256 (trezor-crypto pin vendored) | - |
| 2 | phase 1 | SHA-256/512, RIPEMD-160, HMAC-SHA256/512, PBKDF2-HMAC-SHA512; `CNX_ERR_RANGE` | 16 |
| 3 | phase 2 | secp256k1: seckey verify, pubkey from seckey / decompress, ECDSA sign / verify / recoverable / recover, ECDH | 30 |
| 4 | phase 4 | the two BIP-32 tweak steps, the BIP-39 wordlist blob and its length | 34 |
| 5 | 2026-08-16 | `cnx_memzero` | 35 |
| 6 | 2026-08-16 | libsecp256k1: BIP-340 sign / verify, x-only key, BIP-341 tweak (seckey and pubkey) + lengths | 43 |
| 7 | 2026-09-10 | `cnx_pubkey_combine` (BIP-352 receiving) | 44 |

The script layer's 51: phase 3 encodings (19), phase 4 HD (11), phase 5 transactions (13, 2026-08-11), WIF (2,
2026-08-15), two taproot handlers alongside ABI 6, and the BIP-341 sighash and script-path handlers (4, 2026-08-23).

### The library on an engine

| Date | Engine / platform | What ran | Result |
|---|---|---|---|
| 2026-08-08 | OXT (platform not recorded) | suite paste: the `.lcb`'s five questions | green. Module loads, binds resolve, ABI guard holds (via `sPrepare`), `UIntSize` return works, empty `Data` marshals; keccak256 / sha256 / ripemd160 byte-exact, SHA3 != Keccak. Phase 1 closed |
| 2026-08-09 | OXT | first run of the script layer (coin-selftest, folded) | red: the step-2 defect and throw-in-catch (traps 12, 13). Both fixed; the checker refuses both forms |
| 2026-08-10 | OXT | folded suite harness | 205/206: the one red line was `"m/"`, the trailing-separator fail-open (trap 14). The C `int` flag (33 vs 65) and `Boolean` returns proven |
| 2026-08-10 | OXT | same-day re-run, script layer embedded | 207/207; every public handler of the time (65) executed. Phases 2-4 closed |
| 2026-08-12 | Windows x64 | suite paste, phase 5 | THE ENGINE PASS LANDED 2026-08-12: 230/230; the BIP-143 signed tx byte for byte on the path the trailing-empty-scriptSig fix repaired, both new refusals, EIP-155 / EIP-1559 exact. Phase 5 closed |
| 2026-08-17 | Windows x86_64, NT 10.0, OXT 9.6.3 | suite paste (1,836 folded checks, 0 failed, 7 skips) | coinxt 278/278 at ABI 6: WIF (14 checks; an xprv refused on payload length), the `cnx_memzero` bind, BIP-340 vector 1 byte for byte, cases 5 (an off-curve key answers false) and 6 (odd R), three tamper negatives, fresh-aux signatures that differ and both verify (the full 19, 10 negative, run headless in `coin-kat.py`), the BIP-341 wallet vectors, `cxBtcAddressP2TR` still not tweaking, an empty `Data` in an OPTIONAL slot, a three-argument foreign call, an array return by name |
| 2026-08-20 | Windows | suite paste, whole run | 1981 passed / 0 failed / 1 skipped overall; coinxt's own count not recorded |
| 2026-08-24 | Windows x86_64, OXT 9.6.3 | suite paste (2373/0/3) | coinxt 290/290, including the 12-check BIP-341 section: both sighash paths, the `0xfa` leaf, the sorted fold, the control block, every refusal |
| 2026-09-24 | Windows (the engine reports Win32), the 2026-09-12 release DLL at ABI 7 (its first engine load, the maintainer's account), 64-bit by the same account (given 2026-09-26, after this row said "the bitness not recorded"), so the `x86_64-win32` one | the D-23 suite paste (2620/5/3; none of the five failures was coinxt's) | coinxt 296/296 and the core's two samplers 11/11. ABI 7's first engine run: the "secp256k1 keys" section's six `cxPubkeyCombine` checks (G + G is 2G, one key is itself, the intermediate-infinity sum G + (-G) + 2G, and three refusals: the point at infinity, a length not a multiple of 33, an empty set), the first `Data`-of-many-keys shape this binding marshalled. `cxCheckABI` passed against the shipped binary; every section through phase 5 green |
| 2026-09-25 | Linux (box2dxt's lines print `the platform` as Linux); by the maintainer's account 64-bit Kubuntu 24.04 with the latest committed builds, so the `x86_64-linux` library of `421bab3` (release run 34657390798, 2026-09-12) at ABI 7; the latest OXT (no version recorded), no preflight, and the report the launch's second Run all, by the same account (given 2026-09-26) | the D-23 suite paste as regenerated at `f1346e0` (2672/0/10; this member's folded code as on 2026-09-24, comments aside) | coinxt 296/296 and the core's two samplers 11/11; board row 308/0/0. `cxCheckABI` passed against the loaded library (ABI 7, which agrees with the account): that file's first engine load and ABI 7's first recorded run on Linux, the "secp256k1 keys" section's six `cxPubkeyCombine` checks included; every section through phase 5 green, line for line as on Windows the day before. The wallet is not in the paste |
| 2026-09-25 (Windows; the Kit report's clock 10:54 PM local) | Windows (the engine reports Win32), by the maintainer's account the machine of the 2026-09-24 runs and 64-bit, so the `x86_64-win32` library, INFERRED to be the 2026-09-12 DLL at ABI 7 (none committed since; `cxCheckABI` agrees); no preflight (the same account: none on either machine); the OXT build and whether the report is a launch's first or second Run all not recorded | the same D-23 suite paste as the Linux run (INFERRED from the version lines both reports print: the board stamp `suite-board-1`, holde-em's "stack v0.25.5 harness v47" and riptide's third probe line; 2653/2/10, the two failures were the live loopbacks, neither coinxt's) | coinxt "296 passed, 0 failed of 296 checks" and board row 308/0/0; "PASS  cxCheckABI passes against the shipped binary", and the six `cxPubkeyCombine` lines PASS: ABI 7 on the `x86_64-win32` DLL, as on 2026-09-24 |
| 2026-09-26 (Linux; the Kit report's clock "Saturday, September 26, 2026 4:23 PM") | Linux, by the maintainer's account the machine of the 2026-09-25 Linux run (64-bit Kubuntu 24.04, the latest committed builds, so the `x86_64-linux` library of `421bab3` at ABI 7; "the latest" OXT, no version recorded, and whether it was the 2026-09-25 build not stated); a fresh stack, no preflight, and the report the launch's second Run all, taken with Copy results (the same account, given 2026-09-26) | PR #147's D-23 suite paste (INFERRED from the version lines the report prints, which exist together only in that batch: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line; its head `2ec9594` carries the paste as last regenerated at `986769f`; 2876/0/10), with this member's library and coin-selftest as that batch left them: work-plan row #8's library half and coin-selftest's hex compares through `stSameHex` | coinxt "299 passed, 0 failed of 299 checks", board row 311/0/0; "PASS  cxCheckABI passes against the shipped binary" (ABI 7, which agrees with the account); every section green. 299 is 2026-09-25's 296 plus the three lines row #8 added to "fail-closed regressions", each PASS: "bech32 refuses a value one ulp above 3" and "bech32 refuses a value within 2.2e-15 below zero" (both refusals message-checked, "whole number between 0 and 31") and "and 3e0, a spelling the engine calls whole, encodes exactly as 3". So `cxBech32EncodeValues`'s exact whole-number guard (`is not an integer`, its own `if` ahead of the range) refused 3.0000000000000004 and -0.000000000000001 on an engine, the two values the old `is not trunc()` line let through by the engine's rule (suite engine note 2.12; the old line ran on engines on 2026-09-24 and 2026-09-25, but only on whole values, 32 and -1 among them, never on these two), and let "3e0" through to the same string as 3, so `"3e0" is an integer` answered true there, as note 2.12 reads the source (OBSERVED, Linux). The section's three older refusal lines (a data value of 32, a negative value, an uppercase HRP) ran as rewritten the same day, the spec passed and the message checked, for the first time. The wallet (coin-wallet, wallet-core) is not in the paste: its batch changes did not run |
| 2026-09-26 (Linux; the suite's engine preflight, and the Kit report's clock "Saturday, September 26, 2026 5:11 PM") | Linux, OXT 9.7.0-dp-1 (OBSERVED in the preflight's engine block, with systemVersion `Linux 6.8.0-139-generic` and processor `x86_64`; INFERRED for the paste run reported with it); presumably the machine of the 4:23 PM run, so the `x86_64-linux` library of `421bab3` again (not stated for these two reports); for the paste run, its launch's on-open Run all and the only one in that launch, by the maintainer's account (given later that day: "5:11 was the on open run only"), and Copy results not stated | the suite's `tests/preflight.livecodescript`, its first Linux run and its first at ABI 7 anywhere (the Windows preflights of 2026-08-17 and 2026-08-24 were at ABI 6); and the batch paste a second time (INFERRED from its version lines, the 4:23 PM run's) | Preflight: "CoinXT loads; its ABI guard accepted the installed library (expects ABI 7)" PASS, LOADED at 7: `cxCheckABI`, called as a command, was silent, so its strict equality held (an INFERENCE, as the report says: the guard exposes no number). The details line names no version (the extension half has none to print); the script-layer row SKIPPED as expected (its hint `start using stack "coinxt"`; the paste embeds the layer). The paste: 2876 / 0 / 10, line for line the 4:23 PM report bar the Kit's clock line, four box2dxt joint handles and an image id, so coinxt 299/299 again, row #8's three bech32 lines included: a repeat on one machine |
| 2026-09-26 (Windows; the suite's engine preflight, and the Kit report's clocks "Saturday, September 26, 2026 7:24 PM" and "7:28 PM", two paste runs) | Windows, OXT 9.6.3 (the engine reports Win32) (OBSERVED in the preflight's engine block, with systemVersion `NT 10.0` and processor `x86_64`; INFERRED for the paste runs, whether they shared its launch not stated); by the maintainer's account (given after the pass) the machine of 2026-09-24 and 2026-09-25, a fresh stack, and the two paste runs ONE launch's on-open Run all and its second; so the `x86_64-win32` DLL, presumably the 2026-09-12 file (INFERRED: none committed since, and torrentxt's 997-byte refusals pass); Copy results not stated | the suite's `tests/preflight.livecodescript` (its first Windows run at the current ABIs), and the batch paste twice (INFERRED from its version lines: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line; presumably main's at `a812580`; 2857 passed / 2 failed / 10 skipped each time, the 2 the live loopbacks) | Preflight: "CoinXT loads; its ABI guard accepted the installed library (expects ABI 7)" PASS, LOADED at 7: `cxCheckABI`, called as a command, was silent (an INFERENCE, as the report says): the first Windows preflight at ABI 7 (those of 2026-08-17 and 2026-08-24 were at ABI 6). The details line names no version; the script-layer row SKIPPED as expected. The paste, both runs: coinxt "299 passed, 0 failed of 299 checks", board row 311/0/0; "PASS  cxCheckABI passes against the shipped binary"; every section green, the six `cxPubkeyCombine` lines among them, and row #8's three "fail-closed regressions" lines PASS on Windows: "bech32 refuses a value one ulp above 3" and "bech32 refuses a value within 2.2e-15 below zero" (both message-checked) and "and 3e0, a spelling the engine calls whole, encodes exactly as 3". So `cxBech32EncodeValues`' exact whole-number guard refused both near-integers and let "3e0" through as 3 on this engine too (OBSERVED, Windows; suite engine note 2.12). coin-selftest's `stSameText` / `stSameHex` rewrite (`90e1d5a`) ran only if the paste was `a812580`'s, as presumed: its labels are unchanged, so the report cannot tell. The wallet (coin-wallet, wallet-core) is not in the paste |
| 2026-11-14 (Windows; OXT-Beyond 0.2.8-dp.1, the suite pass) | Windows 11 Home 10.0.26200 (`systemVersion` NT 11.0), `platform` Win32, `processor` x86_64, OXT-Beyond 0.2.8-dp.1 (its installed `.version`, build 202611122022), engine `9.7.1-BeyondEngine` build 25923, all OBSERVED; Seth's PC (the machine of 2026-10-21), driven by Claude through OXT-Beyond's xTalk MCP Bridge, sound muted; every extension OXT-Beyond's BUILT-IN copy, nothing installed by hand, the six `x86_64-win32` DLLs hashed on the machine (SHA-256, OBSERVED): sodiumxt, torrentxt, enetxt, datachannelxt and box2dxt byte-identical to the 2026-11-07 dispatch's (059adc7), coinxt's to the 2026-10-16 dispatch's (e7300f5), the build OXT-Beyond's pin carries | the preflight, then the suite paste at d859d3d (board stamp `suite-board-0961bb91e5ee`) as the stack script of a fresh `xTalkSuiteSelfTest`, closed and reopened, OXT quit and relaunched between the two; its on-open Run all and a second Run all in the same launch, each report read whole through the bridge | preflight LOADED at ABI 7, the script layer answering its known vector; the folded harness 320/0/0 in both runs; whole paste 2983/0/8 twice. The 2026-10-16 rebuild's first engine record (OXT-Beyond's pin predates the 2026-11-07 DLL, which no engine has loaded) |

### Independent acceptance (manual-only by D-17)

| Date | Verifier | What ran | Result |
|---|---|---|---|
| 2026-08-12 | python-bitcointx 1.1.5 (`VerifyScript`, witness flags) | a FRESH native-P2WPKH tx built end to end through the shipped script | accepted; a flipped signature byte and a +1 sat amount rejected |
| 2026-08-13 | python-bitcointx 1.1.5 + eth-account 0.13.7 | all four families: legacy P2PKH, P2WPKH, EIP-155 and EIP-1559 on chain id 137 (wei above 2^53, non-empty data) | 31 checks green, a negative control in each |

`tools/verify-independent-decoder.py` is an ACCEPTANCE run, not a CI gate: its pip dependencies are ones the gate set
cannot assume, it SKIPS loudly without them, and `--require` fails on a skip. No workflow invokes it today (D-17's
brief says the release lane does; the work plan carries that).

### Committed binaries

| Date | Build | Result |
|---|---|---|
| 2026-08-12 | release run 31551536144 | replaced the Zig-built `x86-linux` (`zig cc -target x86-linux-gnu.2.25`) and earlier cross-builds; `kat-windows` executed the x64 DLL against the published vectors before bundling |
| 2026-08-16 | local MinGW cross-builds at ABI 5, then ABI 6 | static checks only: `cnx_*` names identical to Linux (35, then 43), no leaked symbols, `cnx_abi_version` disassembling to the right constant, imports `KERNEL32` / `msvcrt` / `bcrypt` only. Superseded |
| 2026-08-17 | suite `check-binary-freshness.py` gains PE | 43/43 binds resolved and ABI 6 decoded from both DLLs |
| 2026-08-27 | release run 12 | the first `universal-mac` dylib, both slices KAT-driven on the mac runner; all five platforms ship |
| 2026-09-10 | local, ABI 7 (commit `dca02b0`) | all five rebuilt here; the mac one cross-built (Zig + `ld64.lld`, trap 7) with exactly 44 `_cnx_*` names, verified by export trie, ABI constant and slices, not executed |
| 2026-09-12 | release run 34657390798 (commit `421bab3`) | replaced all five at ABI 7 |
| 2026-12-24 | local, emsdk 6.0.12 (`native/build.sh web`) | the web archive alone, rebuilt for the self-checking libsecp256k1 section; the same toolchain first rebuilt the archive it replaces byte for byte from the unchanged source. Self-test run by node |
| 2026-12-25 | release run 51692763304 (`build: named`, coinxt alone; commit `1c5f956`) | replaced the ten desktop and Android libraries with builds of the self-checking libsecp256k1 section, still ABI 7; the run's lanes ran the self-test or the KATs on each platform they can execute (the Android x86 ABIs on the emulator, the ARM ABIs built and not run). No engine has loaded them |

CI executes the committed x86_64-linux library's vectors on every push (`native-coinxt.yml`), and that library met an
engine on 2026-09-25 and again on 2026-09-26 (the ledger above; 64-bit, by the maintainer's account). The 2026-09-12 `x86_64-win32` DLL met one
on 2026-09-24 and again on 2026-09-25 (64-bit OXT, by the maintainer's account given 2026-09-26). The `x86-win32` DLL
may still never have executed anywhere (CI's Windows KAT step is x86_64 only, and every Windows engine run since
2026-09-12 was 64-bit, by the same account); no engine has loaded the `x86-linux` build. The mac and
`arm64-linux` ones met an engine on 2026-12-27: OXT-Beyond 0.2.10's IDE installed the published
package (`v2026.12.26.7`) on a Mac with Apple silicon, on ARM Linux, on Windows and on x86_64 Linux,
and on each `cxKeccak256Len()` answered 32 (the suite's run 52034978284).

### The wallet on an engine

Logs pasted (or runs reported) by the person running the wallet; platform not recorded; testnet unless stated.

| Date | Log | What ran | Result |
|---|---|---|---|
| 2026-08-31 | first real-network run | a wallet generated, its testnet address funded, esplora-clear | no coins shown: `waEsploraPath` sent the mainnet root `/api` for every network, and through `load URL` Esplora's 400 arrived as an empty result. Fixed with per-chain roots and `waBackendChainWhy` |
| 2026-09-01 | first log | electrum-clear, MAINNET, `electrum.blockstream.info:50001`, the demonstration wallet | a full sync on one persistent socket, ids 2-145, a 16 KB history. Also 27 identical "does not pass its BIP-39 checksum" lines (a failed Open committed the bad phrase, trap 38), Test with no backend reported as a failure, and a second Sync appending a second 82-request batch (all fixed) |
| 2026-09-02 | REPORTED, no log | a testnet receive over both clearnet transports | the first coin held; recorded as reported, no more |
| 2026-09-02 | second log | electrum-clear reshaped sync (42 requests for a fresh mainnet wallet); the specific-word BIP-39 diagnostic; esplora-tor (147 circuits, one SOCKS timeout retried once) | **FIRST BROADCAST**, esplora-tor: txid `7978bdd2c097c929cae2ab00084d4454b68b1d054a3f2d53fc7b51b70551e4d5`, 226 vB, one legacy input, RBF, 10000 sat plus 181973 sat change (a self-payment); the reference decoder's txid equals the logged one; seen spent by the next sync. Refresh during a slow sync logged errors (fixed) |
| 2026-09-02 | REPORTED, no log | "neither clearnet nor tor ever fire" | diagnosed as a stopped pump; `waEnsurePolling` added |
| 2026-09-02 | fourth log | fresh open: boot self-check 27 green | esplora-clear, esplora-tor and electrum-clear all fire on both chains. Three defects fixed: a float fee rate refused, a dropped Tor request, Inspect with no raw-tx request |
| 2026-09-02 | fifth log | electrum-tor against the retired v2 onion; the right-click menu | "general SOCKS server failure" (the retry-once seen working on an engine); three boot blocks in one field (fixed); the menu opened on an engine for the first time, acting on the previously selected row (fixed); electrum-clear on testnet synced |
| 2026-09-03 | sixth log | **electrum-tor**, Blockstream's v3 onion, port 143 | full sync, a second wallet, and a broadcast, txid `9bab6640f2bbe01f96a95ffdeca3e96881f1819e677348562ef8bf87da6b719a`, seen spent; 173 requests on 173 streams (streams kept since) |
| 2026-09-03 | seventh log | electrum-tor with kept streams | one stream per sync; an abort mid-sync; a pushed header on the idle stream logged and ignored. Esplora-Tor still used a stream per request (HTTP/1.0, by design then) |
| 2026-09-03 | eighth log | esplora-tor on HTTP/1.1; Electrum batches | 51 requests down one Tor stream; both Blockstream Electrum servers take JSON-RPC batches (a 51-request sync in five round trips) |
| 2026-09-03 | autotest runs before the tenth log | chain phase, electrum-tor | a second spend reused the first one's coin ("insufficient fee, rejecting replacement"), fixed by `waNoteBroadcast`; a vault payment refused "insufficient funds" over 451087 sat (not reproduced headlessly); the onion server refused a batch of 22, fixed by halving. The evening run: two children refused `400 Bad Request` (fixed by marking at queue time), the halving proven (six lines of 11 answered), and the vault payment went through |
| 2026-09-03 19:42 EDT | tenth log, autotest, p2pkh wallet, electrum-tor | 41 passed / 0 failed / 4 skipped in 248 s | a 41-request sync in eight round trips; the note's RBF bump accepted, voiding the note's coins; the silent-payment send and the commit funding built on the replacement's change and accepted; the commit coin seen at 0 conf and the reveal accepted - inscription `f002bfb2bde8ff4354c89ca590291bea96416ed6e2e5797c0e863b9be79bc0eei0`; the vault paid and its coin withheld; every acceptance "reserved when it was queued". Skips: BIP-322 on p2pkh, vault spend after its height, CPFP on a foreign tx, the update swap |
| 2026-09-03 20:13, 20:30 EDT | eleventh log, second autotest, electrum-tor | two runs | a reply-refused broadcast released its coin (balance back to the sat, the node's reason `mempool-script-verify-flag-failed` logged); a bump refused naming the queued child; a change-less sweep bumped by a CPFP child priced from the spend record, accepted. Found and fixed: leaf addresses never marked used and `waNextUnused` handing out a leaf record, the release passing a log label to the decoder, the CPFP rate rounding up. This testnet server accepts a 0.1 sat/vB transaction |
| 2026-09-03 21:54 EDT | twelfth log, second autotest, electrum-tor | 14/14 | the refused broadcast released; the bump refused naming the child; the sweep's CPFP "about 3 sat/vB" (1152 sat over 384 vB); BOTH address windows extending themselves (change chain; receive chain at index 40 on the 27th timelock); every queued transaction accepted after the script finished, so the CPFP pair is real on testnet |

### CI clock (2026-09-11)

The suite's static-gates job had reached 5 h 30 m, and a pull-request run was cancelled at GitHub's 6 h ceiling. Three
changes, none to what is checked: `test-wallet-boot.py` runs its eight boots concurrently (2 h 59 m serial to 89 min
at four workers); the three wallet gates start together and print fixtures-first (the job went to 4 h 06 m); and every
hot `re.match` in the interpreter, riptide's runner and `check-wallet-boot.py` compiles its pattern once (`_rx` /
`_rxi`, 105 sites; A/B 11 m 43 s to 7 m 02 s). CI then ran 2 h 15 m for a pull request and 2 h 32 m for a push.

## Status

Engine-proven: the whole library surface through ABI 7 (all 95 handlers; 296/296 on 2026-09-24 in the suite paste, on
the 2026-09-12 `x86_64-win32` DLL, whose first engine load that was, and on 2026-09-25 on the 2026-09-12 `x86_64-linux`
library, its first too, and on Windows again, INFERRED on the same DLL; 299/299 on 2026-09-26 on that Linux library
and, twice in one launch, on the Windows DLL, `cxBech32EncodeValues`'s exact whole-number guard of 2026-09-25 among them; 290/290 at ABI 6 on 2026-08-24, Windows x86_64)
and, in the wallet, all four public transports, broadcast, RBF, CPFP, an OP_RETURN note, a silent-payment send, an
inscription and a timelock payment (2026-09-01 to 09-03, testnet). Bitcoin spends over the `cx*` sighash and encoder
were accepted on testnet; a native-P2WPKH broadcast is not recorded, and no EIP-155 / EIP-1559 transaction has been
broadcast. Verified statically; needs an OXT pass: every ABI 7 binary but the `x86_64-linux` library (2026-09-25) and
the `x86_64-win32` DLL (2026-09-24 and 2026-09-25; 64-bit by the maintainer's account), so the `x86-win32` DLL may still
never have executed; the wallet surface added from 2026-09-04 (the Ordinals and Vault screens, testnet4, BIP-329,
BIP-322, silent-payment receiving, Runes, BOLT11, the Core backends, the 2026-09-10 fixes, the 2026-09-24 byte-level
2^53 bound in `cwLeRead` / `cwBeRead`, the 2026-09-25 exact-integer bounds of work-plan row #8, coinxt-demo's
`cdWholeField`, the 2026-09-26 `cwExpandExponent` bound, the 2026-09-26 hex compares through `cwSameHex` /
`cwHexCompare`, and the 2026-09-26 bounds of rows #9 and #11: a backend's integers at their parse, the wallet's
sums through `cwAmountAdd`, mBTC moved in text); the library encoders' integer arguments settled as digits at
most 2^53 (`cxCheckedWhole`, row #10, 2026-09-26; the paste carries it, and no engine has run it yet) and the
indexes it uses settled as digits (`cxCheckedIndex`, the review's, 2026-09-28; the paste carries it too), with the
wallet's Core fee read from its own characters the same day;
coinxt-demo's 2026-09-26 EIP-55 mixed-case test (`cdIsMixedCase`) and coin-selftest's asserts
rewritten through `stSameText` / `stSameHex` the same day (the 296/296 above read their bare spellings; the
2026-09-26 Windows paste was presumably `a812580`'s, which carries them, but its report reads the same either way); and what the logs did not reach (the update swap, mainnet
Electrum on port 110, the stale-answer skip, paint/pump timing, the mixed tip+fees batch, the three corrected menu
items, the backend un-marking a coin, Esplora's 400 body in the log, CPFP on a foreign transaction, an Electrum-format
seed opening real coins, a vault release after its height). Open work is in the suite's docs/WORK-PLAN.md.

## Commands

```sh
bash tools/run-gates.sh               # every gate, in order (needs bash); build-all.sh and gates.yml run it (hours)
python3 tools/check-livecodescript.py; python3 tools/check-docs-style.py; python3 tools/check-doc-handlers.py --check
python3 tools/coin-kat.py --check     # KATs: builds the shim in a temp dir, drives it via ctypes (needs cc)
python3 tools/check-selftest-vectors.py --check && python3 tools/check-script-vectors.py --check
python3 tools/check-wallet-ui-version.py [--fix]   # after any waBuild* change
python3 tools/test-wallet-boot.py     # the boot gate's seeded-defect fixtures, BEFORE the gate they prove
python3 tools/check-wallet-vectors.py --check && python3 tools/check-wallet-boot.py --terse
sh native/build.sh asan               # ASan + UBSan self-test of the shim
sh native/build.sh pack [platform-id] # the SHIPPED library -> src/code/<platform-id>/coinxt.<ext>
python3 tools/check-binary-freshness.py
python3 tools/package-extension.py --assemble | --refresh-manifest | --lib <path> --platform-id <id>
python3 tools/verify-independent-decoder.py [--require]   # manual acceptance (pip: python-bitcointx, eth-account)
```

- **Environment.** `COINXT_REQUIRE_CROSSCHECK=1` with `pip install ecdsa` turns the cross-library SKIP in `coin-kat.py`
  and `check-selftest-vectors.py` into a failure (suite-gates.yml sets it). `check-wallet-boot.py` imports
  `../riptide/tools/check-demo-boot.py` (which loads `../nostrxt/tools/nostr_reference.py`), located by
  `XTALK_SIBLINGS=<dir>` or `XTALK_SIBLING_<NAME>=<path>`; an absent riptide exits 2 (setup, not a boot failure).
  `WALLET_BOOT_JOBS=1` serializes the fixture boots.
- **`build.sh` has three outputs**: `libcoinxt.<ext>` in `native/` for the ctypes tooling, the `cnx_selftest`
  sanitizer binary, and the shipped library. `pack` gets *the name* right (`coinxt.<ext>`, NOT `libcoinxt`: the engine
  resolves `c:coinxt>` to the bare name), narrows *the surface* to the 44 `cnx_*` names (`src/coinxt.map`, a `.def` on
  Windows, `-exported_symbols_list` on mac; upstream's `sha256_Init` or `memzero` could collide with another extension
  in the process - a longer printed list means the linker refused it, so do not commit that one), and *strips*
  (byte-reproducible on the same toolchain, so the manifest stays clean).
- Always pass the platform id on a cross build (trap 10); the build stages to a temp file and moves it in only on
  success. The Linux library needs only `libc.so.6` (glibc floor 2.25). Upstream headers go in with `-isystem`.

## Git / workflow

- Develop on a per-task branch; open a draft PR. Do not push to `main` without explicit permission.
- A script change is done when the static gates pass AND it has had, or is flagged as needing, an engine pass. A shim
  change is done when ASan + UBSan are clean, the KATs pass, and `CNX_ABI_VERSION` / `kABIVersion` are bumped together.
- A native change refreshes all five committed binaries (locally, or by the suite's `release-binaries.yml`) and
  `src/code/MANIFEST.sha256` in the same change (suite rule 5); a vendor re-pin refreshes `native/MANIFEST.sha256` and
  `native/vendor/VENDOR.md`. Vendored files are never edited in place.
- No signing claim is done until a CoinXT signature verifies in an independent library. A change needing a new
  SodiumXT primitive splits: the upstream feature lands first, then CoinXT composes it.
- CoinXT is developed here and published into its own repository by the suite (the suite's docs/MEMBER-REPO-SPLIT.md);
  the old export procedure is at `git show cf0484d:coinxt/MIGRATION.md`.
