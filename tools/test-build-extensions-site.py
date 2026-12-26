#!/usr/bin/env python3
"""test-build-extensions-site.py - fixture tests for tools/build-extensions-site.py.

Builds the download page from a made-up release (real .lce zips, a real
SHA256SUMS, a GitHub API release object) and proves what the page must and
must not do: every package is listed with its own download link, version,
platforms and install order; text from a package is escaped; and every
release the builder must refuse (a checksum that does not match, a draft,
no packages, no SHA256SUMS, a package that is not a zip) writes no page and
leaves the last good one in place. Offline: no network, no engine.

    python3 tools/test-build-extensions-site.py
"""

import contextlib
import hashlib
import http.client
import importlib.util
import io
import json
import os
import re
import shutil
import tempfile
import urllib.error
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('build_site', os.path.join(HERE, 'build-extensions-site.py'))
site = importlib.util.module_from_spec(spec)
spec.loader.exec_module(site)

FAILURES = []
BASE = 'https://github.com/example/suite/releases/download/v9/'


def expect(label, ok, detail=''):
    print('%s %s' % ('PASS' if ok else 'FAIL', label))
    if not ok:
        FAILURES.append(label)
        if detail:
            print('    ' + detail)


def manifest(ident, title, version, requires=()):
    req = ''.join('<requires name="%s"/>' % r for r in requires)
    return ('<package version="0.0"><name>%s</name><title>%s</title><author>Someone</author>'
            '<version>%s</version><type>library</type>%s</package>' % (ident, title, version, req)).encode()


def lce(entries):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as zf:
        for name, data in entries:
            zf.writestr(name, data)
    return buf.getvalue()


LONG = ' '.join(['Sentence number %d says a little more.' % i for i in range(30)])

PACKAGES = {
    # a native library: Summary, two platforms, an engine module requirement
    'alphaxt-1.0.0.lce': lce([
        ('manifest.xml', manifest('org.example.alpha', 'AlphaXT', '1.0.0', ['com.livecode.foreign'])),
        ('api.lcdoc', 'Library: org.example.alpha\n\nType: library\n\nSummary:\nBindings to <alLib>, '
                      'the alpha library.\n\nMore prose here: open one with <alOpen>.\nNote: not a key.\n\n'
                      'The steps:\n- one\n- two\n\nTags: Networking, Library\n\n'
                      'Name: alOpen\n\nType: function\n\nSyntax: alOpen(<pPath>)\n\n'
                      'Summary: Open a thing.\n\npPath: Where it is.\n\nName: alClose\n\nType: command\n'),
        ('licenses/LICENSE', b'MIT'), ('licenses/OpenSSL-LICENSE.txt', b'Apache'),
        ('code/x86_64-win32/alpha.dll', b'MZ'), ('code/universal-mac/alpha.dylib', b'\xca\xfe'),
        ('code/riscv64-linux/alpha.so', b'\x7fELF')]),
    # its helpers: a script library that requires it
    'alphaxt-helpers-1.0.0.lce': lce([
        ('manifest.xml', manifest('alphaHelpers', 'AlphaXT helpers', '1.0.0', ['org.example.alpha'])),
        ('api.lcdoc', 'Library: alphaHelpers\n\nTitle: AlphaXT helpers\n\nDescription:\n'
                      'The everyday calls for alphaxt.\n\nTags: Library\n')]),
    # a script library whose documentation names another family, and whose
    # text tries to break out of the page
    'betaxt-2.0.0.lce': lce([
        ('manifest.xml', manifest('beta', 'Beta &lt;script&gt;alert(1)&lt;/script&gt;', '2.0.0')),
        ('api.lcdoc', 'Library: beta\n\nDescription:\nIt composes AlphaXT <img src=x onerror=alert(2)>. '
                      + LONG + '\n\nTags: Networking, Odd one\n')]),
}

# The topics the fixture release gives a button: Networking is carried by
# both families, "Odd one" by one
TOPIC_BUTTONS = ['networking']


def release(**over):
    rel = {
        'tag_name': 'v9', 'name': 'Suite v9', 'draft': False, 'prerelease': True,
        'published_at': '2026-11-15T14:51:29Z', 'html_url': 'https://github.com/example/suite/releases/tag/v9',
        'assets': [{'name': n, 'browser_download_url': BASE + n,
                    'digest': 'sha256:' + hashlib.sha256(d).hexdigest()} for n, d in sorted(PACKAGES.items())]
                  + [{'name': 'SHA256SUMS', 'browser_download_url': BASE + 'SHA256SUMS'}],
    }
    rel.update(over)
    return rel


def write_release(tmp, rel, files=None, sums=None):
    files = dict(PACKAGES if files is None else files)
    if sums is None:
        sums = ''.join('%s  %s\n' % (hashlib.sha256(d).hexdigest(), n) for n, d in sorted(files.items()))
    if sums is not False:
        files['SHA256SUMS'] = sums.encode()
    lce_dir = os.path.join(tmp, 'files')
    shutil.rmtree(lce_dir, ignore_errors=True)
    os.makedirs(lce_dir)
    for n, d in files.items():
        with open(os.path.join(lce_dir, n), 'wb') as f:
            f.write(d)
    rel_json = os.path.join(tmp, 'release.json')
    with open(rel_json, 'w') as f:
        json.dump(rel, f)
    return rel_json, lce_dir


def build(tmp, rel, files=None, sums=None, out='out', extra=()):
    rel_json, lce_dir = write_release(tmp, rel, files, sums)
    out_dir = os.path.join(tmp, out)
    err = io.StringIO()
    with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
        code = site.main(['--out', out_dir, '--release-json', rel_json, '--lce-dir', lce_dir] + list(extra))
    page = None
    if os.path.isfile(os.path.join(out_dir, 'index.html')):
        with open(os.path.join(out_dir, 'index.html'), encoding='utf-8') as f:
            page = f.read()
    return code, page, err.getvalue()


def card(page, filename):
    start = page.index('id="pkg-%s"' % filename)
    return page[start:page.index('</article>', start)]


def test_good(tmp):
    code, page, err = build(tmp, release())
    expect('a good release builds', code == 0 and page is not None, err)
    if page is None:
        return
    for name in PACKAGES:
        expect('%s: its own download link' % name, 'href="%s%s" download' % (BASE, name) in card(page, name))
    expect('the SHA256SUMS link', 'href="%sSHA256SUMS"' % BASE in page)
    expect('the .nojekyll marker', os.path.isfile(os.path.join(tmp, 'out', '.nojekyll')))
    # An .lce opened in the Extension Builder is not recognised, and its
    # reader took the downloads for broken (Box2Dxt's issue 79), so the
    # steps name the right window and say why it is not the other one.
    steps = page[page.index('<ol class="steps">'):]
    steps = steps[:steps.index('</ol>')]
    expect('the steps: download, the Extension Manager and not the Extension Builder, +',
           steps.count('<li>') == 3 and '<b>Tools &gt; Extension Manager</b> (not the Extension Builder:' in steps
           and steps.index('Download its <code>.lce</code>') < steps.index('Extension Manager') < steps.index('<b>+</b>'), steps)
    home = 'https://sethmorrowsoftware.github.io/xtalk-suite/'
    head = page[:page.index('</head>')]
    expect('one canonical address, the Pages site', head.count('rel="canonical"') == 1
           and '<link rel="canonical" href="%s">' % home in head, head[:600])
    expect('link previews: title, description, address', '<meta property="og:title" content="xTalk Suite extensions">' in head
           and '<meta property="og:url" content="%s">' % home in head and 'og:description' in head
           and '<meta name="twitter:card" content="summary">' in head)
    with open(os.path.join(tmp, 'out', 'sitemap.xml'), encoding='utf-8') as f:
        sm = f.read()
    expect('a sitemap of the one page', sm.count('<loc>') == 1 and '<loc>%s</loc>' % home in sm, sm)
    expect('another repository, its own Pages address', site.site_url('Some-One/thing') == 'https://some-one.github.io/thing/')
    a = card(page, 'alphaxt-1.0.0.lce')
    expect('version from the manifest', '<h3>AlphaXT<span class="ver">1.0.0</span><span class="kind">native library</span>' in a, a[:300])
    expect('platform chips with the full name on hover: one platform of a system by its own name, a whole system by the system\'s',
           '<li title="Windows 64-bit">Win 64</li><li title="macOS (Intel and Apple silicon)">macOS</li>' in a, a)
    expect('the file name and size beside the download', '<small>alphaxt-1.0.0.lce &middot; ' in a)
    expect('native platforms in order, an unknown id kept',
           'macOS</li><li title="riscv64-linux">riscv64-linux</li></ul>' in a, a)
    expect('Summary is the description, a name that is not a handler is code',
           '<p class="about">Bindings to <code>alLib</code>, the alpha library.</p>' in a, a)
    expect('the rest of the description is under More, a handler name links to its entry',
           '<details class="more"><summary>More about AlphaXT</summary>' in a
           and 'open one with <a href="#h-alphaxt-alOpen"><code>alOpen</code></a>. Note: not a key.' in a, a)
    expect('a list keeps its lines', '<p>The steps:<br>\n- one<br>\n- two</p>' in a, a)
    expect('every handler listed, with syntax, kind and summary',
           '<summary>All 2 handlers</summary>' in a
           and '<li id="h-alphaxt-alOpen"><code>alOpen(&lt;pPath&gt;)</code><span class="k">function</span>'
               '<span class="s">Open a thing.</span></li>' in a
           and '<li id="h-alphaxt-alClose"><code>alClose</code><span class="k">command</span></li>' in a, a)
    expect('a parameter line is not part of the summary', 'Where it is' not in a)
    expect('topics from the tags, without "Library"',
           '<dt>Topics</dt><dd>Networking</dd>' in a, a)
    expect('the licences the package carries', '<dt>Licences</dt><dd>LICENSE, OpenSSL-LICENSE.txt</dd>' in a, a)
    expect('a family the registry does not know still links its source at the tag',
           'href="https://github.com/%s/tree/v9/alphaxt">Source at v9</a>' % site.REPO in page)
    expect('an engine module is not something to install first', 'com.livecode' not in a
           and '<dt>Install first</dt><dd>nothing</dd>' in a)
    h = card(page, 'alphaxt-helpers-1.0.0.lce')
    expect('a script library runs everywhere', site.SCRIPT_PLATFORMS in h)
    expect('Description is the description', '<p class="about">The everyday calls for alphaxt.</p>' in h)
    expect('install first links the required package',
           '<dt>Install first</dt><dd><a href="#pkg-alphaxt-1.0.0.lce">AlphaXT</a></dd>' in h, h)
    expect('a required family is not repeated as works-with', 'Works with' not in h)
    expect('a package comes before the one that requires it',
           page.index('id="pkg-alphaxt-1.0.0.lce"') < page.index('id="pkg-alphaxt-helpers-1.0.0.lce"'))
    b = card(page, 'betaxt-2.0.0.lce')
    expect('a family named in the documentation is works-with',
           '<dt>Works with</dt><dd><a href="#pkg-alphaxt-1.0.0.lce">AlphaXT</a></dd>' in b, b)
    expect('no markup from a package reaches the page',
           '<script>alert' not in page and '<img' not in page and '&lt;script&gt;' in b
           and '&lt;img src=x' in b, b[:400])
    expect('a long first paragraph is shown whole on its card', 'Sentence number 29 says a little more.</p>' in b)
    expect('each family says how many packages it has',
           '<h2>alphaxt</h2>\n<p>2 packages, in install order</p>' in page
           and '<h2>betaxt</h2>\n<p>One package</p>' in page)
    expect('the SHA-256 is on the card', hashlib.sha256(PACKAGES['betaxt-2.0.0.lce']).hexdigest() in b)
    expect('a pre-release says so', '<span class="pre">Pre-release</span>' in page)
    expect('the contents number and link every family',
           '<a href="#alphaxt"><span class="num">01</span>alphaxt</a>' in page
           and '<a href="#betaxt"><span class="num">02</span>betaxt</a>' in page)
    expect('the count of packages and families', '<b>3</b> packages in <b>2</b> families' in page)
    test_finding(page, a, h, b)
    _, page2, _ = build(tmp, release(prerelease=False), out='out2')
    expect('a full release does not say pre-release', page2 is not None and 'Pre-release' not in page2)
    _, page3, _ = build(tmp, release(), out='out3')
    expect('the same release makes the same page', page3 == page)


def refuses(tmp, label, needle, **kw):
    # the last good page must survive a refused build
    out = os.path.join(tmp, 'kept')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write('LAST GOOD')
    code, page, err = build(tmp, out='kept', **kw)
    expect('refuses %s' % label, code == 1 and needle in err and page == 'LAST GOOD', 'code %r err %r' % (code, err))


def test_pure_lcb(tmp):
    """A pure LCB library (native=False in tools/build-lce-packages.py, such
    as showcontrol's Art-Net, 2026-11-21) has module.lcm and no code/: the
    page calls it an LCB library that runs everywhere, not a script library
    and not a native one."""
    files = dict(PACKAGES)
    files['gammaxt-0.1.0.lce'] = lce([
        ('manifest.xml', manifest('org.example.gamma', 'GammaXT', '0.1.0', ['com.livecode.foreign'])),
        ('api.lcdoc', 'Library: org.example.gamma\n\nType: library\n\nSummary:\nPackets in pure LCB.\n'),
        ('licenses/LICENSE', b'MIT'), ('module.lcm', b'LC\x00\x00'), ('gamma.lcb', b'library org.example.gamma')])
    rel = release(assets=[{'name': n, 'browser_download_url': BASE + n,
                           'digest': 'sha256:' + hashlib.sha256(d).hexdigest()} for n, d in sorted(files.items())]
                  + [{'name': 'SHA256SUMS', 'browser_download_url': BASE + 'SHA256SUMS'}])
    code, page, err = build(tmp, rel, files)
    expect('a release with a pure LCB library builds', code == 0 and page is not None, err)
    if page is None:
        return
    g = card(page, 'gammaxt-0.1.0.lce')
    expect('a pure LCB library is an LCB library', '<span class="kind">LCB library</span>' in g, g[:300])
    expect('...that runs on every platform', site.LCB_PLATFORMS in g and 'Any platform' in g, g)
    h = card(page, 'alphaxt-helpers-1.0.0.lce')
    expect('a script library is still a script library',
           '<span class="kind">script library</span>' in h and site.SCRIPT_PLATFORMS in h, h[:300])


def test_refusals(tmp):
    good = release()
    bad_sums = ''.join('%s  %s\n' % ('0' * 64 if n.startswith('beta') else hashlib.sha256(d).hexdigest(), n)
                       for n, d in sorted(PACKAGES.items()))
    refuses(tmp, 'a package that does not match SHA256SUMS', 'does not match SHA256SUMS', rel=good, sums=bad_sums)
    unlisted = ''.join('%s  %s\n' % (hashlib.sha256(d).hexdigest(), n)
                       for n, d in sorted(PACKAGES.items()) if not n.startswith('beta'))
    refuses(tmp, 'a package SHA256SUMS does not list', 'not listed', rel=good, sums=unlisted)
    wrong = release()
    wrong['assets'][0]['digest'] = 'sha256:' + 'f' * 64
    refuses(tmp, 'a package that does not match GitHub\'s digest', 'digest GitHub recorded', rel=wrong)
    nosums = release()
    nosums['assets'] = [a for a in nosums['assets'] if a['name'] != 'SHA256SUMS']
    refuses(tmp, 'a release without SHA256SUMS', 'no SHA256SUMS', rel=nosums, sums=False)
    refuses(tmp, 'a release with no packages', 'no published release has .lce',
            rel=release(assets=[{'name': 'SHA256SUMS', 'browser_download_url': BASE + 'SHA256SUMS'}]))
    refuses(tmp, 'a draft', 'no published release', rel=release(draft=True))
    refuses(tmp, 'a named draft', 'is a draft', rel=release(draft=True), extra=['--tag', 'v9'])
    refuses(tmp, 'a tag that is not there', 'no release tagged v8', rel=release(), extra=['--tag', 'v8'])
    broken = dict(PACKAGES)
    broken['betaxt-2.0.0.lce'] = b'not a zip'
    rel = release()
    rel['assets'] = [dict(a, digest='sha256:' + hashlib.sha256(broken[a['name']]).hexdigest())
                     if a['name'] in broken else a for a in rel['assets']]
    refuses(tmp, 'a package that is not a zip', 'not a readable extension package', rel=rel, files=broken)
    nover = dict(PACKAGES)
    nover['betaxt-2.0.0.lce'] = lce([('manifest.xml', b'<package><name>beta</name></package>')])
    rel = release()
    rel['assets'] = [dict(a, digest='sha256:' + hashlib.sha256(nover[a['name']]).hexdigest())
                     if a['name'] in nover else a for a in rel['assets']]
    refuses(tmp, 'a manifest with no version', 'no id or version', rel=rel, files=nover)


def test_pick_release():
    older = release(tag_name='v8', published_at='2026-11-01T00:00:00Z')
    newer = release(tag_name='v9')
    draft = release(tag_name='v10', draft=True, published_at=None)
    expect('the newest published release', site.pick_release([older, draft, newer])['tag_name'] == 'v9')
    expect('a named older release', site.pick_release([older, newer], 'v8')['tag_name'] == 'v8')
    expect('a single release object', site.pick_release(newer)['tag_name'] == 'v9')


def test_description():
    doc = 'Library: x\n\nDescription:\nFirst line\nsecond line.\n\nSecond paragraph.\n\nName: h\n\nSummary: not this\n'
    expect('the first paragraph only, joined', site.lcdoc_description(doc) == 'First line second line.')
    expect('a handler entry is never the description',
           site.lcdoc_description('Library: x\n\nName: h\n\nSummary: a handler\n') == '')
    expect('CRLF documents read the same',
           site.lcdoc_description(doc.replace('\n', '\r\n')) == 'First line second line.')
    expect('a short text is not cut', site.shorten('Short.') == 'Short.')


def test_finding(page, a, h, b):
    """What makes the page easy to move about in (2026-12-06): the bar that
    stays at the top (find, platform), the grid of families, the topic
    buttons, and each package a short row whose details open on request.
    The finding is script, so everything it adds is written hidden and the
    page is whole without it."""
    bar = page[page.index('<div class="find"'):page.index('<div class="wrap layout">')]
    expect('the find bar is written hidden, for script to show', bar.startswith('<div class="find" data-js hidden>')
           and '<input id="q" type="search"' in bar, bar[:200])
    expect('the platform choice offers every system', re.findall(r'<option value="([a-z]*)">', bar)
           == ['', 'win', 'mac', 'linux', 'android'], bar)
    expect('a native package is found under its systems', 'data-os="win mac"' in a, a[:200])
    expect('a script library is found under any platform', 'data-os="any"' in h, h[:200])
    expect('a package is found by its topics', 'data-topics="networking"' in a, a[:200])
    expect('...and by its name, family, description and handler names',
           re.search(r'data-find="[^"]*alphaxt-1\.0\.0\.lce[^"]*bindings to allib[^"]*alopen alclose"', a) is not None, a[:400])
    expect('what a package brings is escaped in the find text too',
           re.search(r'data-find="[^"<>]*"', b) is not None and 'data-find="' in b, b[:400])
    tiles = page[page.index('<ul class="tiles">'):]
    tiles = tiles[:tiles.index('</ul>')]
    expect('a tile for every family, linked to it',
           re.findall(r'<li data-fam="([a-z]+)"><a href="#([a-z]+)">', tiles) == [('alphaxt', 'alphaxt'), ('betaxt', 'betaxt')], tiles)
    expect('a tile says what the family is for, from its topics', '<b>alphaxt</b><span>Networking</span>' in tiles, tiles)
    expect('the contents can hide a family with its packages',
           '<li data-fam="alphaxt"><a href="#alphaxt">' in page and '<li data-fam="betaxt"><a href="#betaxt">' in page)
    topics = page[page.index('<ul class="topics"'):page.index('<ul class="tiles">')] if '<ul class="topics"' in page else ''
    expect('a topic is a button only when more than one family carries it',
           re.findall(r'data-topic="([a-z0-9-]+)"', topics) == TOPIC_BUTTONS, topics)
    expect('the topic buttons are written hidden too', not topics or topics.startswith('<ul class="topics" aria-label="Topics" data-js hidden>'))
    expect('what a package needs first is on its row, before its details',
           '<p class="first">Install first: <a href="#pkg-alphaxt-1.0.0.lce">AlphaXT</a></p>' in h
           and h.index('class="first"') < h.index('<details class="more">'), h)
    expect('a package that needs nothing says so only in its details', 'class="first"' not in a)
    expect('the rest of a package is in ONE details, closed', a.count('<details class="more">') == 1
           and '<details class="more" open' not in page
           and a.index('<details class="more">') < a.index('<dl class="facts">') < a.index('All 2 handlers'), a)
    expect('the exact platforms are in the details', '<dt>Platforms</dt><dd>Windows 64-bit, macOS (Intel and Apple silicon), riscv64-linux</dd>' in a, a)
    expect('no author line (a community effort)', '<dt>Author</dt>' not in page)
    expect('the way back to the top', '<a class="totop" id="totop" href="#top"' in page and '<body id="top">' in page)
    expect('one script, inline, after the page', page.count('<script>') == 2 and page.rindex('<script>') > page.index('</footer>'))
    # OXT-Beyond names the members it has built in (tools/oxt/xtalk-extensions.json
    # in its repository), and that has never been all of them: a new member is on
    # this page months before a release there can carry it.
    foot = page[page.index('<footer>'):page.index('</footer>')]
    expect('the foot: what OXT-Beyond has not built in installs there from this page', 'has many of these built in already' in foot
           and 'installs there from this page in the same way' in foot and 'includes all' not in foot, foot)
    chips, oses = site.platform_chips(['x86_64-win32', 'x86-win32', 'x86_64-linux', 'arm64-linux', 'universal-mac', 'zz-os'])
    expect('a system covered whole is one chip, one covered in part a chip per platform, an unknown id kept',
           [c[1] for c in chips] == ['Windows', 'macOS', 'Linux 64', 'Linux ARM', 'zz-os']
           and chips[0][0] == 'Windows 64-bit, Windows 32-bit' and oses == ['win', 'mac', 'linux'], repr((chips, oses)))
    expect('a tile: the title where it says more than the name, then topics it has not said',
           site.what_for({'title': 'Box2D for OpenXTalk', 'tags': ['Physics', 'Games', '3D']}, 'Box2Dxt') == 'Box2D - Physics, Games'
           and site.what_for({'title': 'CoinXT', 'tags': ['Cryptography']}, 'CoinXT') == 'Cryptography'
           and site.what_for({'title': 'Barcodes and QR codes for OpenXTalk', 'tags': ['Barcodes', 'Images']}, 'barcodext')
           == 'Barcodes and QR codes - Images')


def test_links(tmp):
    """The links that come from the tree's own tables: a family's
    repository, docs and examples (tools/member-registry.py) and each
    package's source file (tools/build-lce-packages.py)."""
    rel = release()
    _, lce_dir = write_release(tmp, rel)

    def fetch(a):
        with open(os.path.join(lce_dir, a['name']), 'rb') as f:
            return f.read()

    packages, sums_url = site.collect(rel, fetch)
    members = {'alphaxt': {'title': 'Alpha XT', 'url': 'https://github.com/example/AlphaXT',
                           'docs': True, 'examples': False}}
    sources = {'alphaxt-helpers': ('alphaxt', 'examples/alpha-helpers.livecodescript')}
    page = site.render(rel, packages, sums_url, 'example/suite', members, sources)
    expect('the registry title names the family', '<h2>Alpha XT</h2>' in page)
    expect('the family repository', '<a href="https://github.com/example/AlphaXT">Repository and README</a>' in page)
    expect('documentation at the release tag',
           '<a href="https://github.com/example/suite/tree/v9/alphaxt/docs">Documentation</a>' in page)
    expect('no examples link where the member has none', '>Examples</a>' not in page)
    expect('a package source file at the release tag',
           '<a href="https://github.com/example/suite/blob/v9/alphaxt/examples/alpha-helpers.livecodescript">'
           in card(page, 'alphaxt-helpers-1.0.0.lce'))
    expect('no source link for a package the table does not name', '<dt>Source</dt>' not in card(page, 'betaxt-2.0.0.lce'))
    # the real tables: every package row has a source, and every extension
    # member a repository, so the page cannot lose them silently
    members, sources = site.tree_facts()
    expect('the real registry gives curlxt a repository', members.get('curlxt', {}).get('url', '').endswith('/curlxt'))
    expect('the real package table gives curlxt-tsnet its source',
           sources.get('curlxt-tsnet') == ('curlxt', 'src/tsnet.livecodescript'), repr(sources.get('curlxt-tsnet')))
    expect('apps are not extension families', 'riptide' not in members)


def test_repositories(tmp):
    """A member's own repository is linked only where GitHub shows a README
    in it: a member is on this page before its repository is made, and
    until then the link is its README in the suite, at the release."""
    asked = []

    def answer(what):
        def get(url, accept=None):
            asked.append(url)
            if isinstance(what, int):
                raise urllib.error.HTTPError(url, what, 'refused', {}, None)
            if isinstance(what, Exception):
                raise what
            return what
        return get

    alpha = 'https://github.com/example/AlphaXT'
    expect('a repository with a README is linked', site.has_readme(alpha, answer(b'{"name": "README.md"}')))
    expect('GitHub is asked for that repository\'s README',
           asked == ['https://api.github.com/repos/example/AlphaXT/readme'], repr(asked))
    for label, what in (('no repository there, an empty one or a private one', 404), ('a refusal', 403),
                        ('a server in trouble', 502), ('no connection', urllib.error.URLError('down')),
                        ('no answer in time', TimeoutError('timed out')),
                        ('an answer cut short', http.client.IncompleteRead(b'{'))):
        expect('not linked: %s' % label, not site.has_readme(alpha, answer(what)))

    # the whole run, with a GitHub that has AlphaXT's repository and not yet
    # BetaXT's
    rel = release()
    _, lce_dir = write_release(tmp, rel)
    own = '<a href="https://github.com/example/%s">Repository and README</a>'
    in_suite = '<a href="https://github.com/example/suite/blob/v9/%s/README.md">README</a>'

    def github(url, accept=None):
        if url.endswith('/readme'):
            return answer(b'{}' if url.endswith('/example/AlphaXT/readme') else 404)(url)
        if '/releases?' in url:
            return json.dumps([rel]).encode()
        with open(os.path.join(lce_dir, os.path.basename(url)), 'rb') as f:
            return f.read()

    def facts():
        return ({'alphaxt': {'title': 'AlphaXT', 'url': alpha}, 'gammaxt': {'title': 'Gamma', 'url': alpha + '-gamma'},
                 'betaxt': {'title': 'BetaXT', 'url': 'https://github.com/example/BetaXT'}}, {})

    kept = site.http_get, site.tree_facts
    del asked[:]
    try:
        site.http_get, site.tree_facts = github, facts
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = site.main(['--out', os.path.join(tmp, 'online'), '--repo', 'example/suite'])
        with open(os.path.join(tmp, 'online', 'index.html'), encoding='utf-8') as f:
            page = f.read()
        expect('a run over the network writes the page', code == 0, err.getvalue())
        expect('the member with a repository links it', own % 'AlphaXT' in page and in_suite % 'alphaxt' not in page)
        expect('the member without one links its README in the suite, and nothing links the missing one',
               in_suite % 'betaxt' in page and 'github.com/example/BetaXT' not in page)
        expect('the run names the member without one', re.search(r'linked in the suite: betaxt$', out.getvalue(), re.M),
               out.getvalue())
        expect('only the families on the page are asked about', len(asked) == 2, repr(asked))
        del asked[:]
        code, page, _ = build(tmp, rel, out='offline', extra=['--repo', 'example/suite'])
        expect('a run without the network asks nobody and links the repositories',
               code == 0 and not asked and page and own % 'AlphaXT' in page and own % 'BetaXT' in page, repr(asked))
    finally:
        site.http_get, site.tree_facts = kept


def test_family(tmp):
    """The OpenXTalk family bar (2026-11-26): the strip of links that
    OXT-Beyond's site and the community stacks gallery carry too, at the
    top of the body, this page marked as the family's Extensions, the
    other sites at their addresses, and nothing loaded from anywhere."""
    rel = release()
    _, lce_dir = write_release(tmp, rel)

    def fetch(a):
        with open(os.path.join(lce_dir, a['name']), 'rb') as f:
            return f.read()

    packages, sums_url = site.collect(rel, fetch)
    page = site.render(rel, packages, sums_url, 'example/suite', {}, {})
    expect('one family bar', page.count('<nav class="oxt-family"') == 1)
    expect('the bar comes first in the body, before the masthead',
           page.index('<body id="top">') < page.index('class="oxt-family"') < page.index('<header class="mast">'))
    bar = page[page.index('<nav class="oxt-family"'):]
    bar = bar[:bar.index('</nav>')]
    hrefs = re.findall(r'href="([^"]*)"', bar)
    expect('the family links in their order', hrefs == [
        'https://openxtalk.org/', 'https://sethmorrowsoftware.github.io/OpenXTalk-Beyond/',
        'https://sethmorrowsoftware.github.io/OpenXTalk-Beyond/ide/',
        'https://sethmorrowsoftware.github.io/OpenXTalk-Beyond/lessons/',
        'https://example.github.io/suite/', 'https://oxt-stacks.github.io/oxt-community-stacks/',
        'https://openxtalk.org/forum/'], repr(hrefs))
    expect('this page is marked as the Extensions',
           '<a href="https://example.github.io/suite/" aria-current="page">Extensions</a>' in bar)
    expect('the bar loads nothing', 'src=' not in bar and 'url(' not in site.FAMILY_CSS)
    expect('every rule of the bar is its own', all(
        sel.strip().startswith('.oxt-family') for rule in re.findall(r'([^{}]+)\{', re.sub(r'@media[^{]*\{', '', site.FAMILY_CSS))
        for sel in rule.split(',')))
    expect('the page loads nothing', not re.search(r'<(script|img|iframe)\b[^>]*\bsrc=', page)
           and 'rel="stylesheet"' not in page)


def main():
    tmp = tempfile.mkdtemp(prefix='test-extensions-site-')
    try:
        test_good(tmp)
        test_pure_lcb(tmp)
        test_refusals(tmp)
        test_links(tmp)
        test_repositories(tmp)
        test_family(tmp)
        test_pick_release()
        test_description()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if FAILURES:
        print('test-build-extensions-site: %d FAILED' % len(FAILURES))
        return 1
    print('test-build-extensions-site: OK')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
