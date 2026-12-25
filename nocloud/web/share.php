<?php
/*
 * share.php - the meeting point for No Cloud Quick Share's links.
 *
 * Copy this one file into a folder of a web site that runs PHP 7 or newer (any
 * ordinary shared hosting does), and open it in a browser: the page it shows
 * says whether everything works. It needs no database and no set-up. It keeps
 * what it needs in a folder it makes beside itself, nocloud-rooms, and clears
 * it away again.
 *
 * WHAT IT DOES. The two ends of a link cannot find each other by themselves, so
 * they leave each other notes here: what each needs to connect to the other
 * directly. The file then goes straight from one computer to the other and
 * never comes here. Only where two networks allow no direct connection, a small
 * file may pass through this folder in pieces, each deleted as it is collected
 * (NQ_RELAY_MB below; 0 turns that off).
 *
 * WHAT IT CAN SEE. Nothing of the files, nor their names. Every note and every
 * piece is sealed by the sender's own copy of the app with a key made from the
 * part of the link after the "#", which a browser never sends to a server. This
 * script sees that two addresses are talking, when, and about how much.
 *
 * THE REQUEST is an ordinary form with one field, m, which is the text below in
 * base64url (A-Z a-z 0-9 - _). It is wrapped like that because the filters many
 * hosts put in front of PHP turn away a form with bare tabs and line ends in it.
 * One request can speak for several links at once.
 *
 *     NQ1
 *     = <tab> op <tab> room <tab> me <tab> secret <tab> epoch <tab> after <tab> sent
 *     > <tab> to <tab> note
 *     > ...
 *     = ...
 *
 *   op      "host" (the sender), "join" (a recipient) or "bye"
 *   room    64 hex characters, a hash of the link's secret: nobody without the
 *           link can name it, and the name does not give the link away
 *   me      16 hex characters, this copy's address in the room; the sender's is
 *           always "host"
 *   secret  32 hex characters or more, made up by the caller. The first one an
 *           address comes with is the one it has to come with from then on, so
 *           nobody can speak for anybody else
 *   epoch, after   the room and the number of the last note that arrived, as the
 *           last answer gave them ("0" at first): notes up to it are thrown away
 *   sent    how many notes this address had sent before the ones below. A
 *           request that is repeated, because its answer was lost, therefore
 *           delivers nothing twice
 *
 * THE ANSWER:
 *
 *     ok <tab> NQ1 <tab> the most a relayed file may have, in bytes
 *     = <tab> room <tab> ok <tab> epoch <tab> last <tab> more <tab> quiet
 *     < <tab> number <tab> from <tab> note
 *     = <tab> room <tab> no <tab> reason
 *
 *   quiet is how many seconds ago the sender was last here. A reason is "none"
 *   (no such link: not open yet, or long gone), "over" (its sender stopped it),
 *   "taken", "full" or "busy". "no <tab> bad <tab> why" alone is the answer to a
 *   request that is not one.
 *
 * A PIECE of a relayed file has a request of its own:
 *
 *     NQ1 <tab> put <tab> room <tab> host <tab> secret <tab> to <tab> n
 *         with the piece as the form's file, f. Answer: ok <tab> how many wait,
 *         or no <tab> "wait" (enough are waiting), "off", "spent", "busy", ...
 *     NQ1 <tab> get <tab> room <tab> me <tab> secret <tab> n
 *         answer: "NQ1D" and the piece, or ok <tab> wait. Asking for n throws
 *         away the pieces before it.
 *
 * MIT licence, as the rest of No Cloud Quick Share.
 */

const NQ_VERSION = '1';
const NQ_FOLDER = 'nocloud-rooms';  // beside this file

// The relay, for two networks that allow no direct connection. All of it is
// traffic and disk space of THIS server, so the numbers are small on purpose.
const NQ_MB = 1000000;              // as the app counts them
const NQ_RELAY_MB = 25;             // the biggest file that may pass through here; 0: none
const NQ_RELAY_ROOM_MB = 100;       // ... and all that may pass for one link
const NQ_RELAY_DAY_MB = 250;        // ... and from one internet address in a day
const NQ_RELAY_DISK_MB = 200;       // pieces lying here at one time, all links together

const NQ_IDLE = 900;                // a link whose sender is silent this long is gone (seconds)
const NQ_MAX_ROOMS = 500;           // links open at one time
const NQ_MAX_ROOMS_EACH = 20;       // ... from one internet address. Behind a proxy that hides
                                    // the visitors' own addresses (this, and the day's MB)
                                    // counts for all of them together: make both bigger there
const NQ_MAX_MEMBERS = 24;          // addresses in a room
const NQ_MAX_SECTIONS = 24;         // links in one request
const NQ_MAX_BODY = 120000;         // bytes in one request (many hosts refuse a longer form)
const NQ_MAX_LINES = 400;           // notes in one request
const NQ_MAX_NOTE = 64000;          // bytes in one note
const NQ_MAX_QUEUE = 300000;        // bytes waiting for one address
const NQ_MAX_ANSWER = 200000;       // bytes in one answer; the rest waits for the next
const NQ_MAX_PIECE = 1048576;       // bytes in one piece
const NQ_MAX_WAITING = 4;           // pieces waiting for one address

// Every file kept starts with this, so that a server that hands the folder out
// after all (one that does not read .htaccess) runs it and sends nothing.
const NQ_GUARD = "<?php exit; ?>\n";

ini_set('display_errors', '0');
header('Cache-Control: no-store');
header('X-LiteSpeed-Cache-Control: no-cache');
header('X-Content-Type-Options: nosniff');
header('Referrer-Policy: no-referrer');

if (isset($_SERVER['REQUEST_METHOD']) && $_SERVER['REQUEST_METHOD'] === 'POST') {
    nq_post();
    exit;
}
nq_page();
exit;

// ---------------------------------------------------------------------------
// the requests

function nq_post()
{
    $form = isset($_POST['m']) && is_string($_POST['m']) ? $_POST['m'] : '';
    $body = '';
    if ($form === '') {
        $say = "no\tbad\tan empty request";
    } elseif (strlen($form) > NQ_MAX_BODY * 4 / 3 + 4) {
        $say = "no\tbad\ttoo much in one request";
    } else {
        $body = base64_decode(strtr($form, '-_', '+/'), true);
        $say = $body === false || $body === '' ? "no\tbad\tnot base64url" : '';
    }
    if ($say === '') {
        $lines = explode("\n", str_replace("\r", '', $body));
        $head = explode("\t", $lines[0]);
        if ($head[0] !== 'NQ1') {
            $say = "no\tbad\tnot a request of this version";
        } elseif (count($head) === 1) {
            array_shift($lines);
            $say = nq_notes($lines);
        } elseif ($head[1] === 'put') {
            $say = nq_put($head);
        } elseif ($head[1] === 'get') {
            $file = '';
            $say = nq_get($head, $file);
            if ($file !== '') {
                nq_send($file);
                return;
            }
        } else {
            $say = "no\tbad\top";
        }
    }
    header('Content-Type: text/plain; charset=utf-8');
    echo $say;
}

/* The notes: one section a link. A section that is wrong spoils the request;
 * a link that is not there only its own section. */
function nq_notes($lines)
{
    if (count($lines) > NQ_MAX_LINES) {
        return "no\tbad\ttoo many notes";
    }
    $asked = array();
    foreach ($lines as $line) {
        if ($line === '') {
            continue;
        }
        $part = explode("\t", $line);
        if ($part[0] === '=') {
            if (count($part) !== 8) {
                return "no\tbad\ta section";
            }
            list(, $op, $room, $me, $secret, $epoch, $after, $sent) = $part;
            if ($op !== 'host' && $op !== 'join' && $op !== 'bye') {
                return "no\tbad\top";
            }
            if (!nq_is_room($room)) {
                return "no\tbad\troom";
            }
            if (!nq_is_who($me) || (($op === 'host') !== ($me === 'host') && $op !== 'bye')) {
                return "no\tbad\taddress";
            }
            if (!nq_is_secret($secret)) {
                return "no\tbad\tsecret";
            }
            if (!preg_match('/^[0-9a-f]{1,32}$/D', $epoch) || !preg_match('/^[0-9]{1,12}$/D', $after)
                || !preg_match('/^[0-9]{1,12}$/D', $sent)) {
                return "no\tbad\tnumbers";
            }
            if (count($asked) >= NQ_MAX_SECTIONS) {
                return "no\tbad\ttoo many links";
            }
            $asked[] = array('op' => $op, 'room' => $room, 'me' => $me, 'secret' => $secret,
                'epoch' => $epoch, 'after' => (int) $after, 'sent' => (int) $sent, 'out' => array());
        } elseif ($part[0] === '>') {
            if (count($part) !== 3 || !$asked) {
                return "no\tbad\ta note with no address";
            }
            $at = count($asked) - 1;
            if (!nq_is_who($part[1]) || ($asked[$at]['me'] === 'host') === ($part[1] === 'host')) {
                return "no\tbad\ta note to nobody";
            }
            if (strlen($part[2]) > NQ_MAX_NOTE || !preg_match('/^[A-Za-z0-9_-]*$/D', $part[2])) {
                return "no\tbad\ta note";
            }
            $asked[$at]['out'][] = array($part[1], $part[2]);
        } else {
            return "no\tbad\ta line";
        }
    }
    $dir = nq_folder();
    if ($dir === '') {
        return "no\tbad\tthe folder for the links cannot be written";
    }
    $now = time();
    $say = "ok\tNQ1\t" . (NQ_RELAY_MB * NQ_MB);
    $room_left = NQ_MAX_ANSWER;
    foreach ($asked as $one) {
        $reply = nq_section($dir, $one, $now, $room_left);
        $room_left = max(0, $room_left - strlen($reply));
        $say .= "\n=\t" . $one['room'] . "\t" . $reply;
    }
    return $say;
}

function nq_section($dir, $one, $now, $room_left)
{
    $op = $one['op'];
    $path = nq_path($dir, $one['room']);
    if (!is_file($path)) {
        if ($op === 'bye') {
            return "ok\t0\t0\t0\t0";
        }
        if ($op === 'join') {
            return "no\tnone";
        }
        $why = nq_room_for($dir, $now);
        if ($why !== '') {
            return "no\t" . $why;
        }
    }
    $file = @fopen($path, 'c+');
    if ($file === false || !flock($file, LOCK_EX)) {
        return "no\tbusy";
    }
    $room = nq_read($file);
    if ($room !== null && $room['seen'] < $now - NQ_IDLE && $op !== 'host') {
        $room = null;
    }
    $was = $room;
    $reply = nq_serve($room, $one, $now, $room_left);
    if ($room === null) {
        ftruncate($file, 0);
        @unlink($path);
        nq_drop($dir, $one['room']);
    } elseif ($room !== $was) {
        nq_write($file, $room);
        if (!empty($room['over'])) {
            nq_drop($dir, $one['room']);
        }
    }
    flock($file, LOCK_UN);
    fclose($file);
    return $reply;
}

/* One section against one room, which is null when there is none (and is set to
 * null when it is over). Nothing here reads a clock or a file. */
function nq_serve(&$room, $one, $now, $room_left)
{
    $op = $one['op'];
    $me = $one['me'];
    $key = hash('sha256', $one['secret']);
    if (!empty($room['over'])) {
        return $op === 'bye' ? "ok\t0\t0\t0\t0" : "no\tover";
    }
    if ($room === null) {
        if ($op !== 'host') {
            return $op === 'bye' ? "ok\t0\t0\t0\t0" : "no\tnone";
        }
        $room = array(
            'epoch' => bin2hex(random_bytes(6)), 'seen' => $now, 'last' => 0, 'who' => nq_caller(), 'spent' => 0, 'm' => array()
        );
    }
    if (isset($room['m'][$me])) {
        if (!hash_equals($room['m'][$me]['key'], $key)) {
            return "no\ttaken";
        }
    } elseif ($op === 'bye') {
        return "ok\t0\t0\t0\t0";
    } else {
        // places nobody has used for a while are free again
        foreach ($room['m'] as $id => $m) {
            if ($m['seen'] < $now - NQ_IDLE) {
                unset($room['m'][$id]);
            }
        }
        if (count($room['m']) >= NQ_MAX_MEMBERS) {
            return "no\tfull";
        }
        $room['m'][$me] = array('key' => $key, 'seen' => $now, 'sent' => $one['sent'], 'q' => array());
    }
    if ($op === 'bye') {
        if ($me === 'host') {
            // nothing is kept but that it was stopped, for whoever asks next; it
            // goes when its time is up, as an idle room does
            $room['over'] = 1;
            $room['m'] = array();
            $room['seen'] = $now;
        } else {
            unset($room['m'][$me]);
        }
        return "ok\t0\t0\t0\t0";
    }
    // a room is written to disk only when something changed, so who was here is
    // noted to the nearest few seconds
    if ($room['m'][$me]['seen'] < $now - 10) {
        $room['m'][$me]['seen'] = $now;
    }
    if ($me === 'host' && $room['seen'] < $now - 10) {
        $room['seen'] = $now;
    }

    // what the caller has already had
    $after = $one['epoch'] === $room['epoch'] ? $one['after'] : 0;
    $q = $room['m'][$me]['q'];
    while ($q && $q[0][0] <= $after) {
        array_shift($q);
    }
    if (count($q) !== count($room['m'][$me]['q'])) {
        $room['m'][$me]['q'] = $q;
    }

    // what the caller brings, less what a repeated request brought before
    $n = $one['sent'];
    foreach ($one['out'] as $note) {
        $n++;
        if ($n <= $room['m'][$me]['sent']) {
            continue;
        }
        $room['m'][$me]['sent'] = $n;
        $to = $note[0];
        if (!isset($room['m'][$to])) {
            continue;
        }
        $room['last']++;
        $room['m'][$to]['q'][] = array($room['last'], $me, $note[1]);
        nq_trim($room['m'][$to]['q']);
    }

    // and what is waiting
    $lines = '';
    $last = $after;
    $more = 0;
    foreach ($q as $note) {
        if (strlen($lines) + strlen($note[2]) > $room_left && ($lines !== '' || $room_left < NQ_MAX_ANSWER)) {
            $more = 1;
            break;
        }
        $lines .= "\n<\t" . $note[0] . "\t" . $note[1] . "\t" . $note[2];
        $last = $note[0];
    }
    $quiet = max(0, $now - $room['seen']);
    return "ok\t" . $room['epoch'] . "\t" . $last . "\t" . $more . "\t" . $quiet . $lines;
}

/* Whoever stopped collecting keeps only the newest notes. */
function nq_trim(&$q)
{
    $size = 0;
    foreach ($q as $one) {
        $size += strlen($one[2]) + 40;
    }
    while ($size > NQ_MAX_QUEUE && count($q) > 1) {
        $size -= strlen($q[0][2]) + 40;
        array_shift($q);
    }
}

// ---------------------------------------------------------------------------
// the relay

/* The room of a piece's request, held (its file is locked) for as long as $file
 * is open. '' when all is well, or why not. */
function nq_hold($head, &$file, &$room, &$path)
{
    if (!nq_is_room($head[2]) || !nq_is_who($head[3]) || !nq_is_secret($head[4])
        || !preg_match('/^[0-9]{1,7}$/D', $head[count($head) - 1])) {
        return "no\tbad\ta piece's request";
    }
    $dir = nq_folder();
    if ($dir === '') {
        return "no\tbad\tthe folder for the links cannot be written";
    }
    $path = nq_path($dir, $head[2]);
    $file = is_file($path) ? @fopen($path, 'r+') : false;
    if ($file === false) {
        return "no\tnone";
    }
    if (!flock($file, LOCK_EX)) {
        fclose($file);
        return "no\tbusy";
    }
    $room = nq_read($file);
    if ($room === null || !empty($room['over'])) {
        fclose($file);
        return $room === null ? "no\tnone" : "no\tover";
    }
    if (!isset($room['m'][$head[3]]) || !hash_equals($room['m'][$head[3]]['key'], hash('sha256', $head[4]))) {
        fclose($file);
        return "no\ttaken";
    }
    return '';
}

function nq_put($head)
{
    if (NQ_RELAY_MB <= 0) {
        return "no\toff";
    }
    if (count($head) !== 7 || $head[3] !== 'host' || !nq_is_who($head[5]) || $head[5] === 'host') {
        return "no\tbad\ta piece's request";
    }
    $up = isset($_FILES['f']) && is_array($_FILES['f']) ? $_FILES['f'] : null;
    if ($up === null || !isset($up['error'], $up['tmp_name']) || is_array($up['error']) || $up['error'] !== UPLOAD_ERR_OK
        || !is_uploaded_file($up['tmp_name'])) {
        return "no\tbad\tthe piece did not arrive whole";
    }
    // no more than is allowed, whatever the server lets through
    $piece = (string) file_get_contents($up['tmp_name'], false, null, 0, NQ_MAX_PIECE + 1);
    $size = strlen($piece);
    if ($size < 1 || $size > NQ_MAX_PIECE) {
        return "no\tbad\tthe size of a piece";
    }
    $file = null;
    $room = null;
    $path = '';
    $why = nq_hold($head, $file, $room, $path);
    if ($why !== '') {
        return $why;
    }
    $dir = dirname($path);
    $to = $head[5];
    $mine = nq_pieces($dir, $head[2], $to);
    $name = nq_piece($dir, $head[2], $to, (int) $head[6]);
    $say = '';
    if (!isset($room['m'][$to])) {
        $say = "no\tgone";
    } elseif (in_array($name, $mine, true)) {
        $say = "ok\t" . count($mine);                  // the same request again
    } elseif (count($mine) >= NQ_MAX_WAITING) {
        $say = "no\twait";
    } elseif ($room['spent'] + $size > NQ_RELAY_ROOM_MB * NQ_MB) {
        $say = "no\tspent";
    } elseif (nq_on_disk($dir) + $size > NQ_RELAY_DISK_MB * NQ_MB) {
        $say = "no\tbusy";
    } elseif (!nq_day($dir, $size)) {
        $say = "no\tspent";
    } elseif (@file_put_contents($name, NQ_GUARD . $piece) !== $size + strlen(NQ_GUARD)) {
        @unlink($name);
        $say = "no\tbusy";
    } else {
        $room['spent'] += $size;
        nq_write($file, $room);
        $say = "ok\t" . (count($mine) + 1);
    }
    flock($file, LOCK_UN);
    fclose($file);
    return $say;
}

function nq_get($head, &$found)
{
    if (count($head) !== 6 || $head[3] === 'host') {
        return "no\tbad\ta piece's request";
    }
    $file = null;
    $room = null;
    $path = '';
    $why = nq_hold($head, $file, $room, $path);
    if ($why !== '') {
        return $why;
    }
    $dir = dirname($path);
    $want = nq_piece($dir, $head[2], $head[3], (int) $head[5]);
    foreach (nq_pieces($dir, $head[2], $head[3]) as $one) {
        if (strcmp($one, $want) < 0) {
            @unlink($one);
        }
    }
    if (is_file($want)) {
        $found = $want;
    }
    flock($file, LOCK_UN);
    fclose($file);
    return "ok\twait";
}

function nq_send($name)
{
    $text = (string) @file_get_contents($name, false, null, strlen(NQ_GUARD));
    header('Content-Type: application/octet-stream');
    header('Content-Length: ' . (strlen($text) + 4));
    echo 'NQ1D' . $text;
}

function nq_piece($dir, $room, $to, $n)
{
    return $dir . '/p' . nq_name($room) . '-' . $to . '-' . sprintf('%07d', $n) . '.php';
}

function nq_pieces($dir, $room, $to)
{
    $all = glob($dir . '/p' . nq_name($room) . '-' . $to . '-*.php');
    return $all === false ? array() : $all;
}

function nq_on_disk($dir)
{
    $sum = 0;
    foreach (glob($dir . '/p*.php') ?: array() as $one) {
        $sum += (int) @filesize($one);
    }
    return $sum;
}

/* Counts what one address has put through the relay today; false when that is
 * enough. */
function nq_day($dir, $size)
{
    $file = @fopen($dir . '/day.php', 'c+');
    if ($file === false || !flock($file, LOCK_EX)) {
        return false;
    }
    $text = (string) stream_get_contents($file);
    $day = json_decode((string) substr($text, strlen(NQ_GUARD)), true);
    $today = gmdate('Y-m-d');
    if (!is_array($day) || !isset($day['day'], $day['by']) || $day['day'] !== $today || !is_array($day['by'])) {
        $day = array('day' => $today, 'by' => array());
    }
    $who = 'a' . nq_caller();
    $had = isset($day['by'][$who]) ? (int) $day['by'][$who] : 0;
    $fits = $had + $size <= NQ_RELAY_DAY_MB * NQ_MB;
    if ($fits) {
        $day['by'][$who] = $had + $size;
        rewind($file);
        ftruncate($file, 0);
        fwrite($file, NQ_GUARD . json_encode($day));
        fflush($file);
    }
    flock($file, LOCK_UN);
    fclose($file);
    return $fits;
}

// ---------------------------------------------------------------------------
// what is kept

function nq_is_room($t) { return preg_match('/^[0-9a-f]{64}$/D', $t) === 1; }
function nq_is_who($t) { return preg_match('/^([0-9a-f]{16}|host)$/D', $t) === 1; }
function nq_is_secret($t) { return preg_match('/^[0-9a-f]{32,128}$/D', $t) === 1; }

// a file's name is not the room's: a listing of the folder names no room
function nq_name($room) { return substr(hash('sha256', 'nocloud-room|' . $room), 0, 40); }
function nq_path($dir, $room) { return $dir . '/r' . nq_name($room) . '.php'; }

function nq_drop($dir, $room)
{
    foreach (glob($dir . '/p' . nq_name($room) . '-*.php') ?: array() as $one) {
        @unlink($one);
    }
}

function nq_read($file)
{
    rewind($file);
    $text = stream_get_contents($file);
    if ($text === false || strncmp($text, NQ_GUARD, strlen(NQ_GUARD)) !== 0) {
        return null;
    }
    $room = json_decode(substr($text, strlen(NQ_GUARD)), true);
    if (!is_array($room) || !isset($room['epoch'], $room['seen'], $room['last'], $room['m'], $room['who'], $room['spent'])) {
        return null;
    }
    return $room;
}

function nq_write($file, $room)
{
    $text = NQ_GUARD . json_encode($room);
    rewind($file);
    ftruncate($file, 0);
    fwrite($file, $text);
    fflush($file);
}

/* The folder the links are kept in, made on first use; '' when it cannot be. */
function nq_folder()
{
    $dir = __DIR__ . '/' . NQ_FOLDER;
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
 * counts how much one address has here. */
function nq_caller()
{
    $dir = nq_folder();
    $salt = $dir === '' ? '' : (string) @file_get_contents($dir . '/salt.php');
    if ($salt === '') {
        $salt = NQ_GUARD . bin2hex(random_bytes(16));
        @file_put_contents($dir . '/salt.php', $salt, LOCK_EX);
    }
    $ip = isset($_SERVER['REMOTE_ADDR']) ? $_SERVER['REMOTE_ADDR'] : '';
    return substr(hash_hmac('sha256', $ip, $salt), 0, 16);
}

/* Before a new room: clear away the old ones, and refuse when there are too
 * many. '' means there is room. */
function nq_room_for($dir, $now)
{
    $open = 0;
    $mine = 0;
    $who = nq_caller();
    foreach (glob($dir . '/r*.php') ?: array() as $path) {
        $file = @fopen($path, 'r+');
        if ($file === false) {
            continue;
        }
        if (!flock($file, LOCK_EX | LOCK_NB)) {
            fclose($file);
            $open++;
            continue;
        }
        $room = nq_read($file);
        if ($room === null || $room['seen'] < $now - NQ_IDLE) {
            @unlink($path);
        } elseif (empty($room['over'])) {
            $open++;
            if ($room['who'] === $who) {
                $mine++;
            }
        }
        flock($file, LOCK_UN);
        fclose($file);
    }
    // pieces nobody came for
    foreach (glob($dir . '/p*.php') ?: array() as $one) {
        if ((int) @filemtime($one) < $now - NQ_IDLE) {
            @unlink($one);
        }
    }
    return ($open >= NQ_MAX_ROOMS || $mine >= NQ_MAX_ROOMS_EACH) ? 'busy' : '';
}

// ---------------------------------------------------------------------------
// the page a person sees

function nq_bytes($text)
{
    $n = (float) $text;
    $unit = strtolower(substr(trim((string) $text), -1));
    return $n * ($unit === 'g' ? 1073741824 : ($unit === 'm' ? 1048576 : ($unit === 'k' ? 1024 : 1)));
}

function nq_page()
{
    $dir = nq_folder();
    $https = (!empty($_SERVER['HTTPS']) && strtolower($_SERVER['HTTPS']) !== 'off')
        || (isset($_SERVER['HTTP_X_FORWARDED_PROTO']) && $_SERVER['HTTP_X_FORWARDED_PROTO'] === 'https')
        || (isset($_SERVER['SERVER_PORT']) && $_SERVER['SERVER_PORT'] === '443');
    $facts = array(
        'version' => NQ_VERSION, 'php' => PHP_VERSION, 'phpOk' => PHP_VERSION_ID >= 70000,
        'https' => $https, 'folder' => $dir !== '', 'relay' => NQ_RELAY_MB,
        'upload' => nq_bytes(ini_get('upload_max_filesize')) >= NQ_MAX_PIECE + 65536
            && (nq_bytes(ini_get('post_max_size')) >= NQ_MAX_PIECE + 65536 || nq_bytes(ini_get('post_max_size')) == 0)
    );
    header('Content-Type: text/html; charset=utf-8');
    header("Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    ?><!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<title>No Cloud Quick Share: test page</title>
<style>
  :root { color-scheme: light dark; --page: #f3f5fa; --text: #171f2e; --soft: #57637a; --line: #dbe2ed; --box: #fff; --go: #2962ff; --ok: #16794c; --bad: #c62f2f; }
  @media (prefers-color-scheme: dark) { :root { --page: #11161f; --text: #ecf0f7; --soft: #a8b4c7; --line: #2c3647; --box: #1a212d; --go: #3f73f5; --ok: #63cf97; --bad: #ff9a8d; } }
  body { margin: 0; background: var(--page); color: var(--text); font: 17px/1.5 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }
  main { max-width: 36rem; margin: 0 auto; padding: 3rem 1.25rem; }
  h1 { font-size: 1.6rem; line-height: 1.25; margin: 0 0 .5rem; }
  p { margin: 0 0 1.25rem; color: var(--soft); }
  ul { list-style: none; margin: 0 0 1.5rem; padding: 0; }
  li { padding: .6rem 0; border-top: 1px solid var(--line); }
  li b { display: inline-block; min-width: 3.2rem; color: var(--ok); }
  li.bad b { color: var(--bad); }
  li small { display: block; padding-left: 3.45rem; color: var(--soft); font-size: .9rem; }
  pre { margin: 0 0 1rem; padding: .8rem 1rem; background: var(--box); border: 1px solid var(--line); border-radius: 8px; white-space: pre-wrap; overflow-wrap: anywhere; font-size: .9rem; }
  button { font: inherit; font-weight: 600; color: #fff; background: var(--go); border: 0; border-radius: 8px; padding: .55rem 1.1rem; cursor: pointer; }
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
  function wrap(text) { return btoa(text).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, ''); }
  function send(body, kind) {
    return fetch(location.pathname, { method: 'POST', cache: 'no-store', headers: kind ? { 'Content-Type': kind } : {}, body: body })
      .then(function (r) { if (!r.ok) throw new Error('the server answered ' + r.status); return r; });
  }
  function rows(r) { return r.text().then(function (t) { return t.split('\n').map(function (l) { return l.split('\t'); }); }); }
  function post(head, notes) {
    var text = 'NQ1\n=\t' + head.join('\t') + (notes || []).map(function (l) { return '\n>\t' + l; }).join('');
    return send('m=' + wrap(text), 'application/x-www-form-urlencoded').then(rows);
  }
  function want(ok, what) { if (!ok) throw new Error(what); }
  function round() {
    // a link of its own: opened, joined, a note each way, the same request sent
    // twice, a stranger refused, and the link stopped again
    var room = hex(32), me = hex(8), hs = hex(16), ms = hex(16), note = hex(900), ep;
    return post(['join', room, me, ms, '0', '0', '0']).then(function (a) {
      want(a[1] && a[1][2] === 'no' && a[1][3] === 'none', 'a link that is not open was found');
      return post(['host', room, 'host', hs, '0', '0', '0']);
    }).then(function (a) {
      want(a[1][2] === 'ok', 'a link could not be opened (' + a[1].slice(3).join(' ') + ')');
      return post(['join', room, me, ms, '0', '0', '0'], ['host\thello']);
    }).then(function (a) {
      want(a[1][2] === 'ok', 'the link could not be joined'); ep = a[1][3];
      return post(['join', room, me, ms, ep, '0', '0'], ['host\thello']);
    }).then(function () {
      return post(['host', room, 'host', hs, '0', '0', '0'], [me + '\t' + note]);
    }).then(function (a) {
      want(a.length === 3 && a[2][2] === me && a[2][3] === 'hello', 'a note to the sender did not arrive as it was sent');
      return post(['join', room, me, ms, ep, '0', '1']);
    }).then(function (a) {
      want(a.length === 3 && a[2][3] === note, 'a note from the sender did not arrive as it was sent');
      return post(['join', room, me, hex(16), ep, '0', '1']);
    }).then(function (a) {
      want(a[1][2] === 'no' && a[1][3] === 'taken', 'a stranger could speak for a recipient');
      return { room: room, me: me, hs: hs, ms: ms };
    });
  }
  function relay(k) {
    // one piece of the biggest size, there and back
    var piece = new Uint8Array(<?php echo NQ_MAX_PIECE; ?>), form = new FormData();
    for (var i = 0; i < piece.length; i += 65536) crypto.getRandomValues(piece.subarray(i, i + 65536));
    form.append('m', wrap(['NQ1', 'put', k.room, 'host', k.hs, k.me, '0'].join('\t')));
    form.append('f', new Blob([piece]), 'piece');
    return send(form).then(rows).then(function (a) {
      want(a[0][0] === 'ok', a[0].slice(1).join(' '));
      return send('m=' + wrap(['NQ1', 'get', k.room, k.me, k.ms, '0'].join('\t')), 'application/x-www-form-urlencoded');
    }).then(function (r) { return r.arrayBuffer(); }).then(function (b) {
      b = new Uint8Array(b);
      want(b.length === piece.length + 4, 'a piece came back with ' + b.length + ' bytes');
      for (var i = 0; i < piece.length; i++) want(b[i + 4] === piece[i], 'a piece came back changed');
    });
  }
  function times(n, list) {
    if (!n) return Promise.resolve(list);
    var room = hex(32), hs = hex(16), t = performance.now();
    return post(['host', room, 'host', hs, '0', '0', '0']).then(function (a) {
      want(a[1][2] === 'ok', 'a link could not be opened (' + a[1].slice(3).join(' ') + ')');
      list.push(performance.now() - t);
      return post(['bye', room, 'host', hs, '0', '0', '0']);
    }).then(function () { return times(n - 1, list); });
  }
  function done(note) {
    el('title').textContent = bad ? 'Not ready yet' : 'Everything works';
    el('say').textContent = bad ? 'The lines marked Fix say what is missing.' : 'This server can bring the two ends of a link together.';
    el('line').textContent = 'No Cloud Quick Share ' + F.version + ', PHP ' + F.php + ', HTTPS ' + (F.https ? 'yes' : 'no')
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
  row(F.folder, 'It can keep its notes', 'This script could not make the folder nocloud-rooms beside itself. In cPanel\'s File Manager, make a folder with that name here and give it permissions 755.');
  if (!F.phpOk || !F.folder) { done('not tested'); return; }
  var link, relayed = 'relay off';
  round().then(function (k) {
    link = k;
    row(true, 'The two ends of a link can reach each other through it');
    if (!F.relay) return;
    return relay(k).then(function () {
      relayed = 'relay ' + F.relay + ' MB';
      row(true, 'Files up to ' + F.relay + ' MB can pass through it where no direct way exists');
    }, function (e) {
      relayed = 'relay no (' + String(e.message || e) + ')';
      row(false, 'Files cannot pass through it where no direct way exists', F.upload ? String(e.message || e)
        : 'PHP here takes uploads that are too small. In cPanel\'s MultiPHP INI Editor set upload_max_filesize and post_max_size to 2M or more.');
    });
  }).then(function () {
    return post(['bye', link.room, 'host', link.hs, '0', '0', '0']);
  }).then(function () { return times(6, []); }).then(function (list) {
    list.sort(function (a, b) { return a - b; });
    var mid = Math.round(list[3]), top = Math.round(list[5]);
    row(mid < 2500, 'It answers in ' + mid + ' ms (the slowest took ' + top + ' ms)', 'That is slow. Try again at another time of day.');
    done('notes yes, ' + relayed + ', ' + mid + ' ms typical, ' + top + ' ms slowest');
  }).catch(function (e) {
    row(false, 'The two ends of a link cannot reach each other through it yet', String(e.message || e));
    done('notes no (' + String(e.message || e) + ')');
  });
})();
</script>
</body>
</html>
<?php
}
