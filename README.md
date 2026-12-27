# xTalk Suite

[![Suite gates](https://github.com/SethMorrowSoftware/xtalk-suite/actions/workflows/suite-gates.yml/badge.svg)](https://github.com/SethMorrowSoftware/xtalk-suite/actions/workflows/suite-gates.yml)
[![.lce packages](https://github.com/SethMorrowSoftware/xtalk-suite/actions/workflows/lce-packages.yml/badge.svg)](https://github.com/SethMorrowSoftware/xtalk-suite/actions/workflows/lce-packages.yml)
[![Latest release](https://img.shields.io/github/v/release/SethMorrowSoftware/xtalk-suite?include_prereleases&label=packages)](https://github.com/SethMorrowSoftware/xtalk-suite/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
[![Community: OpenXTalk forums](https://img.shields.io/badge/community-OpenXTalk%20forums-orange)](https://openxtalk.org/forum/)

**[Get the packages](https://github.com/SethMorrowSoftware/xtalk-suite/releases)** ·
**[Built into OXT-Beyond](https://github.com/SethMorrowSoftware/OpenXTalk-Beyond)** ·
[Extensions page](https://sethmorrowsoftware.github.io/OpenXTalk-Beyond/extensions/) ·
[Forum](https://openxtalk.org/forum/) ·
[Contributing](CONTRIBUTING.md) ·
[Security](SECURITY.md)

**Extensions that give OpenXTalk (OXT) and the xTalk family (also LiveCode 9.6.3+) the
capabilities app authors reach for: cryptography, BitTorrent, reliable-UDP realtime, WebRTC, Tor,
Bitcoin and Ethereum primitives, 2-D physics with a game kit, Nostr, show control (OSC, MIDI
and Art-Net lighting), and local AI (language models and speech recognition that run on the
computer itself).** Each is a small, friendly set of xTalk handlers, and each native member
bundles its library inside the extension, so there is nothing else to install. Thirty-three
extensions, plus three apps built on them.

Every member is a thin binding over a proven C/C++ library (or, for serialxt, over the operating
system's own serial calls; or pure LiveCodeScript for OnionXT,
NostrXT, docxt, mailxt and mqttxt, and pure LiveCode Builder for artnetxt), built to one set of engineering rules so
they read as one system and compose: identity, transport and storage can come from different
members. The apps are the proof. All of it is developed here, and each member is also published
into its own repository ([docs/MEMBER-REPO-SPLIT.md](docs/MEMBER-REPO-SPLIT.md)).

## The extensions

| Member | Handlers | Built on | What it gives an xTalk app |
|---|---|---|---|
| [sodiumxt](sodiumxt/) | `sx*` | libsodium | Authenticated encryption, signatures, sealed boxes, Argon2id, key derivation and exchange, streaming and whole-file crypto, BLAKE2b / SHA3-256 / HMAC, the ristretto255 group, a CSPRNG |
| [torrentxt](torrentxt/) | `bt*` | libtorrent-rasterbar | The full BitTorrent protocol: DHT, PEX, magnets, uTP, trackers, web seeds, v1 + v2, BEP44 signed mutable items, and rp1, a peer-wire transport for opaque bytes |
| [enetxt](enetxt/) | `en*` | ENet 1.3.18 | Game-grade reliable UDP: reliable, unreliable-sequenced and unsequenced delivery on independent channels, one-call broadcast, live peer statistics |
| [datachannelxt](datachannelxt/) | `dc*` | libdatachannel 0.24.5 | Browser-interoperable WebRTC data channels with real NAT traversal (ICE) and per-channel reliability |
| [onionxt](onionxt/) | `ox*` / `oxh*` | a local Tor daemon (pure script) | Anonymous TCP streams, self-authenticating v3 onion services (deterministic from a seed), HTTP-over-onion hosting, offline onion-address tools |
| [nostrxt](nostrxt/) | `nx*` / `nxr*` | pure script over coinxt + sodiumxt | NIP-01 events with an owned canonical serializer and BIP-340 signatures, NIP-19 entities, NIP-44 v2 encryption, filters, and a websocket relay client that verifies before it delivers |
| [box2dxt](box2dxt/) | `b2*` / `b2k*` | Box2D v3.1.0 | Rigid-body physics (bodies, shapes, joints, motors, sensors, queries) plus the pure-script b2k game Kit: bodies in pixels and degrees, sprites, input, a player controller, a camera, sound |
| [box3dxt](box3dxt/) | `b3*` / `b3k*` | Box3D (pre-release, pinned to a commit) | 3D rigid-body physics: bodies, eight shape kinds (sphere to triangle mesh and height field), eight joint kinds with limits, springs and motors, ray casts and overlaps, contact, sensor and move events read by polling; plus the pure-script b3k game Kit: things in metres and degrees, an orbiting camera, input, a player controller, drawn by render3dxt when it is loaded or by box3dxt's own renderer |
| [audioxt](audioxt/) | `au*` | miniaudio 0.11.26 | Sound beside the engine's own `play`: any number of sounds mixed at once with low delay, music streamed from WAV, FLAC and MP3, sample-exact start times, fades and loops, groups, 3D placement, tones and noise, microphone capture to samples or straight to a WAV file, decoding and offline rendering |
| [render3dxt](render3dxt/) | `r3*` | its own C renderer, with stb_image and fast_obj compiled in | A textured 3D picture for an ordinary image control: OBJ models with their materials and pictures, boxes to capsules made to measure, PNG / JPEG / BMP / TGA textures, sun and lamp lights, fog, smooth edges, a camera that projects and casts rays, clicking on things; drawn on the processor across its cores, or, when a scene asks, on the graphics card (OpenGL, OpenGL ES or WebGL 2, opened at run time) with shadows and normal maps, and made to draw what box3dxt simulates |
| [pdfxt](pdfxt/) | `pdf*` | PDFium chromium/8165 (prebuilt, a second library beside the shim) | PDF read and written: open a file or bytes (with a password), draw a page as imageData, a BMP or one window of a zoomed page, page text with character boxes, search with highlight rectangles, the outline, links, labels and document information; and new documents and pages, text in the 14 standard fonts or a loaded TrueType font (measured, wrapped and aligned in a box), lines, rectangles and images, filled-in forms, flattened pages, pages merged from other files, attached files, saved to a file or to bytes |
| [gamepadxt](gamepadxt/) | `gp*` | SDL 3.4.20 (its gamepad subsystem only) | Game controllers: Xbox, PlayStation, Switch and most other pads under one button layout, sticks with a dead zone, hot-plug, button and axis events read by polling, rumble and lights, mappings, and virtual pads for on-screen controls and tests |
| [xlsxt](xlsxt/) | `xl*` | libxlsxwriter 1.2.4 + zlib 1.4 + Expat 2.10.0 | Excel `.xlsx` workbooks written and read: sheets, text, numbers, formulas, dates, links, cell formats, merged cells, pictures and charts; a whole tab-delimited table in or out in one call; files from Excel, LibreOffice, Numbers and Google Sheets read back |
| [webpxt](webpxt/) | `wp*` | libwebp 1.6.0 | WebP pictures: decode a file to an image's `imageData` and `alphaData` and encode them back, lossy or lossless, with the file's facts, its ICC, EXIF and XMP chunks, and animations read and written frame by frame |
| [barcodext](barcodext/) | `bc*` | zxing-cpp 3.1.1 | barcodes: read every symbol in an image's `imageData` (QR Code, Data Matrix, Aztec, PDF417, EAN/UPC, Code 128 and the other linear kinds) with its text, bytes, kind and position, and create one as pixels, SVG or a module matrix |
| [coinxt](coinxt/) | `cx*` | trezor-crypto + bitcoin-core/secp256k1 | Bitcoin and Ethereum primitives: hashes, secp256k1 ECDSA (RFC 6979, recoverable), BIP-340 Schnorr and the BIP-341 Taproot tweak and sighash, encodings and addresses, BIP-39/32/44 HD wallets, WIF, Bitcoin legacy / SegWit / Taproot and Ethereum EIP-155 / EIP-1559 transactions |
| [curlxt](curlxt/) | `cu*` / `tsNet*` | libcurl 8.22.0 + libssh2 1.11.1 | HTTP(S), FTP(S), SFTP, SCP and SMTP(S) requests as handles, sync or in the background, large transfers straight to and from files; WebSockets (`ws://`, `wss://`); plus the tsNet calls by name, so stacks written for LiveCode's closed tsNet external run unchanged |
| [oscxt](oscxt/) | `osc*` / `scOsc*` | tinyosc (vendored) | Open Sound Control, the network language of TouchOSC, QLab, Resolume and SuperCollider: messages and bundles built from typed arguments and read back into arrays, OSC 1.0 address patterns matched, sent and received over the engine's own UDP sockets |
| [midixt](midixt/) | `midi*` / `scMidi*` | RtMidi 6.0.0 (on the web, the browser's Web MIDI) | Realtime MIDI: every port listed and opened (and virtual ports of your own on macOS and Linux), notes, controllers, program changes, pitch bends and SysEx sent, and everything that arrives drained by polling, decoded and time-stamped |
| [duckdbxt](duckdbxt/) | `duck*` | DuckDB 1.5.6 (Parquet and JSON compiled in) | SQL in a stack with no server: big CSV, Parquet and JSON files queried where they are, tables kept in a database file, results as one tab-delimited text or value by value, prepared statements, long queries stepped from a timer, a tab-delimited table (or an Excel sheet read with xlsxt) added in one call |
| [mailxt](mailxt/) | `mail*` | the engine's own sockets (pure script) | Email: compose MIME messages with HTML, attachments and inline pictures, send them over SMTP (TLS, STARTTLS; PLAIN, LOGIN, XOAUTH2), read a mailbox over IMAP, take received mail apart, and sign in to Gmail and Microsoft 365 with OAuth2 (PKCE, in the system browser) |
| [mqttxt](mqttxt/) | `mqtt*` | the engine's own sockets (pure script; in a web page, the browser's WebSocket) | MQTT 3.1.1, the language of Home Assistant, ESP32 and Arduino boards and smart devices: connect over TCP, TLS, WebSockets and WebSockets over TLS, publish and subscribe at quality of service 0 to 2 with wildcards, retained messages, a last will and sessions the broker keeps, keep-alive and reconnecting by itself, every event a message sent to your stack |
| [mssqlxt](mssqlxt/) | `mssql*` | FreeTDS 1.5.9's DB-Library (LGPL, built as a second library beside the shim) + OpenSSL | Microsoft SQL Server and Azure SQL: connect with a user name and password (encrypted by default), queries and stored procedures with every result set read as one tab-delimited text or value by value, server messages and row counts, prepared statements whose values go in as values, and long queries stepped from a timer |
| [ocrxt](ocrxt/) | `ocr*` | Tesseract 5.5.5 + Leptonica 1.87.0 (with libpng, libjpeg-turbo and zlib, all linked in) | Text recognition (OCR): the text in a scanned page, a receipt photo or a screenshot read in the stack, from a file, bytes or an image's pixels; every word with its confidence and box, hOCR, TSV and ALTO; a part of the page; reading in the background polled from a timer; searchable PDFs. Language data is downloaded by the stack from a pinned address, never bundled |
| [artnetxt](artnetxt/) | `artnet*` / `scArtnet*` | pure LCB (no native library) | Art-Net DMX lighting: up to 512 channel levels per universe sent to nodes and read from other controllers, and nodes found by ArtPoll discovery, over the engine's own UDP sockets |
| [docxt](docxt/) | `docx*` | pure script (no native library) | Word documents made from a stack: a template designed in Word filled from an array, its tags cut across runs found whole, table rows and paragraphs repeated per list item, sections shown or hidden, Word's own merge fields filled, and a mail merge of many records a page each, every font, picture, header and footer kept |
| [aixt](aixt/) | `ai*` | llama.cpp b12868 + whisper.cpp 1.9.6 | Local AI with no service and no account: any GGUF language model (Llama, Qwen, Phi, Gemma, Mistral) answers a question or holds a conversation, its answer shown as it is written, held to a grammar when a script must read it; texts compared by meaning; and recordings in about a hundred languages turned into timed text, all on the computer the stack runs on |
| [jsxt](jsxt/) | `js*` | QuickJS-ng 0.18.0 | JavaScript run inside a stack with no browser widget: evaluate code and ES modules, call functions with JSON arguments, hand values, JSON and bytes both ways, load libraries written in JavaScript (npm bundles included), timers and promises pumped from a script timer, and events a script posts read by polling. A context has no file, network or process access, and time, memory and stack limits |
| [lanxt](lanxt/) | `lan*` | mjansson/mdns 1.4.3 (public domain, one header) | Local network discovery with mDNS and DNS-SD (Bonjour, zeroconf): a stack announces a service with a name, a type, a port and TXT entries, and finds the services other machines announce (other copies of itself, printers, speakers, anything) as found, updated and lost events with each one's host, port and addresses; service types listed, `.local` names resolved; a loopback mode that needs no network. Desktop only |
| [gpioxt](gpioxt/) | `gpio*` | joan2937/lg 0.2.2 (public domain; its library half, on Linux) | The pins of a Raspberry Pi, or of any Linux board with a GPIO character device: outputs and inputs with pull resistors, every change of a watched pin as a queued event with its time, debounce and a watchdog, software PWM, servo pulses and pulse trains, I2C and SPI devices. A simulator of all three on every desktop platform, with the same calls and refusals, so a stack is written on a laptop and carried to the board. Desktop only; real pins on Linux only |
| [camxt](camxt/) | `cam*` | openpnp-capture 0.0.30 (MIT); libjpeg-turbo 3.1.4.1 inside the Linux library | Webcams: the computer's cameras listed with their picture sizes and frame rates, one opened, each new frame read as an image's imageData (or RGB, RGBA or grey bytes), mirrored, flipped or shrunk on the way; exposure, focus, brightness and the other settings with their ranges and automatics; the macOS permission question asked first. A simulated camera on every desktop platform, with the same calls and refusals, that shows a test picture or one the stack feeds it. Desktop only |
| [serialxt](serialxt/) | `serial*` | each system's own serial calls (nothing bundled) | Serial ports, for an Arduino, a USB adapter, a GPS receiver or anything else with a COM port: every port listed with what it is and who made it, opened at any speed and shape, whole lines read without waiting, text and bytes written in the background, the signal lines set and watched, errors counted, and an unplugged device told as an event. A simulated board, a loopback plug and a linked pair on every desktop platform, with the same calls and refusals. It adds handlers beside the engine's own `open driver`, which stays as it was. Desktop only |
| [spellxt](spellxt/) | `spell*` | Hunspell 1.7.6 (MPL 1.1, GPL 2.0 or later, or LGPL 2.1 or later) | Spell checking in any language that has a Hunspell dictionary: a word checked, suggestions for it, and a whole text checked into the places of its misspelled words as a field counts its chars, the form a field's `flaggedRanges` takes, so the engine draws the underlines itself; a person's own words; stems. No dictionary is bundled: the library has a list of them, each with its address, size, SHA-256 and license, and a stack downloads the one it wants and holds it to that before a byte is written |

Design facts that decide how you use them (each member's own docs have the rest):

- **sodiumxt** is the one member whose payload deliberately crosses the FFI: that is its job.
  Nonces are never caller-supplied for anything that seals bytes; the one exception, the raw
  `sxChaCha20IetfXor` (ABI 10), is a building block for NIP-44, argued in
  `sodiumxt/docs/security.md`.
- **torrentxt** keeps piece data on libtorrent's threads, engine to disk; script issues commands
  and polls small records. One session per process.
- **enetxt** is "pump or nothing": ENet is threadless, so everything happens inside `enPoll`.
- **datachannelxt** is the one binding with true cross-thread callbacks; each only locks, copies
  into a bounded queue and unlocks, and a ThreadSanitizer lane polices that. Signalling is the
  app's job (riptide uses its DM rail, the demo uses the DHT).
- **onionxt** adds no cryptography of its own (every hash and signature is a sodiumxt call) and
  talks only to a tor daemon on loopback, which you install. Attaching to a running tor is the
  proven path; launching one from the library is not yet.
- **nostrxt** is a stateless pure-compute core plus a stateful socket layer in a second file, so it
  can be embedded beside onionxt in one script.
- **box2dxt**'s examples are complete games: a ten-level puzzle platformer, a contraption builder, a
  slingshot tower-knockdown and a physics demo.
- **box3dxt** simulates, and draws the world into a picture a stack shows in an image (a small
  software renderer in the shim; anything finer is the stack's). Box3D is young (no tagged
  release) and trusts its caller, so the shim holds every argument to stated limits and removes
  a body whose motion stops being a number (`box3dxt/docs/getting-started.md`). Its b3k Kit
  makes games of it as box2dxt's Kit does in 2-D; the example, Orb Island, is one file
  (`box3dxt/docs/kit-guide.md`).
- **audioxt** is a second way to make sound, not a replacement: the `play` command and the
  player object are untouched. It never sends a message; a stack asks which sounds ended
  (`auPollEnded`) on a timer, and calls `auShutDown` when it closes
  (`audioxt/docs/getting-started.md`).
- **render3dxt** draws and nothing else: a scene in, `imageData` out, no window and no
  graphics card. It shares box3dxt's world (y up, metres, quaternions) and reads its texts
  as they stand, so a physics step reaches the picture in one call
  (`r3SceneApplyMoves(scene, b3MovesText())`); neither extension needs the other. Models and
  pictures are files from anywhere, so every index and size in one is checked before use.
- **pdfxt** ships two libraries per platform: its own and a pinned, prebuilt PDFium that it loads
  from beside itself. PDFium's floors are higher than the suite's (macOS 13, Android 6.0); on
  an older system the extension loads and every call is refused with a reason. It writes a
  file only when a script calls `pdfSave`, runs no JavaScript from a file, and reports links
  without opening them (`pdfxt/docs/getting-started.md`).
- **gamepadxt** is "poll or nothing": nothing changes between two `gpPoll` calls, and buttons
  are named by position (`south`), not by the letter printed on them. It reads controllers
  and opens no window (`gamepadxt/docs/getting-started.md`).
- **xlsxt** writes a workbook when it is closed and reads the DATA of one (values, formulas,
  number formats), not its looks. It does not edit a file in place or calculate formulas, and the
  reader treats every file as a stranger's: every size in one is bounded
  (`xlsxt/docs/getting-started.md`).
- **webpxt** and **barcodext** speak the engine's own pixel layout: a script hands over
  `the imageData of image` and gets one back, reordering nothing. Both treat a file or a
  picture as untrusted, hold sizes to stated caps, and never leave the caller's thread
  (`webpxt/docs/getting-started.md`, `barcodext/docs/getting-started.md`).
- **curlxt** is "pump or nothing" like enetxt: libcurl runs inside `cuPoll` / `cuWait`, and the
  helpers keep a timer only while something waits. It never touches libURL: `get url` behaves as
  before. Its tsNet layer was written from tsNet's public dictionary only.
- **duckdbxt** runs SQL inside the stack's process: DuckDB's own worker threads run a query, and
  a long one is stepped from a script timer, never reported by a callback. It loads no DuckDB
  extension (Parquet and JSON are compiled in), and its SQL can read and write any file the
  stack can (`duckdbxt/docs/getting-started.md`).
- **mssqlxt** ships TWO libraries a platform: its own MIT shim and `freetds.<ext>`, FreeTDS's
  DB-Library (LGPL) built from source, which the shim loads from its own folder and never links,
  so a user may replace it. It starts no thread: a long query is stepped from a script timer.
  Connections are encrypted by default; the server's certificate is checked only under
  `strict` (`mssqlxt/docs/getting-started.md`).
- **ocrxt** carries no language data: a stack downloads the `.traineddata` files it needs
  from the address `ocrLanguageURL` gives (a fixed commit of Tesseract's own data) and names
  the folder. Reading in the background runs on a thread of the shim's own and is polled from a
  script timer; no callback reaches script (`ocrxt/docs/getting-started.md`).
- **oscxt** and **artnetxt** are codecs: they turn values into datagrams and datagrams back
  into values, and the stack sends and receives with the engine's own UDP sockets (each
  member's helpers do it for you). Neither starts a thread or holds a socket of its own.
- **midixt** is "poll or nothing" on input: RtMidi's thread fills a queue, and `midiPoll` (or
  the helpers' timer) drains it on the engine's thread, up to 256 messages in one call; no
  callback ever runs script. ShowControl's stacks keep working: the library ids, handlers and
  helper names of all three are ShowControl's, unchanged.
- **aixt** runs models on the processor, on a thread of its own per job: an answer or a
  transcription is a job a stack follows from a timer, and no callback runs script. A model is
  a file the stack points at (none ships with the extension, as a useful one is hundreds of
  megabytes) and is trusted as a program is. 64-bit only, with no Android or web build
  (`aixt/docs/getting-started.md`).
- **jsxt** runs JavaScript only inside the call that asked for it: there is no thread, and
  JavaScript never calls script. Timers and promise jobs run when the stack calls `jsPump`
  (from a script timer), and what a script wants to tell the stack it posts as an event the
  stack polls. A context is a sandbox: no file, socket or process access, a time limit (10
  seconds by default), a memory limit and a stack limit, so a script that never ends is
  stopped, not waited for (`jsxt/docs/getting-started.md`).
- **lanxt** is "poll or nothing" too, with no thread at all: packets are read, other
  machines' questions answered and lost services noticed inside `lanPoll`, which the stack
  calls from a timer, so a stack that stops polling stops being found. It finds a peer and
  hands over its host, port and addresses; the connection itself is the stack's own sockets
  (or enetxt's, or datachannelxt's). What is found is a hint about who is there, never proof:
  anyone on the network can announce any name (`lanxt/docs/getting-started.md`).
- **gpioxt** queues and nothing more on lg's thread: a pin's change is copied into a queue
  under a lock there, and the stack reads the queue from its own timer (`gpioPollEvent`).
  It is stricter than lg in one place on purpose: a pin must be claimed as an input or an
  output before it is read or written, so a slip in a pin number is a refusal and never a
  line driven by accident. Its simulator answers the same calls with the same refusals on
  every platform; what a real board adds (the kernel, the wiring, timing) it cannot show
  (`gpioxt/docs/getting-started.md`).
- **camxt** registers no callback at all: openpnp-capture receives frames on its own
  thread and keeps the newest, and the stack takes it (`camGrab`) from its own timer, so
  a stack that asks ten times a second shows ten frames a second and nothing queues. A
  frame is the engine's own picture buffer, so it goes into an image and into anything
  that reads an imageData (barcodext, ocrxt). On a Mac it asks the system's permission
  question before it so much as lists the cameras, and finds none rather than let macOS
  close an application that never said why it wants one (`camxt/docs/getting-started.md`).
- **serialxt** gives each open port one thread that only moves bytes and queues events; the
  stack takes lines and events from its own timer, so a slow device never holds the stack up
  and nothing calls script. It opens a port for itself alone, and never one it was not told
  to: the list is read without opening anything. Its simulated board talks as a small Arduino
  sketch does, and `serialxt/examples/serialxt-board` is that sketch, for a real one
  (`serialxt/docs/getting-started.md`).
- **spellxt** has no thread and no callback: every call runs to its end, and a check of a
  long text is quick enough to repeat after each pause in typing. It never touches a field:
  the stack hands it a text and gets back ranges counted as the FIELD counts its chars, the
  shim summing the lines it is sure of and asking the engine, through the binding, to count
  the others, so an emoji or an accent typed on its own moves no underline. A dictionary is
  a file the stack points at, trusted as its authors wrote it, and each has a license of
  its own, which the catalog names and a stack keeps beside the words. Never hand a field a
  range that runs backwards: the engine does not survive it (engine note 5.23;
  `spellxt/docs/getting-started.md`).
- **coinxt** signs only a digest the app hands it: the app owns custody. Secrets are wiped before
  free. `coinxt/examples/coin-wallet.livecodescript` is a full wallet over Esplora, Electrum or
  Bitcoin Core, clearnet or Tor.
- enetxt and datachannelxt share a **60000-byte message budget**: when a payload stops being a
  message, it becomes a torrent.

The native members share a namespace, `org.openxtalk.library.{sodium,torrent,enet,datachannel,...}`,
so the engine resolves each binding once its extension is installed. box2dxt predates the
convention and ships as `org.openxtalk.box2dxt`, a name already installed on users' machines.

## The apps

| App | What it is | Uses |
|---|---|---|
| [riptide](riptide/) | **Riptide Social**, a serverless social app: one sealed identity seed, a signed BEP44 feed with torrent-borne media, sealed DMs over rp1, WebRTC calls, LAN device sync, an onion-only persona, and a bridge to Nostr. Design: [docs/RIPTIDE-SOCIAL-SPEC.md](docs/RIPTIDE-SOCIAL-SPEC.md); bytes: [docs/RIPTIDE-PROTOCOL.md](docs/RIPTIDE-PROTOCOL.md) | sodiumxt required; torrentxt, enetxt, datachannelxt and coinxt per feature; onionxt and nostrxt carried inside |
| [nocloud](nocloud/) | **No Cloud Quick Share**, a finished file-sharing app with no account and no size limit: a link anybody opens in a browser (WebRTC, always encrypted; the same stack saved for the web is the page), a share code (BitTorrent over the DHT), a private Tor path, or a small web server for your own network | every piece optional: sodiumxt and datachannelxt for links, torrentxt for codes and the web server, barcodext for the QR square; onionxt carried inside (Tor needs a local daemon) |
| [holde-em](holde-em/) | Serverless **Texas Hold'em**: players meet over the DHT, every action lives in a signed hash-chained transcript, and the deal ladder tops out at a ristretto255 mental-poker shuffle with DLEQ proofs | nothing to play the computer or on one screen; torrentxt and sodiumxt for online tables; datachannelxt and a small PHP script for tables a web browser can join; optional onion tables (onionxt carried inside; Tor needs a local daemon) |

Each app probes its optional members at startup and degrades with a clear message when one is
absent, rather than failing.

## Start here (no experience needed)

1. Install [OXT-Beyond](https://github.com/SethMorrowSoftware/OpenXTalk-Beyond/releases), which
   has many of the extensions built in, or another IDE built on LiveCode Community 9 such as
   [OpenXTalk](https://openxtalk.org). An extension it has not comes from [Install](#install).
2. Download this repository (the green **Code** button, then **Download ZIP**) and unzip it
   anywhere, or `git clone` it.
3. In OpenXTalk: `File > New Mainstack`, then `Object > Stack Script`. Paste **all** of
   [`start-here.livecodescript`](start-here.livecodescript), Apply, and **save that stack in the
   unzipped folder's root**, beside this `README.md`. Close its window and open it again.

Do not use `File > Open Stack` on the `.livecodescript` file itself: a script-only file is text,
so opening one builds no window (engine note 5.5 in `docs/OXT-ENGINE-NOTES.md`). Saving the stack
in the repository root is what lets it find everything else by relative path.

Reopening builds a clickable directory of every sample, demo and harness stack. Click one to read
what it is and what it needs; double-click it (or press **Open**) to launch it where it sits. Each
stack carries the script libraries it needs, and a stack missing an extension says so in red
rather than breaking. `tools/check-launcher-registry.py` keeps the directory true to the tree.

## Where it stands

Maturity is uneven by design: members ship as they reach the bar. **The honesty convention:** OXT
is a GUI runtime with no headless way to compile or run `.lcb` or `.livecodescript`, so anything not
observed on a real engine is labelled "verified statically; needs an OXT pass" (Tor paths: "+
live-Tor pass"). A label is removed only for what a run exercised, and a doc that understates a
dated record is wrong too. Each member's `CLAUDE.md` is the authority (its engine evidence ledger
holds every dated record); open work is in [docs/WORK-PLAN.md](docs/WORK-PLAN.md), and
[docs/OXT-PASS-RUNBOOK.md](docs/OXT-PASS-RUNBOOK.md) is how an engine session closes the gap.

| Member | Committed binaries | Latest dated engine record | Still open |
|---|---|---|---|
| sodiumxt | 6 platforms, 4 Android ABIs and a web archive, ABI 10 | full `sxSelfTest()` 106/106 incl. ChaCha20 in the suite paste on Linux, 2026-09-25 (again 2026-09-26), on the `x86_64-linux` file (run 12's) by the maintainer's account (64-bit; ChaCha20's first recorded Linux run), and on Windows, 2026-09-24 to 09-26, on the `x86_64-win32` MSVC DLL by the maintainer's account (64-bit; the 2026-09-12 build's first engine load; libsodium 1.0.22 read by the 2026-09-26 preflight) | the 32-bit MSVC DLL; the 32-bit Linux library; its section of the paste on a Mac; the demo re-pass |
| torrentxt | 6 platforms and 4 Android ABIs, ABI 11 | harness 106/106 in the suite paste on Linux, 2026-09-25 (again 2026-09-26), the 2026-09-12 `x86_64-linux` build's first engine load by the maintainer's account (64-bit; its 996-byte BEP44 refusals agree), and on Windows, 2026-09-24 to 09-26, on the `x86_64-win32` build by the maintainer's account (64-bit; its first engine load, and the first recorded libtorrent 2.1 run on Windows); rp1 chat reported working across two machines on one LAN, 2026-08-27 | the 32-bit Linux and Windows libraries; demo re-opens; the Tor paths; two-machine seed/leech and resume; a real public swarm |
| enetxt | 6 platforms and 4 Android ABIs, ABI 2 | folded 34 checks green and the paste's live loopback COMPLETED in the suite paste on Linux, 2026-09-25 and 09-26, on the 2026-09-12 `x86_64-linux` build by the maintainer's account; folded 34 on the 2026-09-12 `x86_64-win32` DLL, Windows, 2026-09-24 to 09-26 (the paste's loopback stalled there all six times, runbook 5.5), where the standalone selftest ran 68/0/0 with its own async loopback complete on 2026-09-26 (presumably on that DLL); standalone async loopback, 2026-08-13 | LAN chat between two machines; internet chat across two networks |
| datachannelxt | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | folded 39 checks green and the paste's live loopback COMPLETED in the suite paste on Linux, 2026-09-25 and 09-26, on the 2026-09-12 `x86_64-linux` build by the maintainer's account; folded 39 on the 2026-09-12 `x86_64-win32` DLL, Windows, 2026-09-24 to 09-26 (the paste's loopback stalled there all six times, runbook 5.5); standalone async loopback, 2026-08-15; a DHT-signalled chat reported working across two machines on one LAN, 2026-08-27 | the standalone selftest's own async loopback on the 2026-09-12 builds (the paste's own completed on Linux); browser interop; a call across two networks; the loopback demo's itemised record (on 2026-09-26 it "seems to work as intended", by the maintainer's account) |
| curlxt | 6 platforms and 4 Android ABIs, ABI 2 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-21, over a locally built library and then over the committed `x86_64-linux` one (release run 44825160471): 138 checks each, none failed, and over release run 44925581646's (the 0.2.1 shim): 141, none failed; every public handler of the binding called, requests through the binding and the helpers, and `ws://` and `wss://` sockets through the binding and the helpers' timer (`curlxt/tests/engine-selftest.lc`, run again by its native lane on every change); its demo, curlxt Live, start to finish on OXT-Beyond 0.2.7-rc.6's desktop engine with no screen, 2026-11-21, over a local library and both release builds: 26 checks each, every scene to its own verdict, a close and a reopen (`curlxt/tests/engine-demo.livecodescript`, run by the same lane); on Windows x86-64, the 2026-11-14 DLL: the three extensions loaded and probed in OXT-Beyond's Windows CI, 2026-11-14, and `tsNetGetSync`, an async `tsNetGet`, a refused expired certificate and five concurrent `cuRequestAsync` calls on the maintainer's PC through the MCP bridge, 2026-11-15; and in OXT-Beyond 0.2.8-dp.1's IDE on that PC, 2026-11-21, curlxt Live over the built-in 0.1.0 (scene 4, 105 of 105 local requests in each of its two fixed builds), then over ABI 2, the binding compiled there over release run 44825160471's DLL and then run 44925581646's: the boot self-check green, every scene to its own verdict and looked at, a close and a reopen, and `wss://` to a public echo service over Schannel through every WebSocket call of the binding and the helpers | the committed 32-bit and Android ABI 2 libraries on any engine; SFTP, SCP, SMTP, FTP and uploads on an engine; WebSockets in the Linux and mac IDEs; the demo on a screen on Linux and mac; a row in the suite paste |
| box3dxt | 6 platforms, 4 Android ABIs and a web archive, ABI 3 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library: the module loaded, the ABI check passed and every public handler was called (`box3dxt/tests/engine-selftest.lc`, run again by its native lane on every change); its web archive at ABI 2 in Chromium, 2026-11-21: a web engine built locally from OXT-Beyond's pull request 606 played the b3k Kit's Orb Island (its keys not driven), and the same day the web-2026.11.21 pre-release's Stack Player, in Chromium, played it built into a stack file for the community gallery: the window at its size, W walking to an orb that was counted, C dropping crates, V saying render3dxt was not loaded, a click knocking crates over and a drag turning the camera; in the IDE on the maintainer's Windows PC (OXT-Beyond 0.2.8-dp.1), 2026-11-21, the ABI 2 `x86_64-win32` release library installed as an extension: from script, a drop that came to rest, ray casts, a contact event and a picture read as data, picked and cast through, with no assert; and the ABI 2 `x86_64-android` library answering one call in an app on x86_64 emulators, 2026-11-21 (OXT-Beyond's pull request 606); and the committed ABI 3 `x86_64-linux` library on OXT-Beyond 0.2.8-dp.1's Linux server engine, 2026-11-21: its engine self-test 107 passed (the sky's checks among them), the Kit's test 204 with render3dxt and 193 without, Orb Island's 102 and 99, none failed | the committed 32-bit and Android ABI 3 libraries on any engine (the other records are of ABI 2 files or locally built libraries); a window, a frame loop and a game on Windows and macOS; more than one call on Android; a released web engine; a row in the suite paste |
| audioxt | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library and through miniaudio's silent device: the module loaded, the ABI check passed, binary data crossed both ways, a tone was rendered and measured, and every public handler was called; the web archive played and recorded in headless Chromium the same day; in the IDE on the maintainer's Windows PC, 2026-11-21, a CI-built 64-bit DLL loaded on WASAPI and the same self-test passed 89, failed 0; the demo driven on the Linux desktop engine the same day (`audioxt/tests/demo-drive.livecodescript`), later over the committed `x86_64-linux` library, and played in the same Windows IDE through a real sound device by its own meters, then fixed to open on the screen and quickly: 0.14 s in OXT-Beyond 0.2.8-dp.1's IDE on Linux (1.8 s before) and 796 ms in the Windows one (59 s before); on 2026-11-22 OXT-Beyond 0.2.8-dp.2.1's web engine, which links the committed web archive, played the demo in headless Chromium by its own report | the committed 32-bit and Android libraries on any engine; a sound through a Mac's own device; anyone hearing it (nobody has listened); a row in the suite paste |
| render3dxt | 6 platforms, 4 Android ABIs and a web archive, ABI 2 | three engine tests on OXT-Beyond's headless Linux server engine, 2026-11-20, over locally built libraries: the binding alone (`render3dxt/tests/engine-selftest.lc`: the module loaded, pictures drawn from script checked pixel by pixel, every public handler called), with box3dxt beside it (`engine-interop.lc`: a Box3D simulation drawn where Box3D says the bodies are) and its demo stack opened and driven by message (`engine-demo.lc`); all three run again by its native lane on every change. The same day the demo ran in a desktop IDE (OXT-Beyond 0.2.8-dp.2 on Linux, locally built libraries): seen, recorded, dragged, kicked, every button pressed, 57 pictures a second. On Windows (OXT-Beyond 0.2.8-dp.1, dark system appearance) the rebuilt demo was readable, 2026-11-21, and the demo as merged opened there with its boot self-check green (12 passed, 0 failed, 0 skipped) the same day. In a browser, 2026-11-21: a locally built OXT-Beyond web engine with the web archive linked, in Chromium, played OXT-Beyond's Render3D Tour at 59 to 60 pictures a second and the demo at 34 to 36, its boot self-check green (the archive as merged; the one rebuilt with a leak fix has run its own tests under node only). On 2026-11-21 OXT-Beyond 0.2.8-dp.1's Linux server engine loaded the committed x86_64-linux library and passed OXT-Beyond's Android functional test for render3dxt with it (a model, its MTL and a TGA read from disk, drawn, clicked and freed). Those records are of ABI 1 files. The GPU renderer (ABI 2, 2026-11-30): through EGL over Mesa's llvmpipe on x86_64 Linux, natively and in the engine self-test on the Linux server engine (locally built), and over WebGL 2 in headless Chromium | the GPU renderer on a real graphics card on a Mac or Linux, and on Android; the committed 32-bit and Android libraries and the rebuilt web archive on any engine (the other runs loaded locally built ones, bar the web archive as first committed); a window on macOS; a released web engine; a pointer on Windows; a row in the suite paste |
| pdfxt | 6 platforms and 4 Android ABIs, each beside the pinned PDFium, ABI 2 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library and the pinned PDFium: the module loaded, the ABI check passed, pages were drawn into images, text read and searched, and every public handler was called (`pdfxt/tests/engine-selftest.lc`, run again by its native lane on every change); the same self-test in the maintainer's Windows IDE, 2026-11-21, over CI's `x86_64-win32` library: 64 passed, and the 2 first-load checks failed in a session that had used pdfxt first, which they cannot survive (`pdfxt/README.md`); the demo stack driven on the Linux desktop engine without a display, 2026-11-21; on 2026-11-22 over the committed `x86_64-linux` library and its PDFium (release run 44990932105), OXT-Beyond 0.2.7-rc.6: the engine self-test 70 checks, none failed, the demo drive 84 and the demo's own 50, none failed, and the extensions-site package built from them, installed by OXT-Beyond's extension-utils, loaded, probed and ran the same self-test, 70, none failed; and on 2026-12-01 over the committed ABI 2 `x86_64-linux` pair of 0.2.1 (release run 46571526482): the engine self-test, writing included, 107 checks, none failed | more than one call in an IDE on Linux and a Mac; a person using the demo; the committed 32-bit and Android libraries on any engine; a row with a Run in the suite paste |
| gamepadxt | 6 platforms and a web archive, ABI 1 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library and virtual pads: the module loaded, the ABI check passed and every public handler was called (`gamepadxt/tests/engine-selftest.lc`, run again by its native lane on every change); its demo window, Gamepad Lab, driven on OXT-Beyond's Linux desktop engine with no display, 2026-11-21, with that library and without it (`gamepadxt/tests/demo-drive.livecodescript`); the committed web archive in OXT-Beyond's web engine, built by its pull request 612, whose web IDE check ran a virtual pad in Chromium, Firefox and WebKit, 2026-11-21; in the community gallery's Stack Player (OXT-Beyond 0.2.8-dp.2.1, headless Chromium), 2026-11-22: Gamepad Lab found gamepadxt, played its showcases and took over a pad the test put into the browser's Gamepad API, reading its button and stick; in the IDE on the maintainer's Windows PC, 2026-11-21 (OXT-Beyond 0.2.8-dp.1, over a DLL the size of the committed one): Gamepad Lab opened and played its first showcase on its software pad; the committed `x86_64-linux` library under OXT-Beyond 0.2.8-dp.1's Linux desktop engine, 2026-11-21: that drive's 162 checks, run locally | a real controller, on any platform; more than one call in an IDE on Linux and a Mac; the committed 32-bit libraries on any engine; a row in the suite paste |
| xlsxt | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library: the module loaded, the ABI check passed, a workbook with formats, a table, a chart and a picture was written and read back, and every public handler was called (`xlsxt/tests/engine-selftest.lc`, run again by its native lane on every change); in the IDE on the maintainer's Windows PC, 2026-11-21, over the native lane's DLL: that self-test 64/0 and the demo's checks 39/0 (its words were white on white under the dark theme; the demo was rebuilt the same day as a self-playing showcase that names every colour, and that window ran on the same PC readable throughout, its tour and checks 39/0); the committed web archive in OXT-Beyond's web engine, 2026-11-21: a workbook written and read back in Chromium, Firefox and WebKit (its pull request 605, and again in 620, which built xlsxt into 0.2.8-dp.2.1); and two committed release libraries the same day: the `x86_64-android` one in OXT-Beyond's Android check app (that pull request) on Android 13 and 16 x86_64 emulators, `xlLibraryVersion()` and a workbook written in the app's folder and read back cell for cell, and the `x86_64-linux` one running that test on OXT-Beyond 0.2.8-dp.2's Linux standalone engine, headless; and its demo stack in OXT-Beyond 0.2.8-dp.2.1's Stack Player in headless Chromium, 2026-11-22: the tour played to its end and the demo's checks passed 39/0 | the committed 32-bit and ARM Android libraries on any engine; more than one call in an IDE on Linux and a Mac; Android with `xlSetTempFolder` set; every handler in a browser; a file of its own opened in Excel, on the record; a row in the suite paste |
| webpxt | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library: the module loaded, the ABI check passed and every public handler was called (`webpxt/tests/engine-selftest.lc`, run again by its native lane on every change); on 2026-11-21 the same test over the committed `x86_64-linux` library (release run 44846691681): 79 checks, none failed; the same day the IDE on the maintainer's Windows PC (OXT-Beyond 0.2.8-dp.1, 64-bit) loaded the committed `x86_64-win32` library as an installed extension, `wpLibraryVersion()` answered and the community gallery's WebP Studio encoded a picture and decoded it back, and OXT-Beyond's Android check app (its pull request 614) called `wpLibraryVersion()` on an Android 16 x86_64 emulator; on 2026-11-22 every library was rebuilt for the animation-length limit (release run 44965414934, the web archive by hand) and the test, grown to 93 checks, passed over the rebuilt `x86_64-linux` one, none failed (the Windows and Android records are of the 2026-11-21 libraries) | more than one call in an IDE on Linux or a Mac, or on the rebuilt libraries; the web; any 32-bit or ARM Android library; a harness in the suite paste |
| barcodext | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | its own engine self-test on OXT-Beyond's headless Linux server engine, 2026-11-20, over a locally built library: the module loaded, the ABI check passed and every public handler was called (`barcodext/tests/engine-selftest.lc`, run again by its native lane on every change); on 2026-11-21 the same test over the committed `x86_64-linux` library (release run 44846691681): 80 checks, none failed; the same day the IDE on the maintainer's Windows PC (OXT-Beyond 0.2.8-dp.1, 64-bit) loaded the committed `x86_64-win32` library as an installed extension, `bcLibraryVersion()` answered and the community gallery's Barcode Studio made a QR Code and read it back, and OXT-Beyond's Android check app (its pull request 614) called `bcLibraryVersion()` on an Android 16 x86_64 emulator; every picture it read was drawn by its own writer | more than one call in an IDE on Linux or a Mac; a photograph from a camera; the web; any 32-bit or ARM Android library; a harness in the suite paste |
| oscxt | 6 platforms, ABI 2 | its LCB suite under lc-run and its Script suite in OXT-Beyond's headless standalone engine (`-ui`), Linux x86_64, 2026-11-21, over a locally built library: real UDP through the engine's own sockets and an independent OSC peer included (`oscxt/tools/run-lcb-tests.py`, `run-lcs-tests.py`; its native lane runs both on Linux, Windows and macOS on every change); the parser fuzzed under ASan/UBSan the same day; on 2026-11-22 both suites over the committed `x86_64-linux` library (release run 44985328988): the LCB suite's 23 tests (328 checks) and the Script suite's 39 (255 checks), none failed or skipped; the same day the IDE on the maintainer's Windows PC (OXT-Beyond 0.2.8-dp.1, 64-bit) loaded the committed `x86_64-win32` library as an installed extension, `oscVersion()` answered 2 and the shipped self-test passed (29 checks and its UDP loopback), and the IDE on the maintainer's Linux PC (0.2.8-dp.2) loaded the `x86_64-linux` one | more than one call in an IDE on a Mac; a real OSC application (TouchOSC, QLab, Max); Android; a row in the suite paste |
| midixt | 6 platforms and a web archive, ABI 2 | the same two suites on the same engine, 2026-11-21, over a locally built library and the member's mock MIDI backend; on 2026-11-22 both over the committed `x86_64-linux` library (release run 44985328988) beside the mock: the LCB suite's 25 tests (191 checks) and the Script suite's 38 (322 checks), none failed; with no MIDI service there the real library took its no-service path and said so, and the checks that need a service skipped; the same day, on the maintainer's Linux PC (the IDE of OXT-Beyond 0.2.8-dp.2 with it installed), the shipped self-test passed with every check run, its loopback through an ALSA virtual port among them, and the IDE on the maintainer's Windows PC (0.2.8-dp.1, 64-bit) loaded the committed `x86_64-win32` library, `midiVersion()` answered 2 and the self-test passed (29 checks; 2 skipped, Windows MM having no virtual ports); the web archive's tests (2026-11-22) under node, against a stand-in for the browser's Web MIDI | a message through CoreMIDI, Windows MM or a MIDI keyboard on the record; its self-test in an IDE on a Mac; a row in the suite paste; the web archive in a web engine and a browser |
| duckdbxt | 6 platforms and 4 Android ABIs, ABI 1 | natively on x86_64 Linux, 2026-11-30: its smoke test over every export, 125 checks, clean under ASan/UBSan; and its own engine self-test on OXT-Beyond's headless Linux server engine the same day, over a locally built library: CSV, Parquet and JSON files queried, results read through every reader, statements bound, a query stepped from the script, rows added from text, and every public handler called, 61 checks, none failed (`duckdbxt/tests/engine-selftest.lc`, run again by its native lane on every change); the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041): 68 checks on each | more than one call in an IDE; 32-bit and Android on an engine; a row in the suite paste |
| mssqlxt | 6 platforms and 4 Android ABIs, each with its FreeTDS beside it, ABI 1 | natively on x86_64 Linux against SQL Server 2022 in a container, 2026-11-30: its smoke test over every export, 134 checks, clean under ASan/UBSan with no leaks; and its own engine self-test on OXT-Beyond's headless Linux server engine the same day, over locally built libraries against the same server: a connection, queries read as a table and value by value, two result sets in one batch, NULLs, text outside ASCII, dates, binary, a server message, prepared statements whose text stays a value, a query stepped from the script and another cancelled, and every public handler called, 51 checks, none failed (`mssqlxt/tests/engine-selftest.lc`, run again by its native lane on every change, against a SQL Server service container); the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041), with no server to connect to: 15 checks on each | more than one call in an IDE; Azure SQL; a server reached from Windows, macOS or ARM; 32-bit and Android on an engine; a row in the suite paste |
| ocrxt | 6 platforms and 4 Android ABIs, ABI 1 | natively on x86_64 Linux, 2026-11-30: its smoke test over every export with English language data, 229 checks, clean under ASan/UBSan; and its own engine self-test on OXT-Beyond's headless Linux server engine the same day, over a locally built library: a receipt read through the binding as text and as words with their boxes, pixels built by the script, a reading in the background polled from the script, searchable PDFs, and every public handler called, 73 checks, none failed (`ocrxt/tests/engine-selftest.lc`, run again by its native lane on every change, with English data); the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041), with no language data, so nothing was recognized: 18 checks on each | more than one call in an IDE; a picture read on an engine on Windows, macOS or ARM; 32-bit and Android on an engine; a row in the suite paste |
| artnetxt | pure LCB (no library to commit) | the same two suites on the same engine, 2026-11-21: lc-compile `-Werror`, real UDP, discovery and DMX against an independent virtual node | a hardware node or lighting desk on the record; the self-test in an IDE; macOS on the record outside CI; a row in the suite paste |
| docxt | pure script (no library to commit) | its engine self-test in OXT-Beyond's headless standalone engine (`-ui`), Linux x86_64, 2026-11-30: five test templates filled (59 checks), every document it wrote read again by Python's zip and XML readers and by LibreOffice (`docxt/tools/run-engine-selftest.py`) | more than one call in an IDE; Windows and macOS on the record outside CI; Microsoft Word opening its documents; a row in the suite paste |
| aixt | 4 platforms (64-bit only), ABI 1 | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-11-30, over a locally built library, and on 2026-12-01 over the committed `x86_64-linux` one (release run 46571526482): 70 checks each, none failed (the module loaded, jobs followed from script, options and conversations as arrays, text beyond ASCII both ways, embedding, transcription and cancelling; `aixt/tests/engine-selftest.lc`); and on 2026-12-01 its native lane's REAL section over pinned real models: a small language model wrote English, an embedding model found two sentences alike, and whisper's tiny model transcribed a recording (199 checks, none failed) | a real model through an engine; speech on any engine but 64-bit Linux's; more than one call in an IDE; a row in the suite paste |
| jsxt | 6 platforms and 4 Android ABIs, ABI 1 | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-06, over a locally built library: 92 checks, none failed (the module loaded, every public handler called, text beyond ASCII and bytes both ways, modules, timers, promises, events and the three limits; `jsxt/tests/engine-selftest.lc`); the same day its smoke and random-call tests clean under ASan/UBSan, and the web archive's tests run by node; the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041): 92 checks on each | more than one call in an IDE; Windows and macOS outside CI; Android and a browser on an engine; a row in the suite paste |
| lanxt | 6 platforms, ABI 1 | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-06, over a locally built library: 57 checks, none failed (the module loaded, services announced and found between loopback contexts with names beyond ASCII and TXT entries as text and bytes, a late joiner, a change, goodbyes, events as arrays, every public handler called; `lanxt/tests/engine-selftest.lc`); the same day its smoke and random-packet tests clean under ASan/UBSan, and a service announced and found over real multicast between two sockets on one machine; the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041): 57 checks on each | two machines finding each other; another mDNS program (Avahi, Bonjour, a printer) on the record; more than one call in an IDE; Windows and macOS outside CI; a row in the suite paste |
| gpioxt | 6 platforms, ABI 1 | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-06, over a locally built library: 90 checks, none failed, all on the simulator (the module loaded, pins claimed, driven and read, events as arrays with their times, debounce and the watchdog, PWM, servo and pulse trains on the simulator's clock, I2C and SPI bytes both ways whole, every public handler called; `gpioxt/tests/engine-selftest.lc`); the same day its smoke test (438 checks) and random-call test clean under ASan/UBSan, on the simulator and with lg compiled in; the package from the extensions site (`v2026.12.26.6`) passed the self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program), 2026-12-26 (run 52009337041), on the simulator: 90 checks on each | **any real pin**: no Raspberry Pi and no GPIO, I2C or SPI device has met it, and the machine it was built on has no `/dev/gpiochip0`; more than one call in an IDE; Windows and macOS outside CI; a row in the suite paste |
| camxt | 2026-12-06 (ABI 1; the six desktop platforms) | 2026-12-06 in OXT-Beyond's IDE on Windows (engine 9.7.1-BeyondEngine, x86_64), the committed `x86_64-win32` library installed from its `.lce`, with a Logitech C920: listed with its 35 formats, opened at three sizes, a live picture in an image (20 frames a second on screen), mirror, flip, shrink, brightness read and changed, a snapshot exported; and its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-06, over a locally built library: 69 checks, none failed, all on the simulated camera (the module loaded, frames read as binary data and compared byte for byte with the test picture in each layout, mirror, flip and shrink, settings and camera information as arrays, a picture fed in and read back, every public handler called; `camxt/tests/engine-selftest.lc`); the same day its smoke test (491 checks) and random-call test clean under ASan/UBSan, with openpnp-capture compiled in and without | **a real camera on macOS or Linux**, and the macOS permission question; on Windows two cameras at once, a camera another program holds, and any setting but brightness; the 32-bit Windows library on any engine; a row in the suite paste |
| serialxt | 2026-12-26 (ABI 1; the six desktop platforms) | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-26, over a locally built library: 184 checks, none failed, on the simulated ports (the module loaded, the machine's ports listed and left alone, bytes both ways whole, lines, speeds, shapes, signal lines, a break in its turn, events as arrays, an unplugged port, every public handler called; `serialxt/tests/engine-selftest.lc`); its demo window driven on the desktop engine without a display, with the extension, without it and with its library missing, and on a virtual one with the engine's own pointer and keys (`serialxt/tests/demo-drive.livecodescript`); the same day in the OXT-Beyond 0.2.10 IDE on Linux, on a virtual display, by a script with the system's mouse and keyboard: a package of a locally built library installed, called and uninstalled, the demo pasted and opened from `start-here`, clicked and typed into; and its smoke test (2922 checks, two linked pseudo terminals opened by name among them) and random-input test clean under ASan/UBSan and TSan, its Windows code run under Wine over the same pair (2749 checks), OXT-Beyond's Windows engines over it there (the binding on the server engine, that pair opened through its handlers, 205 checks; the demo on the desktop one), LiveCode Community 9.6.3's own Windows engines, of 64 and of 32 bits, and OpenXTalk Lite 9.7.1's over it on Windows 11 (the self-test, 185 checks each, the guide's example and the demo; the 64-bit two under Wine as well), and, as Visual Studio builds it, on Windows 11 with no port opened (1116 checks in the 64-bit and in the 32-bit build) and on GitHub's Windows machines with their one port opened, set and closed on Windows' own driver (1182 checks each), every desktop platform built and tested by its lane on GitHub's machines, macOS on Apple silicon and under Rosetta among them (1278 checks each), and all three engines of an OXT-Beyond release for Windows, for macOS (as ARM and as Intel programs) and for ARM Linux run over those builds there (the self-test, the demo and the guide's example; `serialxt/tests/run-on-engines.py`), OXT-Beyond 0.2.10's engines for 32-bit Linux and 32-bit Windows apps over libraries built for them (the same), the committed libraries (release run 52007595788) that day: the Linux and Windows ones, of 64 and of 32 bits, on every one of those engines but GitHub's (the Windows ones under Wine and on that Windows 11 PC), over the drivers of the virtual machine below, and as a package in that IDE, the package people download: its self-test on 0.2.8's server engines for Windows, macOS and Linux (183 checks and one for each port a machine has; the paragraph on the packages, below), the package itself, worked with the system's mouse and keyboard, in 0.2.10's IDE for Linux and, under Wine, in the one for Windows (53 checks each, 2026-12-26 and 27), and its files on HyperXTalk's own engine for 64-bit Windows apps, under Wine, 2026-12-27 (the self-test, 186 checks, the demo and the guide's example), its Arduino sketch, compiled for an Uno and run on an emulated one, held to the simulated board word for word through serialxt (64 checks), and, in a virtual machine, a stock Linux kernel's own USB serial, FTDI, 16550 and Bluetooth drivers with emulated devices behind them: an Arduino Uno, FTDI adapters and an HC-05 listed, opened, set, used and pulled out, by its C tests and by the public handlers on the engine (`serialxt/tests/vm/run.py`) | **any real serial device**: no Arduino, USB adapter or built-in port has been opened through it on any system; bytes through Windows' own serial driver; a serial port of any kind on macOS; macOS outside CI; more than one call in an IDE on a real Windows or a Mac; HyperXTalk's, LiveCode Community's and OpenXTalk's own IDEs; a row in the suite paste |
| spellxt | 6 platforms, 4 Android ABIs and a web archive, ABI 1 | its engine self-test on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64), 2026-12-26, over a locally built library: 227 checks, none failed (the module loaded, every range `spellCheckText` gave set as a real field's `flaggedRanges` and read back with the misspelled word in it, with emoji, flags, accents typed on their own, jamo, Devanagari and Thai in the text, dictionaries opened from a folder named in three alphabets, every public handler called; `spellxt/tests/engine-selftest.lc`); the same day its demo opened and driven on that engine (`spellxt/tests/engine-demo.lc`: 159 checks, none failed, and its own download of the English dictionary), and drawn, typed into and clicked with real keys and a pointer on that release's desktop engine on a virtual screen; the self-test and the demo on its Windows server engine too, on a real Windows over Visual C++'s build and on its macOS server engine, on Apple silicon (the native lane, run 51932308128: 227 and 76 on each, none failed, and the self-test on the Mac as an Intel program too); the committed libraries (release run 51964033903) that day, both tests again with the same counts: on 0.2.7-rc.6's and 0.2.10's 64-bit Linux engines, the server's and the one that apps and IDEs run on (`spellxt/tools/run-app-engine-tests.py`), on 0.2.10's 32-bit Linux app engine, and on a Windows 11 PC on the app engines of OXT-Beyond 0.2.9 and LiveCode Community 9.6.3, 64-bit and 32-bit, and of OpenXTalk Lite 1.15 (9.7.1-OXT, 64-bit); a package of local builds installed, its demo used and the package uninstalled in OXT-Beyond 0.2.10's Linux IDE on a virtual screen; the package from the extensions site (`v2026.12.26.5`) installed in that IDE that day, German downloaded by the demo's button and a mistake in it corrected, and both there again after the IDE was quit and started; that package's self-test on 0.2.8's server engines for Linux, on x86_64 and ARM, for Windows, and for macOS, on Apple silicon and as an Intel program (run 51978036417: 212 checks on each, none failed); its smoke test (14,621 checks with the real English dictionary) and random-input test clean under ASan/UBSan; the web archive's tests run by node | the committed Android libraries on an engine; more than one call in an IDE on Windows or macOS; LiveCode Community's, OpenXTalk's and HyperXTalk's IDEs; a person at a real screen; a browser; a row in the suite paste |
| mailxt | pure script | the library in OXT-Beyond's standalone engine (`-ui`), 0.2.8-dp.3 and 0.2.7-rc.6, Linux x86-64, 2026-11-30, against local SMTP, IMAP, OAuth2 and HTTPS servers: every SMTP mode and mechanism, every IMAP call, the sign-in end to end and the refusals, with Python's email package re-reading every message sent (`mailxt/tools/run-engine-tests.py`; its native lane runs it on Linux, Windows and macOS on every change) | Gmail, Microsoft 365 or any real server; more than one call in an IDE; HyperXTalk and LiveCode Community; mobile; a row in the suite paste |
| mqttxt | pure script | the library, its demo and its Home Assistant example in OXT-Beyond's standalone engines 0.2.10, 0.2.9 and 0.2.7-rc.6, Linux x86-64 and Windows 11 x86-64, 2026-12-26, with a window and without, also with `explicitVariables` and with the library loaded as an installed extension is, against brokers the run started on 127.0.0.1 (a Python broker that also goes wrong on purpose, and on Linux Mosquitto 2.0.18) over TCP, TLS, WebSockets and WebSockets over TLS, with Python checking what the brokers received; the same tests, with the Python broker, in the engines of LiveCode Community 9.6.3 and OpenXTalk Lite 9.7.1 on Windows 11 x86-64, 2026-12-26; the same in the web Stack Player of 0.2.10 in headless Chromium, over the browser's WebSocket (`mqttxt/tools/run-engine-tests.py`; its native lane runs both on every change, the engine on Linux, Windows and macOS); and in 0.2.10's IDE on Linux, on a virtual screen: the package installed and used by a new stack, and the demo opened from `start-here` and used with the mouse | a real Home Assistant, a board or any broker that is not on the same computer; macOS outside CI; more than one call in an IDE on Windows or macOS; LiveCode Community's; the demo used by hand; HyperXTalk; mobile; a row in the suite paste |
| onionxt | pure script | live-Tor core and `oxh*` hosting at bring-up (pre-suite, undated); offline self-test 74/0/1 in the suite paste, Linux 2026-09-25 and 09-26 and Windows 2026-09-24 to 09-26; Esplora and Electrum over Tor from the coin wallet, 2026-09-02 and 09-03 | launching tor from the library (Mode B); four inline probes; an OnionXT-to-OnionXT round trip; live negative paths |
| nostrxt | pure script | core 277/0/2 in the suite paste, Linux 2026-09-25 and 09-26 and Windows 2026-09-24 to 09-26 (the NIP-44 cipher round trip included); relay connect, publish and ok-confirm live against wss://nos.lol, 2026-08-24 | the relay receive leg; NIP-42; `ws://`; bad-certificate TLS (engine note 6.8) |
| box2dxt | 6 platforms, 4 Android ABIs and a web archive, ABI 4 | Kit harness v32: 385/0 in the suite paste on its 1200-wide card, Linux 2026-09-25 and 09-26 (run 12's `x86_64-linux` file, by the maintainer's account) and Windows 2026-09-24 to 09-26 (on the 2026-09-12 DLL there); every run settles the itemDelimiter half of engine note 2.3 (handler-local). `playLoudness` reads back 0 on Linux and exact on Windows (engine note 5.4), a printed note since v31 | the five game stacks since the 2026-08-14 fold; risk R1 on Linux and macOS |
| coinxt | 6 platforms, 4 Android ABIs and a web archive, ABI 7 | library 299/299 at ABI 7 in the suite paste, Linux and Windows 2026-09-26 (the exact whole-number bech32 guard of 2026-09-25 green on both, engine note 2.12); 296/296 in the suite paste, Linux 2026-09-25 and Windows 2026-09-24 and 09-25, on the 2026-09-12 builds by the maintainer's account (`x86_64-linux` and `x86_64-win32`, both engines 64-bit; the 2026-09-25 Windows run's build INFERRED; the six `cxPubkeyCombine` checks included); 290/290 at ABI 6, 2026-08-24; the wallet's engine logs, 2026-09-01 to 09-03: all four public transports, testnet broadcasts, RBF, CPFP, an inscription | silent-payment receive; the wallet surface added since 2026-09-04; the wallet's exact-integer bounds of 2026-09-25/26; a native-P2WPKH and any Ethereum broadcast; the 32-bit Windows DLL |
| riptide | app | phases 1-4 done on two machines, 2026-08-13 and 2026-08-15; harness 512/0/2 at library 0.13.0 in the suite paste, Linux and Windows 2026-09-26 (on each a second Run all in one launch, by the maintainer's account; wire seqs ordered exactly; its fourth probe line read the same on both, engine note 2.11); harness 489/0/2 in the suite paste, Linux 2026-09-25 (a second Run all in one launch, by the maintainer's account, so the fold's stale-session fix ran; its third probe line read the engine's comparison constant, 10 DBL_EPSILON, engine note 2.10), Windows 2026-09-25 (the same probe lines) and Windows 2026-09-24 (the day's second and third runs; its first read 487/2/2: a stale capability count, and a u64 bound the engine let through; both fixed and green that evening) | the demo's 0.13.0 LAN checks (the library's ran in the paste on 2026-09-26; the demo's are verified statically; needs an OXT pass); 0.14.0's persona index cap, byte-order handle compares and draft change detection (2026-09-26), and the UTF-8 round trip and inbox match its review moved off the number path (2026-09-27; verified statically; needs an OXT pass); live passes of phases 5-8; the faststart re-run; the boot re-paste |
| nocloud | app | 2.0 ran on OXT-Beyond 0.2.9 on Linux on 2026-12-24 (links, codes, Tor on a network of its own, the web server) and as a web page in Chromium; Private over the public Tor network on Windows on 2026-12-25; gates green, including a headless execution gate | the rest of it on Windows, macOS, Firefox and Safari, a real phone, a direct link between two networks: the rest of its OXT checklist |
| holde-em | app | the standalone self-test 1230/0/5 at v0.28.0 (harness v52), web tables of browsers (Chromium) and desktop copies played on one machine, Linux, 2026-12-24; 1174/0/5 at v0.27.0 (harness v51), its turn clock run and players cut off mid-hand among three copies on one machine, Linux, 2026-12-23; 1072/0/5 at v0.26.0 (harness v50) with its new table played, three online games between two copies on one machine included, Linux, 2026-12-23; the standalone self-test 929/0/5 green and a six-seat hotseat session (the table before v0.26.0; its transcript re-derived headlessly), Windows, 2026-09-26; folded harness 929/0/5 at v0.25.6 (harness v48), Linux and Windows, 2026-09-26 (turn-bound acts, table protocol 2, History replaying the table's rules, the open-hand seat rule: their pins' first engine runs, each on one machine); 751/0/5 at v0.25.5 (harness v47), Linux and Windows, 2026-09-25 (the 2026-09-25 hex-compare and canonical-index fixes' pins included); 721/0 at v0.25.3 (harness v45), Windows, 2026-09-24 | v0.25.6 across machines (verified statically; needs an OXT pass); v0.26.0's table and v0.27.0's clocks on Windows and macOS and between machines; v0.28.0's web version in Safari and Firefox, on a phone, between networks and on a real web host; the multi-machine exits, every machine on the same holde-em; Level 2 is not yet wired into played hands |

**The packages people download, on every desktop system.** After every release GitHub's Windows,
macOS and Linux machines take its packages as anyone would
(`.github/workflows/published-selftests.yml`). On 2026-12-26, for release `v2026.12.26.7`, the
engine self-test of each of the 19 members that have one passed over its package on OXT-Beyond
0.2.8's server engines for Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel
program, curlxt's bar that last), none failed (run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's
IDE on Windows, macOS (Apple silicon) and Linux (x86_64 and ARM) did with all 44 packages what its
Extension Manager does (`tools/run-packages-in-ide.py`): each was installed, answered one call
(which loads its library, where it has one), had exactly its documented entries in the Dictionary,
was there again after a restart, was uninstalled, and was installed anew (run 52034978284). It was
the first engine on the record to load the `universal-mac` and `arm64-linux` libraries of sodiumxt,
torrentxt, enetxt, datachannelxt, box2dxt and coinxt. One call shows that the library is the right
one and loads, and no more: where the table leaves a system or an IDE open, it means use beyond
that.

**Platform gaps, suite-wide.** The records below are of the six older members' libraries as the
2026-09-12 release dispatch built them (commit 421bab3); most of those files have been rebuilt since
(`CLAUDE.md`, "History"). Its `x86_64-win32` builds first met an engine on 2026-09-24, in the
suite paste, on a 64-bit OXT by the maintainer's account, and again on 2026-09-25 on that
machine (its binaries not stated: INFERRED the same set, since nothing newer is committed and
torrentxt's 997-byte refusals pass), and again on 2026-09-26 (the batch paste, twice in one
launch, 2,857 / 2 / 10, and the preflight: all six LOADED on OXT 9.6.3, libsodium 1.0.22 read;
the same machine by the maintainer's account). Its `x86_64-linux` builds (sodiumxt's and box2dxt's
were still run 12's) first met an engine on the record on 2026-09-25, in the same paste, green, on
64-bit Kubuntu 24.04 with "the latest builds" and "the latest" OXT by the maintainer's account
(torrentxt's 997-byte refusals agree; the OXT version and library versions were not recorded), and
again on 2026-09-26 on that machine by the same account (the batch paste, 2,876 / 0 / 10). The same
day the engine preflight's first Linux run (presumably that machine; not stated) LOADED all six at
their ABIs on OXT 9.7.0-dp-1 and printed libsodium 1.0.20, enet 1.3.18 and libdatachannel v0.24.5,
the Linux pins. The `universal-mac` dylibs have answered one call each, on 2026-12-27 (above); the
suite paste has not run on a Mac. No record names a 32-bit engine: sodiumxt, torrentxt and coinxt on
x86-win32 (coinxt's 32-bit DLL may never have executed anywhere: CI's Windows KAT step is x86_64
only, and every Windows engine run since 2026-09-24 loaded the 64-bit DLL, by the same account), and
sodiumxt and torrentxt on x86-linux. The Windows DLLs carry libtorrent 2.1.2 and OpenSSL 3.6.5 from
vcpkg rather than the 2.0.11 and 3.5.9 the other platforms pin; libsodium is 1.0.22 everywhere since
2026-11-07. Linux floors vary: both datachannelxt builds and the 32-bit builds of torrentxt and
gamepadxt need glibc 2.38, box2dxt's 32-bit build 2.34. The macOS dylibs are universal (arm64 +
x86_64) and unsigned.

**Android (started 2026-11-18).** All seven native members build for `arm64-android`,
`armv7-android`, `x86_64-android` and `x86-android` with `tools/build-android.sh`, and each built
library is checked as an Android library (ABI, API 21, Android's own libraries only, 16 KB
alignment). Every member's own tests ran on an Android 5.0 emulator for the two x86 ABIs on
2026-11-18, in the release workflow's first Android run; the ARM libraries are built and checked,
not run. The twenty-eight libraries were committed the same day by a second release run (each
member's `src/code/<abi>-android/`). On 2026-11-19 an OXT engine on Android first loaded them:
OXT-Beyond pinned the twenty-eight and its CI ran an app with all seven extensions on x86_64
emulators (Android 13, and Android 16 with 16 KB pages), where each library loaded and answered
one call. No member's selftest has run on an Android engine, and no `x86-android` or ARM library
has been loaded by one: needs an OXT pass on Android. curlxt's four were rebuilt at ABI 2 on
2026-11-21 and tested on the emulator again; the engine load was of its ABI 1 files.
torrentxt's Android libraries as first committed did not work inside an app on Android 11 or later (found
2026-11-21 in OXT-Beyond's app on an Android 13 emulator: a session starts paused, because
libtorrent built for API 21 uses a socket those Androids refuse an app). The recipe now builds
torrentxt alone for API 24 (Android 7.0), where it does not, and its four libraries were rebuilt
that day (commit d47060f): their tests ran on an Android 7.0 emulator for the two x86 ABIs, and
on 2026-11-22 OXT-Beyond's app, with the `x86_64-android` one, started a session unpaused,
listening on every address, and seeded a file on Android 13 and Android 16 emulators
(`docs/ANDROID.md`, "torrentxt in an app at API 24"). No peer has connected on Android yet.
box3dxt joined on 2026-11-20; its four Android libraries were committed that day by its own release run
(6d132d3), tested on the emulator for the two x86 ABIs, the ARM ones built and checked, not run.
OXT-Beyond pinned them in its pull request 606, whose app on the same two emulators had the
`x86_64-android` one answer one call on 2026-11-21. The same day the four were rebuilt at ABI 3
(release run 44914775780), the x86 ones tested on the emulator again; no engine has loaded those.
audioxt joined the same day; its four Android libraries were committed on 2026-11-21 by release
run 44847619287 (78223d8), the x86 ones tested on the emulator, the ARM ones built and checked, not run.
render3dxt joined the same day; its four Android libraries were committed on 2026-11-21 by release
run 44874931964 (f6c0b1a), the x86 ones tested on the emulator, the ARM ones built and checked, not
run. pdfxt joined the same day; its four Android libraries were committed on 2026-11-22 by release
run 44990932105 (c7acd39), each with the pinned prebuilt PDFium beside it, which needs Android
6.0, so that run's Android 5.0 emulator tested the x86 ones IN PART (their refusals; pdfxt's own
lane runs the whole test on Android 6.0); the ARM ones were built and checked, not run. xlsxt,
webpxt and barcodext joined the same day too; their four Android libraries each were committed on
2026-11-21 by their own release runs (xlsxt's 0be6db1, webpxt's and barcodext's 21f75b8;
webpxt's rebuilt on 2026-11-22 for its animation-length limit, 3d35c4a), tested on the
emulator for the two x86 ABIs, the ARM ones built and checked, not run.
gamepadxt, which joined the same day too, is not built for Android. oscxt and midixt joined on
2026-11-21 with no Android build either, nor aixt on 2026-11-30 (`tools/build-android.sh` names
the four desktop-only and says why); artnetxt and docxt have no library.
jsxt joined on 2026-12-06; its four Android libraries were committed that day by release run
47704336105 (c673851) and rebuilt on 2026-12-25 (run 51672484568), the x86 ones tested on the
emulator both times, the ARM ones built and checked, not run.
lanxt joined the same day with no Android build (mDNS needs a Wi-Fi lock only Java can take
there; `tools/build-android.sh` names it desktop-only beside the four).
gpioxt joined the same day with no Android build either (an app there cannot open a GPIO
character device; `tools/build-android.sh` names it desktop-only too).
camxt joined the same day with no Android build either (openpnp-capture has no camera code
for it; `tools/build-android.sh` names it desktop-only as well).
serialxt joined on 2026-12-26 with no Android build (an app there has no serial device file to
open: USB serial goes through Java; `tools/build-android.sh` names it desktop-only too).
spellxt joined on 2026-12-26; its four Android libraries were built that day by release run
51964033903, tested on the emulator for the two x86 ABIs, the ARM ones built and checked, not run.
[docs/ANDROID.md](docs/ANDROID.md) has the method and what differs per member (curlxt reads
Android's system certificate store; onionxt, nostrxt and the three apps are not examined there).

### The suite paste, run by run

`tests/suite-selftest.livecodescript` runs the whole suite from one paste (below). Its dated runs:

| Date | Engine | Result |
|---|---|---|
| 2026-08-08 | not recorded | first end-to-end green, six members installed. One SodiumXT seed derives the SAME ed25519 identity in libsodium and libtorrent; libtorrent's DHT secret key IS SodiumXT's expanded key; TorrentXT accepts a SodiumXT signature over a BEP44 item and REFUSES one minted for another sequence number; one sealed payload crosses both live transports byte-for-byte under the shared 60000-byte budget |
| 2026-08-10 | not recorded | every member's deep self-test folded in: 455 member checks plus the core, 0 failed |
| 2026-08-12 | Windows x64 | 617 folded checks, 0 failed |
| 2026-08-17 | Windows x86_64, OXT 9.6.3 | 1,836 folded checks, 0 failed, 7 skips; all nine folded harnesses green; all six extensions at their expected ABI |
| 2026-08-18 | Linux | the first Linux run, no suite total recorded; box2dxt 373/374, the harness wrong about the engine (engine note 5.4) |
| 2026-08-20 | Windows | 1,981 passed, 0 failed, 1 skipped: the whole run, both live loopbacks, the 60000-byte budget on both transports, teardown |
| 2026-08-24 | Windows x86_64, OXT 9.6.3 | 2,373 passed, 0 failed, 3 skipped: nostrxt's first contact, coinxt's BIP-341, sodiumxt's ABI 10 |
| 2026-08-27 | two machines, one LAN | 2,440 passed, 2 failed, 3 skipped: every folded member green; both failures were the live loopbacks, stalled by loopback UDP being blocked on that machine |
| 2026-09-24 | Windows (the engine reports Win32), three runs; a 64-bit OXT by the maintainer's account | the D-23 board's first engine runs: 2,620 / 5 / 3, then 2,623 / 2 / 3 and 2,623 / 2 / 10 once riptide's two fixes and the board review's were in. Both live loopbacks stalled in all three runs, in the same phases (runbook 5.5); the first run's other three failures were riptide's, fixed that evening, and riptide's probe lines, printed from the second run on, found the engine's comparison tolerance (engine note 2.10) |
| 2026-09-25 | Linux: 64-bit Kubuntu 24.04, the latest committed builds and "the latest" OXT, by the maintainer's account (no OXT version given) | 2,672 passed, 0 failed, 10 skipped, from a SECOND Run all in one launch by the maintainer's account: all ten probed extensions and script layers present and every member row green (nocloud has no in-engine harness), riptide's session sections included (the fold's stale-session fix), both live loopbacks completing (the paste's loopback code finishes on an engine); box2dxt settles engine note 2.3's itemDelimiter half on Linux; riptide's third probe line reads the engine's comparison constant to the digit and shows number-like texts comparing as numbers (engine notes 2.10, 2.11) |
| 2026-09-25 | Windows, the 2026-09-24 machine (64-bit, by the maintainer's account) | 2,653 passed, 2 failed, 10 skipped: every member header as on Linux, riptide's three probe lines character for character, so engine note 2.10's constant and the two items of 2.11 that line probes read the same on Windows; the 2 failures are both live loopbacks, stalled on that machine a fourth time in the same phases (runbook 5.5) |
| 2026-09-26 | Linux, the 2026-09-25 machine (64-bit Kubuntu 24.04, "the latest" OXT and the committed builds, by the maintainer's account; whether the OXT build was 2026-09-25's not stated) | 2,876 passed, 0 failed, 10 skipped, the 2026-09-25/26 batch's first engine run, again from a SECOND Run all in one launch by that account (a fresh stack): every member row green, holde-em v0.25.6 / harness 48 and riptide 0.13.0's exact seq order among them, and coinxt's exact whole-number guard (engine note 2.12); both live loopbacks completed again; riptide's fourth probe line reads "inf", "nan" and a hex float comparing as numbers on Linux (its C library's parse, INFERRED), so free text can compare as a number (engine note 2.11) |
| 2026-09-26 (5:11 PM) | Linux, presumably the same machine (not stated); OXT 9.7.0-dp-1 by the preflight reported with it (INFERRED for this run) | 2,876 passed, 0 failed, 10 skipped again: line for line the earlier run bar the Kit's clock, four generation-tagged joint handles and an image id, so riptide's fourth probe line read the same twice on one machine (a repeat, not a second platform). It was its launch's on-open Run all and the only one, by the maintainer's account, as those handles had INFERRED, where the earlier report was a second (runbook section 8), so a first and a second read alike. The preflight reported with it LOADED all six at their ABIs, its first Linux run |
| 2026-09-26 (7:24 PM and 7:28 PM) | Windows, the 2026-09-24 machine (64-bit), a fresh stack, and both runs in one launch, the on-open Run all and a second, by the maintainer's account; OXT 9.6.3 by that evening's preflight (INFERRED for the runs) | 2,857 passed, 2 failed, 10 skipped, twice: every member header as on Linux that day, holde-em v0.25.6 / harness 48, riptide 0.13.0 and coinxt's exact bech32 guard among them; riptide's fourth probe line identical to Linux's, so on both engines "inf" is "1e999", "0x1.8" is "1.5", two "nan" texts are unequal and a no-break-space-edged "3" is not 3 (each C library's parse, INFERRED: engine note 2.11); the second run's session sections green; the 2 failures are both live loopbacks, stalled on that machine again (runbook 5.5), where enetxt's standalone selftest completed its own the same evening (68/0/0). The preflight LOADED all six at their ABIs and read libsodium 1.0.22 |

## The shared engineering rules

1. **Never call an xTalk handler from a foreign thread.** Inbound events ride a queue that script
   poll-drains on a timer; no callback ever runs script.
2. **The exception firewall.** Every `extern "C"` entry point catches everything and returns an
   error; no exception crosses into the engine.
3. **Payload stays out of script** where a design allows: bulk bytes go engine to disk, and only
   small status records and events cross.
4. **Handles are generation-tagged integers**, validated before use, so a stale handle is a
   harmless no-op, never a crash.
5. **The OXT compiler footguns** (ASCII only, the `k`/`p`/`s`/`t` token-shadow trap, literal
   constants declared before use, `unsafe` around foreign calls, block balance, and more) are
   enforced by `tools/check-livecodescript.py`, one byte-identical, fixture-tested copy in every
   member.

## Install

**The finished packages.** Every extension the suite makes is built as an installable `.lce`
package by `.github/workflows/lce-packages.yml`: each LCB library with its native code for every
committed platform (no Windows library needs the Visual C++ Redistributable),
and each script library (the helpers, the b2k and b3k Kits, coinxt's script layer, curlxt's tsNet calls,
OnionXT and its HTTP server, NostrXT and its relay client); `python3 tools/build-lce-packages.py
list` names them. Its `table` gate refuses an extension member with no package, so a new one
cannot be left off; one with no committed library yet waits, and the first build after its
libraries land packages it. Take them from the download page,
<https://sethmorrowsoftware.github.io/xtalk-suite/> (written from the newest published release by
`tools/build-extensions-site.py` and published by `.github/workflows/pages.yml` each time a release
is published; since 2026-11-21 a push to main that changes any package publishes that release by
itself, so the page follows main), from a GitHub release of
this repository, or from the `xtalk-suite-lce` artifact of a run, then in any
IDE built on LiveCode Community 9 (LiveCode Community 9.6.3, OpenXTalk, HyperXTalk, OXT-Beyond)
choose **Tools > Extension Manager > +** and pick the `.lce`. Install a library before its
helpers or script layer (`torrentxt` before `torrentxt-helpers`, `onionxt` before
`onionxt-httpd`). OXT-Beyond has built in every member its `tools/oxt/xtalk-extensions.json`
names (a member that joined lately, from its first release after it is added there); an installed
package replaces the built-in copy. `tools/build-lce-packages.py` says what a package holds; each run
loads and probes every package on OXT-Beyond's engine (Linux x86-64), and the other platforms'
libraries in a package are the committed ones. After a release every package is installed in
OXT-Beyond's IDE on Windows, macOS and Linux, x86-64 and ARM ("Where it stands", above). The 32-bit
and the Android libraries, and every other IDE: verified statically; needs an IDE pass on each (work
plan 1.2 #29).

**From the tree.** Each native member is a standard OXT extension: an LCB module plus the
per-platform library bundled under `src/code/<arch>-<platform>/`, which the engine finds itself
(no `sudo`, no `LD_LIBRARY_PATH`); artnetxt is the same with no library at all. OnionXT,
NostrXT and docxt are pure LiveCodeScript: `start using`
their `src/*.livecodescript` libraries, or open a demo that carries them
(`onionxt/examples/onionxt-demo.livecodescript`, `nostrxt/examples/nostrxt-demo.livecodescript`).
Install only what you need. Each member answers a load check in the message box:

```
put sxVersion()          -- sodiumxt, e.g. "SodiumXT 0.1.0 (libsodium 1.0.22)"
put btStartSession()     -- torrentxt: a session handle > 0 (then btStopSession it)
put enLibraryVersion()   -- enetxt
put dcLibraryVersion()   -- datachannelxt
put b2Version()          -- box2dxt: prints 4
put cxKeccak256Len()     -- coinxt: prints 32
put cuLibraryVersion()   -- curlxt
put b3LibraryVersion()   -- box3dxt
put auLibraryVersion()   -- audioxt
put r3LibraryVersion()   -- render3dxt
put pdfLibraryVersion()  -- pdfxt
put gpLibraryVersion()   -- gamepadxt
put xlLibraryVersion()   -- xlsxt
put wpLibraryVersion()   -- webpxt
put bcLibraryVersion()   -- barcodext
put oscVersion()         -- oscxt: prints 2 (its ABI)
put midiVersion()        -- midixt: prints 2 (its ABI)
put the number of bytes in artnetBuildPoll()   -- artnetxt: prints 14
put oxVersion()          -- onionxt (its library in use)
put nxVersion()          -- nostrxt (after start using stack "nostrxt")
put docxVersion()        -- docxt (after start using stack "docxt")
put aiLibraryVersion()   -- aixt
put jsLibraryVersion()   -- jsxt
put lanLibraryVersion()  -- lanxt
put gpioLibraryVersion() -- gpioxt
put camLibraryVersion()  -- camxt
put serialLibraryVersion() -- serialxt
put spellLibraryVersion()   -- spellxt
```

## The suite self-test

`tests/suite-selftest.livecodescript` is one stack script that builds its own window, probes every
member and reports PASS / FAIL / SKIP (a member you did not install skips, never fails). It folds in
every extension's deep self-test plus riptide's and holde-em's, adds the cross-member compositions,
and is **generated** by `tools/build-suite-selftest.py`, so it cannot drift from the code it tests.
The ENet and DataChannel async loopbacks stay in their own harnesses (two state machines in one
process would race), and holde-em's live game is held out of reach by a gate. Every `suite gates`
run uploads it as a `suite-selftest` artifact, with its coverage report and the runbook.

**Coverage is measured, not asserted.** `tools/check-suite-coverage.py` holds the paste to a
ratchet: a public handler nothing calls fails the build, and so does a stale excuse. The only
exemptions are onionxt's engine socket callbacks and live-tor legs, each with a written reason. It
counts handlers reached, not tested well, and prints its own numbers: run it. box2dxt's raw `b2*`
binding (whose C side `box2dxt/tests/smoke_test.c` enters in full) and holde-em's `he*` surface are
advisory rows with armed floors.

## How they compose

- **Identity once, transport by reachability.** One SodiumXT seed derives a BEP44 DHT key
  (TorrentXT) AND a v3 onion address (OnionXT): the same ed25519 key, so reaching you is verifying
  you.
- **The transport ladder.** enetxt for many peers at game cadence on a LAN; datachannelxt for
  NAT-traversed internet pairs; torrentxt for bulk and many-to-many; onionxt when the path itself
  must stay private. The 60000-byte budget is the seam where a message becomes a torrent.
- **The social app.** riptide builds all eight phases of its spec: 1-4 (identity, the live feed,
  media, DMs) are done on two machines, the compute of 4, 6 and 7 is engine-verified, and the live
  passes of 5-8 (calls, the LAN mesh, the anon persona, the Nostr bridge) are scripted in
  `riptide/docs/two-machine-runbook.md`. The Nostr bridge is reach, never a dependency: an `RSN1`
  record signed by BOTH the ed25519 handle and the secp256k1 npub.
- **The open social wire.** nostrxt speaks a public protocol: the coinxt BIP-340 key that signs a
  Taproot spend signs a Nostr event, and sodiumxt supplies the randomness and the NIP-44 cipher, so
  an xTalk app can talk to the existing relay ecosystem.
- **The game stack.** box2dxt's Kit is a working game engine and enetxt is game-grade networking.
  holde-em is the worked proof over torrentxt and sodiumxt: serverless poker with a signed
  transcript and a mental-poker deal (its live multi-machine passes are open).
- **The shipped product.** nocloud composes the ladder into file sharing: a link moves files over a
  datachannelxt connection sealed by sodiumxt, and opens in any browser because the same stack
  runs there; codes go over torrentxt, Private over onionxt, and each way degrades independently
  when its member is absent.

## Development

Members build independently (each has its own `CMakeLists.txt` or build script and its own
`tools/run-gates.sh`), and `tools/build-all.sh` walks them; `tools/build-all.sh --gates` runs the
compiler-free gate set. [CLAUDE.md](CLAUDE.md) is the suite's working guide: the rules, the carried
blocks, the gates and the generators. CI runs only from the root:

- **`suite-gates.yml`**: every member's compiler-free gates on every push, plus the native
  cross-member invariants when a change touches them.
- **`native-<member>.yml`**: that member's platform matrix and sanitizer lanes; artifacts only, it
  never commits a binary.
- **`release-binaries.yml`**: a manual dispatch that builds every native member for every platform
  (universal, unsigned macOS dylibs included), checks each library, runs the gates and commits.
  Since 2026-11-18 its `android` job builds all seven for the four Android ABIs through
  `tools/build-android.sh` and runs their tests on an Android 5.0 emulator for the two x86 ABIs
  ([docs/ANDROID.md](docs/ANDROID.md)).
- **`publish-members.yml`**: once the gates pass on `main`, replays each member's changes into its
  own repository, fast-forward only; contributions made there are ported back here.

## Documentation

- Each member's `README.md` is its front door, with its own documentation table.
- [docs/README.md](docs/README.md) indexes the suite documents: the engine runbook and engine
  notes, the work plan, the owner decisions, publishing, the binding playbook, the anonymous
  transport (Model C) and the Riptide spec and protocol.

## Community and support

- **Questions and discussion:** the [OpenXTalk forums](https://openxtalk.org/forum/).
- **Bugs and ideas:** [GitHub issues](https://github.com/SethMorrowSoftware/xtalk-suite/issues),
  with a form for each; [SUPPORT.md](SUPPORT.md) says where each kind of question goes.
- **Security problems:** report them privately, as [SECURITY.md](SECURITY.md) describes. Several
  members guard keys and money, so please do not open a public issue for one.
- **Contributing:** [CONTRIBUTING.md](CONTRIBUTING.md). Everyone taking part follows the
  [Code of Conduct](CODE_OF_CONDUCT.md).

## License

The suite and every member are **MIT** (see `LICENSE`, which also lists each bundled third-party
library and its license: libtorrent (BSD-3) + Boost, libsodium (ISC), ENet (MIT), libdatachannel
(MPL-2.0) + usrsctp (BSD-3), trezor-crypto and bitcoin-core/libsecp256k1 (both MIT), Box2D v3
(MIT)). OnionXT and NostrXT ship no third-party code: OnionXT talks to a Tor daemon you run, and
NostrXT is pure script over its sibling extensions. One gap is known: OpenSSL (Apache-2.0) is
statically linked into torrentxt's Windows, macOS and x86_64-Linux builds and datachannelxt's
Windows and macOS builds, and `LICENSE` does not carry its notice yet (tracked in
[docs/WORK-PLAN.md](docs/WORK-PLAN.md)).
