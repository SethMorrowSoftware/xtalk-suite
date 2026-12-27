# CLAUDE.md

Guidance for Claude Code in the lanxt member of the xtalk-suite monorepo (`lanxt/`). Where
anything disagrees, the code and this file win.

## What this is

**lanxt** is mDNS and DNS-SD (RFC 6762, RFC 6763: Bonjour, zeroconf) for OXT: mjansson/mdns
1.4.3 (ONE public domain header, vendored unchanged at `src/third_party/mdns/mdns.h`) -> the
C shim `src/lan_shim.c` (exports `lnx_*`, **ABI 1**: `LNX_ABI_VERSION` there equals the
literal in `checkABI()` of the binding) -> ONE library `lanxt.{so,dll,dylib}` (bare token)
-> the LCB binding `src/lanxt.lcb` (`org.openxtalk.library.lanxt`, public `lan*`). Desktop
only: `tools/build-android.sh` in the suite names it desktop-only, and there is no web build.
jsxt is its template.

mdns.h builds and parses packets. Everything else is the shim's: the socket and interfaces,
the tables of services, hosts and types with their expiry, the answers to other machines'
questions, the query schedule and the event queue.

## The rules

1. **Never call script from a foreign thread.** There is no other thread. Sockets are read,
   questions answered, queries repeated and records expired inside `lnx_poll`, which the
   stack calls from a timer. Do not add a thread to "answer while the stack is busy": a
   stack that does not poll is not found, and the docs say so.
2. **Nothing crosses the boundary but values.** The shim is C: there is no exception to
   firewall. A refusal returns 0 and sets `lnx_last_error()`.
3. **Text out is copied at once.** Every getter returns a pointer into the context's ONE
   scratch buffer (`scratch_set`), valid until the next call; the binding's `textOf()`
   copies it before it makes another call. Text returns are `Pointer`, NEVER `ZStringNative`:
   the engine frees a returned C string. A TXT value is bytes: a pointer and a length.
4. **Generation-tagged integer handles** for a context, validated before use; a stale or 0
   handle is a harmless no-op.
5. **A packet is untrusted.** Every name is copied out of the packet, NUL-terminated and
   checked for an embedded NUL before it is compared or stored. Everything kept is capped by
   name: `LNX_MAX_SERVICES`, `LNX_MAX_HOSTS`, `LNX_MAX_TYPES`, `LNX_MAX_EVENTS`,
   `LNX_MAX_TXT`, `LNX_MAX_ADDRESSES`, and `LNX_MAX_DATAGRAMS` a poll.
6. **Done means:** a shim change is green in `smoke` AND `fuzz` under
   `-DLANXT_SANITIZE=address` (the leak check included); a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine; both pass
   `bash tools/run-gates.sh`. An ABI change bumps `LNX_ABI_VERSION` and the two literals in
   `checkABI()` together (`tools/check-shim-coverage.py` compares the three). Native-library
   changes refresh the committed binaries through the suite's `release-binaries.yml`;
   `native-lanxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| `docs/api-reference.md` | `tools/build-api-reference.py` |

A new export is: the shim function, its `extern` line and a CALL in `tests/smoke_test.c` (and
its `extern` line in `tests/fuzz_test.c` if the fuzz should reach it), a bind and a public
handler with a doc block in the binding, and a line in the engine self-test's
`sweepEveryHandler`. `tools/check-shim-coverage.py` refuses any of those missing.

## How it works, where it is not obvious

1. **Two kinds of context, one code path.** A network context (mode 0) binds UDP 5353 with
   address reuse, as every mDNS program does, and joins 224.0.0.251 on every interface. A
   loopback context (mode 1) binds an ordinary port on 127.0.0.1. mdns.h sends with
   `sendto()` from inside its own functions, so the header is compiled with `sendto`
   `#define`d to `lnx_sendto_hook`: a send to the group from a loopback context's socket goes
   to every loopback context's port instead. That hook is the ONLY difference between the
   kinds, which is why the tests on loopback contexts are tests of the network code.
2. **Port 5353 decides the time to live.** A question from port 5353 is answered by
   multicast with the records' real time to live. A question from any other port is a
   "legacy" one (RFC 6762 section 6.7) and mdns.h answers it to the asker alone with a time
   to live of 10 seconds. Loopback contexts are always in that case, and so is a network
   context that could not bind 5353 (`legacy`: it can browse and cannot announce). So a
   browse asks again at least every HALF the soonest expiry it holds (`poll_browses`), which
   keeps a 10-second record alive without a special case.
3. **A response repeats its question.** mdns.h's `mdns_socket_listen` hands the callback the
   question section of a RESPONSE too. Answering it would have two announcers answering each
   other for ever, so `record_callback` reads the header's QR bit and ignores those.
4. **One multicast send leaves by one interface.** `each_interface` sets `IP_MULTICAST_IF`
   to each interface in turn and sends again, with that interface's address in the A record.
   An answer to one machine carries the local address the system would use to reach it
   (`local_address_toward`: a connected UDP socket's own name; nothing is sent).
5. **FOUND waits for an address, for two seconds.** A service is reported when its SRV record
   and an address are known, or after two seconds with the host name alone; an address that
   arrives later is an UPDATED event. What `lnx_service_count` and the getters see is only
   what has been reported, so a stack's list is the list its events described.
6. **A service's life is its PTR record's.** `expires` is set from the PTR record only; an
   SRV or TXT record refreshes nothing. A PTR with a time to live of 0 is a goodbye.
7. **`mdns_string_make` reads `name[length - 1]`**, so no empty name ever reaches mdns.h:
   every name is validated before it is stored (`type_normalize`, `host_normalize`,
   `lnx_announce_create`).
8. **A service name with a full stop in it is refused** for announcing: mdns.h splits names
   at full stops when it writes them, so "A.B" would go out as two labels. One FOUND from
   another program is kept whole (the label is the instance name less its type).
9. **An all-lowercase LCB name warns, and the Extension Builder runs `-Werror`**: the binds
   of `lnx_ttl` and `lnx_poll` are `_ttl_seconds` and `_poll_context`.
10. **`the empty array` and `the empty list` are refused by the static gate**: write `{}`
    and `[]`.
11. **Windows.** `WSAStartup` runs once, at the first open, and is never undone (the engine
    uses sockets too). `SOCKET` is passed to mdns.h as `int`, as mdns.h's own code does.
12. **Not done, on purpose, and said in the docs:** no probing for a name already in use
    (RFC 6762 section 8.1), no known-answer suppression, IPv4 transport only. Each is a
    work-plan row, not a bug to fix in passing.

## Status

Verified natively (smoke and fuzz, ASan/UBSan with the leak check, x86_64 Linux; real
multicast between two sockets on one machine) and on the headless Linux server engine
(`tests/engine-selftest.lc`, 2026-12-06, a locally built library, 57 checks, none failed),
and, as the published package, on the server engines for Linux (x86_64 and ARM), Windows and
macOS (2026-12-26, the suite's run 52009337041, 57 on each). OXT-Beyond 0.2.10's IDE on
Windows, macOS and Linux (x86_64 and ARM) installed the package and had one answer from it on
2026-12-27 (run 52034978284). Two machines have not found each other on the record, nothing
has been exchanged with another mDNS program, and an IDE has made no more than that one call:
verified statically; needs an OXT pass. Open work is in the suite's `docs/WORK-PLAN.md`.
