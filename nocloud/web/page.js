/*
 * page.js - the page around No Cloud Quick Share when it runs in a browser.
 *
 * The app itself is the same stack as on a desktop (src/nocloudquickshare.
 * livecodescript), run by OXT-Beyond's engine for browsers. It cannot read a
 * file of the visitor's, save one, or see something being dropped on the page;
 * this script does those things for it, as window.nc:
 *
 *   net, reply          a request to share.php, and its answer
 *   pick, read, forget  files the visitor chose, handed over a block at a time
 *   sink, take, done,   files that arrive: put together and saved; several of
 *   drop, again         them as one zip file
 *   news                what happened in the page since the last time it was asked
 *   busy, look, title,  small things: ask before leaving, colours, clipboard
 *   copy, paste, share
 *
 * Bytes and names change hands as files in the engine's own file system (FS,
 * under /tmp). Nothing that another person sent is ever run or put into the
 * page as HTML.
 *
 * The first half needs no browser, so tools/test-web-page.py runs it by itself.
 */
(function (root) {
  'use strict';

  // ---------------------------------------------------------------- the zip file
  // Stored, not packed: photos, films and archives do not get smaller. The sizes
  // are known before the first byte comes, so where everything goes is known too;
  // only a file's checksum is not, and its header is written again when it is.

  var CRC = (function () {
    var t = [], i, k, c;
    for (i = 0; i < 256; i++) {
      for (c = i, k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
      t[i] = c >>> 0;
    }
    return new Uint32Array(t);
  })();

  function crc32(crc, bytes) {
    crc = ~crc;
    for (var i = 0, n = bytes.length; i < n; i++) crc = CRC[(crc ^ bytes[i]) & 255] ^ (crc >>> 8);
    return ~crc >>> 0;
  }

  var FOUR_GB = 0xFFFFFFFF;

  function fields(size) {
    var v = new DataView(new ArrayBuffer(size)), at = 0;
    return {
      two: function (n) { v.setUint16(at, n, true); at += 2; return this; },
      four: function (n) { v.setUint32(at, n >>> 0, true); at += 4; return this; },
      eight: function (n) { this.four(n % 4294967296); return this.four(Math.floor(n / 4294967296)); },
      put: function (bytes) { new Uint8Array(v.buffer).set(bytes, at); at += bytes.length; return this; },
      out: function () { return new Uint8Array(v.buffer); }
    };
  }

  function stamp(d) {
    return {
      time: d.getHours() << 11 | d.getMinutes() << 5 | d.getSeconds() >> 1,
      day: Math.max(0, d.getFullYear() - 1980) << 9 | d.getMonth() + 1 << 5 | d.getDate()
    };
  }

  // entries: [{ name, size }]. Adds crc, at (where its header stands) and big.
  function zipPlan(entries, when) {
    var at = 0, s = stamp(when || new Date()), enc = new TextEncoder();
    entries.forEach(function (e) {
      e.raw = enc.encode(e.name);
      e.at = at;
      e.big = e.size >= FOUR_GB;
      e.crc = 0;
      e.time = s.time;
      e.day = s.day;
      at += 30 + e.raw.length + (e.big ? 20 : 0) + e.size;
    });
    return at;
  }

  function zipHeader(e) {
    var f = fields(30 + e.raw.length + (e.big ? 20 : 0));
    f.four(0x04034b50).two(e.big ? 45 : 20).two(0x0800).two(0).two(e.time).two(e.day).four(e.crc);
    f.four(e.big ? FOUR_GB : e.size).four(e.big ? FOUR_GB : e.size).two(e.raw.length).two(e.big ? 20 : 0).put(e.raw);
    if (e.big) f.two(1).two(16).eight(e.size).eight(e.size);
    return f.out();
  }

  function zipEnd(entries, at) {
    var out = [], size = 0;
    entries.forEach(function (e) {
      var far = e.at >= FOUR_GB, extra = (e.big ? 16 : 0) + (far ? 8 : 0), f;
      f = fields(46 + e.raw.length + (extra ? extra + 4 : 0));
      f.four(0x02014b50).two(45).two(extra ? 45 : 20).two(0x0800).two(0).two(e.time).two(e.day).four(e.crc);
      f.four(e.big ? FOUR_GB : e.size).four(e.big ? FOUR_GB : e.size).two(e.raw.length).two(extra ? extra + 4 : 0);
      f.two(0).two(0).two(0).four(0).four(far ? FOUR_GB : e.at).put(e.raw);
      if (extra) {
        f.two(1).two(extra);
        if (e.big) f.eight(e.size).eight(e.size);
        if (far) f.eight(e.at);
      }
      out.push(f.out());
      size += out[out.length - 1].length;
    });
    var n = entries.length, end;
    if (at >= FOUR_GB || size >= FOUR_GB || n >= 0xFFFF) {
      end = fields(76);
      end.four(0x06064b50).eight(44).two(45).two(45).four(0).four(0).eight(n).eight(n).eight(size).eight(at);
      end.four(0x07064b50).four(0).eight(at + size).four(1);
      out.push(end.out());
    }
    end = fields(22);
    end.four(0x06054b50).two(0).two(0).two(Math.min(n, 0xFFFF)).two(Math.min(n, 0xFFFF));
    end.four(Math.min(size, FOUR_GB)).four(Math.min(at, FOUR_GB)).two(0);
    out.push(end.out());
    return out;
  }

  // ------------------------------------------------------------ names and lists

  // The app has checked every path already (qlSafePath). This is the second lock:
  // a zip must never hold a way out of the folder it is unpacked in.
  function safePath(path) {
    return path.split('/').map(function (part) {
      part = part.replace(/[\u0000-\u001f\u007f<>:"\\|?*]/g, '_').replace(/[. ]+$/, '');
      return part === '' || /^\.+$/.test(part) ? '_' : part;
    }).join('/');
  }

  // "title LF size TAB path LF ..." as the app writes it
  function readList(text) {
    var lines = text.split('\n'), out = { title: safePath(lines[0].replace(/\//g, '_')), files: [], total: 0 };
    lines.slice(1).forEach(function (line) {
      var m = /^(\d+)\t(.+)$/.exec(line);
      if (!m) return;
      out.files.push({ size: Number(m[1]), name: safePath(m[2]) });
      out.total += Number(m[1]);
    });
    return out;
  }

  // What a system keeps for itself is nobody's file
  function worthSending(path) {
    return !path.split('/').some(function (p, i, all) {
      return p.charAt(0) === '.' && all.length > 1 || /^(\.DS_Store|Thumbs\.db|desktop\.ini)$/i.test(p);
    });
  }

  // [{ path, file }] -> what the app is told: the number of files, the bytes, and
  // the same kind of list
  function makeList(items) {
    var tops = {}, total = 0, lines, title;
    items.forEach(function (it) {
      it.path = it.path.replace(/^\/+/, '').replace(/[\u0000-\u001f\u007f]/g, '_');
      it.at = total;
      total += it.file.size;
      tops[it.path.split('/')[0]] = 1;
    });
    lines = items.map(function (it) { return it.file.size + '\t' + it.path; });
    title = Object.keys(tops).length === 1 ? Object.keys(tops)[0] : items.length + ' files';
    return { count: items.length, total: total, text: title + '\n' + lines.join('\n') };
  }

  // Which parts of which files make up the bytes from..to of the whole
  function partsOf(items, from, to) {
    var lo = 0, hi = items.length - 1, mid, out = [], it, a, b;
    while (lo < hi) {
      mid = (lo + hi + 1) >> 1;
      if (items[mid].at <= from) lo = mid; else hi = mid - 1;
    }
    for (; lo < items.length && items[lo].at < to; lo++) {
      it = items[lo];
      a = Math.max(from, it.at) - it.at;
      b = Math.min(to, it.at + it.file.size) - it.at;
      if (b > a) out.push(it.file.slice(a, b));
    }
    return out;
  }

  function wrap(text) {
    var bytes = new TextEncoder().encode(text), s = '';
    for (var i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
    return btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
  }
  function unwrap(b64) {
    var s = atob(b64.replace(/-/g, '+').replace(/_/g, '/')), bytes = new Uint8Array(s.length);
    for (var i = 0; i < s.length; i++) bytes[i] = s.charCodeAt(i);
    return new TextDecoder().decode(bytes);
  }

  // -------------------------------------------------------- files that arrive
  // One stream of bytes becomes one file, or one zip file. `store` is where it
  // goes: write(at, bytes) in any order that never leaves a gap, and close(),
  // which promises the finished Blob.

  function Arrival(list, store) {
    this.list = list;
    this.store = store;
    this.zip = list.files.length > 1;
    this.name = this.zip ? list.title + '.zip' : (list.files[0] ? list.files[0].name.split('/').pop() : list.title);
    this.at = 0;             // in the finished file
    this.n = 0;              // the file that is coming
    this.left = 0;
    if (this.zip) {
      this.end = zipPlan(list.files);
      this.open();
    }
  }
  // The header of file n, and of every empty one before the next with something in it
  Arrival.prototype.open = function () {
    var e, h;
    while (this.n < this.list.files.length) {
      e = this.list.files[this.n];
      h = zipHeader(e);
      this.store.write(e.at, h);
      this.at = e.at + h.length;
      this.left = e.size;
      if (e.size > 0) return;
      this.n++;
    }
  };
  Arrival.prototype.take = function (bytes) {
    var e, part;
    if (!this.zip) {
      this.store.write(this.at, bytes);
      this.at += bytes.length;
      return;
    }
    while (bytes.length && this.n < this.list.files.length) {
      e = this.list.files[this.n];
      part = bytes.length > this.left ? bytes.subarray(0, this.left) : bytes;
      e.crc = crc32(e.crc, part);
      this.store.write(this.at, part);
      this.at += part.length;
      this.left -= part.length;
      bytes = bytes.subarray(part.length);
      if (this.left === 0) {
        this.store.write(e.at, zipHeader(e));      // now with its checksum
        this.n++;
        this.open();
      }
    }
  };
  Arrival.prototype.finish = function () {
    var at = this.end, store = this.store;
    if (this.zip) {
      zipEnd(this.list.files, this.end).forEach(function (part) { store.write(at, part); at += part.length; });
    }
    return store.close();
  };

  // In memory. Blobs are the browser's to keep: a big one goes to its own disk.
  function MemoryStore() { this.parts = []; this.at = {}; this.end = 0; this.loose = 0; }
  MemoryStore.prototype.write = function (at, bytes) {
    if (at < this.end) {                            // a header once more, same length
      this.parts[this.at[at]] = bytes;
      return;
    }
    if (bytes.length < 65536) this.at[at] = this.parts.length;
    this.parts.push(bytes);
    this.end = at + bytes.length;
    this.loose += bytes.length;
    if (this.loose > 33554432) this.fold();
  };
  // 32 MB of loose pieces become one Blob each time, except the small ones, which
  // may be a header that has to be written again
  MemoryStore.prototype.fold = function () {
    var out = [], run = [], where = {}, at = 0, self = this;
    function flush() { if (run.length) { out.push(new Blob(run)); run = []; } }
    var small = {};
    Object.keys(this.at).forEach(function (k) { small[self.at[k]] = k; });
    this.parts.forEach(function (p, i) {
      if (small[i] !== undefined) { flush(); where[small[i]] = out.length; out.push(p); return; }
      if (p instanceof Blob) { flush(); out.push(p); return; }
      run.push(p);
    });
    flush();
    this.parts = out;
    this.at = where;
    this.loose = 0;
  };
  MemoryStore.prototype.close = function () { return Promise.resolve(new Blob(this.parts, { type: 'application/octet-stream' })); };
  MemoryStore.prototype.drop = function () { this.parts = []; };

  // On the browser's own disk space (the origin private file system), for what is
  // too big to hold. Writes wait for each other; the first failure is kept.
  function DiskStore(folder, name) {
    var self = this;
    this.folder = folder;
    this.name = name;
    this.bad = null;
    this.chain = folder.getFileHandle(name, { create: true }).then(function (h) {
      self.handle = h;
      return h.createWritable();
    }).then(function (w) { self.out = w; });
    this.chain.catch(function (e) { self.bad = e; });
  }
  DiskStore.prototype.later = function (go) {
    var self = this;
    this.chain = this.chain.then(function () { if (!self.bad) return go(); });
    this.chain.catch(function (e) { self.bad = self.bad || e; });
  };
  DiskStore.prototype.write = function (at, bytes) {
    var self = this;
    this.later(function () { return self.out.write({ type: 'write', position: at, data: bytes }); });
  };
  DiskStore.prototype.close = function () {
    var self = this;
    this.later(function () { return self.out.close(); });
    return this.chain.then(function () {
      if (self.bad) throw self.bad;
      return self.handle.getFile();
    });
  };
  DiskStore.prototype.drop = function () {
    var self = this;
    this.chain.catch(function () { }).then(function () { return self.out && self.out.abort ? self.out.abort() : 0; })
      .catch(function () { }).then(function () { return self.folder.removeEntry(self.name); }).catch(function () { });
  };

  if (typeof module === 'object' && module.exports) {
    module.exports = { crc32: crc32, readList: readList, makeList: makeList, partsOf: partsOf, safePath: safePath,
      worthSending: worthSending, wrap: wrap, unwrap: unwrap, Arrival: Arrival, MemoryStore: MemoryStore };
    return;
  }

  // ------------------------------------------------------------------ the page
  var LINK = /#q1-[0-9a-z]/i, nc = {}, news = [], doc = root.document, TITLE = doc.title;
  function tell() { news.push(Array.prototype.join.call(arguments, '\t')); }
  function toss(path) { try { FS.unlink(path); } catch (e) { } }

  nc.news = function () { var out = news.join('\n'); news = []; return out; };

  nc.can = function (what) {
    if (what === 'folders') {
      return 'webkitdirectory' in doc.createElement('input') && root.matchMedia('(any-pointer: fine)').matches ? 'yes' : 'no';
    }
    if (what === 'share') return root.navigator.share && root.matchMedia('(pointer: coarse)').matches ? 'yes' : 'no';
    return 'no';
  };

  // --- the server
  var answer = null;
  nc.net = function (run, kind, url, head) {
    var body, stop = new AbortController(), timer = setTimeout(function () { stop.abort(); }, 60000);
    function said(how, text) { clearTimeout(timer); answer = run + '\n' + how + '\n' + text; }
    answer = null;
    try {
      if (kind === 'put') {
        body = new FormData();
        body.append('m', head);
        body.append('f', new Blob([FS.readFile('/tmp/nc-up')], { type: 'application/octet-stream' }), 'piece');
        toss('/tmp/nc-up');
      } else {
        body = new URLSearchParams({ m: head });
      }
      fetch(url, { method: 'POST', body: body, credentials: 'omit', cache: 'no-store', signal: stop.signal }).then(function (r) {
        if (!r.ok) throw new Error('the server answered ' + r.status);
        return r.arrayBuffer();
      }).then(function (b) {
        var bytes = new Uint8Array(b);
        if (bytes[0] === 78 && bytes[1] === 81 && bytes[2] === 49 && bytes[3] === 68) {     // NQ1D
          FS.writeFile('/tmp/nc-down', bytes);
          said('piece', '');
        } else {
          said('ok', new TextDecoder().decode(bytes));
        }
      }).catch(function (e) { said('no', String(e && e.message || e).split('\n')[0]); });
    } catch (e) { said('no', String(e && e.message || e).split('\n')[0]); }
  };
  nc.reply = function () { var a = answer; if (a === null) return ''; answer = null; return a; };

  // --- files that go out
  var picks = {}, pickN = 0, chooser = null;

  function picked(items) {
    items = items.filter(function (it) { return worthSending(it.path); });
    if (!items.length) { tell('none'); return; }
    items.sort(function (a, b) { return a.path < b.path ? -1 : a.path > b.path ? 1 : 0; });
    var list = makeList(items), id = ++pickN;
    picks[id] = { items: items, total: list.total, asked: {}, order: [] };
    FS.writeFile('/tmp/nc-pick-' + id, list.text);
    tell('pick', id, list.count, list.total);
  }
  // Called from a press in the app, which the browser still counts as the visitor's
  nc.pick = function (folder) {
    if (chooser) chooser.remove();
    chooser = doc.createElement('input');
    chooser.type = 'file';
    chooser.multiple = true;
    if (folder) chooser.webkitdirectory = true;
    chooser.style.cssText = 'position:fixed;left:-99px;top:0;width:1px;height:1px;opacity:0';
    chooser.addEventListener('change', function () {
      var items = Array.prototype.map.call(this.files, function (f) { return { path: f.webkitRelativePath || f.name, file: f }; });
      this.remove();
      if (items.length) picked(items);
    });
    doc.body.appendChild(chooser);
    chooser.click();
  };
  // Block n of the whole, into a file the app can read; it asks again until it is there
  nc.read = function (id, n, block) {
    var p = picks[id], path = '/tmp/nc-out-' + id + '-' + n, from = n * block;
    if (!p) return 'bad';
    if (p.bad) { p.bad = false; return 'bad'; }
    if (from >= p.total || p.asked[n]) return '';
    p.asked[n] = true;
    new Blob(partsOf(p.items, from, Math.min(p.total, from + block))).arrayBuffer().then(function (b) {
      delete p.asked[n];
      if (picks[id] !== p) return;
      FS.writeFile(path, new Uint8Array(b));
      p.order.push(path);
      while (p.order.length > 16) toss(p.order.shift());      // read ahead for somebody who left
    }).catch(function () { delete p.asked[n]; p.bad = true; });
    return '';
  };
  nc.forget = function (id) {
    var p = picks[id];
    if (p) p.order.forEach(toss);
    delete picks[id];
  };

  // --- files that come in
  var sinks = {}, disk = null, BIG = 67108864;
  if (root.navigator.storage && root.navigator.storage.getDirectory && root.FileSystemFileHandle
      && root.FileSystemFileHandle.prototype.createWritable) {
    root.navigator.storage.getDirectory().then(function (dir) {
      return dir.getDirectoryHandle('arriving', { create: true });
    }).then(function (dir) {
      disk = dir;
      // what earlier visits left, once nobody can still be saving it
      return (async function () {
        for await (var name of dir.keys()) {
          if (Date.now() - Number(name.split('-')[0]) > 86400000) dir.removeEntry(name).catch(function () { });
        }
      })();
    }).catch(function () { });
  }
  nc.sink = function (e) {
    var list = readList(new TextDecoder().decode(FS.readFile('/tmp/nc-list')));
    toss('/tmp/nc-list');
    if (sinks[e]) nc.drop(e);
    var store = disk && list.total >= BIG ? new DiskStore(disk, Date.now() + '-' + Math.random().toString(36).slice(2)) : new MemoryStore();
    sinks[e] = new Arrival(list, store);
    return '';
  };
  nc.take = function (e) {
    var bytes = FS.readFile('/tmp/nc-in-' + e);
    toss('/tmp/nc-in-' + e);
    if (!sinks[e] || sinks[e].store.bad) return 'bad';
    sinks[e].take(bytes);
    return '';
  };
  function save(e) {
    var s = sinks[e], a = doc.createElement('a');
    if (!s || !s.blob) return;
    a.href = s.url = s.url || URL.createObjectURL(s.blob);
    a.download = s.name;
    a.style.display = 'none';
    doc.body.appendChild(a);
    a.click();
    setTimeout(function () { a.remove(); }, 1000);
  }
  nc.done = function (e) {
    var s = sinks[e];
    if (!s) return '';
    s.finish().then(function (blob) { s.blob = blob; save(e); }).catch(function (err) {
      console.error(err);
      tell('say', 'bad', wrap('This browser could not keep the file: ' + (err && err.message || err)));
    });
    return '';
  };
  nc.again = save;
  nc.drop = function (e) {
    var s = sinks[e];
    if (!s) return '';
    if (s.url) URL.revokeObjectURL(s.url);
    if (s.store.drop) s.store.drop();
    delete sinks[e];
    return '';
  };

  // --- things held over the page, and pasted into it
  function hasFiles(e) { return e.dataTransfer && Array.prototype.indexOf.call(e.dataTransfer.types, 'Files') >= 0; }
  var over = false;
  function hold(e) {
    var yes = hasFiles(e);
    e.preventDefault();
    e.stopImmediatePropagation();
    e.dataTransfer.dropEffect = yes ? 'copy' : 'none';
    if (yes && !over) { over = true; tell('drag', 'on'); }
  }
  function letGo() { if (over) { over = false; tell('drag', 'off'); } }
  root.addEventListener('dragenter', hold, true);
  root.addEventListener('dragover', hold, true);
  root.addEventListener('dragleave', function (e) {
    e.stopImmediatePropagation();
    if (!e.relatedTarget && (e.clientX <= 0 || e.clientY <= 0 || e.clientX >= root.innerWidth || e.clientY >= root.innerHeight)) letGo();
  }, true);
  function walk(entry, path) {
    return new Promise(function (done) {
      if (entry.isFile) {
        entry.file(function (f) { done([{ path: path + f.name, file: f }]); }, function () { done([]); });
        return;
      }
      var reader = entry.createReader(), all = [];
      (function more() {
        reader.readEntries(function (some) {
          if (!some.length) {
            Promise.all(all.map(function (e) { return walk(e, path + entry.name + '/'); })).then(function (lists) {
              done([].concat.apply([], lists));
            });
            return;
          }
          all = all.concat(some);
          more();
        }, function () { done([]); });
      })();
    });
  }
  root.addEventListener('drop', function (e) {
    var text, entries;
    e.preventDefault();
    e.stopImmediatePropagation();
    letGo();
    if (hasFiles(e)) {
      entries = Array.prototype.map.call(e.dataTransfer.items || [], function (i) { return i.webkitGetAsEntry && i.webkitGetAsEntry(); }).filter(Boolean);
      if (entries.length) {
        Promise.all(entries.map(function (x) { return walk(x, ''); })).then(function (lists) {
          picked([].concat.apply([], lists));
        });
      } else {
        picked(Array.prototype.map.call(e.dataTransfer.files, function (f) { return { path: f.name, file: f }; }));
      }
      return;
    }
    text = e.dataTransfer.getData('text/uri-list') || e.dataTransfer.getData('text/plain');
    if (LINK.test(text)) tell('text', wrap(text.trim()));
  }, true);

  // A picture or a file from the clipboard is something to send, a link something
  // to open. Everything else is for the field the visitor is typing in.
  root.addEventListener('paste', function (e) {
    var d = e.clipboardData, text = d && d.getData('text/plain') || '';
    if (d && d.files && d.files.length) {
      picked(Array.prototype.map.call(d.files, function (f) { return { path: f.name || 'pasted', file: f }; }));
    } else if (LINK.test(text)) {
      tell('text', wrap(text.trim()));
    } else {
      return;
    }
    e.preventDefault();
    e.stopImmediatePropagation();
  }, true);

  nc.paste = function () {
    function ask() {
      var t = root.prompt('Paste the link here:');
      if (t) tell('text', wrap(t.trim()));
    }
    if (!root.navigator.clipboard || !root.navigator.clipboard.readText) { setTimeout(ask, 0); return; }
    root.navigator.clipboard.readText().then(function (t) { tell('text', wrap(t.trim())); }).catch(ask);
  };
  nc.copy = function (b64) {
    var text = unwrap(b64);
    function byHand() {
      var t = doc.createElement('textarea'), ok = false;
      t.value = text;
      t.style.cssText = 'position:fixed;left:0;top:0;opacity:0';
      doc.body.appendChild(t);
      t.select();
      try { ok = doc.execCommand('copy'); } catch (e) { }
      t.remove();
      if (!ok) root.prompt('Copy this:', text);
    }
    if (!root.navigator.clipboard || !root.navigator.clipboard.writeText) { setTimeout(byHand, 0); return; }
    root.navigator.clipboard.writeText(text).catch(byHand);
  };
  nc.share = function (link, name) {
    root.navigator.share({ title: unwrap(name), url: unwrap(link) }).catch(function (e) {
      if (e && e.name !== 'AbortError') nc.copy(link);
    });
  };

  // --- the look
  nc.look = function (rgb) {
    var c = 'rgb(' + rgb.replace(/[^0-9,]/g, '') + ')', m = doc.querySelector('meta[name=theme-color]');
    doc.documentElement.style.background = doc.body.style.background = c;
    if (m) m.content = c;
  };
  nc.title = function (part) { doc.title = part ? part + ' - ' + TITLE : TITLE; };
  var dark = root.matchMedia('(prefers-color-scheme: dark)');
  if (dark.addEventListener) dark.addEventListener('change', function () { tell('look'); });

  // --- staying, and leaving
  // n: how many links are open or files on their way. bye: what tells the server
  // that they are over.
  var going = 0, bye = '', awake = null;
  function stayAwake() {
    if (!root.navigator.wakeLock || doc.hidden) return;
    if (going && !awake) {
      awake = 'asked';
      root.navigator.wakeLock.request('screen').then(function (l) {
        awake = l;
        l.addEventListener('release', function () { awake = null; });
        if (!going) l.release();
      }).catch(function () { awake = null; });
    } else if (!going && awake && awake.release) {
      awake.release();
    }
  }
  nc.busy = function (n, text) { going = n; bye = text; stayAwake(); };
  root.addEventListener('beforeunload', function (e) { if (going) { e.preventDefault(); e.returnValue = ''; } });
  root.addEventListener('pagehide', function (e) {
    if (bye && !e.persisted && root.navigator.sendBeacon) root.navigator.sendBeacon('share.php', new URLSearchParams({ m: bye }));
  });
  doc.addEventListener('visibilitychange', function () { if (!doc.hidden) { tell('back'); stayAwake(); } });
  root.addEventListener('online', function () { tell('back'); });
  root.addEventListener('hashchange', function () { if (LINK.test(location.hash)) tell('text', wrap(location.href)); });
  if (LINK.test(location.hash)) tell('text', wrap(location.href));

  // In a tab nobody is looking at, a browser slows the page's clock down, Chrome
  // to one tick a minute: a sender who goes on reading elsewhere would send
  // nothing. A worker's clock goes on, so then the page takes the time from one.
  (function () {
    var pageSet = root.setTimeout, pageClear = root.clearTimeout, FIRST = 1e9, last = FIRST, waiting = {}, worker;
    try {
      worker = new Worker(URL.createObjectURL(new Blob(['var t={};onmessage=function(e){var i=e.data[0],w=e.data[1];' +
        'if(w<0){clearTimeout(t[i]);delete t[i]}else t[i]=setTimeout(function(){delete t[i];postMessage(i)},w)}'], { type: 'text/javascript' })));
    } catch (e) { return; }
    worker.onmessage = function (e) {
      var go = waiting[e.data];
      delete waiting[e.data];
      if (go) go();
    };
    root.setTimeout = function (go, wait) {
      if (!doc.hidden || !going || typeof go !== 'function') return pageSet.apply(root, arguments);
      var id = ++last, more = Array.prototype.slice.call(arguments, 2);
      waiting[id] = function () { go.apply(root, more); };
      worker.postMessage([id, Math.max(0, +wait || 0)]);
      return id;
    };
    root.clearTimeout = function (id) {
      if (!(id > FIRST)) { pageClear.call(root, id); return; }
      if (waiting[id]) { delete waiting[id]; worker.postMessage([id, -1]); }
    };
  })();

  root.nc = nc;
})(typeof window === 'object' ? window : globalThis);
