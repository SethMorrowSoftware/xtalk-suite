No Cloud Quick Share, web version @VERSION@

To put it on a web site: copy this whole folder there, for example to
https://openxtalk.org/quickshare/ , and open that address. The site needs https
and PHP 7 or newer, which any ordinary shared hosting has. There is no database
and nothing to set up.

To see whether the site can run it, open share.php in a browser. It tests itself
and says what is wrong when something is.

  index.html, page.js   the page
  share.php             where the two ends of a link find each other. It keeps its
                        notes in a folder it makes, nocloud-rooms, and clears them
                        away when they are over. The limits for files that go
                        through this site are at its top (25 MB for one file)
  engine.*              the engine the app runs on, OXT-Beyond's for web pages
  app.bin               the app
  .htaccess             lets browsers keep the big files. Not needed: take it away
                        if the site answers with an error 500

The desktop app makes links to https://openxtalk.org/quickshare/ unless it is told
another address: Settings, "The site your links are on". Links that are made on
the page itself lead back to wherever the page is.

A newer version goes over the old one: copy all the files again.

The app is MIT-licensed: https://github.com/SethMorrowSoftware/xtalk-suite
(nocloud). The engine is OXT-Beyond's, under the GNU General Public License
version 3, and its source is at
https://github.com/SethMorrowSoftware/OpenXTalk-Beyond . The extensions SodiumXT,
DataChannelXT and BarcodeXT are part of it, and so are the fonts, Arimo and Droid
Sans, which are under the SIL Open Font License 1.1.
