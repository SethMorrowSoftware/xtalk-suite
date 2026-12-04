#!/usr/bin/env python3
"""Fixture test for tools/build-game-worlds.py (root CLAUDE.md: fixture
before gate). Proves that its checks bite: a jump too far, a step too high,
a path that blocks itself and a world without a gate home are refused, a
good one is not; that 3.2's pieces (mirrors and torches over switch blocks,
a key on a ledge, a gate of three seals, a pyramid, a chain of growing
dominoes, a line of them with a cage, a switch wall and a lamp) are let
through as they are laid and refused with a ledge too low or too high, a
light with no way home, a torch far from its gate that nothing excuses, a
chain set closer than the engine saw fall, a held domino with none before
it, a lamp its line does not stand in, or a cage the player walks into; that the carried
block, packed another way, still matches; and that a world changed by a
byte does not.

And 3.3's (Galleon Skies): a swing and a great ship are let through as
they are laid, the ship with every part of SHIP_PARTS and the line that
makes her wait; a swing pushed harder than a seat was seen to carry, or
on ropes too short for its span, is refused where it is laid; no isle of
far scenery stands in a ship's lane, and one is seen to when the lanes
are forgotten; land is floating rock where a world asks for it and blocks
where it does not; and a boss that floats without saying how wide it is
is refused.
"""
import base64
import gzip
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NS = {'__name__': 'build_game_worlds', '__file__': os.path.join(HERE, 'build-game-worlds.py')}
exec(compile(open(NS['__file__'], encoding='utf-8').read(), NS['__file__'], 'exec'), NS)


def small():
    w = NS['World']('Fixture', '#000000', '#000000', '#ffffff', '#808080', (30, 90), (0, -1, 0), -9, -10, 1, -4, 'block-grass', 1)
    return w.begin(12, 12).orb(-4)


def valley():
    """A valley of the far isles' kind, as wide as the jungle's, with the
    orbs a gate home needs: what 3.2's pieces are laid in."""
    w = NS['World']('Fixture', '#000000', '#000000', '#ffffff', '#808080', (30, 90), (0, -1, 0), -9, -10, 1, 'none', 'j-stone', 1)
    w.pave, w.wall, w.ground, w.trees = 'g-wall', 'j-stone', 'jungle', ('j-palm',)
    w.opening(36, 24, 16, 4, [])
    return w.orb(-6, 6).orb(-10, 6).orb(-14, 6)


def home(w):
    w.field(36, 14, 0)
    return w.goal(-6)


def cases():
    yield 'a good world', small().island(8, 8, 3, 1).goal(-2), None
    yield 'a jump too far', small().island(8, 8, 9, 0).goal(-2), 'a jump of'
    yield 'a step too high', small().island(8, 8, 2, 2.5).goal(-2), 'a rise of'
    w = small().island(8, 8, 2, 0)
    for _ in range(3):
        w.turn(90)
        w.island(8, 8, 2, 0)
    yield 'a path that comes back on itself', w.island(8, 8, 2, 0).goal(-2), 'in the way of'
    yield 'no gate home', small().island(8, 8, 2, 0), 'no gate home'
    plan = list(NS['PLANS'].values())[0]
    w = small().land(26, 24, 1.6, 0.2, plan).lever(-8, 8)
    yield 'a gate with its lever', w.goal(-1), None
    w = small().land(26, 24, 1.6, 0.2, plan)
    w.gate(w.channel())
    yield 'a gate nothing opens', w.goal(-1), 'a door nothing opens'
    w = small().land(26, 24, 1.6, 0.2, plan)
    ch = w.channel()
    w.source('lever', ch, -22, 0)
    w.gate(ch)
    yield 'a lever too far off', w.goal(-1), 'is too far off'
    w = small().land(26, 24, 1.6, 0.2, plan)
    ch = w.channel()
    w.source('lever', ch, -5, 4)
    w.prop('rocks', -5, 4.5, box=(1, 2, 1))
    w.gate(ch)
    yield 'a lever walled in', w.goal(-1), 'standing in the way'
    w = small().land(26, 24, 1.6, 0.2, plan)
    ch = w.channel()
    w.source('button', ch, -5, 4, 7)
    w.crack(-5, 5.5)
    w.gate(ch)
    yield 'a button a crate holds down', w.goal(-1), 'holds down from the start'
    w = small().land(26, 24, 1.6, 0.2, plan).lever(-8, 8)
    w.bars = []
    yield 'a gate that can be jumped round', w.goal(-1), 'can be jumped round'
    w = small().land(26, 24, 1.6, 0.2, plan).bridge_up()
    w.island(8, 8, 0, 0)
    yield 'a bridge too long to jump', w.goal(-1), None
    w = small().land(26, 24, 1.6, 0.2, plan).bridge_up()
    w.gaps = [(6.0, 0.0)]
    w.island(8, 8, 0, 0)
    yield 'a bridge that can be jumped', w.goal(-1), 'which can be jumped'
    w = small().land(28, 26, 1.6, 0.2, plan).mirror_gate()
    yield 'a light and its mirrors', w.goal(-1), None
    w = small().land(28, 26, 1.6, 0.2, plan).mirror_gate()
    w.mirrors = [(x, z, done, done) for x, z, start, done in w.mirrors]
    yield 'a light that is there already', w.goal(-1), 'from the start'
    w = small().land(28, 26, 1.6, 0.2, plan).mirror_gate()
    w.mirrors = [(x, z, start, start) for x, z, start, done in w.mirrors]
    yield 'a light that never gets there', w.goal(-1), 'cannot be brought'
    yield 'a cannon', small().cannon(12, 1, 8, 8).goal(-2), None
    yield 'a portal', small().portal(14, 1, 8, 8).goal(-2), None
    yield 'a portal one could jump past', small().portal(5, 0, 8, 8).goal(-2), 'which can be jumped'
    yield 'an updraft', small().updraft(6).goal(-2), None
    yield 'blocks on a beat', small().phase_hops(3).island(8, 8, 1.6, 0.2).goal(-2), None
    w = small().island(8, 8, 2, 0)
    w.line('o', 3.0, 1.0, -9.0)
    w.orbs += 1
    yield 'an orb off the way', w.goal(-2), 'the way does not visit'
    w = small().island(8, 8, 2, 0).orb(-4, 2)
    w.prop('rocks', -4, 2, box=(1, 2, 1))
    yield 'a rock on an orb', w.goal(-1), 'something solid where'
    yield 'a locked gate with no key', small().locked().goal(-1), 'no key before it'
    w = small()
    w.need = 5
    yield 'too few orbs', w.island(8, 8, 2, 0).goal(-2), 'needed'
    # 3.2: gates that ask for several things at once, masonry, wide courts
    w = valley()
    w.field(36, 18, 0)
    w.sun_crossing()
    yield 'mirrors over switch blocks', home(w), None
    w = valley()
    w.field(36, 18, 0)
    w.fire_crossing()
    yield 'torches over switch blocks', home(w), None
    w = valley()
    w.field(36, 18, 0)
    w.fire_crossing()
    w.far_ok = set()
    yield 'a torch far from its gate, and not said to be', home(w), 'is too far off'
    w = valley()
    w.field(36, 30, 0)
    w.crate_step(-15.0, -11.5, -1, 6.0, 4.0, 2.4, (-8.0, -4.0))
    w.locked(3.4, 4.0)
    yield 'a key on a ledge, a crate its step', home(w), None
    w = valley()
    w.field(36, 30, 0)
    w.crate_step(-15.0, -11.5, -1, 6.0, 4.0, 2.0, (-8.0, -4.0))
    w.locked(3.4, 4.0)
    yield 'a ledge low enough to jump', home(w), 'jumped without its crate'
    w = valley()
    w.field(36, 30, 0)
    w.crate_step(-15.0, -11.5, -1, 6.0, 4.0, 3.0, (-8.0, -4.0))
    w.locked(3.4, 4.0)
    yield 'a ledge too high from its crate', home(w), "too high from its crate's top"
    w = valley()
    w.field(36, 30, 0)
    w.lamp_and_mirrors((-24.0, -8.0), 0.0, ((-12.0, -8.0),), (-20.0, 6.0))
    yield 'a light no turn of its mirror brings home', home(w), 'ways home, not one'
    w = valley()
    w.taper(60)
    w.field(60, 40, 0)
    w.three_seals()
    yield 'a gate of three seals in a wide court', home(w), None
    w = valley()
    w.taper(60)
    w.field(60, 62, 0)
    w.pyramid(-30.0)
    yield 'a pyramid with the gate home on it', w.cap(60, 0.001), None
    # 3.2: the vale's dominoes: a chain that grows to a bridge, and a line
    # with a cage, a switch wall and a lamp in it
    for share, want in ((0.7, None), (0.45, 'has not seen fall')):
        w = valley()
        w.taper(60)
        w.field(60, 30, 0)
        w.field(60, 24, 0)
        w.river(10)
        w.amplifier(10, (-40.0, -4.4), share=share)
        w.cw, w.cd = 60.0, 8.0
        yield 'a chain of growing dominoes at %s of each one\'s height' % share, home(w), want
    w = valley()
    w.field(36, 20, 0)
    x, z = w.at(-10, 6)
    w.line('dom', 9, x, w.y, z, 0.0, 1.4, 2.4, 0.45, 4.0, 'held')
    yield 'a held domino with none before it', home(w), 'nothing can fell'
    for off, bars, want in ((0.0, 8, None), (1.0, 8, 'does not stand in'), (0.0, 7, 'walks between')):
        w = valley()
        w.taper(60)
        w.field(60, 40, 0)
        w.shuttered_lamp(off, bars)
        yield 'a line, a cage of %d bars a side and a lamp %s m off its last domino' % (bars, off), home(w), want


def skies_small():
    """A pier, a swing, a rock, a ship and the gate home: 3.3's pieces."""
    w = small()
    w.pave, w.wall = 'p-dock', 'c-stone'
    w.pier(6, False, False)
    w.swings(1, 8.0)
    w.island(14, 14, 0.0, 0.0)
    w.pier(18)
    ship = w.ship(40, 'g-galleon', guns=(0.5,))
    w.ashore(ship)
    w.island(12, 12, 0.0, 0.0)
    return w.goal(-3)


def refused(lay):
    """The words a piece is refused with as it is laid, or None."""
    try:
        lay()
    except (ValueError, SystemExit) as e:
        return str(e)
    return None


def skies_faults():
    faults = []
    w = skies_small()
    errors = w.check()
    if errors:
        faults.append('a swing and a ship as they are laid were refused: %s' % errors)
    kinds = [line.split(',')[0] for line in w.lines]
    if kinds.count('shippart') != len(NS['SHIP_PARTS']):
        faults.append('a ship of %d parts where the model has %d' % (kinds.count('shippart'), len(NS['SHIP_PARTS'])))
    if kinds.count('shipwait') != 1 or kinds.count('swingrope') != 1:
        faults.append('a ship that does not wait, or a swing without its ropes')
    if kinds.index('shipwait') < kinds.index('shippart') or [k for k in kinds if k in ('ship', 'shipwait')][-2:] != ['ship', 'shipwait']:
        faults.append('the line that makes a ship wait does not follow her')
    if not any(k == 'e' and ',shot,' in line for k, line in zip(kinds, w.lines)):
        faults.append('a ship with a gun on her way that nothing fires')
    # a seat pushed harder than one was seen to carry, and ropes too short
    for what, lay, want in (('a swing that turns in half the time', lambda: small().pier(6, False, False).swings(1, 8.0, half=1.5), 'm/s2 under the feet'),
                            ('a swing wider than its ropes allow', lambda: small().pier(6, False, False).swings(1, 9.0, 6.0), 'over 38 degrees')):
        said = refused(lay)
        if said is None or want not in said:
            faults.append('%s was let through (%s)' % (what, said))
    # far scenery keeps out of the lanes: a way with a lane all along it
    def far(lanes):
        w = small().island(8, 8, 3, 0)
        w.isle = 'sky'
        if lanes:
            w.lanes.append((-400.0, 0.0, 400.0, 0.0, 400.0))
        w.vistas(6, 'block-grass', ('tree',))
        return [line for line in w.lines if line.startswith('isle,')]
    if far(True):
        faults.append('an isle of far scenery was put in a ship\'s lane')
    if len(far(False)) < 3:
        faults.append('the fixture puts no far scenery where there is no lane')
    if NS['off_line'](0.0, 3.0, -5.0, 0.0, 5.0, 0.0) != 3.0 or abs(NS['off_line'](8.0, 4.0, -5.0, 0.0, 5.0, 0.0) - 5.0) > 1e-9:
        faults.append('how far a place is off a lane is not what it measures')
    # land that floats: only where the world asks, only land, and far ones marked
    w = small().island(8, 8, 3, 0)
    if any(line.startswith('isle,') for line in w.lines):
        faults.append('a world that asked for none has floating rock')
    w = small()
    w.isle = 'sky'
    w.island(8, 8, 3, 0).plat(3, 3, 1, 0).vistas(4, 'block-grass', ('tree',))
    isles = [line.split(',') for line in w.lines if line.startswith('isle,')]
    if [f[-1] for f in isles].count('0') != 1 or [f[-1] for f in isles].count('1') != 4:
        faults.append('floating land: %s' % [f[-1] for f in isles])
    if not any(line.startswith('b,block-grass') and ',3,' in line for line in w.lines):
        faults.append('a stepping stone was made floating rock')
    if any(float(f[9]) <= 0 or float(f[9]) > 9 for f in isles):
        faults.append('rock under an isle deeper than nine metres, or none')
    # a boss that floats says how wide and long it is
    said = refused(lambda: small().island(20, 20, 3, 0).boss('charge', 'g-blackship', 3, 5.0, 1.0, 'Fixture', hover=0.4))
    if said is None or 'how wide and long' not in said:
        faults.append('a boss that floats with no oval was let through (%s)' % said)
    w = small().island(20, 20, 3, 0).boss('charge', 'g-blackship', 3, 5.0, 1.0, 'Fixture', oval=(1.7, 3.1), hover=0.4)
    line = [l for l in w.lines if l.startswith('boss,')][0].split(',')
    if line[11:] != ['1.7', '3.1', '0.4']:
        faults.append('a boss\'s oval is not on its line: %s' % line[11:])
    line = [l for l in small().island(20, 20, 3, 0).boss('charge', 'c-knight', 3, 3.0, 1.8, 'Fixture').lines if l.startswith('boss,')][0].split(',')
    if len(line) != 11:
        faults.append('a round boss\'s line grew: %s' % line)
    return faults


def repack(text, change):
    out, data = [], []

    def flush():
        if data:
            raw = base64.b64decode(''.join(data))
            if raw[:2] == b'\x1f\x8b':
                raw = gzip.compress(change(gzip.decompress(raw)), 1, mtime=0)
            out.append('         put "%s" after tData' % base64.b64encode(raw).decode('ascii'))
            data.clear()
    for line in text.split('\n'):
        t = line.strip()
        if t.startswith('put "') and t.endswith('" after tData'):
            data.append(t[5:-len('" after tData')])
        else:
            flush()
            out.append(line)
    return '\n'.join(out)


def seams(lines):
    """How far apart the two pieces of ground that meet at each shared edge
    are, at worst, in metres: past a hair, sky shows between them."""
    pieces = []
    for line in lines:
        if line.startswith('ground,'):
            _, x, y, z, a, c, r, cell, _, hs, mats = line.split(',')
            c, r = int(c), int(r)
            h = [float(v) for v in hs.split(';')]
            rows = [h[j * (c + 1):(j + 1) * (c + 1)] for j in range(r + 1)]
            pieces.append((float(x), float(y), float(z), float(a), c, r, float(cell), rows, mats[:c], mats[(r - 1) * c:r * c]))

    def at(p, row, letters, s):
        k = s / p[6] + p[4] / 2
        i = max(0, min(p[4] - 1, int(math.floor(k + 1e-9))))
        return None if letters[i] == '.' else p[1] + p[7][row][i] * (1 - k + i) + p[7][row][i + 1] * (k - i)

    out = []
    for p in pieces:
        t = math.radians(p[3])
        ex, ez = p[0] - math.sin(t) * p[5] * p[6], p[2] - math.cos(t) * p[5] * p[6]
        for q in pieces:
            if q is p or abs(q[0] - ex) + abs(q[2] - ez) > 0.05 or abs((q[3] - p[3] + 180) % 360 - 180) > 0.1:
                continue
            half = min(p[4] * p[6], q[4] * q[6]) / 2
            worst = 0.0
            for i in range(int(half * 8) + 1):
                s = -half + i / 4.0
                a, b = at(p, -1, p[9], s), at(q, 0, q[8], s)
                if a is not None and b is not None:
                    worst = max(worst, abs(a - b))
            out.append(worst)
    return out


def main():
    fails = 0
    # ground (2.3): no sky between two pieces, and the check sees one
    met = 0
    for w in NS['make_worlds']():
        s = seams(w.lines)
        met += len(s)
        if s and max(s) > 0.02:
            print('  FAIL %s: pieces of ground %.2f m apart where they meet' % (w.name, max(s)))
            fails += 1
    if met < 40:
        print('  FAIL only %d places where ground meets ground were found' % met)
        fails += 1
    real = NS['World'].shared
    NS['World'].shared = lambda self, s, w: self.edge(s, w)
    if not any(max(seams(w.lines) or [0]) > 0.02 for w in NS['make_worlds']()):
        print('  FAIL a finer piece that keeps its own edge was let through')
        fails += 1
    NS['World'].shared = real
    for name, world, want in cases():
        errors = world.check()
        if want is None and errors:
            print('  FAIL %s was refused: %s' % (name, errors))
            fails += 1
        if want is not None and not any(want in e for e in errors):
            print('  FAIL %s was let through (%s)' % (name, errors))
            fails += 1
    for fault in skies_faults():
        print('  FAIL %s' % fault)
        fails += 1
    made = NS['block'](NS['make_worlds']())
    other = repack(made, lambda raw: raw)
    if other == made:
        print('  FAIL the fixture did not repack anything')
        fails += 1
    if NS['unpacked'](other) != NS['unpacked'](made):
        print('  FAIL the same worlds packed at another level read as different')
        fails += 1
    if NS['unpacked'](repack(made, lambda raw: raw + b' ')) == NS['unpacked'](made):
        print('  FAIL a world whose text changed reads as the same')
        fails += 1
    if NS['make_worlds']()[0].text() != NS['make_worlds']()[0].text():
        print('  FAIL the same world was laid out two ways')
        fails += 1
    if fails:
        print('test-build-game-worlds: FAILED (%d)' % fails)
        return 1
    print('test-build-game-worlds: OK (bad layouts are refused; a swing, a ship, floating land and their refusals hold; repacked worlds match; a changed one is refused)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
