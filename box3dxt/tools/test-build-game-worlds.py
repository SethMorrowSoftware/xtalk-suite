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

And 3.4's (Copper Canyon): a track's places are the ones the engine test
pins for the game's own (oiTrackAt), round a turn either way and past its
ends; a crossing, a train to ride, a siding and a walk along a trestle are
let through as they are laid, every train with its cars and every car
with the boxes of CARS, a ring of track with a butte and a timbered mouth
at each end, a train that only rests resting out of sight, a bell for
every bell the way waits at; a trestle stands nowhere there is land; a canyon's land, its stepping
pillars too, is rock that goes down into the river, and its planks are
not; a line that runs into a butte it was not given, a butte that stands
in the way's own land, and a plate that is not the one its crate was sent
to are refused.

And 3.5's (Starlight Pier): a track's hills are where the engine test pins
the game's own, and as steep; the bumper cars, a coaster with a lift, a
drop, an arch and bars to jump, and a big wheel with a nest at its top are
let through as they are laid: every kart with its ring and its two quiet
bells, the coaster's rails climbing what its track climbs, a strip that
hurts under every bar at the height of the carts' tops, a coin over every
jump and a place for the test to jump from, an orb that is ridden through
counted as visited, every gondola hung on the wheel's rim and the test's
way taking whichever comes; a pier's land is decks on piles that go down
into the sea, its boardwalks too; a steel coaster stands on posts and a
wooden one on timber; and a hill too fast to stand on, a bar or an arch
where the track is not straight and level, bars one jump does not clear, a
second turn or one the wrong way, a ring with no room to come back down,
and one laid into the land behind it are refused.

And 4.0's dressing (the builder's dress): scenery alone. Every world,
dressed, has every line it had bare, in the same order, and only scenery
("d" lines) after them, and the same routes; nothing dressed stands within
1.4 m of a point of the way or 1.9 m of a route's node; the worlds that
have something to grow do grow it, on fields and on isles' tops alike;
and a stone set down on the way, or a line dressing changed, is seen to.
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


def canyon_small(side=-1):
    """A crossing, a train to ride, a siding, pillars to hop and a walk
    along a trestle: 3.4's pieces. With the siding on the ride's own side
    (1) its line runs through the butte the ride's train goes into."""
    w = small()
    w.pave, w.wall, w.isle = 'p-dock', 'r-block', 'mesa'
    w.crossing()
    w.island(14, 14, 0.0, 0.0)
    w.ride([('s', 40.0)], ('r-loco', 'r-deck', 'r-box'), 1, 1)
    w.island(14, 14, 0.0, 0.0)
    w.siding(side=side, land=12.0)
    w.island(12, 12, 0.0, 0.0)
    w.hops(4, 3.2, 2.6, 0.0, 1.3, True, None, 3.0)
    w.island(12, 12, 2.6, 0.0)
    w.trestle_walk(3, 13.0, -1)
    w.island(14, 14, 0.0, 0.0)
    w.goal(-3)
    return w.trestles()


def canyon_faults():
    faults = []
    # a track's places: the numbers tests/engine-demo-probe.livecodescript
    # pins for the game's oiTrackAt, so the two cannot drift apart unseen
    oval = NS['Track'](1, -18.0, 60.3, 12.0, 90.0, [('s', 36.0), ('c', 180), ('s', 36.0), ('c', 180)])
    turn = NS['Track'](2, 0.0, 60.3, 0.0, 0.0, [('c', -90)])
    for track, d, want in ((oval, 0.0, (-18, 12, 90)), (oval, 36.0, (18, 12, 90)), (oval, 36 + 6 * math.pi, (30, 0, 180)),
                           (oval, 36 + 12 * math.pi, (18, -12, 270)), (oval, -5.0, (-23, 12, 90)),
                           (turn, 6 * math.pi, (-12, 12, -90)), (turn, 6 * math.pi + 4, (-16, 12, -90))):
        got = track.at(d)
        if max(abs(a - b) for a, b in zip(got, want)) > 0.001:
            faults.append('track %d at %.1f m is at %s, and the game has it at %s' % (track.number, d, got, want))
    if max(abs(a - b) for a, b in zip(oval.beside(0.0, 2.0, 1.0), (-17, 14))) > 0.001:
        faults.append('the right of a train that runs east is not south of it: %s' % (oval.beside(0.0, 2.0, 1.0),))
    if abs(oval.length - (72 + 24 * math.pi)) > 0.001 or NS['World'].behind(1) != 11.85 or NS['World'].train_long(('a', 'b', 'c')) != 23.7:
        faults.append('a track\'s length, a car\'s place behind the head or a train\'s length is not what it was measured to be')
    w = canyon_small()
    errors = w.check()
    if errors:
        faults.append('a canyon as it is laid was refused: %s' % errors)
    rows = [line.split(',') for line in w.lines]
    kinds = [r[0] for r in rows]
    # every train has cars, every car the boxes of its model, and every car is a mover
    cars = 0
    for i, r in enumerate(rows):
        if r[0] == 'train' and kinds[i + 1] != 'car':
            faults.append('a train with no car: %s' % r)
        if r[0] == 'car':
            cars += 1
            parts = 0
            while i + 1 + parts < len(rows) and kinds[i + 1 + parts] == 'shippart':
                parts += 1
            if parts != len(NS['CARS'][r[1]]):
                faults.append('a %s of %d boxes where CARS has %d' % (r[1], parts, len(NS['CARS'][r[1]])))
    if cars != w.movers or kinds.count('train') != 4:
        faults.append('%d cars for %d movers, in %d trains' % (cars, w.movers, kinds.count('train')))
    if 'car,r-deck,3,0.5,7.5,11.85,1.13' not in w.lines:
        faults.append('a second car is not where the engine test puts one')
    # a ring of track: a butte and a mouth at each end, the ends laid bare
    # of rails, and a halt of the train's own in the dark; the spur ends
    rings = [r for r in rows if r[0] == 'track' and r[5] == 'loop']
    if len(rings) != 4 or kinds.count('tunnel') != 8 or [r[5] for r in rows if r[0] == 'track'].count('stop') != 1:
        faults.append('%d rings of track with %d tunnel mouths' % (len(rings), kinds.count('tunnel')))
    for t in w.tracks:
        ring = [r for r in rows if r[0] == 'track'][t.number - 1][5] == 'loop'
        if ring != (len(t.bare) == 2):
            faults.append('track %d: a ring whose ends are not hidden, or a spur whose are' % t.number)
        # (a train that only rests between its runs rests in the dark)
        for h in rows:
            if h[0] == 'halt' and int(h[1]) == t.number and h[3] == 't' and not any(lo <= float(h[2]) <= hi for lo, hi in t.bare):
                faults.append('track %d: its train rests at %s m, where it is seen' % (t.number, h[2]))
    if [r[3] for r in rows if r[0] == 'halt' and r[1] == '2'] != ['b', 'a'] or [r[3] for r in rows if r[0] == 'halt'].count('t') != 3:
        faults.append('a train to ride does not wait to be boarded and then to be left, or one that is not ridden does not rest')
    if kinds.count('points') != 1 or kinds.count('signal') != 1 or not any(r[0] == 'src' and r[1] == 'lever' for r in rows):
        faults.append('a siding without its points, its signal or its lever')
    # bells: one line for each, and the way waits only at bells there are
    waits = [node[4] for node in w.route if len(node) > 4 and node[3] == 'bell']
    if kinds.count('bell') != w.bells or len(waits) < 3:
        faults.append('%d bells laid for %d counted; the way waits at %d' % (kinds.count('bell'), w.bells, len(waits)))
    for arg in waits:
        if any(int(k) < 1 or int(k) > w.bells for k in str(arg).split('-')):
            faults.append('the way waits at a bell that is not there: %s' % arg)
    # land: rock into the river, pillars too; planks are planks
    mesas = [r for r in rows if r[0] == 'isle']
    if any(r[1] != 'mesa' for r in mesas) or len([r for r in mesas if r[-1] == '0' and float(r[5]) <= 3.5]) < 4:
        faults.append('a canyon whose land, or whose stepping pillars, are not buttes')
    for r in mesas:
        foot = float(r[3]) - float(r[6]) / 2 - float(r[9])
        if abs(foot - (w.sea_y - 2.0)) > 0.11:
            faults.append('a butte whose rock ends at %.1f, not under the river at %.1f' % (foot, w.sea_y - 2.0))
            break
    if not any(r[0] == 'b' and r[1] == 'p-dock' for r in rows):
        faults.append('a platform of planks was made rock')
    if any(line.startswith('isle,') for line in small().island(8, 8, 3, 0).lines):
        faults.append('a world that asked for none has buttes')
    # a trestle stands nowhere there is land (asked of the lines, not of
    # the method that placed them)
    stands = [r for r in rows if r[0] == 'trestle']
    if len(stands) < 20:
        faults.append('only %d trestles under four rings of track over the deep' % len(stands))
    for r in stands:
        x, y, z = float(r[1]), float(r[2]), float(r[3])
        for m in mesas:
            mx, mz, mw, md = float(m[2]), float(m[4]), float(m[5]), float(m[7])
            if int(float(m[8])) % 180 == 90:
                mw, md = md, mw
            if abs(x - mx) < mw / 2 - 0.3 and abs(z - mz) < md / 2 - 0.3 and float(m[3]) + float(m[6]) / 2 > y - 0.8:
                faults.append('a trestle at %.1f,%.1f stands in the land at %.1f,%.1f' % (x, z, mx, mz))
    # refusals: a line through a butte that is not its own, a butte in the
    # way's land, and a plate that is not its crate's
    errors = canyon_small(1).check()
    for want in ('runs into a mesa', 'a butte at', 'stands in a mesa'):
        if not any(want in e for e in errors):
            faults.append('a siding laid through another line\'s butte was let through: no "%s" in %s' % (want, errors))

    def wrong_plate():
        w = small().island(16, 16, 3, 0)
        w.crate_here(-5.0, 4.0)
        w.source('lever', w.channel(), -9.0, 4.0, 0.0)
        w.plate_here(w.channel(), -5.0, -4.0)
    said = refused(wrong_plate)
    if said is None or 'not the one its crate' not in said:
        faults.append('a plate that is not its crate\'s was let through (%s)' % said)

    def right_plate():
        w = small().island(16, 16, 3, 0)
        w.crate_here(-5.0, 4.0)
        w.plate_here(w.channel(), -5.0, -4.0)
    if refused(right_plate) is not None:
        faults.append('a crate and its plate as they are laid were refused: %s' % refused(right_plate))
    return faults


# 3.5: a coaster's run with all a run may hold: a lift taken slowly, an arch
# on the level at its top, a drop taken fast, a bar alone and two in one jump
FAIR_RUN = (('s', 4.0), ('v', 3.5), ('h', (26.0, 8.0)), ('s', 1.5), ('a', 0), ('s', 1.5), ('v', 9.0), ('h', (26.0, -8.0)),
            ('s', 9.0), ('x', 1), ('s', 14.0), ('x', 2), ('s', 9.0))


def boards():
    """The first deck of a pier: planks on piles over the sea."""
    w = NS['World']('Fixture', '#000000', '#000000', '#ffffff', '#808080', (30, 90), (0, -1, 0), -10.5, -10, 1, -7.5, 'p-dock', 1)
    w.pave, w.wall, w.isle = None, 'p-dock', 'pier'
    return w.begin(12, 12).orb(-4)


def fair_small(run=FAIR_RUN, style='wood', **more):
    """The bumper cars, a coaster and the big wheel with a nest at its
    top: 3.5's pieces."""
    w = boards()
    w.dodgems(2)
    w.island(12, 12, 0.0, 0.0)
    w.coaster(list(run), style, ('a-cart1', 'a-cart'), 1, 1, name='ride', orbs=(0.5,), **more)
    w.island(12, 12, 0.0, 0.0)

    def nest(m):
        m.plat(3.6, 3.6, 0.6, 0.0, 0, 'p-plank', 0.4)
        m.post_under(m.cx, m.cz, m.y - 0.4)
        m.orb(-2.7, 0)
    w.wheel(10.0, 8, 40.0, 1, top=nest)
    w.island(12, 12, 0.0, 0.0)
    w.goal(-3)
    return w.trestles()


def fair_faults():
    faults = []
    CART, CART_TOP, KART, GONDOLA, HANG, BAR, BAR_UP, BAR_GAP = [NS[k] for k in ('CART', 'CART_TOP', 'KART', 'GONDOLA', 'HANG', 'BAR', 'BAR_UP', 'BAR_GAP')]
    # a track's hills: the numbers tests/engine-demo-probe.livecodescript
    # pins for the game's oiTrackAt (x, y, z, yaw and the slope), so the two
    # cannot drift apart unseen
    hills = NS['Track'](1, 0.0, 60.3, -40.0, 0.0, [('s', 10.0), ('h', (20.0, 6.0)), ('s', 10.0), ('h', (24.0, -6.0)), ('s', 46.0), ('c', 90), ('s', 10.0)])
    for d, want in ((5.0, (0, 60.3, -35, 0, 0)), (15.0, (0, 61.178680, -25, 0, 0.333216)), (20.0, (0, 63.3, -20, 0, 0.471239)),
                    (30.0, (0, 66.3, -10, 0, 0)), (35.0, (0, 66.3, -5, 0, 0)), (52.0, (0, 63.3, 12, 0, -0.392699)), (64.0, (0, 60.3, 24, 0, 0))):
        x, z, yaw = hills.at(d)
        y, slope = hills.up(d)
        if max(abs(a - b) for a, b in zip((x, y, z, yaw, slope), want)) > 0.001:
            faults.append('a track with hills is at %s at %.0f m, and the game has it at %s' % ((x, y, z, yaw, slope), d, want))
    if abs(hills.up(200.0)[0] - 60.3) > 0.001 or hills.up(200.0)[1] or hills.up(-3.0) != (60.3, 0.0) or abs(hills.rise) > 1e-9:
        faults.append('a track with hills is not level before its beginning and past its end')
    w = fair_small()
    errors = w.check()
    if errors:
        faults.append('a fair as it is laid was refused: %s' % errors)
    rows = [line.split(',') for line in w.lines]
    kinds = [r[0] for r in rows]
    tracks = [r for r in rows if r[0] == 'track']
    # the bumper cars: a ring of four quarter turns for each kart, by turns
    # one way round and the other; a kart is a train of one, of its own
    # kind; two quiet bells to a ring, and the way waits only at bells
    # there are; an orb in the middle of every ring
    trains = [(r, rows[i + 1]) for i, r in enumerate(rows) if r[0] == 'train']
    if [t[4] for t, _ in trains] != ['kart', 'kart', 'coaster']:
        faults.append('two karts and a coaster are trains of the kinds %s' % [t[4] for t, _ in trains])
    for i, (t, car) in enumerate(trains[:2]):
        ring = tracks[int(t[1]) - 1]
        turn = 'c5:%d' % (90 if i % 2 == 0 else -90)
        if ring[5:] != ['loop'] + [turn] * 4:
            faults.append('kart %d drives %s, not a ring of four quarter turns its own way round' % (i + 1, ring[5:]))
        if car[:5] != ['car', car[1]] + [NS['n'](v) for v in KART] or not car[1].startswith('a-kart'):
            faults.append('a kart is not a kart\'s slab: %s' % car)
        if kinds[rows.index(t) + 2] == 'car':
            faults.append('a kart is a train of more than one')
    bells = [r for r in rows if r[0] == 'bell']
    if len(bells) != 4 or w.bells != 4 or any(r[7:] != ['quiet', '1.3'] for r in bells) or sorted(r[5] for r in bells) != ['1', '1', '2', '2']:
        faults.append('two rings of bumper cars with the bells %s' % [r[5:] for r in bells])
    for r in bells:
        # (a bell stands where its ring is at the metres it listens for)
        x, z, _ = w.tracks[int(r[5]) - 1].at(float(r[6]))
        if abs(x - float(r[1])) > 0.01 or abs(z - float(r[3])) > 0.01:
            faults.append('the bell at %s,%s listens for a kart at %s m, which is at %.2f,%.2f' % (r[1], r[3], r[6], x, z))
    waits = [node[4] for node in w.route if len(node) > 4 and node[3] == 'bell']
    if waits != [1, 2, 3, 4]:
        faults.append('the way through two rings waits at the bells %s' % waits)
    for r in tracks[:2]:
        # (a ring begins where the way goes into it, heading across it)
        mid = (float(r[1]), float(r[3]) - 5.0)
        if not any(o[0] == 'o' and abs(float(o[1]) - mid[0]) < 0.01 and abs(float(o[3]) - mid[1]) < 0.01 for o in rows):
            faults.append('no orb in the middle of the ring at %s,%s' % mid)
    # the coaster: a ring that climbs and falls the same, slow before its
    # lift and fast only from the top; boarded where it says to jump the
    # bars, then left
    ride = tracks[2]
    t = w.tracks[2]
    if ride[5] != 'loop' or [s for s in ride[6:] if s.startswith('h')] != ['h26:8', 'h26:-8'] or abs(t.rise) > 0.001:
        faults.append('a coaster\'s track is %s' % ride[5:])
    lift = [s for s in t.segs if s[7] > 0][0]
    marks = [(float(r[2]), float(r[3])) for r in rows if r[0] == 'speed' and r[1] == '3']
    if marks != sorted(marks) or len(marks) != 3 or marks[0][0] > lift[0] or marks[0][1] != 3.5 or marks[1][0] < lift[0] + lift[1] or marks[1][1] != 9.0:
        faults.append('a coaster with a lift from %.0f to %.0f m is told how fast at %s' % (lift[0], lift[0] + lift[1], marks))
    halts = [r for r in rows if r[0] == 'halt']
    if [r[1:2] + r[3:] for r in halts] != [['3', 'b', 'bars'], ['3', 'a', '2']] or not float(halts[0][2]) < lift[0] < marks[2][0] < float(halts[1][2]) + 20:
        faults.append('a coaster\'s halts: %s' % halts)
    if [c[:5] for tr, c in trains[2:]] != [['car', 'a-cart1'] + [NS['n'](v) for v in CART]]:
        faults.append('a coaster\'s first cart is not a cart\'s slab: %s' % trains[2][1])
    if kinds.count('car') + kinds.count('ship') != w.movers:
        faults.append('%d cars and %d gondolas for %d movers' % (kinds.count('car'), kinds.count('ship'), w.movers))
    # its rails on a hill climb what the track climbs, each length tipped
    # nose up (less than 0) where it climbs
    climbed, along = 0.0, 0.0
    for r in rows:
        if r[0] == 'u' and r[1] == 'a-hill':
            ahead = float(ride[3]) - float(r[4])
            if lift[0] < ahead < lift[0] + lift[1]:
                tip = math.radians(float(r[9]))
                climbed -= float(r[7]) * NS['HILL_UNIT'] * math.sin(tip)
                along += float(r[7]) * NS['HILL_UNIT'] * math.cos(tip)
                if tip >= 0 or abs(float(r[3]) - t.up(ahead)[0]) > 0.12:
                    faults.append('a rail %.1f m up a lift is at %s, tipped %s' % (ahead - lift[0], r[3], r[9]))
    if abs(climbed - 8.0) > 0.05 or abs(along - 26.0) > 0.05:
        faults.append('the rails of a lift of 8 m in 26 climb %.2f m in %.2f' % (climbed, along))
    if sum(1 for r in rows if r[0] == 'd' and r[1] == 'a-arch') != 1:
        faults.append('a coaster with an arch in its run has none over its track')
    # the bars: a strip that hurts at the height of the carts' tops under
    # every one, as wide as the cart; two posts each; a coin over every
    # jump and no other near; and the test jumps before each jump's first
    strips = [r for r in rows if r[0] == 'z']
    bars = [r for r in rows if r[0] == 'u' and r[1] == 'a-bar']
    top = t.y + CART_TOP
    if len(strips) != 3 or len(bars) != 3:
        faults.append('three bars in a run are %d strips and %d bars' % (len(strips), len(bars)))
    for strip, bar in zip(strips, bars):
        if strip[1] != bar[2] or strip[3] != bar[4] or abs(float(strip[2]) - top) > 0.001 or strip[4:] != [NS['n'](BAR[0] - 0.2), '1']:
            faults.append('the strip %s is not under the bar %s, at the carts\' tops and as wide as a cart' % (strip, bar))
        if abs(float(bar[3]) - (top + BAR_UP + BAR[1] / 2)) > 0.006 or bar[5:8] != [NS['n'](v) for v in BAR]:
            faults.append('a bar is not just over the carts\' tops, or not its size: %s' % bar)
    if len(bars) == 3 and abs(abs(float(bars[2][4]) - float(bars[1][4])) - BAR_GAP) > 0.001:
        faults.append('two bars of one jump are not %s m apart' % BAR_GAP)
    posts = [r for r in rows if r[0] == 'u' and r[1] == 'a-post']
    if len(posts) != 2 * len(bars) + 2 + 2:
        faults.append('%d posts for three bars, an arch, a gantry and a nest' % len(posts))
    coins = [(float(r[2]), float(r[3]), float(r[4])) for r in rows if r[0] == 'i' and r[1] == 'coin']
    jumps = [(float(bars[0][4]), 3.0), ((float(bars[1][4]) + float(bars[2][4])) / 2, 2.5 + BAR_GAP / 2)] if len(bars) == 3 else []
    for z, lead in jumps:
        over = [c for c in coins if abs(c[0] - float(bars[0][2])) < 1.0 and abs(c[2] - z) < 5.4]
        if len(over) != 1 or abs(over[0][1] - (top + 2.2)) > 0.001 or abs(over[0][2] - z) > 0.001:
            faults.append('the coins near the jump at %.1f are %s' % (z, over))
        # (the train runs toward lesser z here)
        if not any(len(node) > 4 and node[3] == 'rj' and node[4] == w.movers - 8 and abs(node[2] - (z + lead)) < 0.001 and abs(node[1] - top) < 0.001 for node in w.route):
            faults.append('the test is not told to jump %.1f m before the jump at %.1f' % (lead, z))
    if sum(1 for node in w.route if len(node) > 4 and node[3] == 'rj') != 2:
        faults.append('three bars in two jumps are not two places to jump from')
    if [node[3:] for node in w.route if len(node) > 4 and node[3] in ('b', 'r')][:2] != [('b', w.movers - 8), ('r', w.movers - 8)]:
        faults.append('the test does not board the coaster\'s second cart and leave it')
    # an orb that is ridden through: over the track, and counted as visited
    if len(w.rode) != 1 or not any(r[0] == 'o' and abs(float(r[1]) - w.rode[0][0]) < 0.01 and abs(float(r[3]) - w.rode[0][1]) < 0.01
                                   and abs(float(r[2]) - (t.up(float(ride[3]) - w.rode[0][1])[0] + CART_TOP + 1.1)) < 0.01 for r in rows):
        faults.append('a ridden orb is not over the track where a rider passes: %s' % w.rode)
    # the big wheel: its gondolas, then the wheel that names the first of
    # them; every place a gondola stops is on the rim, HANG under its pin;
    # each begins a place further round; the lowest is boarded from the deck
    ships = [i for i, k in enumerate(kinds) if k == 'ship']
    wheel = [r for r in rows if r[0] == 'wheel']
    if len(ships) != 8 or len(wheel) != 1 or kinds[ships[-1] + 1] != 'wheel' or ships != list(range(ships[0], ships[0] + 8)):
        faults.append('a wheel of eight is %d gondolas and %d wheels, or they are not together' % (len(ships), len(wheel)))
    else:
        wl = wheel[0]
        first = w.movers - 7
        if wl[5:8] != ['10', '8', str(first)] or wl[10] != NS['n'](HANG):
            faults.append('the wheel\'s line does not name its size, its gondolas and their hang: %s' % wl)
        hub = (float(wl[1]), float(wl[2]), float(wl[3]))
        deck = [r for r in rows if r[0] == 'isle' and r[5:8] == ['8', '1', '14']][0]
        floor = float(deck[3]) + 0.5
        for k, i in enumerate(ships):
            r = rows[i]
            if r[1:5] != ['a-gondola'] + [NS['n'](v) for v in GONDOLA] or len(r) != 8 + 3 * 32:
                faults.append('a gondola\'s line is %s... of %d' % (r[:8], len(r)))
                break
            # (sixteen places, and at every other one it stops: three of the same)
            pts = [tuple(float(v) for v in r[8 + 3 * j:11 + 3 * j]) for j in range(32)]
            if any(abs(math.hypot(p[2] - hub[2], p[1] + HANG - hub[1]) - 10.0) > 0.011 or abs(p[0] - hub[0]) > 0.001 for p in pts):
                faults.append('gondola %d stops off the rim' % (k + 1))
            low = min(pts, key=lambda p: p[1])
            if abs(low[1] + GONDOLA[1] / 2 - (floor + 0.2)) > 0.011:
                faults.append('gondola %d is lowest at %.2f, and the deck is at %.2f' % (k + 1, low[1], floor))
            want = math.radians(360.0 * k / 8)
            if abs(pts[0][1] + HANG - (hub[1] - 10.0 * math.cos(want))) > 0.011 or pts[0] != pts[1] or pts[0] != pts[2] or pts[2] == pts[3]:
                faults.append('gondola %d does not begin %d places round, or does not stop there' % (k + 1, k))
        # the test takes whichever gondola comes: on at the bottom, off a
        # quarter round at the gantry, or (the side way) at the very top
        want = '%d 8' % first
        main = [node for node in w.route if len(node) > 4 and node[4] == want]
        side = [node for r in w.side_routes for node in r if len(node) > 4 and node[4] == want]
        if [node[3] for node in main] != ['b', 'r'] or [node[3] for node in side] != ['b', 'r']:
            faults.append('the way and its side way do not each board whichever gondola comes and leave it: %s, %s' % (main, side))
        elif abs(main[1][1] - main[0][1] - 10.0) > 0.001 or abs(side[1][1] - side[0][1] - 20.0) > 0.001:
            faults.append('the gantry is not a quarter of the way round, or the nest not at the top')
    # land: decks on piles that go down into the sea, boardwalks too; what
    # is asked for in planks is planks
    isles = [r for r in rows if r[0] == 'isle']
    if any(r[1] != 'pier' or r[-1] != '0' for r in isles) or len([r for r in isles if r[5] == '4' and r[6] == '0.5']) < 6:
        faults.append('a pier whose decks, or whose boardwalks, are not decks on piles')
    for r in isles:
        foot = float(r[3]) - float(r[6]) / 2 - float(r[9])
        if abs(foot - (w.sea_y - 1.5)) > 0.06:
            faults.append('a deck whose piles end at %.1f, not in the sea at %.1f' % (foot, w.sea_y - 1.5))
            break
    if sum(1 for r in rows if r[0] == 'b' and r[1] == 'p-plank') != 2:
        faults.append('a gantry and a nest of planks were made decks on piles')
    # a wooden coaster stands on timber, a steel one on posts
    steel = [line.split(',') for line in fair_small(style='steel').lines]
    wide = [r for r in steel if r[0] == 'u' and r[1] == 'a-post' and r[5] == '0.9' and r[7] == '0.9']
    if kinds.count('trestle') < 40 or any(r[0] == 'trestle' for r in steel) or len(wide) < 30 + 2:
        faults.append('%d trestles under a wooden coaster; %d trestles and %d posts under a steel one'
                      % (kinds.count('trestle'), sum(1 for r in steel if r[0] == 'trestle'), len(wide)))
    if not any(r[0] == 'u' and r[1] == 'a-hill2' for r in steel) or any(r[0] == 'u' and r[1] == 'a-hill' for r in steel):
        faults.append('a steel coaster is not laid in its own rails')
    # refusals, each with a run that is good but for the one thing
    lift = (('s', 4.0), ('v', 3.5), ('h', (26.0, 8.0)))
    for what, lay, want in (
            ('a hill taken too fast to stand on', lambda: fair_small(lift + (('s', 3.0), ('v', 9.0), ('h', (12.0, -8.0)), ('s', 20.0))), 'too fast to stand on'),
            ('a bar a metre before a drop', lambda: fair_small(lift + (('s', 3.0), ('x', 1), ('s', 1.0), ('v', 9.0), ('h', (26.0, -8.0)), ('s', 9.0))), 'has a bar at'),
            ('a bar a metre past a drop', lambda: fair_small(lift + (('s', 3.0), ('v', 9.0), ('h', (26.0, -8.0)), ('s', 1.0), ('x', 1), ('s', 12.0))), 'has a bar at'),
            ('a bar a metre before the turn', lambda: fair_small(FAIR_RUN + (('x', 1), ('s', 1.0), ('c', -90), ('s', 12.0))), 'has a bar at'),
            ('a bar a metre past the turn', lambda: fair_small(FAIR_RUN + (('c', -90), ('s', 1.0), ('x', 1), ('s', 12.0))), 'has a bar at'),
            ('an arch where a hill ends', lambda: fair_small(lift + (('a', 0), ('s', 3.0), ('v', 9.0), ('h', (26.0, -8.0)), ('s', 9.0))), 'has an arch at'),
            ('an arch where a hill begins', lambda: fair_small(lift + (('s', 3.0), ('a', 0), ('v', 9.0), ('h', (26.0, -8.0)), ('s', 9.0))), 'has an arch at'),
            ('an arch where the turn ends', lambda: fair_small(FAIR_RUN + (('c', -90), ('a', 0), ('s', 12.0))), 'has an arch at'),
            ('two bars taken too slowly for one jump', lambda: fair_small(lift + (('s', 3.0), ('v', 4.0), ('h', (26.0, -8.0)), ('s', 9.0), ('x', 2), ('s', 9.0))), 'does not clear'),
            ('three bars in one jump', lambda: fair_small(lift + (('s', 3.0), ('v', 9.0), ('h', (26.0, -8.0)), ('s', 9.0), ('x', 4), ('s', 12.0))), 'does not clear'),
            ('a ring with no room to come back down', lambda: fair_small((('s', 2.0), ('v', 3.0), ('h', (20.0, 20.0)), ('s', 2.0)), plat=6.0), 'no room to come back'),
            ('a ring laid into the land behind it', lambda: fair_small(lead=4.0), 'runs into'),
            ('a second quarter turn', lambda: fair_small(FAIR_RUN + (('c', -90), ('s', 8.0), ('c', -90), ('s', 8.0))), 'one quarter turn'),
            ('a turn away from its side', lambda: fair_small(FAIR_RUN + (('c', 90), ('s', 8.0))), 'one quarter turn')):
        try:
            got = '; '.join(lay().check())
        except ValueError as e:
            got = str(e)
        if want not in got:
            faults.append('%s was let through (%s)' % (what, got))
    # (and the same runs' good twins: one turn toward its side, a bar and an
    # arch on the level, two bars at speed)
    for what, lay in (('one quarter turn toward its side', lambda: fair_small(FAIR_RUN + (('c', -90), ('s', 8.0)))),
                      ('a bar and an arch three metres from a turn', lambda: fair_small(FAIR_RUN + (('x', 1), ('s', 3.0), ('c', -90), ('s', 3.0), ('a', 0), ('x', 1), ('s', 12.0)))),
                      ('a run that ends lower than it began', lambda: fair_small(lift + (('s', 3.0), ('v', 9.0), ('h', (30.0, -10.0)), ('s', 9.0), ('x', 2), ('s', 9.0))))):
        w = lay()
        errors = w.check()
        if errors:
            faults.append('%s was refused: %s' % (what, errors))
    # (the last one's way back is a lift of its own, taken slowly, and the
    # train has its own speed again at the top of it)
    back = [s for s in w.tracks[2].segs if s[7] > 0][-1]
    marks = [(float(r[2]), float(r[3])) for r in (line.split(',') for line in w.lines) if r[0] == 'speed' and r[1] == '3']
    slow = any(abs(m - (back[0] - 1.0)) < 0.01 and v == 4.0 for m, v in marks)
    again = any(abs(m - (back[0] + back[1])) < 0.01 and v == 7.0 for m, v in marks)
    if abs(back[7] - 2.0) > 0.001 or not slow or not again:
        faults.append('a run that ends 2 m lower comes back up %.1f m from %.1f to %.1f m, told how fast at %s' % (back[7], back[0], back[0] + back[1], marks))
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


def dress_problems(bare, dressed):
    """What dressing did beyond adding scenery off the way: bare and dressed
    are the same world laid twice, once with dress() kept from running."""
    out = []
    if dressed.lines[:len(bare.lines)] != bare.lines:
        out.append('%s: dressing changed a line the world already had' % dressed.name)
    for l in dressed.lines[len(bare.lines):]:
        v = l.split(',')
        if v[0] != 'd':
            out.append('%s: dressing added a line that is not scenery: %s' % (dressed.name, l))
            continue
        x, z = float(v[2]), float(v[4])
        for p in dressed.path:
            if math.hypot(x - p[0], z - p[2]) < 1.4:
                out.append('%s: %s at %.1f,%.1f stands on the way' % (dressed.name, v[1], x, z))
                break
        else:
            for p in dressed.route:
                if math.hypot(x - p[0], z - p[2]) < 1.9:
                    out.append('%s: %s at %.1f,%.1f stands at a node of the route' % (dressed.name, v[1], x, z))
                    break
    if bare.routes() != dressed.routes():
        out.append('%s: dressing changed a route' % dressed.name)
    return out


def dress_faults():
    out = []
    bare = NS['make_worlds']()
    for w in bare:
        w.dressed = True
        w.text()
    grown = {}
    dressed = NS['make_worlds']()
    for b, d in zip(bare, dressed):
        d.text()
        out += dress_problems(b, d)
        grown[d.name] = len(d.lines) - len(b.lines)
    # the valleys, an isle of fields and floating tops, and the buttes
    for name in ('Buccaneer Bay', 'Windmill Vale', 'Galleon Skies', 'Copper Canyon', 'Orb Summit'):
        if grown.get(name, 0) < 100:
            out.append('%s: only %d things grew (dressing reached too little)' % (name, grown.get(name, 0)))
    # the check bites: a stone on the way, and a line of the world changed
    b, d = bare[0], dressed[0]
    p = d.path[len(d.path) // 2]
    d.lines.append('d,stones,%.2f,%.2f,%.2f,0.0,1.0' % (p[0], p[1], p[2]))
    if not any('on the way' in e for e in dress_problems(b, d)):
        out.append('a stone dressed onto the way was let through')
    d.lines.pop()
    k = next(i for i, l in enumerate(d.lines) if l.startswith('b,'))
    d.lines[k] += ' '
    if not any('changed a line' in e for e in dress_problems(b, d)):
        out.append('a line changed by dressing was let through')
    return out


def cannon_faults():
    """4.1: a cannon points where it fires, and a ship's gun the way its
    ball goes; one turned about is seen. (Every cannon of the game stood
    backwards until seth's game of 2026-12-06: its turn was the turtle's
    heading, and Kenney's cannon has its muzzle the other way.)"""
    faults = []
    w = small()
    w.cannon(26, 8, 14, 14)
    w.goal(-3)
    errors = w.check()
    if any('cannon' in e for e in errors):
        faults.append('a cannon as it is laid was refused: %s' % errors)
    line = [l for l in w.lines if l.startswith('cannon,')]
    if len(line) != 1:
        return faults + ['a cannon that is %d lines' % len(line)]
    v = line[0].split(',')
    x, z, turn, tx, tz = float(v[1]), float(v[3]), float(v[4]), float(v[5]), float(v[7])
    a = math.radians(turn)
    # (the game's yaw: a turn of 0 is +z, and its sine is the x of it)
    if (math.sin(a) * (tx - x) + math.cos(a) * (tz - z)) / math.hypot(tx - x, tz - z) < 0.999:
        faults.append('a cannon at %s,%s turned %s does not point at %s,%s' % (v[1], v[3], v[4], v[5], v[7]))
    v[4] = str((turn + 180) % 360)
    w.lines[w.lines.index(line[0])] = ','.join(v)
    if not any('does not point where it fires' in e for e in w.check()):
        faults.append('a cannon with its back to where it fires was let through')
    # a ship's gun
    w = skies_small()
    if any('gun' in e for e in w.check()):
        faults.append("a ship's gun as it is laid was refused")
    gun = [l for l in w.lines if l.startswith('d,g-cannon,')]
    if len(gun) != 1:
        return faults + ['a ship with one gun on her way that has %d' % len(gun)]
    v = gun[0].split(',')
    v[5] = str((float(v[5]) + 180) % 360)
    w.lines[w.lines.index(gun[0])] = ','.join(v)
    if not any('does not point the way its ball goes' in e for e in w.check()):
        faults.append("a ship's gun with its back to her was let through")
    # and every cannon of the game itself
    met = 0
    for world in NS['make_worlds']():
        for l in world.lines:
            if l.startswith('cannon,'):
                met += 1
    if met < 3:
        faults.append('only %d cannons were found in the game' % met)
    return faults


def crate_train_faults():
    """4.1: the trains between a crate that follows and its plate wait
    for it, and one that does not is seen. (Copper Canyon's two were
    ridden without it, to where no train goes back, until the audit of
    2026-12-06.)"""
    faults = []
    w = small()
    w.pave, w.wall, w.isle = 'p-dock', 'r-block', 'mesa'
    w.island(20, 20, 3, 0)
    w.crate_here(-5.0, 4.0)
    w.change(46.0, 52.0, ('r-loco', 'r-deck', 'r-coal'), ('r-loco', 'r-deck', 'r-tank'), 1, 1, 1)
    w.island(20, 20, 0.0, 0.0)
    w.plate_here(w.channel(), -5.0, -4.0)
    w.goal(-3)
    w.trestles()
    if any('does not wait for it' in e for e in w.check()):
        faults.append('two trains that wait for their crate were refused')
    halts = [l for l in w.lines if l.startswith('halt,') and l.split(',')[3] == 'b']
    if len(halts) != 2 or any(l.split(',')[4] != 'crate' for l in halts):
        return faults + ['the two trains of a change with a crate do not both wait for it: %s' % halts]
    w.lines[w.lines.index(halts[1])] = halts[1][:-len('crate')]
    if not any('does not wait for it' in e for e in w.check()):
        faults.append('a train that leaves without the crate was let through')
    # a ride laid there waits too, and one laid where no crate is owed does not
    w = small()
    w.pave, w.wall, w.isle = 'p-dock', 'r-block', 'mesa'
    w.island(20, 20, 3, 0)
    w.ride([('s', 40.0)], ('r-loco', 'r-deck', 'r-box'), 1, 1)
    w.island(20, 20, 0.0, 0.0)
    w.crate_here(-5.0, 4.0)
    w.ride([('s', 40.0)], ('r-loco', 'r-deck', 'r-box'), 1, 1)
    halts = [l.split(',')[4] for l in w.lines if l.startswith('halt,') and l.split(',')[3] == 'b']
    if halts != ['', 'crate']:
        faults.append('rides before and after a crate is given ask for %s' % halts)
    # and the game's own: Copper Canyon's two
    met = sum(1 for world in NS['make_worlds']() for l in world.lines if l.startswith('halt,') and l.endswith(',b,crate'))
    if met != 2:
        faults.append('%d trains of the game wait for a crate, and Copper Canyon has two' % met)
    return faults


def facing_faults():
    """4.2: scenery looks where it was turned to look. FRONT's turn is
    added to the one a world asks for, so a model made back to front or
    sideways still shows its front; a place's set pieces look at the way
    and its guns away from it, a border's hedge runs along the border, a
    landmark looks back down the way, and what stands on an isle's rim
    never looks out over the edge or on; and one turned about is seen.
    (Until seth asked for the first ten isles to be gone over, 2026-12-07,
    every set piece of every plan had its back to the way.)"""
    faults = []
    front = NS['FRONT']
    # every model FRONT and GUNS name is one the game carries
    game = open(NS['GAME'], encoding='utf-8').read()
    for name in sorted(set(front) | set(NS['GUNS'])):
        if 'case "%s.obj"' % name not in game:
            faults.append('%s, which is given a front, is no model of the game' % name)
    if not all(front[k] in (90, 180, 270) for k in front):
        faults.append('a front that is no quarter turn')

    def turn_of(w, model):
        got = [float(l.split(',')[5]) for l in w.lines if l.startswith('d,%s,' % model)]
        return got[0] if len(got) == 1 else None

    # a plan of one place: a model made the usual way round, one made back
    # to front, one made sideways and a gun, right of a way that goes north
    plan = {'posts': 'c-lamp', 'border': ['c-hedge'], 'places': [['y-rack', 'c-banner', 'y-statue', 'j-head', 'p-cannon']]}
    w = valley()
    w.land(36, 30, 0, 0, plan).place(-19, 8.4)
    home(w)
    errors = w.check()
    if any('look' in e or 'aimed' in e for e in errors):
        faults.append('a place as it is laid was refused: %s' % errors)
    # (a turn of 0 looks along +z and of 270 along -x, which is where the
    # way is from a place on its right)
    want = {'y-statue': 270.0, 'j-head': 90.0, 'c-banner': 0.0, 'p-cannon': 90.0}
    for model in sorted(want):
        if turn_of(w, model) != want[model]:
            faults.append("a place's %s is turned %s, and to do as it should it is turned %s" % (model, turn_of(w, model), want[model]))
    hedges = sorted(set(float(l.split(',')[5]) for l in w.lines if l.startswith('d,c-hedge,')))
    if not hedges or any(t not in (0.0, 180.0) for t in hedges):
        faults.append("a border's hedges, which are long along z, are turned %s: they do not run along the border" % hedges)
    for model, said in (('y-statue', 'does not look at the way'), ('j-head', 'does not look at the way'), ('p-cannon', 'not aimed away')):
        line = [l for l in w.lines if l.startswith('d,%s,' % model)][0]
        v = line.split(',')
        v[5] = str((float(v[5]) + 180) % 360)
        at = w.lines.index(line)
        w.lines[at] = ','.join(v)
        if not any(said in e for e in w.check()):
            faults.append('a %s turned about in its place was let through' % model)
        w.lines[at] = line
        w.errors = [e for e in w.errors if said not in e]
    # a box takes the turn that was asked for, whatever FRONT adds: its
    # width lies along the front of what it is the box of
    w = valley()
    w.prop('c-hedge', -4, 3, 0, 0, 1.0, (2.4, 1.6, 1.0))
    box = [l for l in w.lines if l.startswith('n,') and l.endswith(',2.4,1.6,1,0')]
    if turn_of(w, 'c-hedge') != 90.0 or len(box) != 1:
        faults.append("a hedge asked to look back down the way is turned %s, its box %s" % (turn_of(w, 'c-hedge'), box))
    # a landmark looks back down the way: a mill, made back to front, 180
    w = valley()
    w.landmark('v-mill', 7, 0)
    if turn_of(w, 'v-mill') != 180.0:
        faults.append('a windmill on the cliff ahead is turned %s: its sails are not to whoever walks up' % turn_of(w, 'v-mill'))
    # an isle's rim: every pair looks in or back, and one that looks out is seen
    w = small()
    w.island(12, 12, 2.0, 0.0, ('t-arcade',), 8)
    w.goal(-3)
    if any('rim' in e for e in w.check()):
        faults.append("an isle's rim as it is laid was refused")
    rim = [l for l in w.lines if l.startswith('d,t-arcade,')]
    if len(rim) != 8:
        return faults + ["an isle asked for eight things on its rim has %d" % len(rim)]
    for l in rim:
        v = l.split(',')
        # (the isle lies north of the start, about x = 0: in is toward 0)
        t = math.radians(float(v[5]))
        if math.sin(t) * (1 if float(v[2]) > 0 else -1) > 0.1 or math.cos(t) < -0.1:
            faults.append("a cabinet on an isle's rim at %s,%s is turned %s: its back is to the isle or to whoever comes" % (v[2], v[4], v[5]))
    v = rim[0].split(',')
    v[5] = str(90.0 if float(v[2]) > 0 else 270.0)
    w.lines[w.lines.index(rim[0])] = ','.join(v)
    if not any('rim that looks away' in e for e in w.check()):
        faults.append("a cabinet on an isle's rim that looks out over its edge was let through")
    # and the game's own: its plans' places are all held to this
    held = sum(len(world.faces) for world in NS['make_worlds']())
    if held < 400:
        faults.append('only %d things of the game are held to where they look' % held)
    return faults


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
    for fault in skies_faults() + canyon_faults() + fair_faults() + dress_faults() + cannon_faults() + crate_train_faults() + facing_faults():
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
    print('test-build-game-worlds: OK (bad layouts are refused; a swing, a ship, floating land and their refusals hold; a railway, its buttes and their refusals hold; the rides of a fair, its pier and their refusals hold; dressing is scenery off the way, and a stray is seen; a cannon points where it fires, and one turned about is seen; trains wait for a crate on its way, and one that does not is seen; scenery looks where it was turned to look, and one turned about is seen; repacked worlds match; a changed one is refused)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
