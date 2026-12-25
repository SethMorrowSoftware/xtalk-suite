#!/usr/bin/env python3
"""Runs the half of web/page.js that needs no browser, in Node: how the files a
visitor chose are listed and cut into blocks, how a received list is read, and
the zip file that several received files are saved as. The zip files are written
by page.js and read here by Python's own zipfile, which knows nothing of it:
names, dates, sizes, checksums and every byte, empty files, a file of more than
4 GB, one that begins beyond 4 GB, and more than 65,535 of them.

What touches the page itself (choosing, dropping, saving) is not run here.
CLAUDE.md section 4 says in which browser it was seen to work, and when.

Node is not a dependency of the suite, so without a `node` on the PATH this says
SKIP and passes. CI's runners have one.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(HERE, "..", "web", "page.js")
FAILS = []
COUNT = [0]

# The driver: one JSON line a result. FileStore puts what page.js writes where it
# says, so the zip read afterwards is the one a visitor would be given.
DRIVER = r"""
'use strict';
const fs = require('fs'), page = require(process.argv[2]), dir = process.argv[3];
const say = (what, saw) => console.log(JSON.stringify([what, saw]));

class FileStore {
  constructor(name) { this.fd = fs.openSync(dir + '/' + name, 'w'); this.end = 0; this.gap = false; }
  write(at, bytes) {
    if (at > this.end) this.gap = true;
    fs.writeSync(this.fd, bytes, 0, bytes.length, at);
    this.end = Math.max(this.end, at + bytes.length);
  }
  close() { fs.closeSync(this.fd); return Promise.resolve(null); }
}
// bytes that differ from place to place and are the same every time
const fill = (n, seed) => { const b = new Uint8Array(n); let x = seed; for (let i = 0; i < n; i++) { x = (Math.imul(x, 1103515245) + 12345) >>> 0; b[i] = x >>> 16; } return b; };
const join = (all) => { const out = new Uint8Array(all.reduce((n, b) => n + b.length, 0)); let at = 0; all.forEach((b) => { out.set(b, at); at += b.length; }); return out; };

(async () => {
  // ---- numbers and names
  say('crc', page.crc32(0, new TextEncoder().encode('123456789')));
  say('crc in two', page.crc32(page.crc32(0, new TextEncoder().encode('1234')), new TextEncoder().encode('56789')));
  say('safe', ['a/b.txt', '../x', 'a/../../b', '/etc/x', 'C:\\x', '..', 'a/...', 'x. .', 'r\u00e9sum\u00e9'].map(page.safePath));
  say('worth', ['a.txt', '.env', 'd/.git/config', 'd/.hidden', 'd/.DS_Store', '.DS_Store', 'd/Thumbs.db', 'd/a.b'].map(page.worthSending));
  const tricky = 'r\u00e9sum\u00e9 \u6587 \ud83d\ude00\tx\n1';
  say('wrap', [page.wrap(tricky), page.unwrap(page.wrap(tricky)) === tricky]);

  // ---- files chosen: the list, and any block of the whole
  const sizes = [5, 0, 70000, 1, 0, 3000];
  const files = sizes.map((n, i) => ({ path: (i ? '/' : '') + 'top/f' + i + '\t', file: new Blob([fill(n, i + 1)]) }));
  const made = page.makeList(files), whole = join(sizes.map((n, i) => fill(n, i + 1)));
  say('list', made);
  say('two tops', page.makeList([{ path: 'a', file: new Blob(['x']) }, { path: 'b', file: new Blob(['yz']) }]));
  let same = 0;
  const cuts = [[0, 5], [0, 73006], [4, 6], [5, 5], [5, 70005], [70004, 70007], [73005, 73006], [100, 99999]];
  for (const [a, b] of cuts) {
    const got = new Uint8Array(await new Blob(page.partsOf(files, a, b)).arrayBuffer());
    same += Buffer.compare(Buffer.from(got), Buffer.from(whole.slice(a, b))) === 0;
  }
  say('blocks', [same, cuts.length]);

  // ---- files that arrive
  const arrive = async (name, text, data, step) => {
    const list = page.readList(text), mem = new page.MemoryStore(), disk = new FileStore(name);
    let blob;
    for (const store of [mem, disk]) {
      const a = new page.Arrival(page.readList(text), store);
      for (let at = 0; at < data.length; at += step) a.take(data.subarray(at, at + step));
      blob = await a.finish() || blob;
      say(name + ' is saved as', a.name);
    }
    say(name + ' leaves no gap', !disk.gap);
    const inMemory = Buffer.from(await blob.arrayBuffer());
    // a second apart, the two could carry another time: compare without the clock
    say(name + ' is the same from memory', inMemory.length === fs.statSync(dir + '/' + name).size);
    fs.writeFileSync(dir + '/' + name + '.mem', inMemory);
    say(name + ' list', list);
  };
  const names = ['a.txt', 'empty', 'd/r\u00e9sum\u00e9 \u6587.bin', 'd/e/one', 'last empty', 'z'];
  const text = 'My files\n' + names.map((n, i) => sizes[i] + '\t' + n).join('\n');
  await arrive('several.zip', text, whole, 4096);
  await arrive('at-once.zip', text, whole, 1 << 20);
  await arrive('one.bin', 'x\n70000\td/one.bin', fill(70000, 9), 49152);
  await arrive('nothing', 'x\n0\tnothing', new Uint8Array(0), 1);
  await arrive('all-empty.zip', 'none\n0\ta\n0\tb', new Uint8Array(0), 1);
  // more than MemoryStore keeps loose: a header written again after its piece was folded
  const mb = 40000000;
  await arrive('folded.zip', 'big\n' + mb + '\tbig.bin\n3\tafter', join([fill(mb, 3), fill(3, 4)]), 983040);

  // ---- beyond 4 GB. Nobody writes five of them here: the store is a file with a hole
  // in it, and the pump's place is moved over the hole by hand.
  const far = new FileStore('far.zip'), five = 5e9;
  const a = new page.Arrival(page.readList('far\n3\tfirst\n' + five + '\thole.bin\n0\tempty beyond\n4\tbeyond'), far);
  a.take(fill(3, 5));
  a.at += five; a.left = 0; a.n++; a.open();
  a.take(fill(4, 6));
  await a.finish();
  const many = [];
  for (let i = 0; i < 70000; i++) many.push('0\tm/' + i);
  await new page.Arrival(page.readList('many\n' + many.join('\n')), new FileStore('many.zip')).finish();
})().catch((e) => { console.error(e); process.exit(1); });
"""


def check(ok, what, saw=None):
    COUNT[0] += 1
    if not ok:
        FAILS.append(what)
        print("FAIL  %s%s" % (what, "" if saw is None else "  (saw %.300r)" % (saw,)))


def fill(n, seed):
    out, x = bytearray(n), seed
    for i in range(n):
        x = (x * 1103515245 + 12345) & 0xFFFFFFFF
        out[i] = (x >> 16) & 255
    return bytes(out)


def main():
    node = shutil.which("node")
    if not node:
        print("SKIP  no node on this machine: web/page.js was not run")
        return 0
    work = tempfile.mkdtemp(prefix="nocloud-page-")
    try:
        driver = os.path.join(work, "driver.js")
        with open(driver, "w", encoding="utf-8") as fh:
            fh.write(DRIVER)
        ran = subprocess.run([node, driver, os.path.abspath(PAGE), work], capture_output=True,
                             text=True, encoding="utf-8")
        if ran.returncode != 0:
            print("test-web-page: FAIL, the driver stopped\n" + ran.stderr)
            return 1
        said = {}
        for line in ran.stdout.splitlines():
            what, saw = json.loads(line)
            said.setdefault(what, []).append(saw)
        look(said, work)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if FAILS:
        print("test-web-page: FAIL (%d of %d)" % (len(FAILS), COUNT[0]))
        return 1
    print("test-web-page: OK (%d checks: names, lists and blocks, and the zip files read by "
          "Python's zipfile)" % COUNT[0])
    return 0


def look(said, work):
    def one(what, want):
        check(said.get(what) == [want], what, said.get(what))

    one("crc", 0xCBF43926)                                  # the check value of CRC-32
    one("crc in two", 0xCBF43926)
    one("safe", ["a/b.txt", "_/x", "a/_/_/b", "_/etc/x", "C__x", "_", "a/_", "x", "r\u00e9sum\u00e9"])
    one("worth", [True, True, False, False, False, False, False, True])
    saw = said["wrap"][0]
    check(saw[1] and not set(saw[0]) & set("+/="), "text goes through wrap and unwrap whole", saw)
    one("list", {"count": 6, "total": 73006, "text": "top\n5\ttop/f0_\n0\ttop/f1_\n70000\ttop/f2_\n"
                                                     "1\ttop/f3_\n0\ttop/f4_\n3000\ttop/f5_"})
    one("two tops", {"count": 2, "total": 3, "text": "2 files\n1\ta\n2\tb"})
    check(said["blocks"][0][0] == said["blocks"][0][1] == 8, "every block of the whole", said["blocks"])

    names = ["a.txt", "empty", "d/r\u00e9sum\u00e9 \u6587.bin", "d/e/one", "last empty", "z"]
    sizes = [5, 0, 70000, 1, 0, 3000]
    want = [(n, fill(size, i + 1)) for i, (n, size) in enumerate(zip(names, sizes))]
    big = long_fill()
    zips = {"several.zip": want, "at-once.zip": want, "all-empty.zip": [("a", b""), ("b", b"")],
            "folded.zip": [("big.bin", big), ("after", fill(3, 4))]}
    title = {"several.zip": "My files.zip", "at-once.zip": "My files.zip",
             "all-empty.zip": "none.zip", "folded.zip": "big.zip"}
    for name, inside in zips.items():
        check(said[name + " is saved as"] == [title[name]] * 2, name + " is saved as " + title[name])
        check(said[name + " leaves no gap"] == [True], name + " leaves no gap")
        check(said[name + " is the same from memory"] == [True], name + " is as long from memory")
        for path in [name, name + ".mem"]:
            with zipfile.ZipFile(os.path.join(work, path)) as z:
                check(z.namelist() == [n for n, _ in inside], path + " names", z.namelist())
                check(z.testzip() is None, path + " checksums", z.testzip())
                check(all(z.read(n) == data for n, data in inside), path + " bytes")
                check(all(i.compress_type == zipfile.ZIP_STORED and 1 <= i.date_time[1] <= 12
                          and i.date_time[0] >= 2026 for i in z.infolist()), path + " dates")
    one("folded.zip list", {"title": "big", "files": [{"size": 40000000, "name": "big.bin"},
                                                      {"size": 3, "name": "after"}],
                            "total": 40000003})
    for name, data in [("one.bin", fill(70000, 9)), ("nothing", b"")]:       # one file is no zip
        check(said[name + " is saved as"] == [name] * 2, name + " keeps its name")
        for path in [name, name + ".mem"]:
            with open(os.path.join(work, path), "rb") as fh:
                check(fh.read() == data, path + " bytes")

    with zipfile.ZipFile(os.path.join(work, "far.zip")) as z:
        info = z.infolist()
        check([(i.filename, i.file_size) for i in info]
              == [("first", 3), ("hole.bin", 5000000000), ("empty beyond", 0), ("beyond", 4)],
              "far.zip names and sizes", [(i.filename, i.file_size) for i in info])
        check(info[3].header_offset > 5000000000, "a file that begins beyond 4 GB")
        check(z.read("first") == fill(3, 5) and z.read("beyond") == fill(4, 6)
              and z.read("empty beyond") == b"", "the files on either side of 5 GB")
        with z.open("hole.bin") as fh:
            check(fh.read(16) == bytes(16), "a file of more than 4 GB opens")
    with zipfile.ZipFile(os.path.join(work, "many.zip")) as z:
        check(len(z.namelist()) == 70000 and z.namelist()[-1] == "m/69999", "seventy thousand files")


def long_fill():
    """fill(40000000, 3) takes Python half a minute, so the big file is held to what it
    must be by its period instead: the generator's third byte repeats every 2**24 steps."""
    period = 1 << 24
    block = fill(period, 3)
    return (block * 3)[:40000000]


if __name__ == "__main__":
    sys.exit(main())
