# OXT pass checklist

What only a running engine can show. The member's gates settle logic; they **cannot** observe the
runtime behaviours below.

**Where it stands: `[x]` was observed on 2026-12-24** on OXT-Beyond 0.2.9 on Linux x86_64, sections
1 to 6 **over a web page** (raw HTTP requests and Chromium). Still owed for a ticked item: the same
over a **Tor** `.onion` where the section says both, and on **Windows and macOS**. An item left
open says, where it helps, what of it was seen. Sections 9 and 10, links and the web version, are
new with version 2.0.

It covers the HTTP host (custom `.qsroutes.json` routes including `:param` patterns, the `/_qs/*`
endpoints, the header set, `OPTIONS`/`Allow`/`405`, `HEAD`, the reserved namespaces, conditional
GET, CORS preflight, the editor and its throttle), the invariants those ride on (self-building
UI, fail-closed extensions, clean shutdown), the webapp's browser-only claims in section 7, links
in section 9 and the web version in section 10.

**How to use it:** work top-to-bottom, mark each `- [ ]` as pass/fail, fill in the **section
tally** at the bottom as each section closes, and note anything odd inline. Each item is
*action -> expected result*. Anything you can't reach is fine - just say so.

---

## 0. Build & smoke

- [x] Paste the script into a one-card mainstack, compile, **close + reopen** -> the window
      builds, Activity (the lines button) ends in a green boot self-check that names **25 controls**,
      no engine dialog.
- [ ] **Recompile the stack script in place** (the paste-again flow) *without* closing -> UI still
      rebuilds (idempotent `qsBuild`); the poll/refresh loops do not fire against a missing field.

## 1. Custom routes - functional

Test over **both** transports: a web page (paths under `/<token>/...`) and a Tor `.onion` (root).

- [x] Drop the sample `webapp/.qsroutes.json` into a shared folder.
- [x] `GET /api/hello` -> JSON body **+ `Access-Control-Allow-Origin: *`**.
- [x] `GET /api/note` -> body **+ `X-Defined-By: qsroutes.json`**.
- [x] `GET /api/echo?msg=hi` -> reflects `hi`; **`?msg=<script>alert(1)</script>`** comes back
      **escaped**, not raw.
- [x] `GET /api/config` -> streams `config.json` as `application/json` (a `Range:` request -> `206`).
- [x] `GET /go/gallery` **from inside a `/<token>/` mount** - i.e. `GET /<token>/go/gallery` over a
      web page -> `302` with **`Location: /<token>/gallery`** (the mount re-prefix, 2026-08-15;
      verified statically), and *following* the redirect lands on the gallery, **not** a token-gate
      `404`. Over Tor (root mount) the same route -> `302` with `Location: /gallery` unchanged.
      An external `redirect` target (`http://...`) must go out verbatim on both transports.

## 1a. `:param` routes (Phase 3, 2026-08-16 - verified statically + golden-pinned; THIS is its engine pass)

Uses the sample's `GET /api/greet/:name` route. Test over **both** transports.

- [x] `GET /api/greet/world` -> `{"hello":"world"}` (the `:name` capture reached the template)
      **+ `Access-Control-Allow-Origin: *`** (the route says `cors: true`).
- [x] `GET /api/greet/%3Cscript%3E` -> the reflected value comes back **escaped**
      (`&lt;script&gt;`), never raw - a param is hostile input, same discipline as `{{query.*}}`.
- [x] `GET /api/greet/` (empty segment) and `GET /api/greet/a/b` (two segments) -> **`404`**
      (a param matches exactly one non-empty segment; these fall through to the static pipeline).
- [x] `GET /api/greet/a%2Fb` -> the `%2F` decodes to a real `/` **before** routing, so this is
      two segments -> **`404`** (a param can never smuggle a slash).
- [x] **Allow/405 accounting:** `OPTIONS /api/greet/world` -> `200` with `Allow` derived from the
      matching pattern (here `GET, HEAD, OPTIONS`); an unsupported method on that path (e.g.
      `DELETE /api/greet/world`) -> `405` + the same `Allow`. If you add a `POST /api/thing/:id`
      route, `OPTIONS /api/thing/42` must include **`POST`**.
- [x] **CORS preflight on a param path:** `OPTIONS /api/greet/world` (the route is `cors: true`)
      -> the four `Access-Control-*` headers, exactly as an exact-path cors route answers;
      a preflighted cross-origin `fetch` to the param path succeeds.
- [x] **Reserved namespaces stay sealed:** add a route `"path": "/:x"` or `"path": "/_qs/:x"` to
      the config -> it is **skipped at load** (not listed by `/_qs/routes`); `GET /_qs/info` and
      `/_edit` behave exactly as before (no pattern can claim them - request-time backstop).
- [x] **Literal pattern text:** `GET /api/greet/:name` (the `:name` typed literally in the URL)
      -> still served through the matcher, with the capture equal to the literal `:name` text
      (patterns never ride the exact-key fast path).
- [x] **File-kind param route** (add e.g. `"path": "/dl/:tag", "file": "assets/logo.svg"`):
      `GET /dl/v1` streams the file (a `Range:` request -> `206`; route `headers` present);
      the `:tag` capture is **not** substituted into the file target - every `/dl/<anything>`
      serves the same declared file.
- [x] `GET /_qs/routes` lists the pattern route with its literal pattern text
      (`/api/greet/:name`).

## 2. Custom routes - security & fail-closed

- [ ] Malformed `.qsroutes.json` (bad JSON) -> **only** custom routes off; static files still
      serve; log notes it was ignored.
- [ ] Build **without the JSON library** -> custom routes silently off, everything else works.
- [x] A route declaring a path under `/_qs/...` or `/_edit/...` -> **ignored** (cannot shadow the
      reserved namespaces).
- [x] A `file` route pointing at a dotfile (`.env`, `.qsroutes.json`, `.git/config`) -> **skipped**.
- [x] A route header value containing CR/LF -> the injected bytes are **stripped** (no extra
      header line appears in the response). Likewise a route whose `method` holds CR/LF or a
      space (`"POST\r\nX-Evil: 1"`, `"GET /a"`) -> **skipped** at load: absent from
      `/_qs/routes`, and `OPTIONS` on its path answers `Allow: GET, HEAD, OPTIONS` with no
      stray CR (`qsHttpMethodValid`, 2026-09-25; verified statically; this is its pass).
- [x] A templated body with content-type `image/svg+xml` (or `application/javascript`) reflecting
      `{{query.x}}=<script>` -> **escaped** (no executable markup reaches the browser).
- [ ] **Concurrent shares:** a Tor folder share *and* a web-page share up at once -> each sees
      only **its own** routes (confirm via `/_qs/routes` on each).

## 3. Observability endpoints

- [x] `GET /_qs/info` -> JSON with `app, version, mode, share, spa, method` (mode correct per
      transport).
- [x] `GET /_qs/transparency` -> `ip_visible_to_peers:false` / `both_ends_hidden:true` over
      **Tor**; the inverse over a **web page**.
- [x] `GET /_qs/routes` -> lists active routes as `method`/`path`/`kind` **only** (no file
      targets, no redirect `Location`, no disk path); correct per transport.

## 4. Response headers & HTTP correctness

Inspect the raw headers on any file response (curl `-I`, or the webapp Backend inspector).

- [x] Present on every response: `Server`, **`Date`** (valid IMF-fixdate, e.g.
      `Sun, 06 Jul 2026 12:00:00 GMT`), `X-Content-Type-Options: nosniff`, `Cache-Control: no-cache`.
- [x] Present too: **`Referrer-Policy: no-referrer`**, **`X-Frame-Options: DENY`**,
      **`X-Robots-Tag: noindex, nofollow`**, **`Permissions-Policy: browsing-topics=()`**.
- [x] `OPTIONS /` -> `200` + `Allow: GET, HEAD, OPTIONS`.
- [x] `OPTIONS` on a path with a declared `POST` route -> `Allow` **includes `POST`**. Then
      the same path in another case (`OPTIONS /API/submit` for a `/api/submit` route) ->
      `Allow: GET, HEAD, OPTIONS` with **no** `POST`, and `POST /API/submit` is **not** the
      route (a `405`): routing is case-exact since 2026-09-25 (verified statically; this
      is its engine pass). `GET /_qs/info` still answers JSON; `GET /_QS/INFO` does not.
- [x] An unsupported method (e.g. `DELETE /somefile`) -> `405` + `Allow` header.
- [x] `HEAD` on a file -> headers only, **no body**.
- [x] **`HEAD` on a ROUTE** (fixed 2026-08-17; verified statically + golden-pinned, THIS is its
      engine pass): `HEAD /_qs/info` and `HEAD /api/hello` -> the **GET's** headers, the GET's
      `Content-Length`, `Content-Type: application/json`, and **no body** - never `text/html`
      and never the SPA's `index.html` (the pre-fix symptom; `qsRouteLookupKey` now maps HEAD
      onto the GET route). Check over **both** transports.
- [ ] **`HEAD` over Tor specifically** (`qsFsSendText`, fixed the same day): `HEAD /` on a folder
      share -> the listing's headers with its real `Content-Length` and **zero body bytes**
      (compare `curl -s ... | wc -c` for the GET against the `HEAD`). A body here would not
      desync anything (a Tor response closes its stream), so *measure the byte count*; do not
      just look for a working page.
- [x] **A declared `HEAD` route still wins:** add a `"method": "HEAD"` route beside a `GET` one
      on the same path -> `HEAD` runs the HEAD route, `GET` runs the GET route.
- [x] **`HEAD` on a `:param` route** (e.g. `HEAD /api/greet/world`) -> answered by the matching
      `GET` pattern: headers + `Content-Length`, no body, **not** the SPA fallback.
- [x] **The reserved namespaces are never served off disk** (`qsHttpReservedPath`, new
      2026-08-17): `GET /_qs/nope` and `HEAD /_qs/nope` -> **`404`**, not `index.html` at `200`;
      `/_edit/api/nope` likewise, and `GET /_QS/INFO` too (the guard folds case on purpose,
      2026-09-25). Then put a real folder named `_qs` (with a file in it) inside
      the shared folder -> it stays unreachable over HTTP on both transports. (An *unsupported
      method* on a real reserved path, e.g. `DELETE /_qs/info`, is still the route layer's
      `405` + `Allow` - unchanged.)
- [x] Video/audio scrub -> `206 Partial Content`; a multi-range request -> whole file.
- [x] A URL with `?dl=1` (any value; a bare `?dl` is not one) -> `Content-Disposition: attachment`.
- [x] A file named in another alphabet, with an accent or an emoji -> listed, opened and saved under
      its own name (`filename*`). Found broken by this pass and fixed the same day.
- [x] A subfolder's listing (`/<token>/docs/`), its "up" link, and `/<token>/docs` -> a redirect to
      the first. Found broken by reading (work plan nocloud #7) and fixed the same day.
- [ ] MIME spot-check: `.wasm`, `.mjs`, `.xml`, `.map`, `.webmanifest`, `.woff2` served with the
      right types. (Seen: `.webmanifest`, `.js`, `.html`, `.txt`, `.svg`.)
- [x] **Conditional GET (shared head builder, 2026-08-15):** a file response carries
      `ETag: W/"..."`; repeating the GET with that value in `If-None-Match` -> **`304`, empty
      body**; the same again with a `Range:` header -> the bytes (`200`/`206`), never a `304`.
      Check over **both** transports - since 2026-08-15 one shared helper (`qsHttpFileHead`)
      builds every file head for both, so a defect here would now be a shared one (verified
      statically + golden-pinned; this is its engine pass).
- [x] **A cheap modification date of a single file** (D-10): the engine has none that was found.
      `files(<a file>, "detailed")` and `files(<a pattern>, "detailed")` answer empty; only a
      folder's whole listing has dates. The `W/"size-seed-gen"` ETag stands as designed.

## 5. CORS preflight

- [x] `OPTIONS` to a **`cors: true`** route's path -> `Access-Control-Allow-Origin: *`,
      `Access-Control-Allow-Methods: ...`, `Access-Control-Allow-Headers: *`,
      `Access-Control-Max-Age: 600`.
- [x] `OPTIONS` to a **non-cors** path -> **no** `Access-Control-*` headers (only `Allow`).
- [ ] From a page on a *different* origin, a preflighted `fetch` (`PUT`, or `POST` with a custom
      header) to a `cors` route **succeeds** (the browser does not block it).

## 6. Editor login throttle (LAN editor enabled + SodiumXT present)

- [x] Editor **off by default**; `/_edit` -> `404` to a Tor/public visitor.
- [x] Several wrong passwords in a row -> `429` with a **`Retry-After:` header** whose seconds
      match the body message, and the required wait **grows** with each failure.
- [x] An honest user who waits out the window -> not stuck (a quiet streak is forgiven).
- [x] Editor writes cannot escape the shared folder (path confinement).

## 6a. Admin panel + upload/append/delete (editor ON, over a LAN web page)

- [ ] Footer **Admin** link over Tor / a static preview -> the honest "no editor here" card
      (the host answers `404` to the probe); over a LAN web page with the editor on -> the login.
- [ ] Sign in -> the dashboard; **Store/Gallery/Blog** tabs edit an item and **Save** -> the
      change is on disk (`store.json` etc. re-pretty-printed) and the matching public page shows it.
- [ ] **Add**, **Delete** (two-step), and **move up/down** all persist and re-order correctly.
- [ ] **Files** tab lists the folder; **upload a >256 KB file** -> it arrives whole via the
      `write` + `append` slice pair, lands in `assets/uploads/`, and the parent folder is created
      if absent; **Delete** removes one file (a folder is refused). (Seen as requests: `write` +
      `append` whole, folders made, delete, a folder refused; not through the panel.)
- [ ] A cover/media **Upload...** on a store item fills the path field; Save wires it to the product.
- [ ] Error edges: append to a path that is a **folder** -> `409`; an upload over **1 GiB** ->
      `413 "That upload is too large."`; a **hidden (dot) path** write -> `400`; a mid-session token
      expiry (`401`/`404`) -> the panel forces a **re-login** rather than erroring silently.
- [ ] Saving a product with an **empty/duplicate id** (or a post with an empty/duplicate slug) is
      **refused** in the UI; editing a blog post that has headings/lists/code keeps them intact.

## 7. Webapp demo (open the served `webapp/` folder in a browser)

- [ ] **Backend tab** -> live `/_qs/info`; the header inspector shows all **eight** headers
      (including the four privacy ones); `OPTIONS -> Allow`; the templated `/api/echo?msg=...` call.
- [ ] **About tab** -> "honest privacy model" populated from `/_qs/transparency`.
- [ ] **Admin link** in the footer routes to the admin panel (see section 6a).
- [ ] **The service worker registers ONLY in a secure context** (`webapp/sw.js:1-14` states the
      claim; the registration is gated on `window.isSecureContext` at `webapp/app.js:837-838`):
      (Seen at `127.0.0.1`, which a browser calls secure: registered and active.)
      Over a Tor **`.onion`** the About tab's service-worker row reads *registered + active
      (secure context)* and its chip goes live; over a plain **`http://` web page** it reads
      *unavailable here - needs a secure context* and `navigator.serviceWorker.register` is
      never reached. Only a browser can settle this one, which is why it is here.
- [ ] **The Theater's Range claim is true** (the page asserts it at `webapp/app.js:345-352`;
      the seek buttons and the `seeked` report are `:386-397`): click a chapter -> the status
      line says *Seeked to ...*, and the host's Activity log / dev-tools Network shows a
      **`206 Partial Content`** for `assets/film.webm` (or `.mp4`), **not** a fresh whole-file
      `200`. Scrub backwards too - a second `206` at a lower offset.
- [ ] **The Music deck streams the same way** (`webapp/app.js:400-451`): a track does **not**
      fetch until played (`preload="none"`), scrubbing issues `Range:` -> `206`, and each row's
      **get** link (`?dl=1`) arrives as a download with `Content-Disposition: attachment` -
      including the `.wav` interlude, which exercises a different MIME row.
- [ ] **SPA URLs are real URLs** (`history.pushState` in `go()`, `webapp/app.js:1422-1426`):
      moving between tabs changes the address bar with **no page load**; then **reload** on a
      deep tab and **paste that URL into a fresh window** -> the same view, because the host's
      SPA fallback answers the extensionless path with `index.html`; Back/Forward walk the
      history correctly. Over a web page the `/<token>/` prefix must survive every hop. Opening
      the folder over `file://` (no host at all) must take the documented full-navigation
      fallback rather than erroring.

## 8. Fail-closed extensions & clean shutdown

- [x] Without **SodiumXT** -> links, locked files, the folder editor and Private are off; the chip
      at the top says "SodiumXT is missing" and a line under the drop area says what to install.
      Code and Web page still work.
- [x] **No Tor running** -> choosing Private says so and what to start; nothing else is touched.
- [x] Without **TorrentXT** -> the window still builds, links work, the chip says "TorrentXT is
      missing", Code and Web page each say that they need it, the boot self-check SKIPs the session
      and is green, and there is no engine dialog.
- [ ] Quit via window close **and** via a standalone Cmd-Q -> `qsStop` runs (session stops, Tor
      and web listener torn down, temp `.enc` files deleted).

## 9. Links (version 2.0)

Two copies of the app on two computers, ideally on two networks, and the web folder on a real
site (`docs/building-a-standalone.md`, "The web version"). The ticks are of two copies on ONE
computer with `share.php` on PHP's own server.

- [x] Drop one file -> a link at once, a square for a phone's camera; **Copy link** puts it on the
      clipboard. Paste it into Receive in the other copy -> name and size, then **Download**.
- [x] Several files, a folder with folders in it, an empty file, names in other alphabets -> all of
      it arrives under its own names, byte for byte.
- [x] A name that is already there -> `name (2)`; nothing is overwritten.
- [x] With a passphrase -> the other side sees neither names nor sizes before it; a wrong one says so
      and downloads nothing.
- [x] Several people open one link -> each gets it, and the row counts them.
- [x] Break the connection in the middle -> both sides say so, and it carries on where it stopped.
- [x] No direct way (made here with the line `direct`, tab, `false` in the file the app keeps its
      settings in) -> up to 25 MB goes "through <the site>, in sealed pieces"; more than that is
      refused in words.
- [x] Stop on either side, the site gone and back -> the other side says what happened.
- [ ] **Two computers on two networks**, one of them a phone's hotspot. (2026-12-25, page to page
      on openxtalk.org, 3 MB, byte for byte: two tabs on one Windows computer directly, and that
      computer to a cloud machine through the site, that machine's network allowing no direct way.
      A direct way between two networks is still owed.)
- [x] **openxtalk.org/quickshare/ itself:** `share.php` opened in a browser says everything works
      (2026-12-25, Chrome on Windows; at first it stood at "Testing this server", because
      Cloudflare's Rocket Loader took its script).
- [ ] A computer that slept in the middle of a transfer.

## 10. The web version

The ticks are of Chromium on Linux, the phone being Chromium with an iPhone 13's screen and touch.

- [x] Open a link -> the page loads (a bar while it does), shows name and size; Download saves the
      file, several of them as one zip that opens.
- [x] Send from the page: choosing, dropping a folder, pasting a link.
- [x] Phone: the tabs, the keyboard, the sheets, light and dark.
- [x] Leaving in the middle of a transfer -> the browser asks first.
- [ ] Firefox and Safari on a computer.
- [ ] A real iPhone and a real Android phone: choosing photos, saving, the screen locking.
- [ ] A file bigger than the device's memory.

---

## Section tally

Fill this in **as you go**, one verdict per section. It exists because this file is the record
sheet for two runbook sittings that split it (in the suite runbook at the monorepo root,
`docs/OXT-PASS-RUNBOOK.md`: session S1's stretch row **S** takes the web-page half, session
S2's item **7** the Tor half), and a half-finished pass that reports only its failures
cannot be told apart from one that never reached those items at all. `PASS` = every item in the
section passed; `FAIL` = at least one did not (the failure itself goes in Results below);
`PARTIAL` = some items were not reached - say which; `SKIP` = the whole section was out of reach
(no Tor daemon, no second machine, SodiumXT absent).

```
0.  Build & smoke                    ____      4.  Response headers & HTTP    ____
1.  Custom routes - functional       ____      5.  CORS preflight             ____
1a. :param routes                    ____      6.  Editor login throttle      ____
2.  Custom routes - security         ____      6a. Admin panel + upload       ____
3.  Observability endpoints          ____      7.  Webapp demo                ____
9.  Links                            ____      8.  Fail-closed + shutdown     ____
                                               10. The web version            ____
transport: web page ____ / Tor ____            date ________  engine ____________
```

**2026-12-24, OXT-Beyond 0.2.9, Linux x86_64, web page:** 0 PARTIAL (the paste-again flow not
walked); 1, 1a PASS; 2 PARTIAL (a broken file, no JSON library, two shares at once not walked);
3 PASS; 4 PARTIAL (HEAD over Tor, the rest of the MIME types); 5 PARTIAL (no page on another
origin); 6 PASS; 6a PARTIAL (the requests, not the panel); 7 PARTIAL (every page opens, a deep
link's address follows, a range answers `206`, the service worker registers at `127.0.0.1`); 8
PARTIAL (no Cmd-Q); 9 and 10 as ticked. Tor: SKIP for this sheet (a 24 MB file went over a Tor
network of its own that day).

## Results

Bring back a line per failed/surprising item. Format that travels well:

```
4. Date header: PASS
5. CORS preflight non-cors path: FAIL - Access-Control-Allow-Headers still present
```
