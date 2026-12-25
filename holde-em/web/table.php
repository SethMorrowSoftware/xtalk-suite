<?php
/*
 * table.php - the meeting point for holde-em's web tables.
 *
 * Copy this one file into a folder of a web site that runs PHP 7 or newer (any
 * ordinary shared hosting does), and open it in a browser: the page it shows
 * says whether everything works. It needs no database and no set-up. It keeps
 * its tables in a folder it makes beside itself, holdem-tables, and clears them
 * away when they are over.
 *
 * WHAT IT DOES. A page in a browser cannot be called up by another computer, so
 * the players of a table leave each other messages here: first what two of them
 * need to connect directly, and, where a network does not allow that, the
 * game's own messages. It is a post office. It knows nothing about poker: the
 * cards are dealt, sealed and checked by the players' own copies of the game,
 * every message of the game is signed by whoever sent it, and a player's cards
 * are sealed to that player before they come here.
 *
 * THE REQUEST is an ordinary form with one field, m, which is the text below in
 * base64url (A-Z a-z 0-9 - _). It is wrapped like that because the filters many
 * hosts put in front of PHP turn away a form with bare tabs and line ends in it.
 *
 *     HE1 <tab> op <tab> room <tab> me <tab> secret <tab> epoch <tab> after <tab> sent
 *     to <tab> message
 *     ...
 *
 *   op      "host" (whoever opened the table), "join" (anybody else) or "bye"
 *   room    64 hex characters: the table's name here. It is a hash of the
 *           invite's code, so nobody without the invite can name it
 *   me      16 hex characters, this player's address in the room; the host's is
 *           always "host"
 *   secret  32 hex characters or more, made up by the sender. The first one an
 *           address comes with is the one it has to come with from then on, so
 *           nobody can speak for anybody else
 *   epoch, after   the room and the number of the last message that arrived, as
 *           the last answer gave them ("0" at first): messages up to it are
 *           thrown away here
 *   sent    how many messages this address had sent before the ones below. A
 *           request that is repeated, because its answer was lost, therefore
 *           delivers nothing twice
 *
 * THE ANSWER:
 *
 *     ok <tab> epoch <tab> last <tab> more
 *     number <tab> from <tab> message
 *     ...
 *
 *   or "no <tab> reason": "none" (no such table: not opened yet, or long gone),
 *   "over" (its host closed it), "taken", "full", "busy", or "bad" and what was
 *   wrong with the request.
 *
 * Players write to the host, and the host to anybody, because that is how the
 * game's own messages go. A message is printable ASCII and tabs.
 *
 * MIT licence, as the rest of holde-em.
 */

const HE_VERSION = '1';
const HE_FOLDER = 'holdem-tables';  // beside this file
const HE_IDLE = 900;                // a table whose host is silent this long is over (seconds)
const HE_MAX_ROOMS = 400;           // tables open at one time
const HE_MAX_ROOMS_EACH = 12;       // ... from one internet address
const HE_MAX_MEMBERS = 24;          // addresses in a room
const HE_MAX_BODY = 400000;         // bytes in one request
const HE_MAX_LINES = 600;           // messages in one request
const HE_MAX_MESSAGE = 64000;       // bytes in one message
const HE_MAX_QUEUE = 600000;        // bytes waiting for one player
const HE_MAX_ANSWER = 250000;       // bytes in one answer; the rest waits for the next

// Every file kept starts with this, so that a server that hands the folder out
// after all (one that does not read .htaccess) runs it and sends nothing.
const HE_GUARD = "<?php exit; ?>\n";

ini_set('display_errors', '0');
header('Cache-Control: no-store');
header('X-LiteSpeed-Cache-Control: no-cache');
header('X-Content-Type-Options: nosniff');
header('Referrer-Policy: no-referrer');

if (isset($_SERVER['REQUEST_METHOD']) && $_SERVER['REQUEST_METHOD'] === 'POST') {
    header('Content-Type: text/plain; charset=utf-8');
    echo he_answer();
    exit;
}
he_page();
exit;

// ---------------------------------------------------------------------------
// the post office

function he_answer()
{
    $form = isset($_POST['m']) && is_string($_POST['m']) ? $_POST['m'] : '';
    if ($form === '') {
        return "no\tbad\tan empty request";
    }
    if (strlen($form) > HE_MAX_BODY * 4 / 3 + 4) {
        return "no\tbad\ttoo much in one request";
    }
    $body = base64_decode(strtr($form, '-_', '+/'), true);
    if ($body === false || $body === '') {
        return "no\tbad\tnot base64url";
    }
    $lines = explode("\n", str_replace("\r", '', $body));
    $head = explode("\t", array_shift($lines));
    if (count($head) !== 8 || $head[0] !== 'HE1') {
        return "no\tbad\tnot a request of this version";
    }
    list(, $op, $room, $me, $secret, $epoch, $after, $sent) = $head;
    if ($op !== 'host' && $op !== 'join' && $op !== 'bye') {
        return "no\tbad\top";
    }
    if (!preg_match('/^[0-9a-f]{64}$/D', $room)) {
        return "no\tbad\troom";
    }
    if (!preg_match('/^([0-9a-f]{16}|host)$/D', $me) || ($op === 'host') !== ($me === 'host') && $op !== 'bye') {
        return "no\tbad\taddress";
    }
    if (!preg_match('/^[0-9a-f]{32,128}$/D', $secret)) {
        return "no\tbad\tsecret";
    }
    if (!preg_match('/^[0-9a-f]{1,32}$/D', $epoch) || !preg_match('/^[0-9]{1,12}$/D', $after)
        || !preg_match('/^[0-9]{1,12}$/D', $sent)) {
        return "no\tbad\tnumbers";
    }
    if (count($lines) > HE_MAX_LINES) {
        return "no\tbad\ttoo many messages";
    }
    $out = array();
    foreach ($lines as $line) {
        if ($line === '') {
            continue;
        }
        $cut = strpos($line, "\t");
        if ($cut === false) {
            return "no\tbad\ta message with no address";
        }
        $to = substr($line, 0, $cut);
        $text = (string) substr($line, $cut + 1);
        if (!preg_match('/^([0-9a-f]{16}|host)$/D', $to) || ($me === 'host') === ($to === 'host')) {
            return "no\tbad\ta message to nobody";
        }
        if (strlen($text) > HE_MAX_MESSAGE || !preg_match('/^[\x20-\x7e\t]*$/D', $text)) {
            return "no\tbad\ta message";
        }
        $out[] = array($to, $text);
    }

    $dir = he_folder();
    if ($dir === '') {
        return "no\tbad\tthe folder for the tables cannot be written";
    }
    // the file's name is not the room's: a listing of the folder names no room
    $path = $dir . '/t' . hash('sha256', 'holdem-room|' . $room) . '.php';
    $now = time();
    if (!is_file($path)) {
        if ($op === 'bye') {
            return "ok\t0\t0\t0";
        }
        if ($op === 'join') {
            return "no\tnone";
        }
        $why = he_room_for($dir, $now);
        if ($why !== '') {
            return "no\t" . $why;
        }
    }
    $file = @fopen($path, 'c+');
    if ($file === false) {
        return "no\tbad\tthe folder for the tables cannot be written";
    }
    if (!flock($file, LOCK_EX)) {
        fclose($file);
        return "no\tbusy";
    }
    $table = he_read($file);
    if ($table !== null && $table['seen'] < $now - HE_IDLE && $op !== 'host') {
        $table = null;
    }
    $was = $table;
    $reply = he_serve($table, $op, $me, $secret, $epoch, (int) $after, (int) $sent, $out, $now);
    if ($table === null) {
        ftruncate($file, 0);
        @unlink($path);
    } elseif ($table !== $was) {
        he_write($file, $table);
    }
    flock($file, LOCK_UN);
    fclose($file);
    return $reply;
}

/* One request against one table, which is null when there is none (and is set to
 * null when it is over). Nothing here reads a clock or a file. */
function he_serve(&$table, $op, $me, $secret, $epoch, $after, $sent, $out, $now)
{
    $key = hash('sha256', $secret);
    if (!empty($table['over'])) {
        return $op === 'bye' ? "ok\t0\t0\t0" : "no\tover";
    }
    if ($table === null) {
        if ($op !== 'host') {
            return $op === 'bye' ? "ok\t0\t0\t0" : "no\tnone";
        }
        $table = array(
            'epoch' => bin2hex(random_bytes(6)), 'seen' => $now, 'last' => 0, 'who' => he_caller(), 'm' => array()
        );
    }
    if (isset($table['m'][$me])) {
        if (!hash_equals($table['m'][$me]['key'], $key)) {
            return "no\ttaken";
        }
    } elseif ($op === 'bye') {
        return "ok\t0\t0\t0";
    } else {
        // places nobody has used for a while are free again
        foreach ($table['m'] as $id => $m) {
            if ($m['seen'] < $now - HE_IDLE) {
                unset($table['m'][$id]);
            }
        }
        if (count($table['m']) >= HE_MAX_MEMBERS) {
            return "no\tfull";
        }
        $table['m'][$me] = array('key' => $key, 'seen' => $now, 'sent' => $sent, 'q' => array());
    }
    if ($op === 'bye') {
        if ($me === 'host') {
            // nothing is kept but that it was closed, for the players who ask
            // next; it goes when its time is up, as an idle table does
            $table['over'] = 1;
            $table['m'] = array();
            $table['seen'] = $now;
        } else {
            unset($table['m'][$me]);
        }
        return "ok\t0\t0\t0";
    }
    // a table is written to disk only when something changed, so who was here is
    // noted to the nearest few seconds
    if ($table['m'][$me]['seen'] < $now - 10) {
        $table['m'][$me]['seen'] = $now;
    }
    if ($me === 'host' && $table['seen'] < $now - 10) {
        $table['seen'] = $now;
    }

    // what the sender has already had
    if ($epoch !== $table['epoch']) {
        $after = 0;
    }
    $q = $table['m'][$me]['q'];
    while ($q && $q[0][0] <= $after) {
        array_shift($q);
    }
    if (count($q) !== count($table['m'][$me]['q'])) {
        $table['m'][$me]['q'] = $q;
    }

    // what the sender brings, less what a repeated request brought before
    $n = $sent;
    foreach ($out as $one) {
        $n++;
        if ($n <= $table['m'][$me]['sent']) {
            continue;
        }
        $table['m'][$me]['sent'] = $n;
        $to = $one[0];
        if (!isset($table['m'][$to])) {
            continue;
        }
        $table['last']++;
        $table['m'][$to]['q'][] = array($table['last'], $me, $one[1]);
        he_trim($table['m'][$to]['q']);
    }

    // and what is waiting
    $lines = '';
    $last = $epoch === $table['epoch'] ? $after : 0;
    $more = 0;
    foreach ($q as $one) {
        if ($lines !== '' && strlen($lines) + strlen($one[2]) > HE_MAX_ANSWER) {
            $more = 1;
            break;
        }
        $lines .= "\n" . $one[0] . "\t" . $one[1] . "\t" . $one[2];
        $last = $one[0];
    }
    return "ok\t" . $table['epoch'] . "\t" . $last . "\t" . $more . $lines;
}

/* A player who stopped collecting keeps only the newest messages. The game asks
 * its host for whatever it missed. */
function he_trim(&$q)
{
    $size = 0;
    foreach ($q as $one) {
        $size += strlen($one[2]) + 40;
    }
    while ($size > HE_MAX_QUEUE && count($q) > 1) {
        $size -= strlen($q[0][2]) + 40;
        array_shift($q);
    }
}

function he_read($file)
{
    rewind($file);
    $text = stream_get_contents($file);
    if ($text === false || strncmp($text, HE_GUARD, strlen(HE_GUARD)) !== 0) {
        return null;
    }
    $table = json_decode(substr($text, strlen(HE_GUARD)), true);
    if (!is_array($table) || !isset($table['epoch'], $table['seen'], $table['last'], $table['m'], $table['who'])) {
        return null;
    }
    return $table;
}

function he_write($file, $table)
{
    $text = HE_GUARD . json_encode($table);
    rewind($file);
    ftruncate($file, 0);
    fwrite($file, $text);
    fflush($file);
}

/* The folder the tables are kept in, made on first use; '' when it cannot be. */
function he_folder()
{
    $dir = __DIR__ . '/' . HE_FOLDER;
    if (!is_dir($dir)) {
        @mkdir($dir, 0700);
        if (!is_dir($dir)) {
            return '';
        }
    }
    if (!is_file($dir . '/.htaccess')) {
        @file_put_contents($dir . '/.htaccess',
            "<IfModule mod_authz_core.c>\nRequire all denied\n</IfModule>\n"
            . "<IfModule !mod_authz_core.c>\nDeny from all\n</IfModule>\n");
        @file_put_contents($dir . '/index.html', '');
    }
    return is_writable($dir) ? $dir : '';
}

/* Who is asking, as a number that says nothing outside this folder: it only
 * counts how many tables one address has open. */
function he_caller()
{
    $dir = he_folder();
    $salt = $dir === '' ? '' : (string) @file_get_contents($dir . '/salt.php');
    if ($salt === '') {
        $salt = HE_GUARD . bin2hex(random_bytes(16));
        @file_put_contents($dir . '/salt.php', $salt, LOCK_EX);
    }
    $ip = isset($_SERVER['REMOTE_ADDR']) ? $_SERVER['REMOTE_ADDR'] : '';
    return substr(hash_hmac('sha256', $ip, $salt), 0, 16);
}

/* Before a new table: clear away the old ones, and refuse when there are too
 * many. '' means there is room. */
function he_room_for($dir, $now)
{
    $all = glob($dir . '/t*.php');
    if ($all === false) {
        $all = array();
    }
    $open = 0;
    $mine = 0;
    $who = he_caller();
    foreach ($all as $path) {
        $file = @fopen($path, 'r+');
        if ($file === false) {
            continue;
        }
        if (!flock($file, LOCK_EX | LOCK_NB)) {
            fclose($file);
            $open++;
            continue;
        }
        $table = he_read($file);
        if ($table === null || $table['seen'] < $now - HE_IDLE) {
            @unlink($path);
        } else {
            $open++;
            if ($table['who'] === $who && empty($table['over'])) {
                $mine++;
            }
        }
        flock($file, LOCK_UN);
        fclose($file);
    }
    return ($open >= HE_MAX_ROOMS || $mine >= HE_MAX_ROOMS_EACH) ? 'busy' : '';
}

// ---------------------------------------------------------------------------
// the page a person sees

function he_page()
{
    $dir = he_folder();
    $https = (!empty($_SERVER['HTTPS']) && strtolower($_SERVER['HTTPS']) !== 'off')
        || (isset($_SERVER['HTTP_X_FORWARDED_PROTO']) && $_SERVER['HTTP_X_FORWARDED_PROTO'] === 'https')
        || (isset($_SERVER['SERVER_PORT']) && $_SERVER['SERVER_PORT'] === '443');
    $facts = array(
        'version' => HE_VERSION, 'php' => PHP_VERSION, 'phpOk' => PHP_VERSION_ID >= 70000,
        'https' => $https, 'folder' => $dir !== ''
    );
    header('Content-Type: text/html; charset=utf-8');
    header("Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    ?><!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<title>Hold'em tables: test page</title>
<style>
  body { margin: 0; background: #11161b; color: #eef2f5; font: 17px/1.5 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }
  main { max-width: 36rem; margin: 0 auto; padding: 3rem 1.25rem; }
  h1 { font-size: 1.6rem; line-height: 1.25; margin: 0 0 .5rem; }
  p { margin: 0 0 1.25rem; color: #b7c2cb; }
  ul { list-style: none; margin: 0 0 1.5rem; padding: 0; }
  li { padding: .6rem 0; border-top: 1px solid #2a343d; }
  li b { display: inline-block; min-width: 3.2rem; color: #77d391; }
  li.bad b { color: #ff9a8d; }
  li.wait b { color: #93a1ad; }
  li small { display: block; padding-left: 3.45rem; color: #b7c2cb; font-size: .9rem; }
  pre { margin: 0 0 1rem; padding: .8rem 1rem; background: #0b0f13; border: 1px solid #2a343d; border-radius: 8px; white-space: pre-wrap; overflow-wrap: anywhere; font-size: .9rem; }
  button { font: inherit; font-weight: 600; color: #fff; background: #23875a; border: 0; border-radius: 8px; padding: .55rem 1.1rem; cursor: pointer; }
  button:focus-visible { outline: 3px solid #f0be55; outline-offset: 2px; }
</style>
</head>
<body>
<main>
<h1 id="title">Testing this server&hellip;</h1>
<p id="say">This takes a few seconds.</p>
<ul id="list"></ul>
<div id="report" hidden>
<p>Copy this line and send it back:</p>
<pre id="line"></pre>
<button id="copy" type="button">Copy</button>
</div>
<noscript><p>This page needs JavaScript to test the server.</p></noscript>
</main>
<script data-cfasync="false">
// (the attribute: behind Cloudflare, its Rocket Loader would take this script and never run it)
(function () {
  var F = <?php echo json_encode($facts, JSON_HEX_TAG | JSON_HEX_AMP | JSON_HEX_APOS | JSON_HEX_QUOT); ?>;
  var bad = 0;
  function el(id) { return document.getElementById(id); }
  function row(ok, text, help) {
    var li = document.createElement('li'), b = document.createElement('b');
    b.textContent = ok ? 'OK' : 'Fix'; li.className = ok ? '' : 'bad';
    li.appendChild(b); li.appendChild(document.createTextNode(' ' + text));
    if (!ok) { bad++; if (help) { var s = document.createElement('small'); s.textContent = help; li.appendChild(s); } }
    el('list').appendChild(li);
  }
  function hex(n) {
    var a = new Uint8Array(n), s = ''; crypto.getRandomValues(a);
    for (var i = 0; i < n; i++) s += (a[i] + 256).toString(16).slice(1);
    return s;
  }
  function post(head, lines) {
    var text = ['HE1'].concat(head).join('\t') + (lines || []).map(function (l) { return '\n' + l; }).join('');
    return fetch(location.pathname, { method: 'POST', cache: 'no-store',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: 'm=' + btoa(text).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '') })
      .then(function (r) { return r.text().then(function (t) {
        if (!r.ok) throw new Error('the server answered ' + r.status);
        return t.split('\n').map(function (l) { return l.split('\t'); }); }); });
  }
  function want(ok, what) { if (!ok) throw new Error(what); }
  function round() {
    // a table of its own: opened, joined, a message each way, the same request
    // sent twice, a stranger refused, and the table closed again
    var room = hex(32), me = hex(8), hs = hex(16), ms = hex(16), wire = 'w\t' + hex(400), ep;
    return post(['join', room, me, ms, '0', '0', '0']).then(function (a) {
      want(a[0][0] === 'no' && a[0][1] === 'none', 'a table that is not open was found');
      return post(['host', room, 'host', hs, '0', '0', '0']);
    }).then(function (a) {
      want(a[0][0] === 'ok', 'a table could not be opened (' + a[0].slice(1).join(' ') + ')');
      return post(['join', room, me, ms, '0', '0', '0'], ['host\thello']);
    }).then(function (a) {
      want(a[0][0] === 'ok', 'the table could not be joined'); ep = a[0][1];
      return post(['join', room, me, ms, ep, '0', '0'], ['host\thello']);
    }).then(function () {
      return post(['host', room, 'host', hs, '0', '0', '0'], [me + '\t' + wire]);
    }).then(function (a) {
      want(a.length === 2 && a[1][1] === me && a[1][2] === 'hello', 'a message to the host did not arrive as it was sent');
      return post(['join', room, me, ms, ep, '0', '1']);
    }).then(function (a) {
      want(a.length === 2 && a[1].slice(2).join('\t') === wire, 'a message from the host did not arrive as it was sent');
      return post(['join', room, me, hex(16), ep, '0', '1']);
    }).then(function (a) {
      want(a[0][0] === 'no' && a[0][1] === 'taken', 'a stranger could speak for a player');
      return post(['bye', room, 'host', hs, '0', '0', '0']);
    });
  }
  function times(n, list) {
    if (!n) return Promise.resolve(list);
    var room = hex(32), hs = hex(16), t = performance.now();
    return post(['host', room, 'host', hs, '0', '0', '0']).then(function (a) {
      want(a[0][0] === 'ok', 'a table could not be opened (' + a[0].slice(1).join(' ') + ')');
      list.push(performance.now() - t);
      return post(['bye', room, 'host', hs, '0', '0', '0']);
    }).then(function () { return times(n - 1, list); });
  }
  function done(note) {
    el('title').textContent = bad ? 'Not ready yet' : 'Everything works';
    el('say').textContent = bad ? 'The lines marked Fix say what is missing.' : 'This server can bring the players of a table together.';
    el('line').textContent = "Hold'em tables " + F.version + ', PHP ' + F.php + ', HTTPS ' + (F.https ? 'yes' : 'no')
      + ', folder ' + (F.folder ? 'yes' : 'no') + ', ' + note;
    el('report').hidden = false;
    el('copy').onclick = function () {
      var b = this;
      function said() { b.textContent = 'Copied'; }
      if (navigator.clipboard) navigator.clipboard.writeText(el('line').textContent).then(said, pick); else pick();
      function pick() { var r = document.createRange(); r.selectNodeContents(el('line')); var s = getSelection(); s.removeAllRanges(); s.addRange(r); }
    };
  }
  row(F.phpOk, 'PHP ' + F.php, 'Choose PHP 7.4 or newer for this site (in cPanel: MultiPHP Manager).');
  row(F.https, 'The address starts with https', 'Open this page with https:// in front. If that fails, turn on a certificate for the site (in cPanel: SSL/TLS Status).');
  row(F.folder, 'It can keep its tables', 'This script could not make the folder holdem-tables beside itself. In cPanel\'s File Manager, make a folder with that name here and give it permissions 755.');
  if (!F.phpOk || !F.folder) { done('not tested'); return; }
  round().then(function () {
    row(true, 'Players can reach each other through it');
    return times(8, []);
  }).then(function (list) {
    list.sort(function (a, b) { return a - b; });
    var mid = Math.round(list[4]), top = Math.round(list[7]);
    row(mid < 1500, 'It answers in ' + mid + ' ms (the slowest took ' + top + ' ms)', 'That is slow for a game. Try again at another time of day.');
    done('messages yes, ' + mid + ' ms typical, ' + top + ' ms slowest');
  }).catch(function (e) {
    row(false, 'Players cannot reach each other through it yet', String(e.message || e));
    done('messages no (' + String(e.message || e) + ')');
  });
})();
</script>
</body>
</html>
<?php
}
