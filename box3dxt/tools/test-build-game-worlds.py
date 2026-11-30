#!/usr/bin/env python3
"""Fixture test for tools/build-game-worlds.py (root CLAUDE.md: fixture
before gate). Proves that its checks bite: a jump too far, a step too high,
a path that blocks itself and a world without a gate home are refused, a
good one is not; that the carried block, packed another way, still matches;
and that a world changed by a byte does not.
"""
import base64
import gzip
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NS = {'__name__': 'build_game_worlds', '__file__': os.path.join(HERE, 'build-game-worlds.py')}
exec(compile(open(NS['__file__'], encoding='utf-8').read(), NS['__file__'], 'exec'), NS)


def small():
    w = NS['World']('Fixture', '#000000', '#000000', '#ffffff', '#808080', (30, 90), (0, -1, 0), -9, -10, 1, -4, 'block-grass', 1)
    return w.begin(12, 12).orb(-4)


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


def main():
    fails = 0
    for name, world, want in cases():
        errors = world.check()
        if want is None and errors:
            print('  FAIL %s was refused: %s' % (name, errors))
            fails += 1
        if want is not None and not any(want in e for e in errors):
            print('  FAIL %s was let through (%s)' % (name, errors))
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
    print('test-build-game-worlds: OK (bad layouts are refused; repacked worlds match; a changed one is refused)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
