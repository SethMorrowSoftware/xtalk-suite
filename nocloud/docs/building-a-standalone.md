# Building a standalone app

No Cloud Quick Share is a single stack script, and it is **standalone-ready**: the UI
self-builds on every launch (nothing needs to persist in the stackfile), every handler
declares its variables (strict / `explicitVariables`-clean), and quitting is caught by
`shutdownRequest`, so a packaged `.exe` / `.app` / Linux binary shuts its session down
cleanly even on Cmd-Q or a Dock quit.

## Before you package

Confirm it runs from source first (the Quick start in `../README.md`): create a one-card
mainstack, paste `../src/nocloudquickshare.livecodescript` into its **stack script**,
compile, then close and reopen the window. If it builds its UI and logs "ready", you are
ready to package.

## In the standalone builder

On OXT-Beyond 0.2.9 and newer all of these are built in and only want ticking. Every one is
optional to the app: it looks for each at the start, names what is missing, and the rest works.

1. **SodiumXT** (`org.openxtalk.library.sodium`): links, passphrases, the Private way, the
   folder editor's password. Leave it out and only unlocked codes and web pages are left.
2. **DataChannelXT** (`org.openxtalk.library.datachannel`): the direct way of a link. Without
   it a link moves only small files, through the site.
3. **TorrentXT** (`org.openxtalk.library.torrent`): the Code and Web page ways.
4. **BarcodeXT** (`org.openxtalk.library.barcodext`): the square for a phone's camera.
5. **The Internet library (libURL):** links talk to their site through it. The web page's
   look at the public address uses it too.
6. **The JSON Library**, if a shared folder should be able to bring its own routes in a
   `.qsroutes.json` (see `user-routes.md`). (`JSONToArray` works in the IDE without this, but a
   standalone needs the library ticked in Inclusions.)
7. **Nothing else.** OnionXT is not in the builder: the script carries it. At run time the
   Private way needs SodiumXT and a **local Tor** on the user's machine (system tor on
   `127.0.0.1:9051`, or Tor Browser on `9151`). The sample site in `../webapp/` is *content
   the user serves*, not something the standalone must bundle.

## Runtime facts to know

- **Received files land in `Documents/No Cloud Quick Share`** on every platform (made on
  first use), or in the folder chosen in the settings. Nothing there is ever overwritten: a
  second `photo.jpg` becomes `photo (2).jpg`.
- **What the app remembers** (the settings, not the files) is one small text file in the
  user's preferences folder.
- **The release version** is the constant `kQsAppVersion` (`2.0.0`). It is in the help and
  settings, the startup log line, the `version` field of `/_qs/info` and the name the web
  version is built under. Bump it when you cut a release.
- **The window's version** is a separate constant, `kQsUiVersion`. A saved stack rebuilds its
  window when it differs; a fresh standalone always builds clean, so it matters only when you
  change the layout.
- **The Web page way opens a router port** via UPnP / NAT-PMP (through TorrentXT) and looks up
  the public IP; where the router will not cooperate, the local-network link still works and
  the app explains the state.

## The web version

The page behind the links is this same stack, saved for the web, in a folder of its own.

1. In OXT-Beyond 0.2.9 or newer, with the app's saved stack open, `start using` the stack
   script [`web/build-web.livecodescript`](../web/build-web.livecodescript) and say in the
   message box: `nocloudWebBuild "/some/empty/folder"`.
2. In a terminal: `python3 web/make-site.py /some/empty/folder /where/the/site/goes`
   (`--zip FILE` packs it as well). That puts the page, `share.php` and the built app together
   and packs the engine, so a visitor loads about 13 MB once.
3. Copy that folder to the site, for example to `https://openxtalk.org/quickshare/`. It needs
   https (a browser gives a page its connections and its encryption only there) and PHP 7 or
   newer. There is no database, and nothing to set up.
4. Open `share.php` there in a browser. It tests itself and says what is wrong if something is.

The desktop app makes links to `kQlHome`, `https://openxtalk.org/quickshare/`. A person can
change that in the settings; for a site of your own, change the constant before you build.
Links made on the page itself lead back to wherever the page is.

**The limits are at the top of `share.php`:** what may pass through the site when two networks
allow no direct way (25 MB a file, 250 MB a day from one address; `0` turns it off), and how
many links may be open at once (500). Everything it keeps is in `nocloud-rooms` beside it, and
goes away by itself.

**What the page can and cannot do.** It sends and receives links, with everything links do:
several files, folders, passphrases, the camera's square. It has no codes, no Tor and no web
page of its own, because a browser allows none of them. Several files arrive as one zip. A big
transfer is written to the browser's own storage as it comes, where the browser has any
(otherwise it is kept in memory), so the room on the device is the limit. The page asks the
phone to stay awake while something moves. One that is put away anyway stops the page, and the
transfer carries on when it is opened again.

## Per-platform notes

- The app has no native code of its own; the standalone builder bundles the prebuilt
  extensions above for the target platforms you select.
- Tor is a runtime dependency on the user's machine, not something you bundle.
- Test each packaged target with at least a Link in both directions (to a browser and back),
  a Code, a passphrase, and a Private share with Tor running.
