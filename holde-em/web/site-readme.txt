Texas Hold'em, web version @VERSION@

To put it on a web site: copy this whole folder there, for example to
https://openxtalk.org/holdem/ , and open that address. The site needs https and
PHP 7 or newer, which any ordinary shared hosting has. There is no database and
nothing to set up.

To see whether the site can run it, open table.php in a browser. It tests itself
and says what is wrong when something is.

  index.html         the page the game is played on
  table.php          where the players of a table find each other. It keeps its
                     tables in a folder it makes, holdem-tables, and clears them
                     away when they are over
  holdem-engine.*    the engine the game runs on, OXT-Beyond's for web pages
  holdem-game.bin    the game
  .htaccess          lets browsers keep the big files. Not needed: take it away if
                     the site answers with an error 500

A newer version goes over the old one: copy all the files again.

The game is MIT-licensed: https://github.com/SethMorrowSoftware/xtalk-suite
(holde-em). Its cards' and sounds' licences are named there. The engine is
OXT-Beyond's, under the GNU General Public License version 3, and its source is
at https://github.com/SethMorrowSoftware/OpenXTalk-Beyond . The extensions
SodiumXT and DataChannelXT are part of it, and so are the fonts, Arimo and Droid
Sans, which are under the SIL Open Font License 1.1.
