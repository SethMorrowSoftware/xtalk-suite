#!/usr/bin/env python3
"""build-game-worlds.py - make Orb Island's worlds from the second on and
carry them into the game script.

World 1 is the island, built by hand in the game. The others are laid out
HERE, with a turtle that walks the level: each call puts the next piece
(an island, a row of stepping blocks, a ferry, a lift, a spring ...) at
the end of the last, so the distances a player must jump are the numbers
in the calls, and the way through the level is known. That way is written
twice: into the world, where the camera follows it, and into
tests/orb-routes.txt, which tests/engine-worlds.lc plays with the
keyboard, so a level nobody could finish fails the engine test.

The worlds travel in the game as text (a piece a line, see oiWorldBuild),
gzipped and base64ed between the GAME WORLDS markers, beside the map's
pictures (examples/models/thumbs/, made by hand from the game itself).

Two checks run on every world: no piece may stand in the way of another
(a later stretch of path must pass well over or under an earlier one, or
beside it), and no jump may be longer or higher than the player makes
with room to spare.

Since 3.2 a far isle is laid with pieces that ask for several things at
once, each a method below with its reasons: a valley that widens (taper)
into courts 60 m across, masonry of any size with a real texture (stone,
stone_bridge, pyramid, ruin_wall), a wall of the switch blocks that stops
a lamp's light (swall), a lamp whose mirrors have exactly one way home
(lamp_and_mirrors), and the puzzles built of them: sun_crossing (mirrors
reached in one colour of the switch blocks each), fire_crossing (torches
and the blocks against one clock), crate_step (a key on a ledge, a crate
the step up) and three_seals (a crystal, a plate and torches on one gate).
The vale's second half adds two of dominoes: amplifier (a chain of growing
ones, each felled by the one before, whose giant falls across a stream and
is the bridge; laid only at the gap and the growth the engine was seen to
fell) and shuttered_lamp (one line with a domino caged in switch bars, a
switch wall across it and a lamp its last domino stands in).

Since 3.3 (Galleon Skies) there are pieces that CARRY the player over the
deep: swings (a seat on a cosine-sampled arc, laid only as hard-pushed as
a seat was seen on the engine to carry: SWING_PUSH), pier, ship (Kenney's
galleon as ONE mover of the SHIP_PARTS boxes, measured off the model, that
waits to be boarded; guns that fire across her way; `beside` lays a second
ship gangway to gangway with the first one's far place) and ashore. Where
something sails or swings is a lane (self.lanes) that far scenery keeps out
of. A world that sets `isle` has its land emitted as rock that floats
("isle" lines), its far scenery too, and cloudsea lays Kenney's clouds in
the mist under it. A boss may be given an oval and a float (boss).

Since 3.4 (Copper Canyon) there is a RAILWAY. A Track here is the game's
own (oiTrackAt: straights and quarter turns of BEND metres), so a piece
can ask where a train will be: rails lays one with Kenney's rails along
it, train puts an engine and cars on it (each car a mover, its boxes
measured off the model: CARS), halt says where it stops and for what,
tunnel stands a butte over where a ring of track goes out of sight, and
trestles, called last, puts timber under every metre that is over the
deep. The pieces a level is laid with are built of those: crossing (a
line met on foot, with a bell), ride (a train boarded at one platform
and left at the next, with beams and coins over its load, and a signal
if it is `held`), change (out of one train into another, a crate in
hand: crate_here and plate_here), trestle_walk (along the line itself,
from bay to bay between an express's runs) and siding (a lever throws
the points and a freight's flat cars are the bridge). A world whose
`isle` is "mesa" has its land, its stepping pillars too, emitted as
buttes whose rock goes down into the river (mesa is one that is only
scenery). Two checks are the railway's: no track may run into land or a
butte except where it was laid bare for one, and no butte may stand in
the way's own land.
tools/test-build-game-worlds.py lays each one, and each refusal.

Standard library only. Randomness is seeded: the same source always makes
the same worlds.

    python3 tools/build-game-worlds.py          # rewrite the block and the routes
    python3 tools/build-game-worlds.py --check  # the gate: both match
"""
import base64
import gzip
import math
import os
import random
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, 'examples', 'box3dxt-orb-island.livecodescript')
ROUTES = os.path.join(ROOT, 'tests', 'orb-routes.txt')
THUMBS = os.path.join(ROOT, 'examples', 'models', 'thumbs')
BEGIN, END = '-- BEGIN GAME WORLDS', '-- END GAME WORLDS'
CHUNK = 760
# what the player can jump: 6.4 m/s up against the world's gravity, 6.5 m/s
# across; a layout may ask for this much of it
JUMP, SPEED, REACH_SHARE, RISE_SHARE = 6.4, 6.5, 0.72, 0.8


def sin(a):
    # rounded: C libraries differ in a sine's last bit, and the layout must
    # not (the gate compares what another machine made)
    return round(math.sin(a), 12)


def cos(a):
    return round(math.cos(a), 12)


def n(v):
    t = '%.2f' % v
    t = t.rstrip('0').rstrip('.')
    return '0' if t in ('-0', '') else t


# what is loose: its width and height, metres. The rest of a world's props
# stand where they are. ONE RULE (2026-12-03): what looks loose is loose,
# wherever a player can get to it. Until then a model here was a thing to
# pick up in one place and fixed scenery in the next (a land's borders, an
# arena's rim, an island's props past the 34th toy), and the far isles had
# nothing to pick up at all. decor_at() now makes every one of these a
# toy, at the size its kind has here, unless it is put out of reach (far).
TOYS = {'p-barrel': (1.0, 1.3), 'p-crate': (1.2, 1.1), 'y-fish': (1.4, 0.6), 'y-logs': (1.2, 0.5),
        'g-pumpkin': (1.0, 1.0), 'g-pumpkin2': (0.9, 1.1), 'f-present': (1.0, 1.1), 'f-present2': (1.0, 1.1),
        's-straw': (1.0, 1.2), 's-cherry': (1.1, 1.1), 's-cupcake': (1.1, 1.2), 's-muffin': (1.1, 1.0),
        's-apple': (1.0, 1.1), 's-orange': (1.0, 1.0), 's-tomato': (1.0, 1.0), 's-melon': (1.2, 1.1), 's-soda': (0.8, 1.2),
        's-fries': (0.9, 1.2), 'w-box': (1.1, 1.1), 'w-cone': (0.8, 0.9), 'y-open': (1.0, 1.2),
        'd-barrel': (1.0, 1.2), 'd-pot': (0.8, 1.0), 'd-potion': (0.7, 0.9), 't-books': (1.1, 0.8), 't-cone': (0.8, 0.9),
        't-radio': (1.2, 0.9), 't-ball': (1.2, 1.2), 'y-board': (1.4, 0.5), 'x-planet': (1.0, 1.3),
        # 2026-12-03: what else looks loose in the worlds
        's-cream': (1.2, 0.8), 's-mushroom': (1.1, 1.1), 't-banana': (1.2, 0.9), 't-tv': (1.6, 1.1),
        'j-crate': (1.2, 0.6), 'j-barrel': (0.85, 1.2), 'v-pumpkin': (1.1, 0.8), 'v-hay': (1.5, 0.9), 'v-hay2': (1.5, 0.95),
        # 3.2: the market's stools and the fields' melons
        'v-stool': (0.7, 0.8), 'v-melon': (1.0, 0.9),
        # 3.2: the temple's pots and urns
        'j-pot': (0.9, 1.0), 'j-pot2': (0.7, 0.75), 'j-urn': (0.8, 1.1),
        # 3.3: the sky harbours' cargo
        'g-crate': (1.2, 1.1), 'g-bottle': (0.6, 0.9)}
# sleeping bodies cost a world little, and one loose thing a frame is asked
# whether it is near enough to draw; still, a ceiling
TOYS_MOST = 110

# WHICH WAY A MODEL LOOKS (4.2, 2026-12-07). The turn a world gives a piece
# of scenery says where its FRONT looks: a statue's face, a stall's
# counter, a machine's screen, a tent's way in, and of what is long and
# thin (a hedge, a fence, a banner's cloth) its long side. Most of
# Kenney's models have that on +z, which is what every world here was
# written for; these do not, and decor_at() turns each on by what is
# written against it (180: made back to front; 90: its front on -x; 270: on
# +x). Until 4.2 nothing knew, so a stall here and there traded with the
# cliff behind it, Castle Heights' hedges and Windmill Vale's fences stood
# end-on to their borders like the teeth of a comb (while their boxes, as
# written, ran along them), a banner's cloth was edge-on to whoever walked
# up to it, and Star Station's gate turrets looked away. Found by
# photographing all 338 models from +z and -z (and the doubtful from four
# sides), not from their names: a new model wants the same look before it
# is given a place with a front.
FRONT = {'a-drinks': 180, 'a-ride': 180, 'j-head': 180, 'j-tent': 180, 't-info': 180, 't-racer': 180, 't-stall': 180,
         'v-mill': 180, 'w-screen': 180, 'w-screen2': 180, 'x-dish': 180, 'x-dish2': 180, 'x-turret': 180,
         'y-house2': 180, 'y-shop': 180,
         'c-banner': 90, 'c-flag': 90, 'c-hedge': 90, 'c-water': 90, 's-lolly': 90, 'v-banner': 90, 'v-banner2': 90,
         'v-bench': 90, 'v-fence': 90, 'v-gate': 90, 'v-mill2': 90, 'v-wheel': 90,
         'c-ball': 270}
# what is aimed: among a place's set pieces these alone look AWAY from the
# way, over whatever lies beyond, so that whoever walks in stands where
# the gunner would and not before the muzzle
GUNS = ('p-cannon', 'g-cannon', 'c-ball')

# ---- 3.3, Galleon Skies: Kenney's two great ships (one hull) as the game
# moves them. The mover is the waist's deck; SHIP_PARTS are the rest of
# what is solid, each one more box of the same body (the game's
# "shippart"), measured from the model itself, in the kit's own metres:
# x0, x1 (across), z0, z1 (along the keel, the bow at +z), its top, and
# its bottom where that is not just under the waist. build-game-models.py's
# g-galleon row puts the model's SHIP_MID at the mover's middle, SHIP_S
# times its size.
SHIP_S = 1.6
SHIP_DECK = 2.10
SHIP_SLAB = (-1.75, 1.75, -3.4, 0.9)
SHIP_MID = (SHIP_DECK - 0.25 / SHIP_S, (SHIP_SLAB[2] + SHIP_SLAB[3]) / 2)
SHIP_RAIL = 2.60
# a swing's seat (build-game-models.py's g-seat): across, thick, along;
# and the most a seat's turn may push at the feet, m/s2 (seen to carry)
SEAT = (2.4, 0.35, 2.0)
SWING_PUSH = 6.0
SHIP_GANGWAY = (-2.33, -1.43)
SHIP_PARTS = (
    # the waist: its rails either side of the gangways, the gangways' sills,
    # the way between the bow's stairs, the hatch's cover, the cargo
    (-2.25, -1.75, -3.0, -2.33, 2.60), (-2.25, -1.75, -1.43, 0.6, 2.60), (-2.25, -1.75, 0.6, 1.5, 2.90),
    (1.75, 2.25, -3.0, -2.33, 2.60), (1.75, 2.25, -1.43, 0.6, 2.60), (1.75, 2.25, 0.6, 1.5, 2.90),
    (-2.3, -1.75, -2.33, -1.43, 2.10), (1.75, 2.3, -2.33, -1.43, 2.10),
    (-0.9, 0.9, 0.9, 1.5, 2.10),
    (-0.72, 0.62, -2.62, -1.15, 2.37),
    (-1.65, -1.05, -1.25, -0.65, 2.65), (0.98, 1.62, -1.29, -0.51, 2.56),
    # the mainmast
    (-0.35, 0.15, -0.6, -0.15, 7.0, 2.1),
    # the bow: its stairs, the bulkhead between them, the deck narrowing
    # to the stem, its rail, the bowsprit, the foremast
    (-1.75, -0.9, 0.9, 1.1, 2.45), (0.9, 1.75, 0.9, 1.1, 2.45),
    (-1.75, -0.9, 1.1, 1.9, 2.80), (0.9, 1.75, 1.1, 1.9, 2.80),
    (-0.75, 0.75, 1.5, 1.9, 3.30),
    (-1.7, 1.7, 1.9, 2.9, 2.80), (-1.3, 1.3, 2.9, 3.3, 2.80), (-1.1, 1.1, 3.3, 3.7, 2.80),
    (-0.9, 0.9, 3.7, 4.1, 2.80), (-0.5, 0.5, 4.1, 4.6, 2.80),
    (-2.25, -1.7, 1.5, 2.9, 3.30), (1.7, 2.25, 1.5, 2.9, 3.30),
    (-1.85, -1.3, 2.9, 3.3, 3.30), (1.3, 1.85, 2.9, 3.3, 3.30),
    (-1.6, -1.1, 3.3, 3.7, 3.30), (1.1, 1.6, 3.3, 3.7, 3.30),
    (-1.4, -0.9, 3.7, 4.1, 3.30), (0.9, 1.4, 3.7, 4.1, 3.30),
    (-1.0, -0.5, 4.1, 4.6, 3.30), (0.5, 1.0, 4.1, 4.6, 3.30),
    (-0.6, 0.6, 4.6, 5.0, 3.30),
    (-0.25, 0.2, 5.0, 6.4, 3.40, 3.1),
    (-0.25, 0.15, 3.9, 4.35, 7.0, 2.8),
    # the stern: stairs either side of the cabin's front, the castle's
    # deck over the cabin, the stairs' inner rails, the rails round the
    # castle, the mizzen
    (-1.75, -0.85, -3.4, -3.1, 2.45), (0.85, 1.75, -3.4, -3.1, 2.45),
    (-1.75, -0.95, -3.85, -3.4, 2.80), (0.95, 1.75, -3.85, -3.4, 2.80),
    (-1.75, -0.95, -4.15, -3.85, 3.15), (0.95, 1.75, -4.15, -3.85, 3.15),
    (-0.85, 0.85, -3.7, -3.4, 4.00),
    (-0.65, 0.65, -4.15, -3.7, 3.50),
    (-0.95, -0.65, -4.45, -3.55, 4.00), (0.65, 0.95, -4.45, -3.55, 4.00),
    (-1.75, 1.75, -6.1, -4.15, 3.50),
    (-2.25, -1.75, -3.4, -3.0, 3.3), (1.75, 2.25, -3.4, -3.0, 3.3),
    (-2.25, -1.75, -6.5, -3.4, 4.00), (1.75, 2.25, -6.5, -3.4, 4.00),
    (-1.75, 1.75, -6.5, -6.1, 4.10),
    (-0.3, 0.15, -5.55, -5.1, 7.5, 3.5),
)


# ---- 3.4, Copper Canyon: Kenney's Train Kit as the game runs it (the
# game's notes are over oiTrackMake). A track is straights and quarter
# turns of BEND metres, the size of the kit's large corner at RAIL_S; a
# car is a mover whose slab is its deck, and CARS are the rest of what is
# solid on each model, measured off it in the kit's own metres as a
# ship's parts are: x0, x1 (across), z0, z1 (along, its front at +z), its
# top, and its bottom where that is not the deck. Nothing solid is wider
# than 0.6 either side: a platform's edge is PLAT_A or PLAT_B from the
# middle of the rails, and a car passes it.
RAIL_S = 3.0
RAIL_UP = 0.12
BEND = 12.0
# 3.5: a hill's rails are laid in lengths of this (Kenney's coaster track, a
# unit of it at RAIL_S)
HILL_UNIT = 3.0
ARC = BEND * math.pi / 2
CAR_DECK = 0.46
CAR_SLAB = (3.0, 0.5, 7.5)
CAR_MID = CAR_DECK - CAR_SLAB[1] / 2 / RAIL_S
CAR_PITCH = 8.1
CAR_UP = CAR_DECK * RAIL_S
# a platform one boards from stands over the deck, and its edge is near
# it: one steps down and across. The one a train comes to is lower than
# the deck and further off, because a locomotive's cylinders reach 2.4 m
# from the middle of the rails, lower than a deck: they pass under the
# first and beside the second
PLAT_A = (0.4, 1.9)
PLAT_B = (-0.3, 2.5)
# 3.5, Starlight Pier: Kenney's Coaster Kit at the railway's three times. A
# cart is ridden on its top: the slab is a hand wider than the cart, its
# top the cart's own, 0.6 of the kit's units over what its wheels run on.
# A station's edge is nearer than a railway's (a cart is 2.1 m wide)
CART = (2.4, 0.5, 3.9)
CART_TOP = 0.6 * RAIL_S
CART_PITCH = 4.2
CART_A = (0.4, 1.5)
CART_B = (-0.3, 1.6)
COASTERS = {'wood': ('a-rail', 'a-bend', 'a-hill'), 'steel': ('a-rail2', 'a-bend2', 'a-hill2')}
# what a hill may ask of who stands on a cart: the deck drops from under
# them no faster than this share of the world's gravity
HILL_SHARE = 0.55
# the big wheel's gondola (the kit's fenced walk at 2.8), and how far
# under the wheel's pin the middle of its floor's slab hangs
GONDOLA = (2.8, 0.5, 2.8)
HANG = 2.49
# a bar across a coaster's track, to jump: Kenney's striped barrier, as
# long as the cart is wide and a little more, BAR_UP over the carts' tops;
# two bars BAR_GAP apart are one jump
BAR = (3.2, 0.45, 0.45)
BAR_UP = 0.15
BAR_GAP = 2.6
# a bumper car (the Car Kit's kart at twice its size): what bumps
KART = (2.0, 1.2, 2.9)
_STAKES = ((-0.6, -0.4, 0.6, 1.0, 1.16), (0.4, 0.6, 0.6, 1.0, 1.16), (-0.6, -0.4, -1.0, -0.6, 1.16), (0.4, 0.6, -1.0, -0.6, 1.16))
_BOX = ((-0.5, 0.5, -1.25, 1.25, 1.36),)
CARS = {
    'r-loco': ((-0.6, 0.6, -1.3, 0.15, 1.45), (-0.4, 0.4, -1.3, 0.15, 1.7), (-0.45, 0.45, 0.15, 1.25, 1.15), (-0.2, 0.2, 0.3, 1.1, 1.45)),
    'r-flat': _STAKES, 'r-deck': _STAKES,
    'r-lumber': _STAKES + ((-0.5, 0.5, -1.3, 1.3, 0.7), (-0.4, 0.4, -1.3, 1.3, 0.9), (-0.3, 0.3, -1.3, 1.3, 1.0)),
    'r-cont': _BOX, 'r-cont2': _BOX, 'r-cont3': _BOX,
    'r-box': ((-0.6, 0.6, -1.2, 1.2, 0.8), (-0.6, -0.4, -1.2, 1.2, 1.3, 0.8), (0.4, 0.6, -1.2, 1.2, 1.3, 0.8),
              (-0.4, 0.4, 0.95, 1.2, 1.3, 0.8), (-0.4, 0.4, -1.2, -0.95, 1.3, 0.8)),
    'r-coal': ((-0.6, 0.6, -1.25, 1.25, 1.3), (-0.35, 0.35, -1.0, 1.0, 1.5)),
    'r-tank': ((-0.6, 0.6, -1.0, 0.9, 1.5), (-0.3, 0.3, -1.0, 0.9, 1.7)),
}


# 4.0: dress's scatter at its usual size stands about knee high, but the
# Nature Kit's single flowers are 1.1 to 1.3 m tall as the game fits them,
# as tall as the hero; grown on open ground they are set down to this much
# of that, so a meadow is flowers and not a hedge
SCATTER_SCALE = {'v-flower': 0.5, 'j-flower': 0.55, 'j-flower2': 0.55}


def seg_at(x, z, yaw, r, t):
    """Where a stretch of track that begins at x,z heading yaw (the game's:
    0 is +z, 90 +x) is t metres on: the game's oiSegAt, to the letter. A
    radius of 0 is a straight; an arc's yaw counts up when its radius is
    more than 0."""
    a = math.radians(yaw)
    if r == 0:
        return x + sin(a) * t, z + cos(a) * t, yaw
    b = a + t / r
    return x + r * (cos(a) - cos(b)), z + r * (sin(b) - sin(a)), round(math.degrees(b), 6)


class Track:
    """A track as the game keeps it (oiTrackMake, oiTrackAt): `segs` are
    ('s', metres), ('c', 90 or -90), a quarter turn of BEND with yaw
    counting up or down, and (3.5) ('h', (metres, rise)): a straight that
    climbs `rise` over its length (less than 0: falls), level at both its
    ends, half a wave of a cosine between them."""
    def __init__(self, number, x, y, z, yaw, segs):
        self.number, self.y, self.segs = number, y, []
        at, up = 0.0, 0.0
        for kind, val in segs:
            rise = 0.0
            if kind == 's':
                r, length = 0.0, float(val)
            elif kind == 'h':
                r, length, rise = 0.0, float(val[0]), float(val[1])
            else:
                # a quarter turn of BEND, or (3.5) (degrees, radius)
                deg, rad = val if isinstance(val, tuple) else (val, BEND)
                r, length = (rad if deg > 0 else -rad), rad * abs(deg) * math.pi / 180
            self.segs.append((at, length, x, z, yaw, r, up, rise))
            x, z, yaw = seg_at(x, z, yaw, r, length)
            at += length
            up += rise
        self.length, self.rise, self.end = at, up, (x, z, yaw % 360)
        # half of what runs on it, and a hand: a railway car's 1.5 m
        self.wide, self.kit = 1.7, ()

    def hit(self, d):
        for s in self.segs:
            if d <= s[0] + s[1]:
                return s
        return self.segs[-1]

    def at(self, d):
        """x, z and yaw at d metres: straight on before its beginning and
        past its end, as a train's tail needs."""
        hit = self.hit(d)
        t = d - hit[0]
        if t > hit[1]:
            x, z, yaw = seg_at(hit[2], hit[3], hit[4], hit[5], hit[1])
            return seg_at(x, z, yaw, 0, t - hit[1])
        if t < 0:
            return seg_at(hit[2], hit[3], hit[4], 0, t)
        return seg_at(hit[2], hit[3], hit[4], hit[5], t)

    def up(self, d):
        """How high the top of the rails is at d metres, and how much the
        track rises there in a metre along the ground (oiTrackAt's)."""
        hit = self.hit(d)
        t = d - hit[0]
        if t > hit[1]:
            return self.y + hit[6] + hit[7], 0.0
        if t < 0 or not hit[7]:
            return self.y + hit[6], 0.0
        u = math.pi * t / hit[1]
        return self.y + hit[6] + hit[7] * (1 - cos(u)) / 2, hit[7] * math.pi / (2 * hit[1]) * sin(u)

    def beside(self, d, across, along=0.0):
        """A place `across` metres to the right of the way a train runs at
        d metres (less than 0: to its left), and `along` further on."""
        x, z, yaw = self.at(d)
        a = math.radians(yaw)
        return x + sin(a) * along - cos(a) * across, z + cos(a) * along + sin(a) * across


# Kenney's painted skies (kenney.nl, CC0), carried in art.zip as
# sky/<name>.jpg: each one's colour at its horizon, and where its sun or
# moon is painted, in degrees round from the middle of the picture (0 for
# a sky with neither). The game's oiSkySet gives a world's to the Kit.
SKIES = {
    'day': ('#afc4f2', 150), 'morning': ('#f9e0c3', 150), 'night': ('#2e3a68', 150), 'candy': ('#d6c6ea', 152),
    'dusk': ('#5a52c0', 0), 'deep': ('#12133d', 0), 'galaxy': ('#343772', 0), 'nebula': ('#4b4c9b', 0),
}


class World:
    def __init__(self, name, sky, sea, sun, shade, fog, light, kill, gravity, need, sea_y, block, seed, thick=1.4):
        self.name, self.gravity, self.need, self.block, self.thick = name, gravity, need, block, thick
        self.rng = random.Random(seed)
        self.lines, self.route, self.side_routes, self.pieces, self.errors = [], [], [], [], []
        self.path, self.movers, self.orbs, self.coins = [], 0, 0, 0
        self.x = self.y = self.z = 0.0
        self.h = 0.0
        self.in_branch = False
        self.last, self.prev = None, {}
        self.pend, self.props = [], []
        self.cx = self.cz = self.cw = self.cd = 0.0
        self.sea_y = sea_y
        self.mirrors, self.phases, self.beams = [], 0, []
        self.ground, self.trees, self.grounds = None, (), 0
        self.bumps, self.coast, self.lava = [], 0, None
        self.toys = 0
        self.bars, self.gaps = [], []
        self.sources = self.chans = self.foes = 0
        self.openers, self.doors, self.opener_y, self.keys, self.locks = [], [], {}, 0, 0
        self.look = [name, sky, sea, sun, shade, fog[0], fog[1], light[0], light[1], light[2], kill, gravity, need, sea_y]
        self.light = light
        self.skypic = None
        self.goal_put = False
        self.pave = 'stones'
        self.wall = block
        self.keep_off = []
        self.far = set()
        # 4.2: what was turned to look at something (face), for check()
        self.faces = []
        # the ground set a world's land wears as rocks that float (3.3's
        # "isle" lines, the game's oiIsleMake); None: plain blocks
        self.isle = None
        # 4.0: the ground's own small things (dress): what grows on a
        # field's open ground, in clumps (scatter), and the rocks fallen to
        # the foot of its cliffs (foot); each field is noted as it is laid
        # and dressed once the whole world is laid, so nothing put after it
        # is grown over
        self.scatter, self.foot, self.dress_jobs, self.dressed = (), (), [], False
        # a clump to every so many square metres of field, but no more than
        # dress_most clumps in a world: a world's scenery is drawn a cell at
        # a time, and Windmill Vale's seventeen fields at that density cost
        # its frames a quarter more on the processor (2026-12-06)
        self.dress_every, self.dress_most, self.foot_size = 10.0, 260, 1.0
        # and the flat tops of a world's floating isles and buttes (its
        # "isle" pieces), noted as each is laid: (x, z, yaw, top, w, d,
        # piece); their scatter is scatter_size times its usual size, so a
        # butte's rocks, two metres as Kenney made them, are stones on it
        self.dress_tops, self.scatter_size = [], 1.0
        self.rings, self.switches, self.colours = 0, [], []
        # which of the plan's places is put next: counted over the whole
        # world, so no two lands of it are dressed alike (2026-12-03)
        self.vign = 0
        self.marks, self.eyes = [], []
        # 3.2: openers that may stand far from their gate (a crossing's
        # torches, back over the water): no dots are laid from them
        self.far_ok = set()
        # 3.3: where something sails or swings: far scenery keeps clear of
        # these (x1, z1, x2, z2, how far), which are no piece to stand on
        self.lanes = []
        # 3.4: the railway's tracks (Track), and how many bells there are
        self.tracks, self.bells = [], 0
        # 3.5: where an orb is ridden through
        self.rode = []

    # ---- where things are
    def at(self, fwd, side=0.0):
        a = math.radians(self.h)
        return (self.x - sin(a) * fwd + cos(a) * side, self.z - cos(a) * fwd - sin(a) * side)

    def hill(self, x, z):
        """How high the hills of the ground are at a place."""
        h = 0.0
        for bx, bz, r, up in self.bumps:
            k = math.hypot(x - bx, z - bz) / r
            if k < 1:
                h += up * (0.5 + 0.5 * cos(math.pi * k))
        return h

    def line(self, kind, *vals):
        self.lines.append(','.join([kind] + [n(v) if isinstance(v, float) else str(v) for v in vals]))

    def mark(self, fwd, side=0.0, kind='w'):
        """A place on the piece just put, visited in the order it lies."""
        px, pz = self.at(fwd, side)
        self.pend.append((fwd, px, self.y + self.hill(px, pz), pz, kind))
        return self

    def flush(self):
        """The last piece's places, nearest first, go into the route; a way
        mark (not an orb's, a flag's or a puzzle's place) that falls where
        something may come to lie (keep_off: x, z, radius) is left out."""
        todo, self.pend = sorted(self.pend, key=lambda p: p[0]), []
        for _, x, y, z, kind in todo:
            if kind == 'w' and any(math.hypot(x - kx, z - kz) < r for kx, kz, r in self.keep_off):
                continue
            self.add_node(x, y, z, kind, '')

    def node(self, x, y, z, kind='w', arg=''):
        self.flush()
        self.add_node(x, y, z, kind, arg)
        return self

    def clear(self, x, z, r=1.7):
        """Scattered props in the way of something found there are taken out."""
        for i, j, px, pz in self.props:
            if math.hypot(px - x, pz - z) < r:
                self.lines[i] = ''
                if j is not None:
                    self.lines[j] = ''

    def clear_way(self, x0, z0, x1, z1, r=1.0):
        """And those that stand on the straight way between two places."""
        dx, dz = x1 - x0, z1 - z0
        length = dx * dx + dz * dz
        for i, j, px, pz in self.props:
            t = max(0.0, min(1.0, ((px - x0) * dx + (pz - z0) * dz) / length)) if length else 0.0
            if math.hypot(px - x0 - t * dx, pz - z0 - t * dz) < r:
                self.lines[i] = ''
                if j is not None:
                    self.lines[j] = ''

    def add_node(self, x, y, z, kind='w', arg=''):
        if self.route and self.route[-1][3] != 'y':
            self.clear_way(self.route[-1][0], self.route[-1][2], x, z)
        self.route.append((x, y, z, kind, arg))
        if not self.in_branch and kind in 'wbrjlut':
            if not self.path or math.dist(self.path[-1], (x, y, z)) > 3:
                self.path.append((x, y, z))

    def turn(self, deg):
        """Turn right by deg (left when negative); the next piece goes there."""
        self.h -= deg

    def move(self, fwd, side=0.0):
        self.x, self.z = self.at(fwd, side)

    # ---- the checks
    def reach(self, rise):
        g = -self.gravity
        t = (JUMP + math.sqrt(max(0.0, JUMP * JUMP - 2 * g * rise))) / g
        return SPEED * t

    def check_jump(self, gap, rise, side=0.0):
        top = JUMP * JUMP / (2 * -self.gravity)
        if rise > top * RISE_SHARE:
            self.errors.append('%s: a rise of %.2f m, over %.2f' % (self.name, rise, top * RISE_SHARE))
            return
        far = math.hypot(max(0.0, gap), side)
        if far > self.reach(rise) * REACH_SHARE:
            self.errors.append('%s: a jump of %.2f m up %.2f, over %.2f' % (self.name, far, rise, self.reach(rise) * REACH_SHARE))

    def keep(self, x, z, w, d, top, bottom, head, what):
        near = {self.last, self.prev.get(self.last)}
        for i, (ox, oz, ow, od, ot, ob, oh, owhat) in enumerate(self.pieces):
            # the piece it comes after, and the one before that, it may touch
            if i in near:
                continue
            if not overlap((x, z, w + 0.6, d + 0.6, self.h), (ox, oz, ow + 0.6, od + 0.6, oh)):
                continue
            lo, hi = (top, ob) if top < ob else (ot, bottom)
            if hi - lo < 4.2 and not (top <= ob - 4.2 or ot <= bottom - 4.2):
                self.errors.append('%s: %s at %.1f,%.1f,%.1f is in the way of %s at %.1f,%.1f,%.1f'
                                   % (self.name, what, x, top, z, owhat, ox, ot, oz))
        self.put_piece((x, z, w, d, top, bottom, self.h, what))

    def put_piece(self, piece):
        self.pieces.append(piece)
        self.prev[len(self.pieces) - 1] = self.last
        self.last = len(self.pieces) - 1

    # ---- pieces. Each is put `gap` beyond the edge the turtle stands at,
    # its top `rise` above it, and leaves the turtle at its far edge.
    def plat(self, w, d, gap=0.0, rise=0.0, side=0.0, block=None, thick=None, flag='', route=True, jump=True):
        thick = thick or self.thick
        if self.isle == 'pier':
            thick = min(thick, 1.0)
        self.flush()
        if jump:
            self.check_jump(gap, rise, max(0.0, abs(side) - w / 2))
        self.y += rise
        cx, cz = self.at(gap + d / 2, side)
        # (a butte may be a pillar: 3.4's hoodoos are hopped along)
        # (3.5: a pier's decks are planks on piles, its boardwalks too)
        least = {'mesa': (2.5, 2.0), 'pier': (2.5, 0.4)}.get(self.isle, (6.0, 2.0))
        if self.isle and (block or self.block) == self.block and min(w, d) >= least[0] and thick >= least[1] and not flag:
            self.line('isle', self.isle, cx, self.y - thick / 2, cz, float(w), float(thick), float(d), float(self.h % 360),
                      *self.under(cx, cz, min(w, d), self.y - thick), 0)
            # 4.0: a top wide enough to have ground off the way is dressed
            # (dress); a pier's decks are planks, and stay bare
            if self.isle != 'pier' and min(w, d) >= 5.0:
                self.dress_tops.append((cx, cz, self.h, self.y, w, d, len(self.pieces)))
        else:
            self.line('b', block or self.block, cx, self.y - thick / 2, cz, float(w), float(thick), float(d), float(self.h % 360), flag)
        self.keep(cx, cz, w, d, self.y, self.y - thick, self.h, 'platform')
        self.move(gap + d / 2, side)
        self.cx, self.cz, self.cw, self.cd = self.x, self.z, w, d
        self.move(d / 2)
        if route:
            if d > 7:
                self.mark(-d + 1.2).mark(-1.2)
            else:
                self.mark(-d / 2)
        return self

    @staticmethod
    def isle_under(x, z, across):
        """How deep the rock under a floating isle goes, and the seed of
        its raggedness (where it is, so the same isle is the same rock)."""
        return round(min(9.0, 0.42 * across), 1), int(abs(x) * 7 + abs(z) * 13 + across * 3) % 9973 + 1

    def under(self, x, z, across, bottom):
        """The same for a piece of this world: a butte (3.4's "mesa") is
        not afloat, it stands in the river, and its rock goes down from
        its `bottom` into the water."""
        deep, seed = self.isle_under(x, z, across)
        if self.isle == 'mesa':
            deep = round(bottom - self.sea_y + 2.0, 1)
        if self.isle == 'pier':
            # (its piles go down into the sea)
            deep = round(bottom - self.sea_y + 1.5, 1)
        return deep, seed

    def hops(self, count, size=2.6, gap=2.4, rise=0.0, zig=0.0, coins=True, block=None, thick=0.8, flag=''):
        for i in range(count):
            s = (zig if i % 2 == 0 else -zig) if i == 0 else (-2 * zig if i % 2 else 2 * zig)
            if i == 0:
                s = zig
            if coins:
                self.coin(gap / 2, 0.5 * s, 1.5 + rise / 2)
            self.plat(size, size, gap, rise, s, block, thick, flag)
        if zig and count % 2:
            # back on the line the row began on
            pass
        return self

    def stairs(self, count, rise=0.8, w=3.2, d=2.4, gap=0.3, block=None):
        for _ in range(count):
            self.plat(w, d, gap, rise, 0, block, 1.2)
        return self

    def bridge(self, length, w=2.4, gap=0.0, rise=0.0, block=None, coins=3, thick=0.5):
        self.plat(w, length, gap, rise, 0, block, thick)
        for i in range(coins):
            self.coin(-length * (i + 1) / (coins + 1), 0, 0.9)
        return self

    def island(self, w, d, gap=2.0, rise=0.0, props=(), count=8, solid=(), block=None, thick=3.0, side=0.0, lane=None):
        """A piece of land, with props round its rim that leave the way free."""
        self.plat(w, d, gap, rise, side, block, thick)
        x, z = self.x, self.z
        # in pairs, one either side of the way, the same model on both: a
        # place that looks laid out, not strewn
        rows = max(1, int(round(count / 2.0)))
        edge = w / 2 - 1.1
        for r in range(rows if props and edge > 1.5 else 0):
            f = -d + 1.3 + (d - 2.6) * (r + 0.5) / rows
            name = props[(r + len(self.pieces)) % len(props)]
            # in turn, one pair looks back down the way at whoever comes and
            # the next in over the land (4.2: until then they took the four
            # quarters in turn, so every other pair of machines, cabinets
            # or screens had its back to the land it stood on)
            turn = 270.0 * ((r + len(self.pieces)) % 2)
            for s in (-edge, edge):
                px, pz = self.at(f, s)
                loose = name in TOYS
                if loose:
                    self.toy_at(name, px, self.y, pz, self.h)
                else:
                    at = len(self.lines)
                    self.decor_at(name, px, self.y, pz, self.h + turn * (1 if s > 0 else -1), 1.0)
                    self.face(at, name, 'rim', 1 if s > 0 else -1)
                i, j = len(self.lines) - 1, None
                if name in solid and not loose:
                    self.line('n', px, self.y + 1.0, pz, 0.7, 2.0, 0.7, 0.0)
                    j = i + 1
                self.props.append((i, j, px, pz))
        self.x, self.z = x, z
        return self

    def face(self, i, model, kind, out):
        """What the scenery just put as line i was turned to look at, for
        check(): the way it stands beside ('way'), anything but ('gun'), or
        its own land or whoever comes ('rim'); `out` is the side of the way
        it stands on. Kept by the start of its line, which is where it
        stands, not by i: lines are put in before it later (a cannon)."""
        if len(self.lines) > i and self.lines[i].startswith('d,%s,' % model):
            a = math.radians(self.h)
            self.faces.append((','.join(self.lines[i].split(',')[:5]) + ',', kind, -out * cos(a), out * sin(a), sin(a), cos(a)))

    def toy_at(self, model, x, y, z, turn=0.0):
        w, h = TOYS[model]
        self.toys += 1
        y += self.hill(x, z)
        self.line('toy', model, float(x), float(y), float(z), float(turn % 360), float(w), float(h))

    def decor_at(self, model, x, y, z, turn=0.0, scale=1.0, far=False):
        if model in self.trees and any(math.hypot(x - mx, z - mz) < self.MARK_ROOM for mx, mz in self.marks):
            return
        if model in TOYS and not far:
            # what looks loose is loose, and at the one size its kind has
            # everywhere (TOYS), so a thing to pick up is known on sight
            w, h = TOYS[model]
            self.toys += 1
            self.line('toy', model, float(x), float(y), float(z), float(turn % 360), float(w * scale), float(h * scale))
            return
        if far:
            self.far.add(len(self.lines))
        # the turn asked for is where its front looks (FRONT)
        self.line('d', model, float(x), float(y), float(z), float((turn + FRONT.get(model, 0)) % 360), float(scale))

    def prop(self, model, fwd, side, up=0.0, turn=0.0, scale=1.0, box=None):
        """Scenery placed from where the turtle stands, its front looking
        where `turn` says (0: back down the way, at whoever comes; FRONT
        knows which side of a model that is); box gives it something to bump
        into, "w,h,d", w along its front, whichever side of the model that
        is (so the box takes the turn asked for, not FRONT's)."""
        px, pz = self.at(fwd, side)
        up += self.hill(px, pz)
        self.decor_at(model, px, self.y + up, pz, self.h + turn, scale)
        if box and model not in TOYS:
            bw, bh, bd = box
            self.line('n', px, self.y + up + bh / 2, pz, float(bw), float(bh), float(bd), float((self.h + turn) % 360))
        return self

    def sea_prop(self, model, fwd, side, turn=0.0, scale=1.0, up=0.0):
        px, pz = self.at(fwd, side)
        self.decor_at(model, px, self.sea_y + up, pz, self.h + turn, scale, far=True)
        return self

    # ---- what there is to find
    def coin(self, fwd, side=0.0, up=0.9):
        px, pz = self.at(fwd, side)
        self.line('i', 'coin', px, self.y + up + self.hill(px, pz), pz)
        self.coins += 1
        return self

    def coins_row(self, count, start, step, side=0.0, up=0.9):
        for i in range(count):
            self.coin(start + i * step, side, up)
        return self

    def coins_ring(self, fwd, side, radius, count, up=0.9):
        for i in range(count):
            a = 2 * math.pi * i / count
            self.coin(fwd + radius * sin(a), side + radius * cos(a), up)
        return self

    def orb(self, fwd=0.0, side=0.0, up=1.1, on=0.0):
        """An orb `up` over the ground, or over a block `on` metres high."""
        px, pz = self.at(fwd, side)
        self.line('o', px, self.y + on + up + self.hill(px, pz), pz)
        self.orbs += 1
        self.clear(px, pz)
        if not any(math.hypot(px - q[1], pz - q[3]) < 0.4 for q in self.pend):
            self.pend.append((fwd, px, self.y + on + self.hill(px, pz), pz, 'c'))
        return self

    def orb_mid(self, up=1.1, side=0.0):
        """On the last platform's middle."""
        return self.orb(-self.cd / 2, side, up)

    def item(self, kind, fwd, side=0.0, up=0.9, arg='', on=0.0):
        """A thing to find, on the ground or `on` metres up (a block)."""
        px, pz = self.at(fwd, side)
        self.line('i', kind, px, self.y + on + up + self.hill(px, pz), pz, arg)
        self.clear(px, pz, 1.4)
        if kind == 'key':
            self.pend.append((fwd, px, self.y + on + self.hill(px, pz), pz, 'c'))
            self.keys += 1
        return self

    def landmark(self, model, fwd, side=0.0, scale=1.6, up=None, room=None, turn=0.0):
        """Something tall on the cliff tops, seen from far down the valley:
        at a bend, straight ahead of the player walking up to it, and at the
        end, over the arena (the audit of 2026-12-03: steer by sight, not
        by the map). Its front looks back down the way, at whoever walks up
        to it (4.2: it looked the other way, which a windmill made back to
        front and a stone head hid, while the lookout showed its blind wall
        and the second mill its sails to the cliff)."""
        px, pz = self.at(fwd, side)
        # the cliff tops' trees keep out of its way, those put already and
        # those put after (a bend's are put after the landmark before it)
        for i, l in enumerate(self.lines):
            v = l.split(',')
            if v[0] == 'd' and v[1] in self.trees and math.hypot(float(v[2]) - px, float(v[4]) - pz) < (room or self.MARK_ROOM):
                self.lines[i] = ''
        self.marks.append((px, pz))
        ex, ez = self.at(min(fwd - 30.0, -6.0), 0.0)
        self.eyes.append((ex, self.y + 2.4, ez, px, self.y + self.CLIFF + 3.0, pz))
        # (not by decor_at, which would keep a tree-shaped landmark out)
        self.line('d', model, float(px), float(self.y + (self.CLIFF - 0.4 if up is None else up)), float(pz), float((self.h + turn + FRONT.get(model, 0)) % 360), float(scale))
        return self

    def centerpiece(self, block, size, models, up=-3.0, low=10.0):
        """A sky world's landmark: one big isle where the way winds round
        it, seen from nearly everywhere on it. Put as near the middle of the
        way as leaves it `low` metres clear of every piece, so nobody lands
        on it by mistake."""
        xs = [p[0] for p in self.path]
        zs = [p[2] for p in self.path]
        mx, mz = sum(xs) / len(xs), sum(zs) / len(zs)
        best, at, most = 1e9, None, -1.0
        steps = 32
        for i in range(steps + 1):
            for j in range(steps + 1):
                x = min(xs) + (max(xs) - min(xs)) * i / steps
                z = min(zs) + (max(zs) - min(zs)) * j / steps
                near = min(math.hypot(x - q[0], z - q[1]) - max(q[2], q[3]) / 2 for q in self.pieces) - size / 2
                most = max(most, near)
                if near >= low and math.hypot(x - mx, z - mz) < best:
                    best, at = math.hypot(x - mx, z - mz), (x, z)
        if at is None:
            self.errors.append('%s: no room for a centrepiece (%.1f m clear at best)' % (self.name, most))
            return self
        x, z = at
        y = sum(p[1] for p in self.path) / len(self.path) + up
        self.lines.append('u,%s,%s,%s,%s,%s,%s,%s,%s' % (block, n(x), n(y - 1.5), n(z), n(size), '3', n(size), '20'))
        for k, (model, scale, ds, df, rise) in enumerate(models):
            self.decor_at(model, x + ds, y + rise, z + df, 40.0 * k + 15, scale, far=True)
        self.put_piece((x, z, size, size, y, y - 3.0, 20.0, 'centrepiece'))
        return self

    def heart(self, fwd, side=0.0):
        return self.item('heart', fwd, side, 1.0)

    def flag(self, fwd, side=0.0):
        px, pz = self.at(fwd, side)
        self.line('i', 'flag', px, self.y + self.hill(px, pz), pz, float(self.h % 360))
        self.clear(px, pz)
        self.mark(fwd, side, 'f')
        return self

    def lamp(self, fwd, side, up, color='#ffd296', reach=9):
        px, pz = self.at(fwd, side)
        self.line('a', px, self.y + up, pz, color, reach)
        return self

    # ---- things that move
    def ferry(self, dist, rise=0.0, gap=0.35, secs=None, wait=1.6, model='mv-wood', size=(3.0, 0.6, 3.0), side=0.0, turn_after=0):
        """A platform that carries the player `dist` on (and `rise` up)."""
        self.movers += 1
        k = self.movers
        w, t, d = size
        secs = secs or max(2.0, math.hypot(dist, rise) / 3.0)
        ax, az = self.at(gap + d / 2, side)
        bx, bz = self.at(gap + d / 2 + dist, side)
        self.flush()
        self.line('m', model, w, t, d, float(secs), float(wait), ax, self.y - t / 2, az, bx, self.y + rise - t / 2, bz)
        ex, ez = self.at(0.0 - 0.7)
        self.node(ex, self.y, ez, 'w')
        self.node(ax, self.y, az, 'b', k)
        self.node(bx, self.y + rise, bz, 'r', k)
        if not self.in_branch:
            # the camera looks on along the ride
            for i in range(1, 4):
                f = i / 4.0
                self.path.insert(len(self.path) - 1, (ax + (bx - ax) * f, self.y + rise * f, az + (bz - az) * f))
        for i in range(1, 4):
            self.line('i', 'coin', ax + (bx - ax) * i / 4, self.y + rise * i / 4 + 1.1, az + (bz - az) * i / 4)
            self.coins += 1
        self.move(gap + dist + d + 0.0, side)
        self.y += rise
        self.put_piece((bx, bz, w, d, self.y, self.y - t, self.h, 'ferry'))
        return self

    def lift(self, rise, gap=0.35, secs=None, wait=1.6, model='mv-wood', size=(3.0, 0.6, 3.0)):
        return self.ferry(0.0, rise, gap, secs or max(2.0, abs(rise) / 2.6), wait, model, size)

    def turner(self, gap=1.4, rise=0.0, speed=35, model='platform', coins=True):
        self.check_jump(gap, rise)
        self.flush()
        self.y += rise
        px, pz = self.at(gap + 1.5)
        self.line('t', model, px, self.y - 0.3, pz, float(speed))
        if coins:
            self.line('i', 'coin', px, self.y + 1.0, pz)
            self.coins += 1
        self.keep(px, pz, 3, 3, self.y, self.y - 0.6, self.h, 'turner')
        self.move(gap + 3.0)
        self.mark(-1.5)
        self.cd = 3.0
        return self

    def crumble(self, count=1, gap=1.4, rise=0.0):
        for _ in range(count):
            self.check_jump(gap, rise)
            self.flush()
            self.y += rise
            px, pz = self.at(gap + 1.2)
            self.line('x', px, self.y - 0.25, pz)
            self.coin(gap + 1.2, 0, 1.0)
            self.keep(px, pz, 2.4, 2.4, self.y, self.y - 0.5, self.h, 'crumble')
            self.move(gap + 2.4)
            self.mark(-1.2)
            self.cd = 2.4
        return self

    def spring(self, w, d, rise, gap=1.0, speed=None, block=None, thick=None, kind='spring', island=None):
        """A spring on the far edge of the last platform, and the platform
        it throws the player up to, its near edge `gap` beyond."""
        g = -self.gravity
        speed = speed or math.sqrt(2 * g * (rise + 1.7))
        # the island's far place is where the spring stands
        self.pend = [p for p in self.pend if not (p[4] == 'w' and p[0] > -2.0 and self.cd > 7)]
        self.flush()
        sx, sz = self.at(-1.0)
        self.clear(sx, sz)
        self.line('i', kind, sx, self.y, sz, float(speed))
        for k in range(1, 4):
            self.line('i', 'coin', sx, self.y + rise * k / 4.0 + 1.2, sz)
            self.coins += 1
        ax, az = self.at(-3.0)
        self.node(ax, self.y, az)
        self.node(sx, self.y, sz, 'j')
        self.y += rise
        if island:
            self.island(w, d, gap, 0.0, *island)
        else:
            self.plat(w, d, gap, 0.0, 0, block, thick, jump=False)
        return self

    def belt(self, length, push, w=3.0, gap=0.0, rise=0.0, coins=2):
        """A conveyor: push above 0 helps the player on, below 0 works against it."""
        self.plat(w, length, gap, rise, 0, 'w-belt', 0.6)
        a = math.radians(self.h)
        mx, mz = self.at(-length / 2)
        # the box across and along, turned to the world's axes (a belt runs
        # along x or z: the turtle must face one of them)
        if round(self.h) % 180 == 0:
            self.line('v', mx, self.y, mz, float(w), float(length), -sin(a) * push, -cos(a) * push)
        else:
            self.line('v', mx, self.y, mz, float(length), float(w), -sin(a) * push, -cos(a) * push)
        for i in range(coins):
            self.coin(-length * (i + 1) / (coins + 1))
        return self

    # ---- what there is to fear
    def foe(self, kind, model, tall, speed, f1, s1, f2, s2, up=0.0, scale=1.0):
        ax, az = self.at(f1, s1)
        bx, bz = self.at(f2, s2)
        self.foes += 1
        self.line('e', kind, model, float(speed), float(tall), ax, self.y + up, az, bx, self.y + up, bz, float(scale))
        return self

    def walker(self, model, tall=1.6, speed=1.8, across=True, fwd=None, scale=1.0):
        """A foe that walks the last platform, side to side or along it."""
        f = -self.cd / 2 if fwd is None else fwd
        if across:
            r = max(0.6, self.cw / 2 - 0.9)
            return self.foe('walk', model, tall, speed, f, -r, f, r, 0, scale)
        return self.foe('walk', model, tall, speed, f - self.cd / 2 + 1.4, 0, f + self.cd / 2 - 1.4, 0, 0, scale)

    def flyer(self, model, tall=1.3, speed=2.4, span=3.0, fwd=None, up=0.5, scale=1.0):
        f = -self.cd / 2 if fwd is None else fwd
        return self.foe('fly', model, tall, speed, f, -span, f, span, up, scale)

    def hazard(self, model, tall, speed, span, fwd=None, up=0.9, scale=1.0):
        """A saw or a rolling ball that crosses the way: wait for it to pass."""
        f = -self.cd / 2 if fwd is None else fwd
        return self.foe('hard', model, tall, speed, f, -span, f, span, up, scale)

    def spikes(self, fwd, w, d=1.3, model='spikes'):
        """A strip of spikes across the way, to jump."""
        px, pz = self.at(fwd)
        if round(self.h) % 180 == 0:
            self.line('z', px, self.y, pz, float(w), float(d))
        else:
            self.line('z', px, self.y, pz, float(d), float(w))
        k = max(1, int(w // 1.5))
        for i in range(k):
            s = (i - (k - 1) / 2) * 1.5
            qx, qz = self.at(fwd, s)
            self.decor_at(model, qx, self.y, qz, self.h, 1.0)
        return self.mark(fwd - d / 2 - 1.1, 0, 'l').mark(fwd + d / 2 + 1.6)

    # ---- gates
    def locked(self, w=3.0, d=4.0, gap=0.0, rise=0.0):
        """A short bridge with a locked gate across it: a key opens it."""
        land = self.cw
        if self.ground:
            d = 4.0
            self.notch()
        else:
            self.plat(w, d, gap, rise, 0, None, 0.8, route=False)
        self.bar(land, d / 2, (w + 1.6) / 2 - 0.05)
        px, pz = self.at(-d / 2)
        self.locks += 1
        if self.keys < self.locks:
            self.errors.append('%s: a locked gate with no key before it' % self.name)
        self.line('l', px, self.y + 2.4, pz, float(w + 1.6), 4.8, 0.8, float(self.h % 360))
        return self.mark(-d + 0.4, 0, 'k').mark(-0.8)

    def puzzle(self, w, d, gap=2.0, rise=0.0, props=(), count=6, solid=()):
        """An island whose far gate opens while a crate stands on its plate."""
        self.island(w, d, gap, rise, props, count, solid)
        self.pend = self.pend[:1]
        px, pz = self.at(-d * 0.42, -w * 0.28)
        kx, kz = self.at(-d * 0.75, w * 0.2)
        self.line('k', kx, self.y, kz)
        self.clear(px, pz, 2.6)
        self.clear(kx, kz, 2.2)
        # the gate: a neck of land past the island, walled by it
        self.plat(4.0, 3.0, 0.0, 0.0, 0, None, 1.4, route=False)
        gx, gz = self.at(-1.5)
        self.line('p', px, self.y, pz, gx, self.y + 1.6, gz, 5.0, 3.2, 0.6, float(self.h % 360))
        # walls nobody sees, so the gate cannot be jumped, over or round
        self.bar(w, 1.5, 2.45)
        # the bot: to the crate, pick it up, to the plate, put it down, on
        a = math.radians(self.h)
        sx, sz = kx + sin(a) * 1.5, kz + cos(a) * 1.5
        self.flush()
        self.route.append((sx, self.y, sz, 'w', ''))
        self.route.append((kx, self.y, kz, 'g', ''))
        # stand so that "in front" is the plate
        tx, tz = px + sin(a) * 1.15, pz + cos(a) * 1.15
        bx, bz = px + sin(a) * 3.0, pz + cos(a) * 3.0
        self.route.append((bx, self.y, bz, 'w', ''))
        self.route.append((tx, self.y, tz, 'd', ''))
        ex, ez = self.at(-4.6)
        self.route.append((ex, self.y, ez, 'o', ''))
        self.node(*self._p(-0.6))
        return self

    # ---- 2.1: open land, switches, arenas and bosses
    def land(self, w, d, gap=1.6, rise=0.2, plan=None, block=None):
        """Open country with a plan (PLANS): an avenue's posts at its way in
        and its gate, a border along both sides, and the paved way. The two
        places off the way are laid by place(), round what is found there."""
        if self.ground:
            self.field(w, d, 6, [(s * 8.4, d - f) for s in (-1, 1) for f in (19, 11.5, 3.6)] + [(s * 4.6, d - f) for s in (-1, 1) for f in (17, 14)])
        else:
            self.island(w, d, gap, rise, (), 0, (), block)
        self.plan = plan
        self.paved()
        posts, border = plan['posts'], plan['border']
        for f in (-d + 1.4, -1.4):
            for s in (-3.6, 3.6):
                self.prop(posts, f, s, box=(0.8, 3.0, 0.8))
        k = int((d - 3) // 3.2)
        for i in range(k):
            for s in (-1, 1):
                self.prop(border[i % len(border)], -1.9 - 3.2 * i, s * (w / 2 - 0.8), turn=90 * s)
        self.nook = 0
        self.heart(-2.6, -2.2)
        return self

    def place(self, fwd, side):
        """One of the plan's places: what belongs together, in a horseshoe
        open to the way, with an orb in its middle and a cracked crate by it.
        They are dealt in turn over the world, not over each land, so the
        beach and the fort's yard are not furnished the same. Every set
        piece looks at the way (4.2: each had its back to it, so a statue
        was a plinth and a neck, an arcade a row of grey cabinets and a
        snowman a pile of snow to whoever walked past), bar a gun (GUNS)."""
        places = self.plan['places']
        things = places[self.vign % len(places)]
        self.vign += 1
        self.nook += 1
        out = 1 if side > 0 else -1
        for i, model in enumerate(things):
            a = math.radians(-78 + 156.0 * i / max(1, len(things) - 1))
            f, s = fwd + 2.9 * math.sin(a), side + out * 2.9 * math.cos(a)
            if model in TOYS:
                px, pz = self.at(f, s)
                self.toy_at(model, px, self.y, pz, self.h)
            else:
                at, gun = len(self.lines), model in GUNS
                self.prop(model, f, s, turn=(90 if gun else -90) * out, box=(1.1, 1.8, 1.1))
                self.face(at, model, 'gun' if gun else 'way', out)
        self.orb(fwd, side)
        self.crack(fwd + 1.5, side - out * 2.6, 3, 1 if self.nook == 2 else 0)
        return self

    def paved(self):
        """Stepping stones drawn along the way over the last piece."""
        k = int((self.cd - 2) // 2.7)
        for i in range(k):
            px, pz = self.at(-1.6 - i * 2.7, 0.25 * (1 if i % 2 else -1))
            self.lines.append('u,%s,%s,%s,%s,1.9,0.12,1.9,%s' % (
                self.pave, n(px), n(self.y + 0.0), n(pz), n((self.h + (9 if i % 2 else -7)) % 360)))
        return self

    def pillars(self, names):
        """An arena's rim: something tall at its corners and between them."""
        w, d = self.cw / 2 - 1.4, self.cd / 2 - 1.4
        spots = [(a, b) for a in (-1, 1) for b in (-1, 1)] + [(-1, 0), (1, 0), (-1, .5), (1, .5), (-1, -.5), (1, -.5), (-.5, 1), (.5, 1), (-.5, -1), (.5, -1)]
        for i, (s, f) in enumerate(spots):
            px, pz = self.at(-self.cd / 2 + f * d, s * w)
            self.clear(px, pz, 1.0)
            self.decor_at(names[i % len(names)], px, self.y, pz, self.h + 90 * (i % 4), 1.0 + 0.12 * (i % 3))
        return self

    def crack(self, fwd, side, coins=3, heart=0, size=1.2):
        px, pz = self.at(fwd, side)
        self.clear(px, pz, 2.2)
        self.line('break', px, self.y + self.hill(px, pz), pz, float(size), coins, heart)
        self.coins += coins
        return self

    def channel(self):
        self.chans += 1
        return self.chans

    def source(self, kind, ch, fwd, side, a=0, b=0):
        px, pz = self.at(fwd, side)
        self.clear(px, pz, 2.6)
        self.line('src', kind, ch, px, self.y, pz, a, b)
        self.sources += 1
        self.openers.append((self.sources, kind, ch, px, pz))
        self.opener_y[self.sources] = self.y
        return self.sources, px, pz

    def bar(self, land, back, half, seen=True):
        """What makes a gate one: without it a player jumps round it. Walls
        nobody sees go out from the gate's two sides, further than a jump
        from the land's own edge carries, and over it; `land` is the width
        of what it stands before and `back` how far behind the turtle the
        gate's line is. A low wall that is seen closes the land's far edge."""
        out = land / 2.0 + 1.15 * self.reach(0.0) + 1.0
        length = out - half
        for s in (-1, 1):
            x, z = self.at(-back, s * (half + length / 2))
            self.line('n', x, self.y + 2.5, z, float(length), 13.0, 0.6, float(self.h % 360))
            self.bars.append((x, z, length, 0.6, self.y + 9.0, self.y - 4.0, self.h, len(self.pieces)))
        x, z = self.at(-back)
        self.line('n', x, self.y + 3.3 + 4.6, z, float(2 * half + 0.6), 9.2, 0.6, float(self.h % 360))
        self.line('bar', x, self.y, z, float(self.h % 360), float(out - 0.5))

    def edge_wall(self, land, gap):
        """The low wall along a land's far edge, open `gap` in the middle."""
        length = (land - gap) / 2.0 - 0.3
        for s in (-1, 1):
            x, z = self.at(-0.5, s * (gap / 2 + length / 2))
            self.line('b', self.wall, x, self.y + 0.55, z, float(length), 1.1, 0.5, float(self.h % 360), '')

    def trail(self, n, kind, x, z, to):
        """Dots from an opener to what it opens."""
        length = math.hypot(to[0] - x, to[1] - z)
        k = max(2, int(length / 1.3))
        for i in range(1, k + 1):
            q = (i + 0.6) / (k + 1.2)
            self.line('dot', n, kind, x + (to[0] - x) * q, self.y + 0.02, z + (to[1] - z) * q)

    def mouth(self, ch, x, z):
        self.line('mouth', ch, x, self.y + 0.8, z)
        self.doors.append((ch, x, self.y, z))

    def gate(self, ch):
        """A neck of land past the last piece, with a gate across it."""
        x, z = self.at(-0.6)
        self.mouth(ch, x, z)
        for n, kind, c, sx, sz in self.openers:
            if c == ch and kind != 'arena' and n not in self.far_ok:
                self.trail(n, kind, sx, sz, (x, z))
        land = self.cw
        if self.ground:
            self.notch()
            depth = 2.0
        else:
            self.edge_wall(land, 4.4)
            self.plat(4.0, 3.0, 0.0, 0.0, 0, None, 1.4, route=False)
            depth = 1.5
        gx, gz = self.at(-depth)
        self.line('door', ch, 'gate', 5.0, 3.2, 0.6, float(self.h % 360), gx, self.y + 1.6, gz, gx, self.y - 1.75, gz, 0.9)
        self.bar(land, depth, 2.45)
        self.gx = self.at(-2 * depth - 1.8)
        return self

    def wait_gate(self, ch):
        self.add_node(self.gx[0], self.y, self.gx[1], 'o', ch)
        self.node(*self._p(-0.6))
        return self

    def lever(self, fwd, side):
        """A gate a lever out on the land opens."""
        fwd, side = -3.4, 6.0 if side > 0 else -6.0
        ch = self.channel()
        _, px, pz = self.source('lever', ch, fwd, side, float((self.h + 90) % 360))
        a = self.at(fwd - 1.3, side)
        self.flush_to(fwd - 1.4)
        self.add_node(a[0], self.y, a[1], 'v', self.sources)
        self.flush()
        self.gate(ch)
        return self.wait_gate(ch)

    def flush_to(self, fwd):
        late = [p for p in self.pend if p[0] > fwd]
        self.pend = [p for p in self.pend if p[0] <= fwd]
        self.flush()
        self.pend = late

    def arena(self, first):
        """A gate that opens once the foes put since `first` are beaten."""
        ch = self.channel()
        self.source('arena', ch, -self.cd / 2, 0, first + 1, self.foes)
        self.flush()
        x, z = self.at(-self.cd * 0.45)
        self.add_node(x, self.y, z, 'a', '%d-%d' % (first + 1, self.foes))
        self.gate(ch)
        return self.wait_gate(ch)

    def timed(self, secs, fwd, side):
        """A button that holds the gate for a few seconds: press it and run."""
        ch = self.channel()
        self.flush()
        _, px, pz = self.source('button', ch, fwd, side, secs)
        self.add_node(px, self.y, pz, 'w')
        self.gate(ch)
        return self.wait_gate(ch)

    def carry(self, ch, pf, ps, kf, ks, size=None):
        """A plate, a crate (of `size` metres when not the usual one), and
        the way the test's player brings it."""
        n, px, pz = self.source('plate', ch, pf, ps)
        kx, kz = self.at(kf, ks)
        self.clear(kx, kz, 2.4)
        if size:
            self.line('k', kx, self.y, kz, 'heavy crate', '', float(size))
        else:
            self.line('k', kx, self.y, kz)
        a = math.radians(self.h)
        self.add_node(kx + sin(a) * 1.5, self.y, kz + cos(a) * 1.5, 'w')
        self.route.append((kx, self.y, kz, 'g', n))
        self.add_node(px + sin(a) * 3.0, self.y, pz + cos(a) * 3.0, 'w')
        self.route.append((px + sin(a) * 1.15, self.y, pz + cos(a) * 1.15, 'd', n))
        # back off the crate before going round it
        self.add_node(px + sin(a) * 3.0, self.y, pz + cos(a) * 3.0, 'w')
        return self

    def two_crates(self):
        """A gate that asks for a crate on each of two plates."""
        ch, w, d = self.channel(), self.cw, self.cd
        self.flush()
        self.carry(ch, -3.6, -w * 0.3, -d * 0.72, -w * 0.14)
        self.carry(ch, -3.6, w * 0.3, -d * 0.6, w * 0.16)
        x, z = self.at(-6.6)
        self.add_node(x, self.y, z, 'w')
        self.gate(ch)
        return self.wait_gate(ch)

    def bridge_up(self, model='mv-wood'):
        """A bridge, too long to jump, that rises out of the deep while a
        crate stands on its plate."""
        ch, w, d = self.channel(), self.cw, self.cd
        self.flush()
        self.carry(ch, -3.6, -w * 0.28, -d * 0.7, w * 0.16)
        x, z = self.at(-0.6)
        self.mouth(ch, x, z)
        self.trail(self.openers[-1][0], 'plate', self.openers[-1][3], self.openers[-1][4], (x, z))
        # as many pieces as it takes to be too far to jump
        pieces = int(math.ceil((1.15 * self.reach(0.0) + 1.0) / 3.0))
        if self.ground:
            self.river(3.0 * pieces)
        for k in range(pieces):
            bx, bz = self.at(1.5 + 3.0 * k)
            self.line('door', ch, model, 3.0, 0.6, 3.0, float(self.h % 360), bx, self.y - 7.0, bz, bx, self.y - 0.32, bz, 1.6)
        self.gaps.append((3.0 * pieces, self.y))
        x, z = self.at(-1.0)
        self.add_node(x, self.y, z, 'o', ch)
        for k in range(pieces):
            x, z = self.at(1.5 + 3.0 * k)
            self.add_node(x, self.y, z, 'w')
        self.move(3.0 * pieces)
        return self

    # ---- 2.3: real ground
    CELL, CLIFF, RIM = 2.0, 6.0, 10.0
    MARK_ROOM = 5.0

    def earth(self, w, d, height, letter, cell=None):
        """A piece of ground `w` wide between its cliffs and `d` deep, from
        the turtle on: height(s, f) and letter(s, f, h, slope) say what each
        place is like ('.' leaves a cell out). The cliffs and their tops lie
        outside `w`."""
        c = cell or self.CELL
        cols = int(round((w + 2 * self.RIM) / c))
        rows = int(round(d / c))
        hs = [[height((i - cols / 2.0) * c, j * c) for i in range(cols + 1)] for j in range(rows + 1)]
        mats = []
        for j in range(rows):
            for i in range(cols):
                q = (hs[j][i], hs[j][i + 1], hs[j + 1][i], hs[j + 1][i + 1])
                mats.append(letter((i + 0.5 - cols / 2.0) * c, (j + 0.5) * c, sum(q) / 4.0, (max(q) - min(q)) / c))
        self.lines.append('ground,%s,%s,%s,%s,%d,%d,%s,%s,%s,%s' % (
            n(self.x), n(self.y), n(self.z), n(self.h % 360), cols, rows, n(c), self.ground,
            ';'.join(n(v) for row in hs for v in row), ''.join(mats)))
        self.grounds += 1

    def side(self, f, s, across, along, high=14.0):
        """A wall nobody sees along a valley's foot."""
        x, z = self.at(f, s)
        self.line('side', x, self.y + high / 2 - 4, z, float(across), float(high), float(along), float(self.h % 360))

    def cliff(self, over, noise=0.0):
        """How high a cliff is `over` metres outside a valley's foot."""
        if over <= 0:
            return 0.0
        k = min(1.0, over / 4.0)
        return self.CLIFF * k * k * (3 - 2 * k) + (noise if over > 3.9 else 0.0)

    def edge(self, s, w, noise=0.0):
        """How high the land is at `s` across a valley `w` wide: level
        within it, a cliff outside, or a beach on the side the coast is."""
        over = abs(s) - w / 2
        if over > 0 and self.coast and s * self.coast > 0:
            return -min(4.4, over * 0.55)
        return self.cliff(over, noise)

    def shared(self, s, w):
        """edge(), as a neighbour made of CELL sized cells draws it: straight
        between its corners. A finer piece ends on this, or a sliver of sky
        shows between the two."""
        half = round((w + 2 * self.RIM) / self.CELL) / 2.0
        k = math.floor(s / self.CELL + half + 1e-9)
        a = (k - half) * self.CELL
        t = (s - a) / self.CELL
        return self.edge(a, w) * (1 - t) + (self.edge(a + self.CELL, w) * t if t > 1e-9 else 0.0)

    def letter(self, s, f, h, slope, path=2.1):
        if slope > 0.85:
            return 'r'
        if h > 3.5:
            return 't'
        if h < -1.0:
            return 'e'
        if abs(s) < path and h < 0.4:
            return 'p'
        return 'a' if (int(s // 4) + int(f // 4)) % 2 else 'b'

    def rim_trees(self, w, d, start=2.0):
        """Trees along the tops of the cliffs, either side."""
        for i in range(int((d - start) // 4.5) + 1):
            for s in (-1, 1):
                if s == self.coast:
                    continue
                px, pz = self.at(start + i * 4.5, s * (w / 2 + 6.2 + (i % 3) * 0.9))
                self.decor_at(self.trees[(i + (s > 0)) % len(self.trees)], px, self.y + self.CLIFF - 0.4, pz,
                              self.h + 70 * i, 1.0 + 0.12 * (i % 3))

    def field(self, w, d, hills=6, avoid=(), paved=None):
        """Open ground between two cliffs. Hills, no steeper than is walked,
        keep off the way and off the places in `avoid`, (side, forward from
        the near edge). `paved(s, f)` gives the letter of a place that is
        paved (a court's flagstones), or None where the ground is left as
        it grows."""
        self.flush()
        rng, bumps, tries = self.rng, [], 0
        while len(bumps) < hills and tries < 400:
            tries += 1
            r = rng.uniform(4.0, 7.0)
            s = round(rng.uniform(10.5, max(10.6, w / 2)) * rng.choice((-1, 1)), 2)
            if d < 2 * r + 2:
                continue
            f = round(rng.uniform(r + 0.5, d - r - 0.5), 2)
            if any(math.hypot(s - q, f - p) < r + 3.4 for q, p in avoid):
                continue
            if any(math.hypot(s - q, f - p) < 4.5 for q, p, _, _ in bumps):
                continue
            bumps.append((s, f, round(r, 2), round(rng.uniform(0.22, 0.34) * r, 2)))
        noise = [[round(rng.uniform(-0.7, 0.9), 2) for _ in range(40)] for _ in range(2)]

        def height(s, f):
            h = self.edge(s, w, noise[s > 0][int(f // 2) % 40] if 0.5 < f < d - 0.5 else 0.0)
            for q, p, r, up in bumps:
                k = math.hypot(s - q, f - p) / r
                if k < 1:
                    h += up * (0.5 + 0.5 * cos(math.pi * k))
            return h

        def letter(s, f, h, slope):
            got = self.letter(s, f, h, slope)
            return (paved(s, f) or got) if paved and got in 'abp' else got
        self.earth(w, d, height, letter)
        self.dress_jobs.append((self.x, self.z, self.h, self.y, w, d, height, letter))
        for q, p, r, up in bumps:
            bx, bz = self.at(p, q)
            self.bumps.append((bx, bz, r, up))
        for s in (-1, 1):
            self.side(d / 2, s * (w / 2 + 1.4), 0.6, d)
        self.rim_trees(w, d)
        self.move(d / 2)
        self.keep(self.x, self.z, w, d, self.y, self.y - 1.0, self.h, 'field')
        self.cx, self.cz, self.cw, self.cd = self.x, self.z, float(w), float(d)
        self.move(d / 2)
        self.mark(-d + 1.2).mark(-1.2)
        return self

    def cap(self, w, fwd):
        """A cliff that ends the valley, `fwd` from the turtle: before it
        (the start's, behind the player) when fwd is below 0."""
        was = (self.x, self.z, self.h)
        self.x, self.z = self.at(fwd)
        if fwd < 0:
            self.h += 180
        self.earth(w, 10.0, lambda s, f: self.cliff(max(f, abs(s) - w / 2)), self.letter)
        self.side(1.4, 0.0, w + 4.0, 0.6)
        for i in range(int((w + 8) // 4.5)):
            px, pz = self.at(6.2 + (i % 3) * 0.9, -w / 2 - 2 + 4.5 * i)
            self.decor_at(self.trees[i % len(self.trees)], px, self.y + self.CLIFF - 0.4, pz, self.h + 50 * i, 1.0 + 0.12 * (i % 3))
        self.x, self.z, self.h = was
        return self

    def notch(self, d=4.0):
        """A ridge of rock across the valley with a way through it, 4 m
        wide: where a gate stands. As wide as the field before it."""
        w = self.cw

        def height(s, f):
            if abs(s) < 2.1:
                return 0.0
            if f < 0.1 or f > d - 0.1:
                return self.shared(s, w)
            return max(self.edge(s, w), 5.6) if not (self.coast and s * self.coast > w / 2 + 3) else self.edge(s, w)
        self.earth(w, d, height, self.letter, 1.0)
        for s in (-1, 1):
            self.side(d / 2, s * (2.45 + (w / 2 + 1.0) / 2), w / 2 + 1.0, d - 1.0)
        self.rim_trees(w, d)
        self.move(d)
        x, z = self.at(-d / 2)
        self.put_piece((x, z, 4.6, d, self.y, self.y - 1.0, self.h, 'notch'))
        return self

    def river(self, length):
        """A stream across the valley, `length` from the turtle on (which
        stays): what crosses it is put there after."""
        w = self.cw

        def height(s, f):
            h = self.edge(s, w)
            return h if h > 0 or f < 0.1 or f > length - 0.1 else -4.2
        self.earth(w, length, height, self.letter)
        x, z = self.at(length / 2)
        self.line('water', x, self.y - 1.6, z, float(w + 1), float(length - 1.2), float(self.h % 360), self.ground)
        for s in (-1, 1):
            self.side(length / 2, s * (w / 2 + 1.4), 0.6, length)
        self.rim_trees(w, length)
        return self

    def opening(self, w, d, back, hills=5, avoid=()):
        """The field a world begins on: a cliff behind, the player `back`
        metres from its far edge."""
        self.z = d / 2.0
        self.field(w, d, hills, avoid)
        self.cap(w, -d)
        sx, sz = self.at(-back)
        self.start = (sx, self.y + 1, sz, self.h % 360)
        self.pend = self.pend[1:]
        self.route = [(sx, self.y, sz, 's', '')]
        self.path = [(sx, self.y, sz)]
        return self

    def climb(self, rise):
        """A cliff across the valley, and a column of wind that carries the
        player up it: the valley goes on at the top."""
        w = self.cw
        self.flush()
        x, z = self.at(-5.5)
        self.add_node(x, self.y, z, 'w')
        wx, wz = self.at(-2.2)
        self.line('wind', wx, self.y, wz, 3.2, float(rise + 1.8), 7.0)
        for k in range(1, 5):
            self.line('i', 'coin', wx, self.y + rise * k / 5.0 + 1.0, wz)
            self.coins += 1
        self.earth(w, 4.0, lambda s, f: max(self.cliff(abs(s) - w / 2) + (rise if f > 1 else 0.0), rise if f > 1 else 0.0), self.letter)
        for s in (-1, 1):
            self.side(2.0, s * (w / 2 + 1.4), 0.6, 4.0, 22.0)
        self.add_node(wx, self.y + rise, wz, 'u')
        self.y += rise
        self.move(4.0)
        x, z = self.at(-1.0)
        self.add_node(x, self.y, z, 'w')
        self.put_piece((x, z, w, 4.0, self.y, self.y - rise, self.h, 'climb'))
        return self

    def stair_up(self, rise, tex=None, ledge=1, dress=None, each=0.8):
        """3.8's polish pass, where the near isles climb: a cliff across the
        valley and a stair of masonry up the middle of its face, steps of
        no more than `each` (a run and a jump each, as the pyramid's), so
        the valley goes on `rise` higher. Halfway up, a pillar beside the
        stair (to the right for `ledge` 1, the left for -1, none for 0)
        holds an orb a jump up from its step. `dress(w, top)` puts what
        stands round the stair's foot (w.y still the foot's) and gets the
        depth of the cliff band."""
        w = self.cw
        self.flush()
        k = int(math.ceil(rise / each - 1e-9))
        step = rise / k
        run = 1.4
        f0 = 1.2
        last = f0 + (k - 1) * run
        # the face is a slope over one cell of the ground (CELL): the last
        # step reaches through it, so the stair meets the top flush
        face = self.CELL * math.ceil(last / self.CELL)
        d = face + 2 * self.CELL
        y0 = self.y

        def height(s, f):
            return self.edge(s, w) + (rise if f > face + 0.01 else 0.0)
        self.earth(w, d, height, self.letter)
        for s in (-1, 1):
            self.side(d / 2, s * (w / 2 + 1.4), 0.6, d, 22.0)
        if dress:
            dress(self, d)
        for i in range(k):
            fa = f0 + i * run
            fb = fa + run if i < k - 1 else face + self.CELL
            self.stone((fa + fb) / 2.0, 0.0, 4.0, fb - fa, (i + 1) * step, 0.0, 0.0, tex)
        # the turtle's places: the foot, each step, the top
        x, z = self.at(f0 - 1.0)
        self.add_node(x, y0, z, 'w')
        mid = k // 2 if ledge else -1
        for i in range(k):
            x, z = self.at(f0 + i * run + 0.7)
            self.add_node(x, y0 + (i + 1) * step, z, 'w')
            if i == mid:
                top = (i + 1) * step + each
                lx, lz = self.at(f0 + i * run + 0.7, ledge * 3.9)
                self.stone(f0 + i * run + 0.7, ledge * 3.9, 2.2, 2.2, top, 0.0, 0.0, tex)
                self.line('o', lx, y0 + top + 1.1, lz)
                self.orbs += 1
                self.add_node(lx, y0 + top, lz, 'c')
                self.add_node(x, y0 + (i + 1) * step, z, 'w')
        mx, mz = self.at(d / 2)
        self.put_piece((mx, mz, w, d, y0 + rise, y0, self.h, 'stair'))
        self.y = y0 + rise
        self.move(d)
        x, z = self.at(-self.CELL)
        self.add_node(x, self.y, z, 'w')
        return self

    def battlements(self, d, model='g-rampart', each=2.0, tower='g-turret', every=7, scale=1.0):
        """3.8: walls along both cliff tops of the last `d` metres (the
        turtle at their far end), a tower every `every` lengths: a valley
        that is the inside of a castle. Scenery only, out of reach. (Not
        the Castle Kit's own wall and tower, which are plain tan blocks
        without their tops: the Pirate Kit's grey stone reads as a castle.)"""
        w = self.cw
        top = self.y + self.CLIFF - 0.7
        for i in range(int(d // each)):
            f = -d + each * (i + 0.5)
            for s in (-1, 1):
                if s == self.coast:
                    continue
                x, z = self.at(f, s * (w / 2 + 4.8))
                if tower and i % every == 0:
                    self.decor_at(tower, x, top, z, self.h, scale, far=True)
                else:
                    self.decor_at(model, x, top, z, self.h + 90, 1.0, far=True)
        return self

    def bend(self, deg):
        """A square of ground where the valley turns, right for deg above 0.
        Its far cliff and the one on the outside close it; the next piece
        begins at its other side."""
        w = self.cw
        self.flush()
        out = -1 if deg > 0 else 1

        def letter(s, f, h, slope):
            # what the next piece covers is left to it
            return '.' if -out * s > w / 2 else self.letter(s, f, h, slope, path=-1)
        # where a coast ends, its cliff rises from the beach
        self.earth(w, w + self.RIM, lambda s, f: self.edge(s, w) if f < 0.1 and out * s > 0 else self.cliff(max(f - w, out * s - w / 2)), letter)
        self.side(w / 2, out * (w / 2 + 1.4), 0.6, w + 2.8)
        self.side(w + 1.4, 0.0, w + 2.8, 0.6)
        for i in range(int((w + 8) // 4.5)):
            for f, s in ((w + 6.2, -w / 2 - 2 + 4.5 * i), (2.0 + 4.5 * i, out * (w / 2 + 6.2))):
                if -out * s > w / 2:
                    continue
                px, pz = self.at(f, s)
                self.decor_at(self.trees[i % len(self.trees)], px, self.y + self.CLIFF - 0.4, pz, self.h + 60 * i, 1.0 + 0.1 * (i % 3))
        self.move(w / 2)
        self.keep(self.x, self.z, w, w, self.y, self.y - 1.0, self.h, 'bend')
        self.cx, self.cz, self.cw, self.cd = self.x, self.z, float(w), float(w)
        self.add_node(self.x, self.y, self.z, 'w')
        self.h -= deg
        self.move(w / 2)
        return self

    # ---- 2.3: light, portals, wind, cannons, blocks on a beat
    def mirror_gate(self):
        """A lamp, two mirrors and a crystal: the light, turned twice,
        crosses the way and opens the gate."""
        ch, w, d = self.channel(), self.cw, self.cd
        f1, f2, s1 = -d * 0.52, -6.0, 4.4
        ex, ez = self.at(f1, w / 2 - 2.5)
        self.line('beam', ex, self.y, ez, float((self.h + 90) % 360))
        # the normal of a mirror that turns the light from across to ahead,
        # and the same one from ahead to across
        a = math.radians(self.h)
        nx, nz = cos(a) - sin(a), -cos(a) - sin(a)
        k = int(round(math.degrees(math.atan2(nx, nz)) / 45.0)) % 4
        todo = []
        for f, off in ((f1, 2), (f2, 1)):
            mx, mz = self.at(f, s1)
            self.clear(mx, mz, 1.8)
            self.line('mirror', mx, self.y, mz, (k + off) % 4)
            self.mirrors.append((mx, mz, (k + off) % 4, k))
            todo.append((f, len(self.mirrors), (4 - off) % 4))
        n, sx, sz = self.source('eye', ch, f2, -(w / 2 - 6.4))
        self.beams.append(((ex, ez, self.h + 90), [m for _, m, _ in todo], (sx, sz)))
        self.flush()
        for f, m, times in todo:
            x, z = self.at(f - 1.3, s1)
            self.add_node(x, self.y, z, 'm', '%d-%d' % (m, times))
        x, z = self.at(f2 + 2.6, 0)
        self.add_node(x, self.y, z, 'w')
        self.gate(ch)
        return self.wait_gate(ch)

    def trace(self, beam, turns):
        """Where a lamp's light goes with the mirrors at `turns`: True when
        it ends on its crystal."""
        (x, z, turn), mine, eye = beam
        a = math.radians(turn)
        dx, dz = -sin(a), -cos(a)
        for _ in range(8):
            best, hit = 30.0, None
            for what, (px, pz), r in [(m, self.mirrors[m - 1][:2], 0.5) for m in mine] + [('eye', eye, 0.4)]:
                along = (px - x) * dx + (pz - z) * dz
                off = abs((px - x) * dz - (pz - z) * dx)
                if 0.3 < along < best and off < r:
                    best, hit = along, what
            if hit is None:
                return False
            if hit == 'eye':
                return True
            x, z = x + dx * best, z + dz * best
            n = math.radians(45 * turns[hit])
            dot = dx * sin(n) + dz * cos(n)
            if abs(dot) < 0.2:
                return False
            dx, dz = dx - 2 * dot * sin(n), dz - 2 * dot * cos(n)
        return False

    def drop_edge(self):
        """The place at the last piece's far edge is not gone to when
        something stands there instead, unless an orb is found at it."""
        orbs = [(float(v[1]), float(v[3])) for v in (l.split(',') for l in self.lines) if v[0] == 'o']
        self.pend = [p for p in self.pend if p[4] != 'w' or not p[0] > -2.2
                     or any(math.hypot(p[1] - x, p[3] - z) < 0.6 for x, z in orbs)]

    def cannon(self, dist, rise, w, d, props=(), count=5, solid=(), block=None):
        """A cannon on the last piece's far edge, and the island it shoots
        the player onto, `dist` beyond."""
        self.drop_edge()
        self.flush()
        cx, cz = self.at(-1.4)
        y0, h0 = self.y, self.h
        self.clear(cx, cz, 1.8)
        # a run-up, where the piece is long enough to have one
        if self.cd > 5:
            x, z = self.at(-3.4)
            self.add_node(x, self.y, z, 'w')
        at = len(self.lines)
        self.y += rise
        self.move(dist)
        self.island(w, d, 0.0, 0.0, props, count, solid, block)
        self.clear(self.cx, self.cz, 1.6)
        tx, tz = self.cx, self.cz
        # 4.1: its turn is the way it fires, in the game's own degrees
        # (the cannon's muzzle is along its model's +z: a turn of 0 fires
        # toward +z). Until now it was the turtle's heading, which is the
        # other way about, and every cannon stood backwards
        aim = math.degrees(math.atan2(tx - cx, tz - cz)) % 360
        self.lines.insert(at, 'cannon,%s,%s,%s,%s,%s,%s,%s' % tuple(n(v) for v in (cx, y0, cz, aim, tx, self.y, tz)))
        # (a line put in moves the numbers the props are known by)
        self.props = [(i + 1 if i >= at else i, j + 1 if j is not None and j >= at else j, px, pz) for i, j, px, pz in self.props]
        g, t = -self.gravity, max(1.2, math.hypot(tx - cx, tz - cz) / 13)
        v = (self.y + 0.8 - y0 - 1.2) / t + 0.5 * g * t
        for k in range(1, 6):
            s = t * k / 6
            self.line('i', 'coin', cx + (tx - cx) * k / 6, y0 + 1.2 + v * s - 0.5 * g * s * s, cz + (tz - cz) * k / 6)
            self.coins += 1
        self.route.append((cx, y0, cz, 'n', '%s_%s_%s' % (n(tx), n(self.y), n(tz))))
        # it lands in the middle: what is nearer is gone back to
        self.pend = [(f, px, py, pz, kind) for f, px, py, pz, kind in self.pend]
        return self

    def portal(self, dist, rise, w, d, props=(), count=5, solid=(), block=None):
        """Two rings: one on the last piece's far edge, one on an island too
        far off to jump to."""
        self.drop_edge()
        self.flush()
        ax, az = self.at(-1.2)
        y0 = self.y
        self.clear(ax, az, 1.8)
        # a run-up, where the piece is long enough to have one
        if self.cd > 5:
            x, z = self.at(-3.4)
            self.add_node(x, self.y, z, 'w')
        self.gaps.append((float(dist), self.y))
        self.y += rise
        self.move(dist)
        self.island(w, d, 0.0, 0.0, props, count, solid, block)
        bx, bz = self.at(-d + 1.4)
        self.clear(bx, bz, 1.8)
        self.line('portal', ax, y0, az, float((self.h + 180) % 360), bx, self.y, bz, float(self.h % 360))
        self.pend = [p for p in self.pend if p[0] > -d + 2.6]
        self.route.append((ax, y0, az, 'x', ''))
        return self

    def updraft(self, rise, w=4.0, d=4.0, block=None):
        """A column of wind past the last piece's edge, and the platform it
        carries the player up to."""
        self.flush()
        x, z = self.at(-1.0)
        self.add_node(x, self.y, z, 'w')
        wx, wz = self.at(1.5)
        # a grating under it, so a step into it is a step and not a leap
        self.line('b', block or self.block, wx, self.y - 0.4, wz, 3.0, 0.8, 3.0, float(self.h % 360), '')
        self.put_piece((wx, wz, 3.0, 3.0, self.y, self.y - 0.8, self.h, 'updraft'))
        self.line('wind', wx, self.y, wz, 2.8, float(rise + 1.6), 7.0)
        for k in range(1, 5):
            self.line('i', 'coin', wx, self.y + rise * k / 5.0 + 1.0, wz)
            self.coins += 1
        self.y += rise
        self.add_node(wx, self.y, wz, 'u')
        self.move(3.0)
        self.plat(w, d, 0.1, 0.0, 0, block, jump=False)
        return self

    def phase_hops(self, count, size=2.8, gap=1.5, rise=0.3, style='x'):
        """A row of blocks that take turns to be there (`style` 'g', 3.8: a
        ghost's floors, pale, for the Haunted Hollow)."""
        for k in range(count):
            self.check_jump(gap, rise)
            self.flush()
            self.y += rise
            px, pz = self.at(gap + size / 2)
            self.line('phase', style, px, self.y - 0.3, pz, float(size), 0.6, float(size), float(self.h % 360), k % 2)
            self.phases += 1
            self.keep(px, pz, size, size, self.y, self.y - 0.6, self.h, 'phase block')
            self.coin(gap + size / 2, 0, 1.0)
            self.move(gap + size)
            self.cd = size
            self.cw = size
            self.add_node(px, self.y, pz, 't', self.phases)
        return self

    def boss(self, style, model, hp, tall, scale, name, oval=None, hover=0.0):
        """The last piece becomes a boss's arena. `oval` is (half its width,
        half its length) for a boss that is not as round as it is tall, a
        ship: it is touched within that, turned as it is turned; `hover`
        is how high it floats while it is not dizzy."""
        x, z = self.at(-self.cd / 2)
        more = () if oval is None else (float(oval[0]), float(oval[1]), float(hover))
        if oval is None and hover:
            raise SystemExit('a boss that floats says how wide and long it is')
        self.line('boss', style, model, x, self.y, z, float(min(self.cw, self.cd) / 2 - 0.8), hp, float(tall), float(scale), name, *more)
        # something to throw, always: these come back when they are lost
        r = min(self.cw, self.cd) / 2
        for f, s in ((-self.cd / 2 - 0.45 * r, 0.6 * r), (-self.cd / 2 - 0.45 * r, -0.6 * r), (-self.cd / 2 + 0.55 * r, 0.5 * r)):
            kx, kz = self.at(f, s)
            self.clear(kx, kz, 1.6)
            self.line('k', kx, self.y, kz, 'arena crate')
        self.mark(-self.cd / 2 - 1.5, 0, 'q')
        return self

    # ---- 3.0: the far isles' puzzles (the game's THE FAR ISLES' PUZZLES)
    def torches(self, spots, secs):
        """A gate that opens once every torch on the land burns at once:
        each burns `secs` after the player walks up to it, so they are lit
        in one run; then the gate stays open. The test's player lights them
        in the order given, from beside each on the way's side."""
        ch = self.channel()
        self.flush()
        for f, s in spots:
            self.source('torch', ch, f, s, float(secs))
            ax, az = self.at(f, s - 1.6 if s > 0 else s + 1.6)
            self.add_node(ax, self.y, az, 'w')
        self.gate(ch)
        return self.wait_gate(ch)

    def switch(self, fwd, side, want):
        """A switch on the ground, which swaps the red blocks and the blue;
        the test's player steps on it until the blue or the red stand."""
        px, pz = self.at(fwd, side)
        self.clear(px, pz, 2.0)
        self.line('tog', px, self.y + self.hill(px, pz), pz)
        self.switches.append((px, self.y, pz))
        self.node(px, self.y, pz, 'p', want)
        return self

    def sblock(self, colour, fwd, side, size=2.6, thick=0.8, route=True):
        """A switch block, its top level with the turtle: 'r' red, which
        stand from the start, or 'b' blue."""
        px, pz = self.at(fwd, side)
        self.line('tb', 0 if colour == 'r' else 1, px, self.y - thick / 2, pz, float(size), float(thick), float(size), float(self.h % 360))
        self.colours.append((colour, px, self.y, pz, size))
        self.keep(px, pz, size, size, self.y, self.y - thick, self.h, 'switch block')
        if route:
            self.node(px, self.y, pz, 'w')
        return self

    def pillar(self, fwd, side, w, d, deep=7.0):
        """A column of stone out of a river or a chasm, its top level with
        the turtle: somewhere solid in the middle of a crossing."""
        px, pz = self.at(fwd, side)
        self.line('b', self.block, px, self.y - deep / 2, pz, float(w), float(deep), float(d), float(self.h % 360), '')
        self.keep(px, pz, w, d, self.y, self.y - deep, self.h, 'pillar')
        return self

    def plinth(self, fwd, side, high=1.2, w=2.2):
        """A block of stone standing on the land, to be jumped up on."""
        px, pz = self.at(fwd, side)
        self.clear(px, pz, 1.8)
        self.line('b', self.block, px, self.y + high / 2, pz, float(w), float(high), float(w), float(self.h % 360), '')
        return self

    def ring(self, fwd, side, secs, coins):
        """A ring to run through, and its red coins (fwd, side, the height
        of what each lies on): they come out for `secs` seconds, and all
        found, an orb comes out where the ring stood. The test's player
        takes them in the order given."""
        self.rings += 1
        k = self.rings
        px, pz = self.at(fwd, side)
        py = self.y + self.hill(px, pz)
        self.clear(px, pz, 2.2)
        self.line('ring', px, py, pz, float(secs), float(self.h % 360))
        self.node(px, py, pz, 'i', k)
        for f, s, up in coins:
            cx, cz = self.at(f, s)
            cy = self.y + up + self.hill(cx, cz)
            self.clear(cx, cz, 1.2)
            self.line('rc', cx, cy + 0.9, cz, k)
            self.node(cx, cy, cz, 'c')
        self.line('ro', px, py + 1.1, pz, k)
        self.orbs += 1
        self.node(px, py, pz, 'c')
        return self

    def ring_gate(self, fwd, side, secs, coins):
        """A ring of red coins whose finding opens the gate past the land:
        the ring is the puzzle, not a prize beside it (2026-12-03, Castle
        Heights' tilting yard, where rings are first met)."""
        ch = self.channel()
        self.ring(fwd, side, secs, coins)
        self.source('ring', ch, fwd, side, self.rings)
        self.flush()
        self.gate(ch)
        return self.wait_gate(ch)

    def rope_bridge(self, length):
        """A rope bridge from the turtle across what is ahead (a river put
        there first): planks on hinges that sag and sway, too long a way to
        jump. The turtle goes to its far end."""
        self.flush()
        x, z = self.at(0.0)
        self.line('rope', x, self.y, z, float(length), float(self.h % 360))
        self.gaps.append((float(length), self.y))
        k = max(2, int(length // 3.2))
        for i in range(1, k + 1):
            bx, bz = self.at(length * i / (k + 1))
            self.add_node(bx, self.y - 0.3, bz, 'w')
        mx, mz = self.at(length / 2)
        self.move(length)
        self.put_piece((mx, mz, 2.4, length, self.y, self.y - 0.4, self.h, 'rope bridge'))
        return self

    def seesaw(self, rise=4.2, crate=(-12.5, 3.6)):
        """A cliff across the valley too high to jump, a see-saw before it
        and a heavy crate on the field. The plank's middle lies half a
        metre on the cliff's side of its hinge, so that end rests down by
        the cliff and the near end stands up; and it is heavy (some 3 kg),
        so the player alone, 0.4 kg, cannot bring the near end down, nor a
        crate stood on the low end make a step tall enough. Only the crate
        set on the HIGH end, the player standing on the plank to put it
        there, brings the cliff's end up: from there the cliff is a jump.
        Fallen back down, the plank still leans the crate's way, so the
        climb is the near end now and the walk up over the hinge."""
        w = self.cw
        # the field's last mark would walk the bot in under the low end
        self.pend = [p for p in self.pend if p[0] < -9.0 or p[4] != 'w']
        self.flush()
        y0 = self.y
        a = math.radians(self.h)
        lean = math.sin(math.radians(20.0))
        # the hinge 1.5 m up, 4.6 m short of the cliff's foot: the plank
        # runs from 3 m back of it to 4 m on, its end 0.6 m off the cliff
        top, pf = y0 + 1.5, -4.6
        hx, hz = self.at(pf)
        self.line('saw', hx, top, hz, float(self.h % 360), 20.0, -0.5, 0.6)
        mx, mz = self.at(pf + 0.5)
        self.clear(mx, mz, 4.6)
        kx, kz = self.at(*crate)
        self.clear(kx, kz, 2.4)
        self.line('k', kx, y0, kz, 'heavy crate', 2.0)
        # the crate, picked up from behind it; carried along beside the
        # plank to its low end, up onto it and over the hinge; put down on
        # the high end (the player facing it); then back to the low end,
        # which is high now, and the jump
        self.add_node(kx + sin(a) * 1.5, y0, kz + cos(a) * 1.5, 'w')
        self.route.append((kx, y0, kz, 'g', 'saw'))
        x, z = self.at(pf + 3.6, 2.6)
        self.add_node(x, y0, z, 'w')
        x, z = self.at(pf + 3.4, 0.3)
        self.add_node(x, top - 3.4 * lean, z, 'w')
        x, z = self.at(pf + 0.6)
        self.add_node(x, top - 0.6 * lean, z, 'w')
        x, z = self.at(pf - 0.9)
        self.route.append((x, top + 0.9 * lean, z, 'd', 'saw'))
        for d in (1.4, 3.7):
            x, z = self.at(pf + d)
            self.add_node(x, top + d * lean, z, 'w')
        self.check_jump(-pf - 3.7, y0 + rise - (top + 3.7 * lean))

        # the valley's sides as the 2 m pieces either side draw them
        # (shared): this piece's 1 m cells would leave slivers of sky
        def height(s, f):
            return self.shared(s, w) + (rise if f > 0.9 else 0.0)
        self.earth(w, 4.0, height, self.letter, 1.0)
        # and its face a sheer wall of stone over the ground's slope: the
        # slope alone let a player pressed to it, jumping, find a footing
        # on it (found 2026-12-03, from a crate at the foot of the cliff)
        fx, fz = self.at(0.5)
        self.line('b', self.block, fx, y0 + (rise - 0.6) / 2, fz, float(w + 2.8), float(rise + 0.6), 1.0, float(self.h % 360), '')
        for s in (-1, 1):
            self.side(2.0, s * (w / 2 + 1.4), 0.6, 4.0, 22.0)
        self.y += rise
        self.move(4.0)
        x, z = self.at(-2.0)
        self.add_node(x, self.y, z, 'w')
        self.put_piece((x, z, w, 4.0, self.y, self.y - rise, self.h, 'cliff'))
        return self

    # ---- 3.1: Windmill Vale's dominoes and its great mill
    def dominoes(self, pts, plate=True, gap=None, loose=None, lane=None, spacing=1.45, w=1.4, h=2.4, d=0.45, wall=None, route=True):
        """A line of dominoes along `pts` ((fwd, side) on the piece just
        put, in the order they fall), one every `spacing` metres, each
        facing the next. With `plate` the last falls on a plate that opens
        the gate put next (gate() and wait_gate(), as torches() does), and
        the channel is returned in self.dch. `gap` (an index) leaves that
        domino's place empty, an outline, and lays it at `loose` (fwd,
        side) to be carried back (F). The test's player fetches the loose
        one, sets it down by its outline, walks round behind the first and
        into it, waits for the line to be down, and goes on by `lane`.
        3.2: `wall` (an index, 'r' or 'b') stands a thin wall of the
        switch blocks between that domino and the next, which stops the
        line while its colour stands; and with `route` False the way is
        the caller's to write (self.dspots, self.dline and self.dgap say
        where things are)."""
        self.flush()
        world = [self.at(f, s) for f, s in pts]
        # the line resampled along its length
        lens = [0.0]
        for (ax, az), (bx, bz) in zip(world, world[1:]):
            lens.append(lens[-1] + math.hypot(bx - ax, bz - az))
        total = lens[-1]
        spots = []
        k = int(total // spacing) + 1
        for i in range(k):
            u = min(total, i * spacing)
            j = max(1, min(len(world) - 1, next((q for q in range(1, len(lens)) if lens[q] >= u - 1e-9), len(lens) - 1)))
            seg = lens[j] - lens[j - 1]
            t = (u - lens[j - 1]) / seg if seg else 0.0
            (ax, az), (bx, bz) = world[j - 1], world[j]
            spots.append((ax + (bx - ax) * t, az + (bz - az) * t, math.degrees(math.atan2(bx - ax, bz - az)) % 360))
        self.dlines = getattr(self, 'dlines', 0) + 1
        line = self.dlines
        y = self.y
        for x, z, yaw in spots:
            if abs(self.hill(x, z)) > 0.04:
                self.errors.append('%s: a domino on a hill at %.1f,%.1f' % (self.name, x, z))
            self.clear(x, z, 1.3)
        for i, (x, z, yaw) in enumerate(spots):
            if i == gap:
                lx, lz = self.at(*loose)
                self.clear(lx, lz, 1.8)
                self.line('dgap', line, x, y, z, float(yaw), w, h, d, 4.0, lx, y, lz, float((yaw + 90) % 360))
            else:
                self.line('dom', line, x, y, z, float(yaw), w, h, d, 4.0)
        if wall is not None:
            (ax, az, yaw), (bx, bz, _) = spots[wall[0]], spots[wall[0] + 1]
            self.line('tb', 0 if wall[1] == 'r' else 1, (ax + bx) / 2, y + 1.3, (az + bz) / 2, w + 1.0, 3.4, 0.34, float(yaw % 360))
            self.colours.append((wall[1], (ax + bx) / 2, y, (az + bz) / 2, w + 1.0))
        x, z, yaw = spots[-1]
        a = math.radians(yaw)
        tx, tz = x + math.sin(a) * (h + d) / 2, z + math.cos(a) * (h + d) / 2
        self.line('dl', line, tx, y, tz)
        self.dch = None
        if plate:
            ch = self.dch = self.channel()
            self.clear(tx, tz, 2.6)
            self.line('src', 'domino', ch, tx, y, tz, line, 0)
            self.sources += 1
            self.openers.append((self.sources, 'domino', ch, tx, tz))
            self.opener_y[self.sources] = y
        self.dspots, self.dline, self.dgap = spots, line, None
        if gap is not None:
            x, z, yaw = spots[gap]
            a = math.radians(yaw)
            # beside its place, on the side the way is
            out = 1.0 if (math.cos(a) * (self.x - x) - math.sin(a) * (self.z - z)) > 0 else -1.0
            self.dgap = (x + out * math.cos(a) * 1.0, z - out * math.sin(a) * 1.0)
        if not route:
            return self
        # the test's way: the loose one fetched and set by its outline
        if gap is not None:
            lx, lz = self.at(*loose)
            self.add_node(lx, y, lz, 'g', '')
            self.add_node(self.dgap[0], y, self.dgap[1], 'e', line)
        self.push_nodes()
        if lane:
            self.node(*self._p(*lane))
        return self

    def push_nodes(self):
        """The test's player round behind the last line's first domino,
        and into it until the line is down."""
        x, z, yaw = self.dspots[0]
        a = math.radians(yaw)
        self.add_node(x - math.sin(a) * 2.2, self.y, z - math.cos(a) * 2.2, 'w')
        self.add_node(x + math.sin(a) * 1.0, self.y, z + math.cos(a) * 1.0, 'z', self.dline)

    def amplifier(self, length, loose, grow=1.5, count=7, share=0.7, side=1.0):
        """A chain of GROWING dominoes on the near bank of a stream put
        just before (river()): each half as tall again as the one before
        it, from one a metre high to a giant that falls across the stream
        and lies there, a bridge. Only the smallest can be pushed (the
        rest are "held": each is felled by the one before), and it is not
        in its place: it lies at `loose` (fwd, side), to be carried back.
        Measured on the engine, 2026-12-04: with a gap of 0.65 to 0.75 of
        each one's height before the next, seven fell in about eleven
        seconds; at 0.45 the first leant on the second and stopped.
        The chain's last links come to lie on the giant's foot, so the way
        onto the bridge is a stone jetty beside it, a step lower than the
        bank (nothing that falls can land on it). The turtle goes to the
        far bank."""
        y = self.y
        if not 0.65 <= share <= 0.75 or abs(grow - 1.5) > 1e-6 or count > 7:
            self.errors.append('%s: a chain of growing dominoes at a gap, a growth or a length the engine has not seen fall' % self.name)
        hs = [(length + 1.9) / grow ** (count - 1 - i) for i in range(count)]
        ds = [0.16 * 1.22 ** i for i in range(count)]
        ws = [min(2.7, 0.7 * 1.25 ** i) for i in range(count)]
        # the giant stands where giant() stands one; the rest behind it
        fs = [0.0] * count
        fs[-1] = -ds[-1] / 2 - 0.9
        for i in range(count - 2, -1, -1):
            fs[i] = fs[i + 1] - share * hs[i] - ds[i]
        # the field's way marks down the chain's lane would walk the test's
        # player through the dominoes: left out
        a = math.radians(self.h)

        def lane(p):
            off = cos(a) * (p[1] - self.x) - sin(a) * (p[3] - self.z)
            return p[4] == 'w' and p[0] > fs[0] - 3.0 and abs(off) < 3.0
        self.pend = [p for p in self.pend if not lane(p)]
        self.flush()
        self.dlines = getattr(self, 'dlines', 0) + 1
        line = self.dlines
        yaw = (self.h + 180.0) % 360
        lx, lz = self.at(*loose)
        self.clear(lx, lz, 1.8)
        for i in range(count):
            x, z = self.at(fs[i])
            if abs(self.hill(x, z)) > 0.04:
                self.errors.append('%s: a domino on a hill at %.1f,%.1f' % (self.name, x, z))
            self.clear(x, z, max(1.3, ws[i] / 2 + 0.8))
            if i == 0:
                self.line('dgap', line, x, y, z, yaw, ws[i], hs[i], ds[i], 4.0, lx, y, lz, float((yaw + 90) % 360))
            else:
                self.line('dom', line, x, y, z, yaw, ws[i], hs[i], ds[i], 4.0 if i < count - 1 else 2.0, 'held')
        tx, tz = self.at(-0.9 + hs[-1] / 2)
        self.line('dl', line, tx, y, tz)
        self.gaps.append((float(length), y))
        # the jetty
        self.stone(1.9, side * 3.6, 3.2, 4.8, 6.0, -6.3)
        # the test's way
        self.add_node(lx, y, lz, 'g', '')
        x, z = self.at(fs[0], side * 1.0)
        self.add_node(x, y, z, 'e', line)
        x, z = self.at(fs[0] - 2.2)
        self.add_node(x, y, z, 'w')
        x, z = self.at(fs[0] + 1.0)
        self.add_node(x, y, z, 'z', line)
        for f, s_, up in ((-2.0, side * 3.6, 0.0), (2.6, side * 3.6, -0.3), (2.9, 0.0, ds[-1]),
                          (length / 2, 0.0, ds[-1]), (length - 0.6, 0.0, ds[-1])):
            x, z = self.at(f, s_)
            self.add_node(x, y + up, z, 'w')
        ex, ez = self.at(-0.9 + hs[-1])
        self.keep_off.append((ex, ez, 2.5))
        mx, mz = self.at(length / 2)
        h = hs[-1]
        self.move(length)
        self.mark(-0.9 + h + 2.8 - length)
        self.put_piece((mx, mz, ws[-1], length, y + ds[-1], y, self.h, 'giant domino'))
        self.run_up = -fs[0] + 3.0
        return self

    def shuttered_lamp(self, off=0.0, bars=8):
        """The last piece (a court 60 wide, 40 deep) becomes the vale's
        last gate, which wants two things of one line of dominoes: its
        last domino on the plate, and the light on the crystal, which that
        same domino stands in until it falls. The line has a domino gone,
        shut in a pen of RED switch walls, and a BLUE wall standing in its
        way further on: the pen opens only while the blue stand, the line
        runs only while the red do. So: the switch (blue), the domino out
        of the pen, the switch again (red), the domino into its gap, the
        mirror turned, and the push. Pushed in blue, the line stops at the
        wall and stands up again: nothing is ever stuck. (`off` moves the
        lamp along the line from its last domino, and `bars` is how many
        bars a side of the pen has: the fixture test's, to show what is
        refused.)"""
        w, d, y = self.cw, self.cd, self.y
        self.pend = [p for p in self.pend if p[0] < -d + 2.0 or p[4] != 'w']
        self.flush()
        f0, s0, n, step = -31.0, 9.0, 16, 1.45
        last = f0 + (n - 1) * step
        pen = (-30.0, -16.0)
        self.dominoes(((f0, s0), (last + 0.01, s0)), gap=4, loose=pen, wall=(10, 'b'), route=False)
        ch = self.dch
        # the pen: a cage of red bars, higher than a jump from anything
        # loose and closer than the player is wide (0.44 m between two, to its 0.6),
        # so the domino is SEEN in it, which four walls would hide
        if 5.2 / (bars - 1) - 0.3 > 0.5:
            self.errors.append('%s: a cage whose bars the player walks between' % self.name)
        for i in range(bars):
            t = -2.6 + 5.2 * i / (bars - 1)
            for f, s in ((pen[0] - 2.6, pen[1] + t), (pen[0] + 2.6, pen[1] + t)) + (
                    ((pen[0] + t, pen[1] - 2.6), (pen[0] + t, pen[1] + 2.6)) if 0 < i < bars - 1 else ()):
                self.swall('r', f, s, 0.3, 0.3, 4.2, 0.4)
        sx, sy, sz = self.toggle(-22.0, -7.0)
        # the lamp shines across the court through the last domino's place
        # (a leg of light reaches 26 m in the game: the lamp stands 23 m
        # from its mirror)
        todo = self.lamp_and_mirrors((last + off, 12.5), 90.0, ((last + off, -10.5),), (-2.8, -10.5))
        # the light must be stopped by the last domino while it stands (it
        # is 0.45 m thick), or the crystal is lit before the line is run
        if abs(off) > 0.45 / 2 - 0.05:
            self.errors.append("%s: a lamp's light that the line's last domino does not stand in" % self.name)
        self.source('eye', ch, -2.8, -10.5)

        def nd(f, s, kind='w', arg=''):
            x, z = self.at(f, s)
            self.add_node(x, y, z, kind, arg)
        (m1, p1, mf, ms), = todo
        nd(mf - 1.3, ms + 0.6)
        nd(mf - 1.3, ms + 0.6, 'm', '%d-%d' % (m1, p1))
        self.add_node(sx, y, sz, 'p', 'blue')
        nd(pen[0], pen[1], 'g', '')
        self.add_node(sx, y, sz, 'p', 'red')
        self.add_node(self.dgap[0], y, self.dgap[1], 'e', self.dline)
        self.push_nodes()
        nd(f0 - 2.2, 0.0)
        self.gate(ch)
        return self.wait_gate(ch)

    def giant(self, length, w=2.6, d=0.6):
        """A giant domino on the near bank of a stream put just before
        (river()), facing across it: pushed from behind it falls, and lies
        from bank to bank, a bridge (the game makes it fast there). The
        turtle goes to the far bank."""
        self.flush()
        # its foot a metre back from the edge, so a slip of it in the fall
        # does not take it into the water; it lies a metre on the far bank
        h = length + 1.9
        self.dlines = getattr(self, 'dlines', 0) + 1
        line = self.dlines
        x, z = self.at(-d / 2 - 0.9)
        yaw = (self.h + 180.0) % 360
        self.clear(x, z, 2.4)
        self.line('dom', line, x, self.y, z, yaw, float(w), float(h), float(d), 2.0)
        tx, tz = self.at(-0.9 + h / 2)
        self.line('dl', line, tx, self.y, tz)
        self.gaps.append((float(length), self.y))
        bx, bz = self.at(-d / 2 - 3.4)
        self.add_node(bx, self.y, bz, 'w')
        px, pz = self.at(0.0)
        self.add_node(px, self.y, pz, 'z', line)
        for f in (1.2, length / 2, length - 0.6):
            px, pz = self.at(f)
            self.add_node(px, self.y + d, pz, 'w')
        # off it onto the far bank, well past its end: where a fall leaves
        # that end is not the same twice (to half a metre, seen 2026-12-03),
        # and a way-mark on it is reached on top or beside, by chance. The
        # next piece's marks keep off it too (flush)
        ex, ez = self.at(-0.9 + h)
        self.keep_off.append((ex, ez, 2.5))
        mx, mz = self.at(length / 2)
        self.move(length)
        # a mark, so that an orb put on the domino after is visited first
        self.mark(-0.9 + h + 2.8 - length)
        self.put_piece((mx, mz, w, length, self.y + d, self.y, self.h, 'giant domino'))
        return self

    def mill(self, radius=6.0, count=4, rev=24.0, steps=16):
        """The great mill, against a cliff across the valley: its sails
        turn, and carry `count` platforms round on their tips, kept level.
        One is boarded at the bottom and left at three o'clock, to the
        right, onto a shelf of stone that runs up to the cliff's top,
        `radius` + 0.5 above: the valley goes on there."""
        w = self.cw
        # the field's last mark would walk the test's player into the tower
        self.pend = [p for p in self.pend if p[0] < -11.0 or p[4] != 'w']
        self.flush()
        y0 = self.y
        hub = y0 + radius + 0.2
        rise = radius + 0.5
        sx, sz = math.cos(math.radians(self.h)), -math.sin(math.radians(self.h))
        # the tower against the cliff, its cap above the hub; solid
        tx, tz = self.at(-2.7)
        self.line('d', 'v-tower', tx, y0, tz, float(self.h % 360), 1.0)
        self.line('d', 'v-cap', tx, y0 + 7.3, tz, float(self.h % 360), 1.25)
        self.line('n', tx, y0 + 3.7, tz, 4.4, 7.4, 4.4, float(self.h % 360))
        # the platforms, a wheel of movers a quarter round apart. A wheel
        # that never stops is boarded at a run; this one rests a step at
        # every quarter, as a fair's wheel does to let people on, so each
        # quarter point is written twice, and all `count` rest together
        first = self.movers + 1
        f0 = -7.4
        secs = rev / steps
        quarter = steps // 4
        if steps % 4 or (steps // count) % quarter:
            raise ValueError('mill: the platforms must sit on quarter points to rest together')
        for k in range(count):
            self.movers += 1
            pts = []
            for j in range(steps):
                th = math.radians(360.0 * (j + k * steps / count) / steps)
                px, pz = self.at(f0, radius * math.sin(th))
                pts += [px, hub - radius * math.cos(th) - 0.3, pz]
                if j % quarter == 0:
                    pts += pts[-3:]
            self.line('m', 'mv-wood', 2.6, 0.6, 2.4, float(secs), 0.0, *[float(v) for v in pts])
        # the sails turn about their own x, which this turn points back
        # along the way, so their angle grows to the LEFT: the way across
        # is given left (seen in the engine's pictures, 2026-12-03; with it
        # right they turned against the platforms). At rest the model's
        # sails stand as an X, so 45 puts one at the bottom platform
        hx, hz = self.at(-5.6)
        self.line('sail', 'v-sails', hx, hub, hz, float((self.h + 90) % 360), round(radius / 1.56 * 1.06, 3), first, n(-sx), n(-sz), 45.0)
        # the shelf, from beside three o'clock to the cliff
        lw = 3.0
        side = radius + 1.6 + lw / 2
        cx, cz = self.at(f0 / 2 - 0.6, side)
        self.line('b', self.wall, cx, y0 + rise / 2, cz, lw, float(rise), float(-f0 + 1.2), float(self.h % 360), '')
        # the cliff, and the valley up on it
        self.earth(w, 4.0, lambda s, f: max(self.cliff(abs(s) - w / 2) + (rise if f > 1 else 0.0), rise if f > 1 else 0.0), self.letter)
        for s in (-1, 1):
            self.side(2.0, s * (w / 2 + 1.4), 0.6, 4.0, 22.0)
        # the test's way: in front, on at the bottom, off at three o'clock
        bx, bz = self.at(f0 - 3.4)
        self.add_node(bx, y0, bz, 'w')
        bx, bz = self.at(f0)
        self.add_node(bx, y0 + 0.2, bz, 'b', first)
        rx, rz = self.at(f0, radius)
        self.add_node(rx, y0 + rise, rz, 'r', first)
        if not self.in_branch:
            for q in (0.35, 0.7):
                th = math.radians(90 * q)
                px, pz = self.at(f0, radius * math.sin(th))
                self.path.insert(len(self.path) - 1, (px, hub - radius * math.cos(th), pz))
        for f in (f0, -1.0):
            px, pz = self.at(f, side)
            self.add_node(px, y0 + rise, pz, 'w')
        self.put_piece((cx, cz, lw, -f0 + 1.2, y0 + rise, y0, self.h, 'mill shelf'))
        self.y += rise
        self.move(4.0)
        x, z = self.at(-1.0, side)
        self.add_node(x, self.y, z, 'w')
        self.put_piece((x, z, w, 4.0, self.y, self.y - rise, self.h, 'mill cliff'))
        return self

    # ---- 3.3, Galleon Skies: swings over the deep, and ships that sail it
    def swings(self, count=1, span=8.0, length=7.0, half=3.0, rest=1.5, legs=6):
        """`count` swings in a row over the deep past the last piece's edge:
        a seat on two ropes hung from a rock that floats overhead, going to
        and fro over `span` metres in `half` seconds each way and resting
        `rest` at each end, where it is level with the edge it left and the
        one it comes to. With more than one, each hands on to the next:
        they rest together a step apart, every other one half a swing
        behind. The turtle is left at the far edge: the next piece goes
        there with no gap. Laid only as slow as a seat was seen to carry
        the player (SWING_PUSH: what is under the feet at the turn)."""
        a = span / 2.0
        if a / length > 0.62:
            raise ValueError('swings: %.1f m on ropes of %.1f m swings over 38 degrees' % (span, length))
        push = (math.pi / half) ** 2 * a
        if push > SWING_PUSH:
            raise ValueError('swings: %.1f m/s2 under the feet, over the %.1f a seat was seen to carry' % (push, SWING_PUSH))
        secs = half / legs
        dups = max(1, int(round(rest / secs)))
        top = math.sqrt(length * length - a * a)
        sw, st, sd = SEAT
        self.flush()
        ex, ez = self.at(-0.7)
        self.add_node(ex, self.y, ez, 'w')
        fx, fz = -sin(math.radians(self.h)), -cos(math.radians(self.h))
        f = 0.35 + sd / 2
        for k in range(count):
            self.movers += 1
            mid = f + a
            pts = []
            for i in range(legs + 1):
                th = -math.asin(a / length) * math.cos(math.pi * i / legs)
                px, pz = self.at(mid + length * math.sin(th))
                pts.append((px, self.y + top - length * math.cos(th) - st / 2, pz))
            # to and fro, each end written once more for every leg it rests
            way = [pts[0]] * (dups + 1) + pts[1:legs] + [pts[legs]] * (dups + 1) + pts[legs - 1:0:-1]
            if k % 2:
                way = way[len(way) // 2:] + way[:len(way) // 2]
            # (a mover goes to its second place first: begin at the last)
            way = way[-1:] + way[:-1]
            px, pz = self.at(mid)
            self.line('ship', 'g-seat', sw, st, sd, float((self.h + 180) % 360), float(secs), 0.0, *[float(v) for q in way for v in q])
            self.line('swingrope', self.movers, px, self.y + top, pz, float(self.h % 360), float(length + st / 2), sw, n(fx), n(fz))
            self.decor_at('g-rock' if k % 2 == 0 else 'g-rock2', px, self.y + top - 0.3, pz, 37.0 * (self.movers + 1), 1.0, far=True)
            ax, az = self.at(f)
            bx, bz = self.at(f + span)
            self.add_node(ax, self.y, az, 'b', self.movers)
            self.add_node(bx, self.y, bz, 'r', self.movers)
            for i in (1, 2, 3):
                cx, cz = self.at(f + span * i / 4.0)
                dip = length * math.cos(math.asin((span * i / 4.0 - a) / length)) - top
                self.line('i', 'coin', cx, self.y - dip + 1.1, cz)
                self.coins += 1
            self.put_piece((bx, bz, sw, sd, self.y, self.y - st, self.h, 'swing'))
            f += span + sd + 0.3
        far = f - sd / 2 + 0.05
        self.gaps.append((far, self.y))
        self.lanes.append(self.at(0.0) + self.at(far) + (11.0,))
        self.move(far)
        self.cw, self.cd = sw, sd
        return self

    def corner(self, deg):
        """Turn on the last piece, a square one: the way leaves it by the
        side `deg` round (90 right, -90 left), at that side's middle."""
        self.flush()
        self.x, self.z = self.cx, self.cz
        self.turn(deg)
        self.move(self.cw / 2.0)
        self.cw, self.cd = self.cd, self.cw
        return self.mark(-1.4)

    def pier(self, length, coins=True, lamps=True):
        """A boardwalk out over the deep, in lengths of about six metres."""
        k = max(1, int(round(length / 6.0)))
        for i in range(k):
            self.plat(4.0, length / k, 0.0, 0.0, 0, 'p-dock', 0.5, jump=False)
            if lamps and i % 2 == 0:
                for sd in (-1.7, 1.7):
                    self.prop('c-lamp', -length / k + 0.4, sd, 0, 0, 0.8)
        if coins:
            self.coins_row(int(length / 3), -length + 2.0, 3.0)
        self.cd = length
        return self

    def ship(self, dist, model='g-galleon', secs=None, rest=6.0, side=1, rise=0.0, guns=(), beside=None):
        """A great ship moored at the last piece (a pier 4 m wide; the
        turtle at its far end), sailing `dist` on. She is one mover of many
        parts (SHIP_PARTS): every deck, stair and rail of the model is
        solid. She waits for the player to come aboard ("shipwait"), and
        where she comes to for the player to leave her. A pier is level
        with her rails: one steps down to her deck through the gangway.
        `guns` are places along her way, 0 to 1, where a gun on a rock
        fires across her: over the heads of whoever keeps to the waist,
        through whoever stands on her castle or her bow, or jumps.
        With `beside` (what ship() gave for another), she lies waiting
        where that one comes to, gangway to gangway, on its far side from
        its pier. The turtle is left abeam of where she comes to, where a
        pier's middle would be: ashore() builds that pier."""
        s = SHIP_S
        rail = (SHIP_RAIL - SHIP_DECK) * s
        reach = 2.0 + 0.4 + 2.25 * s
        gang = ((SHIP_GANGWAY[0] + SHIP_GANGWAY[1]) / 2 - SHIP_MID[1]) * s
        self.flush()
        if beside is None:
            off, back, deck = side * reach, 5.0, self.y - rail
            gx, gz = self.at(-back + gang)
            self.add_node(gx, self.y, gz, 'w')
        else:
            side = 1 if beside['off'] > 0 else -1
            off, back, deck = beside['off'] + side * (4.5 * s + 0.6), 0.0, beside['deck']
            gx, gz = self.at(gang, beside['off'] + side * 2.1 * s)
            self.add_node(gx, deck, gz, 'w')
        self.movers += 1
        k = self.movers
        secs = secs or dist / 3.2
        ax, az = self.at(-back, off)
        bx, bz = self.at(-back + dist, off)
        w, d = (SHIP_SLAB[1] - SHIP_SLAB[0]) * s, (SHIP_SLAB[3] - SHIP_SLAB[2]) * s
        self.line('ship', model, w, 0.5, d, float((self.h + 180) % 360), float(secs), float(rest), ax, deck - 0.25, az, bx, deck + rise - 0.25, bz)
        for part in SHIP_PARTS:
            x0, x1, z0, z1, top = part[:5]
            bottom = part[5] if len(part) > 5 else SHIP_DECK - 0.3
            self.line('shippart', (x1 - x0) * s, (top - bottom) * s, (z1 - z0) * s, ((z0 + z1) / 2 - SHIP_MID[1]) * s,
                      ((top + bottom) / 2 - SHIP_MID[0]) * s, (x0 + x1) / 2 * s)
        # aboard: from her stern rail to her bowsprit's end, between her rails
        self.line('shipwait', (SHIP_MID[1] + 6.5) * s, (6.5 - SHIP_MID[1]) * s, 2.3 * s)
        self.add_node(ax, deck, az, 'b', k)
        self.add_node(bx, deck + rise, bz, 'r', k)
        if not self.in_branch:
            for i in range(1, 6):
                q = i / 6.0
                self.path.insert(len(self.path) - 1, (ax + (bx - ax) * q, deck + rise * q + 1.0, az + (bz - az) * q))
        # coins along her way: a low row a step to one side of her keel,
        # met standing in the waist, and a high one to the other, met from
        # her castle. None where she lies moored: they would be in her decks
        for i in range(int((dist - 30) / 5.0) + 1):
            q = (15.0 + 5.0 * i) / dist
            for across, up in ((2.0, 1.0), (-2.0, 3.3)):
                if across < 0 and i % 2:
                    continue
                cx, cz = self.at(-back + dist * q, off + across)
                self.line('i', 'coin', cx, deck + rise * q + up, cz)
                self.coins += 1
        # the guns: each on a rock beyond her, its ball crossing her way
        for j, q in enumerate(guns):
            gx, gz = self.at(-back + dist * q, off + side * 15.0)
            tx, tz = self.at(-back + dist * q, off - side * 13.0)
            y = deck + rise * q
            self.lines.append('u,%s,%s,%s,%s,5,3,5,%s' % (self.wall, n(gx), n(y - 1.5), n(gz), n((self.h + 20 * j) % 360)))
            turn = math.degrees(math.atan2(tx - gx, tz - gz))
            self.decor_at('g-cannon', gx, y, gz, turn, 1.5, far=True)
            fx, fz = self.at(-back + dist * q - 1.7, off + side * 15.0)
            self.decor_at('g-jolly', fx, y, fz, turn, 1.0, far=True)
            self.foes += 1
            self.line('e', 'shot', 'p-ball', 9.0, 1.1, gx, y + 2.9, gz, tx, y + 2.9, tz, 1.0, n(0.37 * j % 1.0))
        # (her hull is 21 m long: the lane reaches past both her ends)
        self.lanes.append(self.at(-back - 13.0, off) + self.at(-back + dist + 13.0, off) + (17.0,))
        self.move(dist - back, off - side * reach)
        self.y = deck + rise + rail
        return {'off': side * reach, 'deck': deck + rise, 'mover': k}

    def ashore(self, ship, pier=21.0):
        """The pier a ship comes to: the turtle (left by ship()) stands
        abeam of her middle. The way goes from her waist out of the
        gangway, up onto the pier, and on to its far end."""
        s = SHIP_S
        side = 1 if ship['off'] > 0 else -1
        gang = ((SHIP_GANGWAY[0] + SHIP_GANGWAY[1]) / 2 - SHIP_MID[1]) * s
        gx, gz = self.at(gang, ship['off'] - side * 2.1 * s)
        self.add_node(gx, ship['deck'], gz, 'w')
        px, pz = self.at(gang)
        self.move(-7.0)
        k = max(1, int(round(pier / 7.0)))
        for i in range(k):
            self.plat(4.0, pier / k, 0.0, 0.0, 0, 'p-dock', 0.5, route=False, jump=False)
            if i % 2 == 0:
                for sd in (-1.7, 1.7):
                    self.prop('c-lamp', -pier / k + 0.4, sd, 0, 0, 0.8)
        self.add_node(px, self.y, pz, 'w')
        self.cd = pier
        self.mark(-1.2)
        return self

    # ---- 3.4: the railway (Copper Canyon). A track is laid in the world's
    # own places, not from the turtle: the pieces below (crossing, ride,
    # trestle_walk, siding) work those out from where the turtle stands.
    def rails(self, x, y, z, yaw, segs, after='loop', bare=(), kit=('r-rail', 'r-bend', None)):
        """A track from x,z, the top of its rails at y, heading the game's
        yaw; Kenney's rails are laid along it, a straight's stretched to
        fit and a quarter turn's as they are. `bare` are stretches (from,
        to, in metres) nobody sees, inside a butte: they are laid without.
        `kit` names the straight, the quarter turn and (3.5) the short
        length a hill is laid in, each tipped to its own slope."""
        t = Track(len(self.tracks) + 1, x, y, z, yaw % 360, segs)
        t.bare = tuple(bare)
        self.tracks.append(t)

        def word(k, v):
            if k == 's':
                return 's' + n(v)
            if k == 'h':
                return 'h%s:%s' % (n(v[0]), n(v[1]))
            return 'c%s:%d' % ((n(v[1]), v[0]) if isinstance(v, tuple) else (n(BEND), v))
        self.line('track', float(x), float(y), float(z), float(yaw % 360), after, *[word(k, v) for k, v in segs])

        def seen(a, b):
            return not any(lo <= (a + b) / 2 <= hi for lo, hi in bare)
        t.kit = kit
        for at, length, sx, sz, syaw, r, up, rise in t.segs:
            if kit is None:
                pass
            elif rise:
                if not kit[2]:
                    raise ValueError('rails: this kit has no piece for a hill')
                # a hill in lengths of about three metres, each along its
                # own chord: tipped (less than 0 is nose up) and stretched
                # to reach from one to the next
                k = max(1, int(round(length / HILL_UNIT)))
                for i in range(k):
                    y0, y1 = t.up(at + length * i / k)[0], t.up(at + length * (i + 1) / k)[0]
                    px, pz, _ = seg_at(sx, sz, syaw, 0, length * (i + 0.5) / k)
                    self.lines.append('u,%s,%s,%s,%s,1,1,%s,%s,%s' % (kit[2], n(px), n((y0 + y1) / 2), n(pz),
                        '%.3f' % (math.hypot(length / k, y1 - y0) / HILL_UNIT), n(syaw % 360), n(-math.degrees(math.atan2(y1 - y0, length / k)))))
            elif r == 0:
                k = max(1, int(round(length / 12.0)))
                for i in range(k):
                    if seen(at + length * i / k, at + length * (i + 1) / k):
                        px, pz, _ = seg_at(sx, sz, syaw, 0, length * i / k)
                        self.lines.append('u,%s,%s,%s,%s,1,1,%s,%s' % (kit[0], n(px), n(y + up), n(pz), n(length / k / 12.0), n(syaw % 360)))
            elif seen(at, at + length):
                # the kit's corner turns one way: a turn the other way is
                # the same piece laid from its far end
                if r < 0:
                    self.line('d', kit[1], float(sx), float(y + up), float(sz), float(syaw % 360), 1.0)
                else:
                    ex, ez, _ = seg_at(sx, sz, syaw, r, length)
                    self.line('d', kit[1], float(ex), float(y + up), float(ez), float((syaw + 270) % 360), 1.0)
            k = max(1, int(math.ceil(length / 8.0)))
            for i in range(k):
                a, b = seg_at(sx, sz, syaw, r, length * i / k), seg_at(sx, sz, syaw, r, length * (i + 1) / k)
                self.lanes.append((a[0], a[1], b[0], b[1], 10.0))
        return t

    def train(self, track, metres, speed, cars):
        """A train with its head at `metres` of a track: the first of
        `cars` is in front. Each car is a mover with a number."""
        self.line('train', track.number, float(metres), float(speed))
        first = self.movers + 1
        for k, model in enumerate(cars):
            self.movers += 1
            self.line('car', model, CAR_SLAB[0], CAR_SLAB[1], CAR_SLAB[2], CAR_SLAB[2] / 2 + CAR_PITCH * k, CAR_UP - CAR_SLAB[1] / 2)
            for part in CARS[model]:
                x0, x1, z0, z1, top = part[:5]
                bottom = part[5] if len(part) > 5 else CAR_DECK - 0.1
                self.line('shippart', (x1 - x0) * RAIL_S, (top - bottom) * RAIL_S, (z1 - z0) * RAIL_S, (z0 + z1) / 2 * RAIL_S,
                          ((top + bottom) / 2 - CAR_MID) * RAIL_S, (x0 + x1) / 2 * RAIL_S)
        return {'track': track, 'first': first, 'cars': cars}

    @staticmethod
    def train_long(cars):
        return CAR_PITCH * (len(cars) - 1) + CAR_SLAB[2]

    @staticmethod
    def behind(k):
        """How far behind a train's head the middle of its car k is."""
        return CAR_SLAB[2] / 2 + CAR_PITCH * k

    def halt(self, track, metres, kind, arg=''):
        self.line('halt', track.number, float(metres), kind, arg)

    def bell(self, x, z, y, turn, track, metres):
        self.bells += 1
        self.line('bell', float(x), float(y), float(z), float(turn % 360), track.number, float(metres))
        return self.bells

    def mesa(self, x, z, w, d, top, turn, thick=3.0, dress=()):
        """A butte that is not walked on: w across and d along the way
        `turn` looks, its top at `top`, rock from there into the river.
        `dress` are models stood on it, out of reach."""
        self.line('isle', 'mesa', float(x), float(top - thick / 2), float(z), float(w), float(thick), float(d), float(turn % 360),
                  round(top - thick - self.sea_y + 2.0, 1), int(abs(x) * 7 + abs(z) * 13 + w * 3) % 9973 + 1, 0)
        self.pieces.append((x, z, w, d, top, top - thick, turn, 'mesa'))
        a = math.radians(turn)
        for k, model in enumerate(dress):
            q = (k + 0.5) / len(dress)
            f, s = (q - 0.5) * (d - 5.0), (0.5 - ((k * 0.37 + 0.2) % 1.0)) * (w - 5.0)
            self.decor_at(model, x + sin(a) * f + cos(a) * s, top, z + cos(a) * f - sin(a) * s, 47.0 * k + turn, 1.0 + 0.15 * (k % 3), far=True)

    def tunnel(self, track, metres, hide, into, wide=15.0, high=9.5, dress=('r-cactus', 'r-rock', 'r-cactus2', 'r-spire')):
        """The butte a track runs into at `metres` of it (or, not `into`,
        comes out of there), `hide` metres of the track inside it, and the
        timbered mouth in its face."""
        x, z, yaw = track.at(metres)
        length = hide + 3.0
        cx, cz, _ = seg_at(x, z, yaw, 0, (1 if into else -1) * length / 2)
        self.mesa(cx, cz, wide, length, track.y + high, yaw, high + 3.0, dress)
        self.line('tunnel', float(x), float(track.y), float(z), float((yaw + (180 if into else 0)) % 360))

    def on_land(self, x, z, y, room=0.0, thin=True):
        """Is a place of a track on land (or in a butte)? A thin deck of
        planks does not count unless `thin`."""
        for px, pz, pw, pd, top, bottom, ph, what in self.pieces:
            a = math.radians(ph)
            dx, dz = x - px, z - pz
            if abs(-sin(a) * dx - cos(a) * dz) <= pd / 2 + room and abs(cos(a) * dx - sin(a) * dz) <= pw / 2 + room:
                if top > y - 0.8 and (thin or top - bottom >= 1.0):
                    return what
        return None

    def trestles(self, step=4.0):
        """Timber bents under every track where it is over the deep: laid
        last, when all the land is known."""
        for t in self.tracks:
            if t.kit is None:
                continue
            posts = t.kit == COASTERS['steel']
            gap = 6.0 if posts else step
            d = gap / 2
            while d < t.length:
                x, z, yaw = t.at(d)
                ty = round(t.up(d)[0], 2)
                if not self.on_land(x, z, ty, 0.0, False):
                    if posts:
                        # Kenney's steel post, stretched from the sea to
                        # under the rails
                        high = ty - 0.4 - (self.sea_y - 1.0)
                        self.lines.append('u,a-post,%s,%s,%s,0.9,%s,0.9,%s' % (n(x), n(ty - 0.4 - high / 2), n(z), n(high), n(yaw % 360)))
                    else:
                        self.line('trestle', float(x), float(ty), float(z), float(yaw % 360), round(2 * (ty - self.sea_y + 1.0)) / 2.0)
                d += gap
        return self

    def station(self, length, top_over, edge, track, metres, side, lamps=True, up=CAR_UP):
        """A platform of planks beside a track, its middle abeam of
        `metres` of it, on the track's left (side 1) or right; the turtle
        is put at its near end and left at its far end, heading as the
        trains run."""
        x, z, yaw = track.at(metres)
        px, pz = track.beside(metres, -side * (edge + 2.0))
        self.h = yaw - 180
        self.x, self.z = px, pz
        self.move(-length / 2)
        self.y = track.up(metres)[0] + up + top_over
        self.plat(4.0, length, 0.0, 0.0, 0, 'p-dock', 0.5, route=False, jump=False)
        if lamps:
            for f in (-length + 0.5, -0.5):
                self.prop('c-lamp', f, -side * 1.7, 0, 0, 0.8)
        return self

    def crossing(self, cars=('r-loco', 'r-coal', 'r-box'), speed=9.0, reach=26.0, side=1, rest=7.0, neck=(6.0, 10.0)):
        """A neck of land that a line crosses, from a butte on one side to
        a butte on the other: the first train met, and it is met on foot.
        Its bell rings and its lamps wink from when the train sets out
        until it is past; the train rests out of sight between its runs,
        so there is always a quiet time to cross in. The test's player
        waits at the bell (a node "bell") until it is quiet."""
        self.plat(neck[0], neck[1], 0.0, 0.0, 0, None, 3.0, route=False)
        ty = self.y + RAIL_UP
        hide = self.train_long(cars) + 4.0
        f = -neck[1] / 2
        sx, sz = self.at(f, -side * (reach + hide))
        total = 2 * (reach + hide)
        t = self.rails(sx, ty, sz, self.h + 180 - 90 * side, [('s', total)], 'loop', ((0, hide - 1.0), (total - hide + 1.0, total)))
        self.train(t, total - 2.0, speed, cars)
        self.halt(t, total - 2.0, 't', float(rest))
        self.tunnel(t, hide, hide, False)
        self.tunnel(t, total - hide, hide, True)
        bx, bz = self.at(f - 2.6, 2.4)
        n1 = self.bell(bx, bz, self.y, self.h + 180, t, reach + hide)
        bx, bz = self.at(f + 2.6, -2.4)
        self.bell(bx, bz, self.y, self.h, t, reach + hide)
        self.add_node(*self._p(-neck[1] + 1.0))
        self.add_node(*(self._p(f - 3.4) + ('bell', n1)))
        self.add_node(*self._p(-1.0))
        return self

    def ride(self, mid, cars, board=1, side=1, speed=6.0, lead=16.0, tail=16.0, plat=12.0, gap=5.0, coins=True, held=None, beams=(), high=()):
        """A train to ride. A boardwalk goes out `lead` metres to a
        platform; the line comes out of a butte to the `side` (1: the
        right), round a quarter turn, and stands at the platform until the
        player is aboard car `board`; it runs `mid` (straights and quarter
        turns) and stops at a second platform for as long as the player is
        aboard, then goes on round a quarter turn into another butte, and
        comes round again. The decks are a step down from the first
        platform and a step over the second. `held` is a channel: until it
        is on, the train waits at a signal outside its butte and does not
        come in. `beams` are places along the run, 0 to 1, where a timber
        frame stands over the line, low enough to sweep whoever rides a
        roof and clear of whoever stands or jumps on a deck; `high` are
        stretches (from, to: 0 to 1) with coins at a roof's height. The
        turtle is left at the end of a boardwalk `tail` metres past the
        second platform."""
        self.pier(lead, False, False)
        self.pier(plat, False, True)
        self.cd = plat
        ya = self.y
        ty = ya - PLAT_A[0] - CAR_UP
        deck = ty + CAR_UP
        off = side * (2.0 + PLAT_A[1])
        hide = self.train_long(cars) + 4.0
        back = self.behind(board)
        sx, sz = self.at(-plat - BEND, off + side * (BEND + gap + hide))
        bend = -90 * side
        # the second platform is PLAT_B from the rails, not PLAT_A: the
        # line keeps straight and the platform stands further off
        segs = [('s', gap + hide), ('c', bend), ('s', plat / 2 + back)] + list(mid) + [('s', plat + 4.0), ('c', bend), ('s', gap + hide)]
        total = sum(v if k == 's' else ARC for k, v in segs)
        t = self.rails(sx, ty, sz, self.h + 180 + 90 * side, segs, 'loop', ((0, hide - 1.0), (total - hide + 1.0, total)))
        m_a = gap + hide + ARC + plat / 2 + back
        m_b = total - (gap + hide) - ARC - (plat + 4.0) + 2.0 + plat / 2 + back
        tr = self.train(t, (gap + hide - 1.0) if held else m_a, speed, cars)
        if held:
            self.halt(t, gap + hide - 1.0, 's', held)
            px, pz = t.beside(gap + hide + 1.0, -side * 2.6)
            self.line('signal', float(px), float(ty), float(pz), float((self.h + 90 * side) % 360), held)
        # (4.1: with a crate on its way to a plate it waits for it, as
        # change()'s two do)
        self.halt(t, m_a, 'b', 'crate' if getattr(self, 'cargo', 0) > self.sources else '')
        self.halt(t, m_b, 'a', 2.0)
        self.tunnel(t, hide, hide, False)
        self.tunnel(t, total - hide, hide, True)
        k = tr['first'] + board
        ax, az, _ = t.at(m_a - back)
        self.flush()
        self.add_node(*self._p(-plat / 2))
        self.add_node(ax, deck, az, 'b', k)
        run = (m_b - m_a)
        for i in range(1, int(run / 9.0)):
            cx, cz, _ = t.at(m_a - back + run * i / int(run / 9.0))
            self.path.append((cx, deck + 1.0, cz))
        if coins:
            self.run_coins(t, m_a - back, run, deck, high)
        # over the roofs: Kenney's container is 2.7 m over a deck
        roof = (1.36 - CAR_DECK) * RAIL_S
        for lo, hi in high:
            d = lo * run
            while d <= hi * run:
                cx, cz, _ = t.at(m_a - back + d)
                self.line('i', 'coin', cx, deck + roof + 1.0, cz)
                self.coins += 1
                d += 3.0
        for q in beams:
            self.beam(t, m_a - back + q * run, deck + roof + 1.1)
        bx, bz, _ = t.at(m_b - back)
        self.station(plat, PLAT_B[0], PLAT_B[1], t, m_b - back, side)
        self.add_node(bx, deck, bz, 'r', k)
        self.add_node(*self._p(-plat / 2))
        self.pier(tail, False, False)
        return {'track': t, 'train': tr, 'deck': deck, 'mover': k, 'a': m_a, 'b': m_b}

    def run_coins(self, track, start, run, deck, high=()):
        """Coins over a line where a car's deck passes under them: down
        its middle and a step to either side by turns, none in the
        stretches `high` (0 to 1 of the run), where they are overhead."""
        i, d = 0, 9.0
        while d < run - 9.0:
            cx, cz = track.beside(start + d, (0.0, 0.9, 0.0, -0.9)[i % 4])
            if not any(lo <= d / run <= hi for lo, hi in high):
                self.line('i', 'coin', cx, deck + 1.0, cz)
                self.coins += 1
            i, d = i + 1, d + 4.5

    def change(self, d1, d2, cars1, cars2, board1=1, board2=1, side=1, speed=6.0, lead=16.0, tail=16.0, plat=12.0, gap=5.0):
        """Two trains, and a change from one to the other out over the
        river. The first is boarded as ride()'s is and runs d1 metres to
        where there is no platform: the second stands there on a line
        beside it, a stride away, and goes when the player has stepped
        across to it; it runs d2 on to a platform. The first comes from a
        butte on the `side` and goes back to that side; the second comes
        from the other side, and leaves, past the platform, to the first's
        (the platform is on its other hand)."""
        self.pier(lead, False, False)
        self.pier(plat, False, True)
        self.cd = plat
        ty = self.y - PLAT_A[0] - CAR_UP
        deck = ty + CAR_UP
        off = side * (2.0 + PLAT_A[1])
        bend = -90 * side
        hide1, hide2 = self.train_long(cars1) + 4.0, self.train_long(cars2) + 4.0
        back1, back2 = self.behind(board1), self.behind(board2)
        sx, sz = self.at(-plat - BEND, off + side * (BEND + gap + hide1))
        segs = [('s', gap + hide1), ('c', bend), ('s', plat / 2 + back1 + d1 + 2.0), ('c', bend), ('s', gap + hide1)]
        total = sum(v if k == 's' else ARC for k, v in segs)
        p = self.rails(sx, ty, sz, self.h + 180 + 90 * side, segs, 'loop', ((0, hide1 - 1.0), (total - hide1 + 1.0, total)))
        m_a = gap + hide1 + ARC + plat / 2 + back1
        m_x = m_a + d1
        t1 = self.train(p, m_a, speed, cars1)
        # 4.1: with a crate on its way to a plate (crate_here), neither
        # train leaves without it: there is no way back for who forgot it
        need = 'crate' if getattr(self, 'cargo', 0) > self.sources else ''
        self.halt(p, m_a, 'b', need)
        self.halt(p, m_x, 'a', 2.0)
        self.tunnel(p, hide1, hide1, False)
        self.tunnel(p, total - hide1, hide1, True)
        # the second line, 4.5 m from the first: a deck's width and a stride
        f_e = -plat / 2 + d1
        lat = off - side * 4.5
        f_q0 = f_e - CAR_SLAB[2] / 2 - CAR_PITCH * (len(cars2) - 1 - board2) - 2.0
        f_b = f_e + d2
        qx, qz = self.at(f_q0 - BEND, lat - side * (BEND + gap + hide2))
        segs = [('s', gap + hide2), ('c', -bend), ('s', f_b + plat / 2 + 2.0 - f_q0), ('c', bend), ('s', gap + hide2)]
        total = sum(v if k == 's' else ARC for k, v in segs)
        q = self.rails(qx, ty, qz, self.h + 180 - 90 * side, segs, 'loop', ((0, hide2 - 1.0), (total - hide2 + 1.0, total)))
        m_qb = gap + hide2 + ARC + f_e + back2 - f_q0
        m_qa = m_qb + d2
        t2 = self.train(q, m_qb, speed, cars2)
        self.halt(q, m_qb, 'b', need)
        self.halt(q, m_qa, 'a', 2.0)
        self.tunnel(q, hide2, hide2, False)
        self.tunnel(q, total - hide2, hide2, True)
        k1, k2 = t1['first'] + board1, t2['first'] + board2
        self.flush()
        self.add_node(*self._p(-plat / 2))
        ax, az, _ = p.at(m_a - back1)
        self.add_node(ax, deck, az, 'b', k1)
        for i in range(1, int(d1 / 9.0)):
            cx, cz, _ = p.at(m_a - back1 + d1 * i / int(d1 / 9.0))
            self.path.append((cx, deck + 1.0, cz))
        ex, ez, _ = p.at(m_x - back1)
        self.add_node(ex, deck, ez, 'r', k1)
        cx, cz, _ = q.at(m_qb - back2)
        self.add_node(cx, deck, cz, 'b', k2)
        for i in range(1, int(d2 / 9.0)):
            cx, cz, _ = q.at(m_qb - back2 + d2 * i / int(d2 / 9.0))
            self.path.append((cx, deck + 1.0, cz))
        self.run_coins(p, m_a - back1, d1, deck)
        self.run_coins(q, m_qb - back2, d2, deck)
        bx, bz, _ = q.at(m_qa - back2)
        self.station(plat, PLAT_B[0], PLAT_B[1], q, m_qa - back2, side)
        self.add_node(bx, deck, bz, 'r', k2)
        self.add_node(*self._p(-plat / 2))
        self.pier(tail, False, False)
        return self

    def crate_here(self, fwd, side):
        """A crate that is wanted far from here, on the plate put next
        (plate_here): the test's player picks it up and takes it along."""
        kx, kz = self.at(fwd, side)
        self.clear(kx, kz, 2.4)
        # (a crate that follows: lost, it comes back at the player's last
        # flag, since no train goes back to where it stood)
        self.lines.append('k,%s,%s,%s,,,,follow' % (n(kx), n(self.y), n(kz)))
        self.flush()
        a = math.radians(self.h)
        self.add_node(kx + sin(a) * 1.5, self.y, kz + cos(a) * 1.5, 'w')
        self.cargo = self.sources + 1
        self.route.append((kx, self.y, kz, 'g', self.cargo))
        return self

    def plate_here(self, ch, fwd, side):
        """The plate the crate of crate_here is brought to."""
        num, px, pz = self.source('plate', ch, fwd, side)
        if num != self.cargo:
            raise SystemExit('a plate that is not the one its crate was sent to')
        self.far_ok.add(num)
        a = math.radians(self.h)
        self.flush()
        self.add_node(px + sin(a) * 3.0, self.y, pz + cos(a) * 3.0, 'w')
        self.route.append((px + sin(a) * 1.15, self.y, pz + cos(a) * 1.15, 'd', num))
        self.add_node(px + sin(a) * 3.0, self.y, pz + cos(a) * 3.0, 'w')
        return self

    def beam(self, track, metres, under):
        """A timber frame over a line: two posts and a beam whose
        underside is at `under`. Only the beam is solid."""
        x, z, yaw = track.at(metres)
        self.line('n', float(x), under + 0.3, float(z), 6.0, 0.6, 0.6, float(yaw % 360))
        self.lines.append('u,p-dock,%s,%s,%s,6.4,0.6,0.6,%s' % (n(x), n(under + 0.3), n(z), n(yaw % 360)))
        for s in (-2.8, 2.8):
            px, pz = track.beside(metres, s)
            high = under + 0.9 - (track.y - 0.6)
            self.lines.append('u,p-dock,%s,%s,%s,0.5,%s,0.5,%s' % (n(px), n(track.y - 0.6 + high / 2), n(pz), n(high), n(yaw % 360)))

    def trestle_walk(self, spans=4, span=13.0, side=1, cars=('r-loco', 'r-tank', 'r-coal'), speed=9.0, rest=6.0, lead=8.0, gap=8.0, orb=(2,)):
        """The way goes ALONG a line: a boardwalk out to it, a turn to the
        `side`, `spans` lengths of trestle with the rails down its middle,
        and a turn off it again. A train comes the other way, out of the
        butte ahead: at every length's end there is a bay to stand in while
        it passes, and a bell that rings while it is coming. The test's
        player stands in each bay until its bell and the bell of the NEXT
        one are both quiet: the train is at the next one first, and the
        next one's bell is quiet again while its tail is still passing
        this one. `orb` are the bays an orb waits in."""
        self.pier(lead, False, False)
        self.plat(4.0, 4.0, 0.0, 0.0, 0, 'p-dock', 0.5, route=False, jump=False)
        s0 = self._p(-4.0 - 1.2)
        j1 = (self.cx, self.y, self.cz)
        self.corner(side * 90)
        self.pend = []
        hw = self.h
        ty = self.y + RAIL_UP
        hide = self.train_long(cars) + 4.0
        walk = spans * span + 4.0
        total = 2 * (hide + gap + 2.0) + walk
        sx, sz = j1[0] - sin(math.radians(hw)) * (walk + 2.0 + gap + hide), j1[2] - cos(math.radians(hw)) * (walk + 2.0 + gap + hide)
        t = self.rails(sx, ty, sz, hw, [('s', total)], 'loop', ((0, hide - 1.0), (total - hide + 1.0, total)))
        self.train(t, total - 2.0, speed, cars)
        self.halt(t, total - 2.0, 't', float(rest))
        self.tunnel(t, hide, hide, False)
        self.tunnel(t, total - hide, hide, True)
        m_j1 = hide + gap + 2.0 + walk

        def spot(along, across):
            return (j1[0] - sin(math.radians(hw)) * along + cos(math.radians(hw)) * across, self.y,
                    j1[2] - cos(math.radians(hw)) * along - sin(math.radians(hw)) * across)
        stops, axis, bells, bays = [s0], [j1], [], []
        # (the first bell and the last stand on the boardwalks that come to
        # the line and leave it, and face whoever walks them)
        bx, _, bz = spot(-1.7, side * 3.0)
        bells.append(self.bell(bx, bz, self.y, hw - 90 * side, t, m_j1))
        for i in range(1, spans + 1):
            self.plat(4.0, span, 0.0, 0.0, 0, 'p-dock', 0.5, route=False, jump=False)
            along = 2.0 + i * span
            if i < spans:
                out = side if i % 2 else -side
                rx, _, rz = spot(along, out * 3.75)
                self.line('b', 'p-dock', rx, self.y - 0.25, rz, 3.5, 0.5, 3.5, float(hw % 360), '')
                bays.append((rx, rz, 3.5, 3.5, self.y, self.y - 0.5, hw, 'bay'))
                bx, _, bz = spot(along - 1.4, out * 5.1)
                bells.append(self.bell(bx, bz, self.y, hw + 180, t, m_j1 - along))
                stops.append(spot(along, out * 4.0))
                axis.append(spot(along, 0.0))
                if i in orb:
                    self.line('o', stops[-1][0], self.y + 1.1, stops[-1][2])
                    self.orbs += 1
                for q in (0.3, 0.5, 0.7):
                    cx, _, cz = spot(along - span * q, 0.0)
                    self.line('i', 'coin', cx, self.y + 0.9, cz)
                    self.coins += 1
        self.plat(4.0, 4.0, 0.0, 0.0, 0, 'p-dock', 0.5, route=False, jump=False)
        j2 = (self.cx, self.y, self.cz)
        bx, _, bz = spot(walk - 1.7, -side * 3.0)
        bells.append(self.bell(bx, bz, self.y, hw + 180, t, m_j1 - walk))
        self.corner(-side * 90)
        self.pend = []
        # (known as pieces only now: a bay touches the two lengths it is
        # between, which is no mistake)
        self.pieces.extend(bays)
        axis.append(j2)
        stops.append(self._p(1.2))
        for i in range(len(stops) - 1):
            self.add_node(*(stops[i] + ('bell', '%d-%d' % (bells[i + 1], bells[i]))))
            self.add_node(*axis[i])
            self.add_node(*axis[i + 1])
            self.add_node(*stops[i + 1])
        self.pier(lead, False, False)
        return self

    def siding(self, cars=('r-loco', 'r-flat', 'r-flat', 'r-flat'), side=1, speed=6.0, rest=5.0, land=20.0):
        """The train is the bridge. A boardwalk runs out from the land and
        stops; another begins further on than a jump carries. A freight
        runs past on a line 24 m to the `side`, from butte to butte. A
        lever on the land throws the points: the next time round the
        freight swings over on to a siding beside the boardwalks and stands
        at its end, its last car by the one and its first by the other,
        and the way on is along its decks. `land` is how far the second
        boardwalk goes on to the next land."""
        ch = self.channel()
        _, lx, lz = self.source('lever', ch, -3.2, side * 5.0, float((self.h + 90) % 360))
        self.far_ok.add(self.sources)
        a = self.at(-4.5, side * 5.0)
        self.flush()
        self.add_node(a[0], self.y, a[1], 'v', self.sources)
        ya = self.y
        ty = ya - PLAT_A[0] - CAR_UP
        deck = ty + CAR_UP
        off = side * (2.0 + PLAT_A[1])
        last = len(cars) - 1
        hide = self.train_long(cars) + 4.0
        f_s0 = 16.0
        f_c3 = f_s0 + CAR_SLAB[2] / 2 + 0.25
        buffer_f = f_c3 + self.behind(last)
        f_c1 = buffer_f - self.behind(1)
        gap_a, run = 6.0, buffer_f + 14.0 - (f_s0 - 2 * BEND)
        mx, mz = self.at(f_s0 - 2 * BEND - gap_a - hide, off + side * 2 * BEND)
        total = 2 * hide + gap_a + run
        main = self.rails(mx, ty, mz, self.h + 180, [('s', total)], 'loop', ((0, hide - 1.0), (total - hide + 1.0, total)))
        px, pz, _ = main.at(hide + gap_a)
        spur = self.rails(px, ty, pz, self.h + 180, [('c', 90 * side), ('c', -90 * side), ('s', buffer_f - f_s0)], 'stop')
        self.line('points', main.number, hide + gap_a, spur.number, 0.0, ch)
        tr = self.train(main, total - 2.0, speed, cars)
        self.halt(main, total - 2.0, 't', float(rest))
        self.tunnel(main, hide, hide, False)
        self.tunnel(main, total - hide, hide, True)
        sx, sz = main.beside(hide + gap_a - 3.0, -side * 2.8)
        self.line('signal', float(sx), float(ty), float(sz), float((self.h + 90 * side) % 360), ch)
        # a buffer stop at the siding's end
        bx, bz, byaw = spur.at(spur.length + 0.6)
        self.lines.append('u,p-dock,%s,%s,%s,3.4,1.6,0.6,%s' % (n(bx), n(ty + 0.8), n(bz), n(byaw % 360)))
        self.pier(f_c3 + 2.0, False, True)
        self.gaps.append((f_c1 - f_c3 - 4.0, 0))
        k = tr['first'] + last
        self.flush()
        self.add_node(*self._p(-2.0))
        cx, cz = self.at(-2.0, off)
        self.add_node(cx, deck, cz, 'b', k)
        self.add_node(cx, deck, cz, 'r', k)
        for j in range(last - 1, 0, -1):
            cx, cz = self.at(-2.0 + CAR_PITCH * (last - j), off)
            self.add_node(cx, deck, cz, 'w')
            for q in (-0.5, 0.5):
                qx, qz = self.at(-2.0 + CAR_PITCH * (last - j - 0.5) + q, off)
                self.line('i', 'coin', qx, deck + 1.6, qz)
                self.coins += 1
        keep = self.h
        self.station(4.0, PLAT_B[0], PLAT_B[1], spur, spur.length - self.behind(1), side, False)
        self.h = keep
        self.add_node(*self._p(-2.0))
        self.pier(land, False, True)
        return self

    # ---- 3.2: wider valleys, masonry, and gates that ask for several
    # things at once. A channel opens when ALL its sources are on (the
    # game's oiDoorsMove), and a lamp's light is a ray that anything solid
    # stops: so a switch wall can stand in the light, a crate can, and one
    # gate can want a crystal lit, a plate held down and torches burning.
    # ---- 3.5, Starlight Pier: a coaster, a big wheel and bumper cars
    def carts(self, track, metres, speed, models, kind='coaster', slab=CART, pitch=CART_PITCH, up=CART_TOP - CART[1] / 2):
        """A coaster's train with its head at `metres` of a track: carts
        ridden on their tops, each a mover with a number. (A bumper car is
        a train of one, of the kind "kart".)"""
        self.line('train', track.number, float(metres), float(speed), kind)
        first = self.movers + 1
        for k, model in enumerate(models):
            self.movers += 1
            self.line('car', model, slab[0], slab[1], slab[2], slab[2] / 2 + pitch * k, float(up))
        return {'track': track, 'first': first, 'cars': models}

    def coaster(self, run, style='wood', carts=('a-cart1', 'a-cart', 'a-cart'), board=1, side=1, speed=7.0,
                lead=16.0, tail=16.0, plat=14.0, coins=True, name='coaster', orbs=()):
        """A coaster to ride: a ring of track beside the way, on the
        `side` (1: the right). A boardwalk goes out `lead` metres to its
        station; the train stands there until the player is on the top of
        cart `board`, runs `run`, and stops at a second station for as
        long as the player is aboard; then it goes on round and comes to
        the first again. `run` is straights ('s', metres), hills ('h',
        (metres, rise)), at most one quarter turn ('c', toward the side:
        the way turns with it), and ('v', top): from there on the train
        may run that fast (it is slow up a lift and fast down a drop, and
        is down to a slower top before it reaches it). The ring is closed
        here: the way back is as long as the way out, and climbs or falls
        what the run did not. The turtle is left at the end of a
        boardwalk `tail` metres past the second station. (`lead` and
        `tail` are longer than a turn is wide, so the ring's ends clear
        the land before and after.) `orbs` are places along the run, 0 to
        1, with an orb where a rider's middle passes. ('x', count) in a
        run is bars across the track there, just over the carts' tops,
        to jump: one, or `count` of them BAR_GAP apart, taken in one
        jump. Who touches one loses a heart (a strip of spikes, as wide
        as the cart, at the height of its top) and stays aboard. ('a',
        0) is an arch of lights over the track there."""
        self.pier(lead, False, False)
        self.pier(plat, False, True)
        self.cd = plat
        ty = self.y - CART_A[0] - CART_TOP
        off = side * (2.0 + CART_A[1])
        back = CART[2] / 2 + CART_PITCH * board
        bend = -90 * side
        pre = 1.0
        sx, sz = self.at(-plat - pre, off)
        yaw = self.h + 180
        legs, speeds, at, net, bars, arches = [[('s', pre + plat + 2.0)]], [], pre + plat + 2.0, 0.0, [], []
        run_from = at

        def lay(kind, val):
            # (straights that follow one another are one straight)
            if kind == 's' and legs[-1] and legs[-1][-1][0] == 's':
                legs[-1][-1] = ('s', legs[-1][-1][1] + val)
            else:
                legs[-1].append((kind, val))
        for kind, val in run:
            if kind == 'v':
                speeds.append((at, float(val)))
            elif kind == 'x':
                bars.append((at, int(val)))
            elif kind == 'a':
                arches.append(at)
            elif kind == 'c':
                if len(legs) > 1 or val != bend:
                    raise ValueError('coaster: one quarter turn, toward its side')
                legs.append([])
                at += ARC
            else:
                lay(kind, val)
                at += val[0] if kind == 'h' else val
                net += val[1] if kind == 'h' else 0.0
        run_to = at
        lay('s', 2.0 + plat + 2.0)
        m_a = pre + plat / 2 + back
        m_b = run_to + 2.0 + plat / 2 + back
        speeds.append((run_to + plat + 4.0, float(speed)))
        long1 = sum(v[0] if k == 'h' else v for k, v in legs[0])
        long2 = sum(v[0] if k == 'h' else v for k, v in legs[1]) if len(legs) > 1 else 0.0
        # the way back: what the run climbed it comes down, on a hill of
        # its own in the middle of the long side (a lift, if the run fell)
        home = [('s', long1)]
        if abs(net) > 0.01:
            hill = min(long1 - 4.0, max(12.0, 3.2 * abs(net)))
            if hill < 2.2 * abs(net):
                self.errors.append('%s: the %s has no room to come back %.1f m' % (self.name, name, -net))
            home = [('s', (long1 - hill) / 2), ('h', (hill, -net)), ('s', (long1 - hill) / 2)]
            if net < 0:
                # a lift: slow up it, and its own speed again at the top
                h0 = run_to + plat + 4.0 + (ARC if long2 else 2 * ARC) + (long1 - hill) / 2
                speeds += [(h0 - 1.0, 4.0), (h0 + hill, float(speed))]
        if long2:
            segs = legs[0] + [('c', bend)] + legs[1] + [('c', bend)] + home + [('c', bend), ('s', long2), ('c', bend)]
        else:
            segs = legs[0] + [('c', bend), ('c', bend)] + home + [('c', bend), ('c', bend)]
        t = self.rails(sx, ty, sz, yaw, segs, 'loop', (), COASTERS[style])
        t.wide = CART[0] / 2 + 0.2
        if math.hypot(t.end[0] - sx, t.end[1] - sz) > 0.02 or abs(t.rise) > 0.001 or abs((t.end[2] - yaw + 180) % 360 - 180) > 0.01:
            self.errors.append('%s: the %s does not come round to where it began' % (self.name, name))
        tr = self.carts(t, m_a, speed, carts)
        self.halt(t, m_a, 'b', 'bars' if bars else '')
        # an arch of lights over the track, on two steel posts of its own
        # (it is low enough that the camera of who rides goes over it)
        for d in arches:
            gx, gz, gyaw = t.at(d)
            foot = t.up(d)[0] - 0.4
            if t.hit(d)[5] or t.up(d - 1.0)[1] or t.up(d + 1.0)[1]:
                self.errors.append('%s: the %s has an arch at %.1f m where its track is not straight and level' % (self.name, name, d))
            self.line('d', 'a-arch', gx, float(foot), gz, float(gyaw % 360), 1.0)
            for sd in (-1, 1):
                px, pz = t.beside(d, sd * 4.0)
                self.post_under(px, pz, foot, 0.9)
        self.halt(t, m_b, 'a', 2.0)
        speeds.sort()
        for d, top in speeds:
            self.line('speed', t.number, float(d), float(top))

        def top_at(d):
            tops = [top for m, top in speeds if m <= d]
            return tops[-1] if tops else speed
        # no hill drops the deck from under who stands on it
        for a, length, _, _, _, _, _, rise in t.segs:
            if rise:
                fast = max([top_at(a)] + [top for m, top in speeds if a < m < a + length])
                if fast * fast * abs(rise) * math.pi ** 2 / (2 * length * length) > HILL_SHARE * -self.gravity:
                    self.errors.append('%s: the %s takes a hill of %.1f m in %.1f at %.1f m/s, too fast to stand on'
                                       % (self.name, name, rise, length, fast))
        k = tr['first'] + board
        ax, az, _ = t.at(m_a - back)
        self.flush()
        self.add_node(*self._p(-plat / 2))
        self.add_node(ax, ty + CART_TOP, az, 'b', k)
        # the bars: each on level track, a strip that hurts at the carts'
        # tops under it, a coin over it to show the jump, and for the test
        # the place its cart is at when it is time to jump
        for d, count in bars:
            fast = top_at(d)
            for j in range(count):
                dj = d + j * BAR_GAP
                cx, cz, cyaw = t.at(dj)
                if t.hit(dj - 2.0)[5] or t.hit(dj + 2.0)[5] or t.up(dj - 2.0)[1] or t.up(dj + 2.0)[1]:
                    self.errors.append('%s: the %s has a bar at %.1f m where its track is not straight and level' % (self.name, name, dj))
                top = t.up(dj)[0] + CART_TOP
                wd = (BAR[0] - 0.2, 1.0) if round(cyaw) % 180 == 0 else (1.0, BAR[0] - 0.2)
                self.line('z', cx, float(top), cz, float(wd[0]), float(wd[1]))
                self.lines.append('u,a-bar,%s,%s,%s,%s,%s,%s,%s' % (n(cx), n(top + BAR_UP + BAR[1] / 2), n(cz), n(BAR[0]), n(BAR[1]), n(BAR[2]), n(cyaw % 360)))
                for sd in (-1, 1):
                    px, pz = t.beside(dj, sd * (BAR[0] / 2 + 0.1))
                    high = CART_TOP + BAR_UP + BAR[1] + 0.3 + 0.9
                    self.lines.append('u,a-post,%s,%s,%s,0.34,%s,0.34,0' % (n(px), n(top - CART_TOP - 0.9 + high / 2), n(pz), n(high)))
            # one jump clears them: up before the first, still up past the
            # last, at the speed the train has there
            lead = 3.0 - 0.5 * (count - 1)
            t1, t2 = (lead - 0.7) / fast, (lead + (count - 1) * BAR_GAP + 0.7) / fast
            g = -self.gravity
            if min(JUMP * t1 - g * t1 * t1 / 2, JUMP * t2 - g * t2 * t2 / 2) < 0.75:
                self.errors.append('%s: the %s has %d bars at %.1f m that one jump at %.1f m/s does not clear' % (self.name, name, count, d, fast))
            mid = d + (count - 1) * BAR_GAP / 2
            cx, cz, _ = t.at(mid)
            self.line('i', 'coin', cx, t.up(mid)[0] + CART_TOP + 2.2, cz)
            self.coins += 1
            jx, jz, _ = t.at(d - lead)
            # (a place of the ride, not of the way's line on the map: the
            # ride's own places are put on that below)
            self.route.append((jx, t.up(d - lead)[0] + CART_TOP, jz, 'rj', k))
        ride = m_b - m_a
        for i in range(1, int(ride / 9.0)):
            d = m_a - back + ride * i / int(ride / 9.0)
            cx, cz, _ = t.at(d)
            self.path.append((cx, t.up(d)[0] + CART_TOP + 1.0, cz))
        if coins:
            # over the middle cart's way, in threes: every third is a jump
            i, d = 0, run_from + 6.0
            while d < run_to - 4.0:
                # (none near a bar: its own coin is the one to read there)
                if not any(b - 5.5 < d < b + (c - 1) * BAR_GAP + 5.5 for b, c in bars):
                    cx, cz = t.beside(d, (0.0, 0.6, 0.0, -0.6)[i % 4])
                    self.line('i', 'coin', cx, t.up(d)[0] + CART_TOP + (2.3 if i % 3 == 2 else 1.0), cz)
                    self.coins += 1
                    i += 1
                d += 4.5
        for q in orbs:
            d = m_a - back + q * ride
            cx, cz, _ = t.at(d)
            self.line('o', cx, t.up(d)[0] + CART_TOP + 1.1, cz)
            self.orbs += 1
            self.rode.append((cx, cz))
        bx, bz, _ = t.at(m_b - back)
        self.station(plat, CART_B[0], CART_B[1], t, m_b - back, side, True, CART_TOP)
        self.add_node(bx, t.up(m_b - back)[0] + CART_TOP, bz, 'r', k)
        self.add_node(*self._p(-plat / 2))
        self.pier(tail, False, False)
        return {'track': t, 'train': tr, 'mover': k, 'a': m_a, 'b': m_b}

    def wheel(self, radius=10.0, count=8, rev=40.0, side=1, pause=2, deck=14.0, top=None, gantry=(4.0, 5.0)):
        """The big wheel. It turns in a plane along the way, on the `side`
        (1: the right) of a deck that runs past its foot; `count`
        gondolas hang between its two rims and stop a moment at every
        place one stood. A gondola is boarded at the bottom, sideways,
        from the deck (the frame's near legs stand on the deck's edge),
        and left a quarter of the way round, forward, on a gantry
        (`gantry` wide and long) `radius` up, where the turtle is left. `top` lays what is at the
        very top, 2 x radius up: it is called with the turtle at the
        gondola's outer edge there, heading away from the deck, and what
        it lays is a side way (out by the gondola, and back by it)."""
        self.plat(8.0, deck, 0.0, 0.0, 0, None, 1.0, jump=False)
        for f in (-deck + 0.6, -0.6):
            self.prop('c-lamp', f, -side * 3.6, 0, 0, 0.8)
        y0 = self.y
        fc, sw = -deck / 2, side * (4.0 + 0.2 + GONDOLA[0] / 2)
        hub = y0 + 0.2 - GONDOLA[1] / 2 + HANG + radius
        steps = 2 * count
        secs = rev / (steps + count * pause)
        first = self.movers + 1
        turn = float(self.h % 360)
        for k in range(count):
            self.movers += 1
            pts = []
            for j in range(steps):
                th = math.radians(360.0 * (j + 2 * k) / steps)
                px, pz = self.at(fc + radius * math.sin(th), sw)
                pts += [px, hub - radius * math.cos(th) - HANG, pz]
                if j % 2 == 0:
                    pts += pts[-3:] * pause
            self.line('ship', 'a-gondola', GONDOLA[0], GONDOLA[1], GONDOLA[2], turn, float(secs), 0.0, *[float(v) for v in pts])
        hx, hz = self.at(fc, sw)
        a = math.radians(self.h)
        self.line('wheel', hx, float(hub), hz, turn, float(radius), count, first, n(-sin(a)), n(-cos(a)), HANG, round(hub - self.sea_y + 1.0, 1))
        self.lanes.append(self.at(fc - radius - 2.0, sw) + self.at(fc + radius + 2.0, sw) + (10.0,))
        # the test's way: beside it on the deck, on at the bottom, off a
        # quarter round. Whichever gondola comes is taken: the test's
        # "b" and "r" read a count after the first mover's number
        any_of = '%d %d' % (first, count)
        self.flush()
        bx, bz = self.at(fc, side * 2.9)
        self.add_node(bx, y0, bz, 'w')
        gx, gz = self.at(fc, sw)
        if top:
            self.branch()
            self.add_node(gx, y0 + 0.2, gz, 'b', any_of)
            self.add_node(gx, y0 + 0.2 + 2 * radius, gz, 'r', any_of)
            self.x, self.z, self.y = gx, gz, y0 + 2 * radius
            self.turn(90 * side)
            self.move(GONDOLA[0] / 2)
            top(self)
            self.back()
        self.add_node(gx, y0 + 0.2, gz, 'b', any_of)
        qx, qz = self.at(fc + radius, sw)
        self.add_node(qx, y0 + 0.2 + radius, qz, 'r', any_of)
        if not self.in_branch:
            for q in (0.35, 0.7):
                th = math.radians(90 * q)
                px, pz = self.at(fc + radius * math.sin(th), sw)
                self.path.insert(len(self.path) - 1, (px, y0 + 0.2 + radius * (1 - math.cos(th)), pz))
        # the gantry: planks on a steel post, a step under the gondola's
        # floor
        self.move(0.0, sw)
        self.y = y0 + radius
        self.plat(gantry[0], gantry[1], fc + radius + GONDOLA[2] / 2 + 0.3, 0.0, 0, 'p-plank', 0.4, jump=False)
        self.post_under(self.cx, self.cz, self.y - 0.4)
        return self

    def post_under(self, x, z, top, wide=1.3):
        """Kenney's steel post, stretched from the sea to `top`."""
        high = top - (self.sea_y - 1.0)
        self.lines.append('u,a-post,%s,%s,%s,%s,%s,%s,0' % (n(x), n(top - high / 2), n(z), n(wide), n(high), n(wide)))
        return self

    def dodgems(self, rings=3, radius=5.0, speeds=(4.0, 5.0, 6.0), w=16.0, karts=('a-kart', 'a-kart2', 'a-kart3'), secs=1.3):
        """The bumper cars: a floor the way crosses, and `rings` karts on
        it, each driving a ring of its own that the way goes through the
        middle of, by turns one way round and the other, each faster than
        the last. There is an orb in the middle of every ring: inside a
        ring is safe. Nothing rings for a kart (they are seen coming);
        the test's player is told by a quiet bell at every place the way
        crosses a ring, `secs` before a kart is there."""
        d = rings * (2 * radius + 2.0) + 4.0
        self.plat(w, d, 0.0, 0.0, 0, None, 1.0, route=False)
        y0 = self.y
        self.flush()
        self.add_node(*self._p(-d + 1.0))
        for i in range(rings):
            fc = -d + 3.0 + radius + i * (2 * radius + 2.0)
            way = 1 if i % 2 == 0 else -1
            sx, sz = self.at(fc - radius, 0.0)
            # heading across the way, the ring's middle on the side it
            # turns to
            t = self.rails(sx, y0, sz, self.h + 180 - 90 * way, [('c', (90 * way, radius))] * 4, 'loop', (), None)
            t.wide = KART[0] / 2 + 0.2
            self.carts(t, 0.5 * math.pi * radius * (1 + 2 * (i % 2)), speeds[i % len(speeds)], (karts[i % len(karts)],), 'kart', KART, 0.0, 0.1 + KART[1] / 2)
            for m, f in ((0.0, fc - radius), (math.pi * radius, fc + radius)):
                bx, bz = self.at(f, 0.0)
                self.bells += 1
                self.line('bell', bx, float(y0), bz, 0.0, t.number, float(m), 'quiet', float(secs))
                self.add_node(*(self._p(f - KART[0] / 2 - 1.3) + ('bell', self.bells)))
                self.add_node(*self._p(f + KART[0] / 2 + 1.3))
                if m == 0.0:
                    self.orb(fc, 0.0)
                    self.flush()
        self.add_node(*self._p(-1.0))
        return self

    def taper(self, w_to, d=6.0):
        """The valley widens, or narrows, to `w_to` over `d` metres: the
        cliffs of the one width run into those of the other, and walls
        nobody sees close the corners' slopes where they are still low."""
        w0 = self.cw
        self.flush()
        lo, wide = min(w0, w_to), max(w0, w_to)

        def height(s, f):
            k = min(1.0, max(0.0, f / d))
            k = k * k * (3 - 2 * k)
            return self.edge(s, w0) * (1 - k) + self.edge(s, w_to) * k
        self.earth(wide, d, height, self.letter)
        cut = (0.72 if w_to > w0 else 0.28) * d
        for s in (-1, 1):
            self.side(cut, s * ((lo + wide) / 4.0 + 0.7), (wide - lo) / 2.0 + 1.4, 0.6)
            self.side(cut / 2.0, s * (w0 / 2.0 + 1.4), 0.6, cut)
            self.side((cut + d) / 2.0, s * (w_to / 2.0 + 1.4), 0.6, d - cut)
        self.rim_trees(wide, d)
        x, z = self.at(d / 2.0)
        self.move(d)
        self.put_piece((x, z, wide, d, self.y, self.y - 1.0, self.h, 'taper'))
        self.cx, self.cz, self.cw, self.cd = x, z, float(w_to), float(d)
        return self

    STONE = ('brick', '.66 .64 .56')

    def stone(self, fwd, side, w, d, high, up=0.0, turn=0.0, tex=None):
        """Masonry: a block `w` across, `d` along and `high` tall, its foot
        `up` above the turtle, that wears one of the ground's pictures in
        tiles (the game's "st"). Blocks of whole tiles (4 m) laid side by
        side read as one wall. Kept to 12 m or less a side: what the game
        shows is asked a 12 m cell at a time (oiTickCells)."""
        px, pz = self.at(fwd, side)
        self.clear(px, pz, max(w, d) / 2.0 + 0.5)
        name, rgb = tex or self.STONE
        self.line('st', name, rgb, px, self.y + up + high / 2.0, pz, float(w), float(high), float(d), float((self.h + turn) % 360))
        return self

    def stone_bridge(self, length, w=3.2):
        """A bridge of stone over a stream put just before (river()), on
        piers. The turtle goes to the far bank."""
        self.flush()
        k = int(math.ceil(length / 6.0))
        each = length / k
        for i in range(k):
            self.stone(each * (i + 0.5), 0.0, w, each, 0.8, -0.8)
            if i:
                self.stone(each * i, 0.0, 2.0, 2.0, 3.6, -4.4)
        for i in range(1, k + 1):
            x, z = self.at(each * (i - 0.5))
            self.add_node(x, self.y, z, 'w')
        mx, mz = self.at(length / 2.0)
        self.move(length)
        self.put_piece((mx, mz, w, length, self.y, self.y - 0.8, self.h, 'stone bridge'))
        return self

    def swall(self, colour, fwd, side, across, along, high=2.6, deep=5.0):
        """A switch WALL: a red or blue block that stands `high` over the
        turtle's level (and `deep` under it, out of a stream), so that it
        stops a lamp's light while its colour stands."""
        px, pz = self.at(fwd, side)
        self.line('tb', 0 if colour == 'r' else 1, px, self.y + (high - deep) / 2.0, pz, float(across), float(high + deep), float(along), float(self.h % 360))
        self.colours.append((colour, px, self.y, pz, max(across, along)))
        return self

    def toggle(self, fwd, side):
        """A switch of the switch blocks, with no place in the way: the
        piece that puts it says when the test's player steps on it."""
        px, pz = self.at(fwd, side)
        self.clear(px, pz, 2.0)
        py = self.y + self.hill(px, pz)
        self.line('tog', px, py, pz)
        self.switches.append((px, self.y, pz))
        return px, py, pz

    def lamp_and_mirrors(self, lamp, turn, mirrors, eye):
        """A lamp at `lamp` (fwd, side) shining along `turn` (0 ahead, 90 to
        the left), the mirrors at `mirrors` and the crystal's place `eye`:
        the lamp and the mirrors are put, each mirror turned away from
        where it must stand, and the presses of F each needs are returned
        with its number, [(number, presses, fwd, side)]. The crystal itself
        is the caller's (source('eye', ...) at `eye`)."""
        lx, lz = self.at(*lamp)
        self.clear(lx, lz, 2.0)
        self.line('beam', lx, self.y, lz, float((self.h + turn) % 360))
        first = len(self.mirrors) + 1
        mine = list(range(first, first + len(mirrors)))
        spots = [self.at(*m) for m in mirrors]
        for mx, mz in spots:
            self.clear(mx, mz, 1.8)
            self.mirrors.append((mx, mz, 0, 0))
        beam = ((lx, lz, self.h + turn), mine, self.at(*eye))
        # the one way of standing the mirrors that brings the light home
        good = []
        for code in range(4 ** len(mine)):
            turns = {m: (code // 4 ** i) % 4 for i, m in enumerate(mine)}
            if self.trace(beam, turns):
                good.append(turns)
        if len(good) != 1:
            self.errors.append('%s: a light with %d ways home, not one' % (self.name, len(good)))
            good = good or [{m: 0 for m in mine}]
        out = []
        for i, m in enumerate(mine):
            done = good[0][m]
            # two presses from home, then one, then two ...: never there
            presses = 2 if i % 2 == 0 else 1
            start = (done - presses) % 4
            self.mirrors[m - 1] = (spots[i][0], spots[i][1], start, done)
            self.line('mirror', spots[i][0], self.y, spots[i][1], start)
            out.append((m, presses, mirrors[i][0], mirrors[i][1]))
        self.beams.append(beam)
        return out

    def sun_crossing(self, length=15.0, bank=12.0, out=7.5, wide=12.0, dress=None):
        """A stream with a stone bridge, and a gate on its far bank that
        the light opens. The lamp's light must go by two mirrors, each on
        an islet in the stream: the left one is reached over a BLUE block,
        the right one over a RED block, and a blue wall stands in the
        light between them. So both mirrors are turned, one in each
        colour, and the blocks are left red for the light to pass: three
        things worked together (switch blocks, mirrors, a door of light).
        Nothing can be left so that it cannot be put right."""
        w, y = self.cw, self.y
        ch = self.channel()
        self.flush()
        self.river(length)
        todo = self.lamp_and_mirrors((-4.0, -wide), 0.0, ((out, -wide), (out, wide)), (length + 4.0, wide))
        for s, colour in ((-wide, 'b'), (wide, 'r')):
            self.stone(out + 0.2, s, 4.0, 4.4, 7.0, -7.0)
            self.sblock(colour, 2.5, s, 2.4, 0.8, route=False)
        self.swall('b', out, -wide * 0.42, 1.4, 2.6, 2.6, 1.8)
        sx, sy, sz = self.toggle(-3.2, 3.6)

        def nd(f, s, kind='w', arg=''):
            x, z = self.at(f, s)
            self.add_node(x, y, z, kind, arg)
        for (m, presses, mf, ms), colour in ((todo[1], 'red'), (todo[0], 'blue')):
            self.add_node(sx, sy, sz, 'p', colour)
            nd(-1.6, ms)
            nd(2.5, ms)
            nd(mf - 1.3, ms)
            nd(mf - 1.3, ms, 'm', '%d-%d' % (m, presses))
            nd(2.5, ms)
            nd(-1.6, ms)
        self.add_node(sx, sy, sz, 'p', 'red')
        nd(-1.2, 0.0)
        self.stone_bridge(length)
        self.cd = 8.0
        self.field(w, bank, 0)
        if dress:
            dress(self)
        self.source('eye', ch, -bank + 4.0, wide)
        self.gate(ch)
        return self.wait_gate(ch)

    def fire_crossing(self, secs=25.0, bank=10.0, dress=None):
        """A stream crossed on switch blocks, with a torch on each bank and
        one on the pillar in the middle: the gate on the far bank opens
        when all three burn at once, so the whole crossing, its two
        switches and its jumps, is made against the first torch's time.
        (The chasm before taught the crossing with nothing at stake.)"""
        w, y = self.cw, self.y
        ch = self.channel()
        self.flush()
        length = 30.0
        self.river(length)

        def nd(f, s, kind='w', arg=''):
            x, z = self.at(f, s)
            self.add_node(x, y, z, kind, arg)
        self.source('torch', ch, -3.0, 4.2, float(secs))
        self.far_ok.add(self.sources)
        nd(-3.0, 2.6)
        sx, sy, sz = self.toggle(-3.0, -3.6)
        self.add_node(sx, sy, sz, 'p', 'blue')
        for f, s in ((2.3, 0.0), (6.9, -1.2), (11.5, 0.0)):
            self.sblock('b', f, s)
        self.stone(16.6, 0.0, 5.0, 5.0, 7.0, -7.0)
        px, pz = self.at(16.6, 0.0)
        self.put_piece((px, pz, 5.0, 5.0, y, y - 7.0, self.h, 'pillar'))
        nd(15.3, 0.0)
        self.source('torch', ch, 17.8, -1.5, float(secs))
        self.far_ok.add(self.sources)
        nd(16.7, -0.9)
        sx, sy, sz = self.toggle(17.7, 1.2)
        self.add_node(sx, sy, sz, 'p', 'red')
        for f, s in ((21.6, 0.0), (25.6, -1.0)):
            self.sblock('r', f, s)
        self.coins_row(3, 2.3, 4.6, 0, 1.6).coins_row(2, 21.6, 4.0, 0, 1.6)
        self.move(length)
        self.cd = 8.0
        self.field(w, bank, 0)
        if dress:
            dress(self)
        self.source('torch', ch, -bank + 3.4, 3.6, float(secs))
        nd(-bank + 3.4, 2.0)
        self.gate(ch)
        return self.wait_gate(ch)

    def crate_step(self, fwd, side, toward=1, w=5.0, d=4.0, high=2.4, crate=(0.0, 0.0), find='key'):
        """A ledge of stone `high` up, too high to jump onto, with
        something on it, and a crate out on the land: carried to the
        ledge's foot and set down there, the crate is the step up. The
        test's player comes at the ledge going forward (`toward` 1) or
        back along the way (-1)."""
        top = JUMP * JUMP / (2 * -self.gravity)
        if high <= top + 0.2:
            self.errors.append('%s: a ledge of %.2f m, which is jumped without its crate' % (self.name, high))
        if high - 1.0 > top * RISE_SHARE:
            self.errors.append("%s: a ledge of %.2f m, too high from its crate's top" % (self.name, high))
        self.flush()
        y = self.y
        self.stone(fwd, side, w, d, high)
        px, pz = self.at(fwd, side)
        if find == 'key':
            self.line('i', 'key', px, y + high + 0.9, pz, '')
            self.keys += 1
        else:
            self.line('o', px, y + high + 1.1, pz)
            self.orbs += 1
        kx, kz = self.at(*crate)
        self.clear(kx, kz, 2.4)
        self.line('k', kx, y, kz)
        face = fwd - toward * d / 2.0

        def nd(f, kind='w', arg='', up=0.0, s=side):
            x, z = self.at(f, s)
            self.add_node(x, y + up, z, kind, arg)
        x, z = self.at(crate[0] - toward * 1.5, crate[1])
        self.add_node(x, y, z, 'w')
        self.route.append((kx, y, kz, 'g', 'step'))
        nd(face - toward * 3.8)
        x, z = self.at(face - toward * 1.72, side)
        self.route.append((x, y, z, 'd', 'step'))
        nd(face - toward * 1.72, 'l')
        nd(face - toward * 0.57, 'w', '', 1.0)
        nd(face + toward * 1.3, 'w', '', high)
        self.add_node(px, y + high, pz, 'c')
        nd(face + toward * 1.0, 'w', '', high)
        nd(face - toward * 4.4)
        return self

    def three_seals(self, secs=14.0):
        """The last piece (a court 60 wide) becomes the gate of three
        seals: one gate that wants a crystal lit, a plate held down and
        two torches burning, all at once. The light goes by two mirrors,
        and the court's one crate stands in it: carried to the plate, it
        is out of the light's way and on the plate at a stroke. The
        torches burn only a while until all three seals are made, so they
        are lit last."""
        w, d, y = self.cw, self.cd, self.y
        ch = self.channel()
        self.pend = [p for p in self.pend if p[0] < -d + 2.0 or p[4] != 'w']
        self.flush()
        back, left = -d + 12.0, -w / 2.0 + 8.0
        todo = self.lamp_and_mirrors((back, -8.0), 90.0, ((back, left), (-8.0, left)), (-8.0, left + 9.0))
        self.source('eye', ch, -8.0, left + 9.0)

        def nd(f, s, kind='w', arg=''):
            x, z = self.at(f, s)
            self.add_node(x, y, z, kind, arg)
        (m1, p1, f1, s1), (m2, p2, f2, s2) = todo
        nd(f1, s1 + 1.3)
        nd(f1, s1 + 1.3, 'm', '%d-%d' % (m1, p1))
        # the big crate, in the light between the mirrors (a crate of one
        # metre would stand under it)
        self.carry(ch, -11.0, w / 2.0 - 18.0, (f1 + f2) / 2.0, left, 1.4)
        nd(f2 - 1.3, s2 + 0.6)
        nd(f2 - 1.3, s2 + 0.6, 'm', '%d-%d' % (m2, p2))
        for s in (-7.5, 7.5):
            self.source('torch', ch, -4.6, s, float(secs))
            nd(-4.6, s - 1.6 if s > 0 else s + 1.6)
        self.gate(ch)
        return self.wait_gate(ch)

    def pyramid(self, fwd, base=48.0, tiers=4, high=2.4, orbs=True):
        """A stepped pyramid of masonry, its middle `fwd` from the turtle:
        each tier 6 m in from the one under it, in blocks of 12 m (three
        tiles of its picture, so the courses run on from block to block),
        a stair of three steps up the middle of each near face, and the
        gate home on its top between four pillars. An orb waits at each
        near corner of the first tier. Blocks that the tier above covers
        whole are left out."""
        # the field's last mark would walk the test's player into its side
        self.pend = [p for p in self.pend if p[0] < fwd - base / 2.0 - 4.0 or p[4] != 'w']
        self.flush()
        y = self.y

        def nd(f, s, up, kind='w', arg=''):
            x, z = self.at(f, s)
            self.add_node(x, y + up, z, kind, arg)
        for t in range(tiers):
            size = base - 12.0 * t
            k = int(round(size / 12.0))
            for i in range(k):
                for j in range(k):
                    if t < tiers - 1 and 1 <= i <= k - 2 and 1 <= j <= k - 2:
                        continue
                    self.stone(fwd - size / 2.0 + 12.0 * (i + 0.5), -size / 2.0 + 12.0 * (j + 0.5), 12.0, 12.0, high, t * high)
            face = fwd - size / 2.0
            for q in (1, 2):
                self.stone(face - 1.2 * (3 - q) + 0.6, 0.0, 4.8, 1.2, 0.8 * q, t * high)
            # a fire in a basket either side of the stair's foot
            for s in (-3.6, 3.6):
                x, z = self.at(face - 1.2, s)
                self.decor_at('g-fire', x, y + t * high, z, self.h, 1.0)
                self.line('n', x, y + t * high + 0.6, z, 0.8, 1.2, 0.8, 0.0)
            nd(face - 3.8, 0.0, t * high)
            nd(face - 1.8, 0.0, t * high + 0.8)
            nd(face - 0.6, 0.0, t * high + 1.6)
            nd(face + 1.3, 0.0, (t + 1) * high)
            if t == 0 and orbs:
                for s in (-size / 2.0 + 2.6, size / 2.0 - 2.6):
                    x, z = self.at(face + 2.0, s)
                    self.line('o', x, y + high + 1.1, z)
                    self.orbs += 1
                    nd(face + 2.0, s, high, 'c')
                nd(face + 1.3, 0.0, high)
        top = tiers * high
        for f, s in ((-4.2, -4.2), (-4.2, 4.2), (4.2, -4.2), (4.2, 4.2)):
            x, z = self.at(fwd + f, s)
            self.decor_at('j-pillar', x, y + top, z, self.h, 1.0)
            self.line('n', x, y + top + 1.6, z, 1.0, 3.2, 1.0, float(self.h % 360))
        px, pz = self.at(fwd)
        self.put_piece((px, pz, base, base, y + top, y, self.h, 'pyramid'))
        self.line('i', 'goal', px, y + top, pz, float(self.h % 360))
        # the tour's shot of the gate home shows the pyramid under it
        self.line('gv', top * 0.45 + 2.2, base * 1.15, base * 0.85)
        self.add_node(px, y + top, pz, 'h')
        self.goal_put = True
        return self

    def ruin_wall(self, fwd, side, heights, along=False, each=2.0, thick=1.0):
        """A broken wall of masonry from (fwd, side) on, across the way or
        `along` it: one block for each of `heights`, 0 a gap."""
        for i, high in enumerate(heights):
            if not high:
                continue
            if along:
                self.stone(fwd + each * (i + 0.5), side, thick, each, high)
            else:
                self.stone(fwd, side + each * (i + 0.5), each, thick, high)
        return self

    def colonnade(self, f0, f1, side, step=6.0, models=('j-pillar',), box=(1.0, 3.2, 1.0)):
        """Pillars in a row along the way, either side of it, from f0 to f1."""
        k = int((f1 - f0) // step) + 1
        for i in range(k):
            for q, s in enumerate((-side, side)):
                self.prop(models[(i + q) % len(models)], f0 + step * i, s, 0, 0, 1.0, box)
        return self

    def lilies(self, length, spots):
        """Lily pads on a stream put just before (river()), at `spots`
        (fwd, side) from its near bank."""
        for i, (f, s) in enumerate(spots):
            x, z = self.at(f, s)
            self.decor_at('j-lily', x, self.y - 1.56, z, 47.0 * i, 1.0 + 0.15 * (i % 3), far=True)
        return self

    def _p(self, fwd, side=0.0):
        px, pz = self.at(fwd, side)
        return (px, self.y, pz)

    # ---- side ways
    def branch(self):
        self.saved = (self.x, self.y, self.z, self.h, self.route, self.in_branch,
                      self.cx, self.cz, self.cw, self.cd, self.last)
        self.flush()
        self.route.append((0.0, 0.0, 0.0, 'y', str(len(self.side_routes) + 1)))
        start = self.route[-2]
        # by the middle of the island, where the side way leaves it
        self.route = [(start[0], start[1], start[2], 's', ''), (self.cx, self.y, self.cz, 'w', '')]
        self.in_branch = True
        return self

    def back(self):
        """The end of a side way: the turtle is where the branch began. The
        bot walks it out; the way back is a fall to the flag."""
        self.flush()
        self.side_routes.append(self.route)
        (self.x, self.y, self.z, self.h, self.route, self.in_branch, self.cx, self.cz, self.cw, self.cd, self.last) = self.saved
        return self

    def pet(self, name, fwd, side=0.0, on=0.0):
        """A friend to find, on the ground or `on` metres up (a block)."""
        px, pz = self.at(fwd, side)
        self.line('i', 'pet', px, self.y + on + 0.62 + self.hill(px, pz), pz, name)
        self.clear(px, pz)
        self.pend.append((fwd, px, self.y + on + self.hill(px, pz), pz, 'c'))
        return self

    def begin(self, w, d, props=(), count=8, solid=()):
        """The island the player starts on, the turtle at its far edge."""
        self.z = d / 2
        self.island(w, d, 0.0, 0.0, props, count, solid)
        sx, sz = self.at(-d + 2.2)
        self.start = (sx, self.y + 1, sz, self.h % 360)
        self.pend = self.pend[1:]
        self.route = [(sx, self.y, sz, 's', '')]
        self.path = [(sx, self.y, sz)]
        return self

    def goal(self, fwd, side=0.0):
        px, pz = self.at(fwd, side)
        self.line('i', 'goal', px, self.y, pz, float(self.h % 360))
        self.node(px, self.y, pz, 'h')
        self.goal_put = True
        return self

    # ---- the far scenery
    def vistas(self, count, block, sets, big=(), low=-7, high=5):
        """Small isles of scenery beside the way, out of reach and clear of
        everything the player walks on."""
        made, tries = [], 0
        while len(made) < count and tries < 4000:
            tries += 1
            x, y, z = self.rng.choice(self.path)
            a, r = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(13, 30)
            px, pz, py = x + r * sin(a), z + r * cos(a), y + self.rng.uniform(low, high)
            if any(math.hypot(px - q[0], pz - q[1]) < 10 + max(q[2], q[3]) / 2 for q in self.pieces):
                continue
            if any(math.hypot(px - q[0], pz - q[1]) < 17 for q in made):
                continue
            if any(off_line(px, pz, *lane[:4]) < lane[4] for lane in self.lanes):
                continue
            made.append((px, pz))
            w = self.rng.uniform(6, 9.5)
            turn = self.rng.uniform(0, 360)
            if block and self.isle:
                # a rock that floats, as the land is, with nothing to stand on
                self.line('isle', self.isle, px, py - 1.5, pz, w, 3.0, w, turn, *self.under(px, pz, w, py - 3.0), 1)
            elif block:
                # decor is stretched as boxes are: width, height, depth
                self.lines.append('u,%s,%s,%s,%s,%s,%s,%s,%s' % (block, n(px), n(py - 1.5), n(pz), n(w), '3', n(w), n(turn)))
            for k in range(self.rng.randint(3, 5)):
                b, d = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(0.8, w / 2 - 1.1)
                self.decor_at(self.rng.choice(sets), px + d * sin(b), py, pz + d * cos(b), self.rng.uniform(0, 360), self.rng.uniform(0.9, 1.3), far=True)
            if big and len(made) % 2:
                self.decor_at(self.rng.choice(big), px, py, pz, self.rng.uniform(0, 360), self.rng.uniform(1.0, 1.4), far=True)
        return self

    def cloudsea(self, count, sea, adrift=0):
        """A sea of cloud (3.3): Kenney's cloud, large and half sunk in the
        world's mist, under the way and to both sides of it, and `adrift`
        smaller ones between the mist and the land, clear of everything
        the player walks on and of the lanes the ships and swings keep."""
        made, tries = [], 0
        while len(made) < count and tries < 8000:
            tries += 1
            x, y, z = self.rng.choice(self.path)
            a, r = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(0, 48)
            px, pz = x + r * sin(a), z + r * cos(a)
            if any(math.hypot(px - q[0], pz - q[1]) < 12.5 for q in made):
                continue
            made.append((px, pz))
            self.decor_at('cloud', px, sea + self.rng.uniform(-1.8, -0.4), pz, self.rng.uniform(0, 360), self.rng.uniform(2.4, 4.2), far=True)
        made, tries = [], 0
        while len(made) < adrift and tries < 8000:
            tries += 1
            x, y, z = self.rng.choice(self.path)
            a, r = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(15, 34)
            px, pz, py = x + r * sin(a), z + r * cos(a), max(sea + 5.0, y - self.rng.uniform(2.5, 8.0))
            if any(math.hypot(px - q[0], pz - q[1]) < 12 + max(q[2], q[3]) / 2 for q in self.pieces):
                continue
            if any(math.hypot(px - q[0], pz - q[1]) < 20 for q in made):
                continue
            if any(off_line(px, pz, *lane[:4]) < lane[4] + 4 for lane in self.lanes):
                continue
            made.append((px, pz))
            self.decor_at('cloud', px, py, pz, self.rng.uniform(0, 360), self.rng.uniform(1.0, 1.9), far=True)
        return self

    def stars(self, count):
        for _ in range(count):
            x, y, z = self.rng.choice(self.path)
            a, r = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(16, 60)
            self.decor_at('x-star', x + r * sin(a), y + self.rng.uniform(-18, 26), z + r * cos(a), self.rng.uniform(0, 360), self.rng.uniform(0.5, 1.4))
        return self

    def sky(self, picture, tint='#ffffff', turn=None):
        """The world's sky (3.6): one of Kenney's painted skies, turned so
        that its sun or moon stands where the world's light comes from (a
        picture with neither is turned as asked), under a tint. The world's
        sky colour, which is its mist's and what a renderer with no sky to
        draw shows, becomes the picture's own at the horizon."""
        horizon, sun = SKIES[picture]
        if turn is None:
            # the light travels along `light`: the sun is the other way
            turn = math.degrees(math.atan2(-self.light[0], self.light[2])) - sun
        t = [int(tint[i:i + 2], 16) for i in (1, 3, 5)]
        h = [int(horizon[i:i + 2], 16) for i in (1, 3, 5)]
        self.look[1] = '#%02x%02x%02x' % tuple((h[i] * int(t[i] / 255.0 * 256 + 0.5)) >> 8 for i in range(3))
        self.skypic = (picture, n(turn % 360), tint)
        return self

    # ---- out
    def taken(self):
        """Where things already stand, as circles (x, z, r) and turned
        rectangles (x, z, w, d, yaw, piece): what dress() keeps off. A
        piece's own rectangle carries its number, so an isle's top can be
        dressed without being kept off itself; anything else carries None."""
        rings, rects = [], []
        skip = {'ground', 'side', 'isle'}
        for l in self.lines:
            v = l.split(',') if l else []
            if not v or v[0] in skip:
                continue
            i0 = next((i for i in range(1, len(v) - 2) if all(num_text(t) for t in v[i:i + 3])), None)
            if i0 is None:
                continue
            x, z = float(v[i0]), float(v[i0 + 2])
            rest = v[i0 + 3:]
            if v[0] in ('water', 'n', 'st') and len(rest) >= 3:
                try:
                    if v[0] == 'water':
                        rects.append((x, z, float(rest[0]), float(rest[1]), float(rest[2]), None))
                    else:
                        rects.append((x, z, float(rest[0]), float(rest[2]), float(rest[3]) if len(rest) > 3 else 0.0, None))
                    continue
                except ValueError:
                    pass
            r = 1.3
            if v[0] == 'd':
                try:
                    r = 0.6 + 0.9 * float(v[6])
                except (ValueError, IndexError):
                    r = 1.3
            rings.append((x, z, r))
        for k, p in enumerate(self.pieces):
            if p[7] != 'field':
                rects.append((p[0], p[1], p[2] + 1.0, p[3] + 1.0, p[6], k))
        for p in self.route:
            rings.append((p[0], p[2], 1.4))
        for p in self.path:
            rings.append((p[0], p[2], 0.9))
        return rings, rects

    def dress(self):
        """4.0: the open ground of every field dressed with what grows there
        (self.scatter: grass, flowers, stones, in clumps of one to four),
        kept off the way, off whatever stands on the ground, and off paving;
        and rocks fallen to the foot of its cliffs (self.foot), sunk a
        little, where the cliffs are (not on a coast, not on a floating
        isle's edge). Scenery only: nothing in it is solid, nothing moves,
        and a world dressed is played exactly as before. Its own random
        numbers, so nothing else in the world moves for it."""
        if self.dressed:
            return
        self.dressed = True
        if not self.scatter and not self.foot:
            return
        rng = random.Random('dress ' + self.name)
        rings, rects = self.taken()

        def free(x, z, room, own=None):
            for cx, cz, r in rings:
                if (x - cx) ** 2 + (z - cz) ** 2 < (r + room) ** 2:
                    return False
            for cx, cz, w, d, yaw, k in rects:
                if k is not None and k == own:
                    continue
                a = math.radians(yaw)
                dx, dz = x - cx, z - cz
                u = dx * cos(a) - dz * sin(a)
                t = dx * sin(a) + dz * cos(a)
                if abs(u) < w / 2 + room and abs(t) < d / 2 + room:
                    return False
            return True

        area = sum(j[4] * j[5] for j in self.dress_jobs) + sum(j[4] * j[5] for j in self.dress_tops)
        every = max(self.dress_every, area / self.dress_most)
        for x0, z0, h0, y0, w, d, height, letter in self.dress_jobs:
            a = math.radians(h0)

            def spot(f, s):
                return x0 - sin(a) * f + cos(a) * s, z0 - cos(a) * f - sin(a) * s
            if self.scatter:
                for _ in range(int(round(w * d / every))):
                    # most of it near the way, where the camera looks
                    if rng.random() < 0.6:
                        s = rng.choice((-1, 1)) * rng.uniform(3.2, min(9.0, w / 2 - 1.0))
                    else:
                        s = rng.uniform(-(w / 2 - 1.0), w / 2 - 1.0)
                    f = rng.uniform(1.0, d - 1.0)
                    if abs(s) < 3.2:
                        continue
                    kind = rng.choice(self.scatter)
                    for _ in range(rng.choice((1, 1, 2, 3, 4))):
                        ss, ff = s + rng.uniform(-1.1, 1.1), f + rng.uniform(-1.1, 1.1)
                        if abs(ss) < 3.0 or abs(ss) > w / 2 - 0.6 or not 0.6 < ff < d - 0.6:
                            continue
                        hh = height(ss, ff)
                        slope = max(abs(height(ss + 1, ff) - hh), abs(height(ss, ff + 1) - hh))
                        if letter(ss, ff, hh, slope) not in 'ab' or slope > 0.6:
                            continue
                        px, pz = spot(ff, ss)
                        if not free(px, pz, 0.5):
                            continue
                        sc = round(rng.uniform(0.7, 1.15) * SCATTER_SCALE.get(kind, 1.0), 2)
                        self.line('d', kind, px, y0 + hh - 0.05, pz, float(rng.randrange(360)), sc)
                        rings.append((px, pz, 0.35))
            if self.foot and not self.isle:
                f = rng.uniform(1.0, 4.0)
                while f < d - 1.0:
                    for side in (-1, 1):
                        if side == self.coast:
                            continue
                        s = side * (w / 2 + rng.uniform(0.5, 1.5))
                        px, pz = spot(f + rng.uniform(-0.8, 0.8), s)
                        if not free(px, pz, 0.8):
                            continue
                        over = abs(s) - w / 2
                        self.line('d', rng.choice(self.foot), px, y0 + self.cliff(over) - 0.3, pz,
                                  float(rng.randrange(360)), round(rng.uniform(0.55, 0.95) * self.foot_size, 2))
                        rings.append((px, pz, 1.2))
                    f += rng.uniform(4.0, 7.5)
        # the tops of isles and buttes: the same clumps, kept a metre and a
        # half off the line walked across the middle and off the rim, and
        # off anything over the top (another piece above it is in its list)
        for cx, cz, h0, y0, w, d, own in self.dress_tops if self.scatter else ():
            a = math.radians(h0)
            for _ in range(int(round(w * d / every))):
                s = rng.choice((-1, 1)) * rng.uniform(1.6, max(1.7, w / 2 - 0.9))
                f = rng.uniform(-(d / 2 - 0.9), d / 2 - 0.9)
                kind = rng.choice(self.scatter)
                for _ in range(rng.choice((1, 1, 2, 3))):
                    ss, ff = s + rng.uniform(-0.8, 0.8), f + rng.uniform(-0.8, 0.8)
                    if abs(ss) < 1.5 or abs(ss) > w / 2 - 0.7 or abs(ff) > d / 2 - 0.7:
                        continue
                    px, pz = cx - sin(a) * ff + cos(a) * ss, cz - cos(a) * ff - sin(a) * ss
                    if not free(px, pz, 0.5, own):
                        continue
                    sc = round(rng.uniform(0.7, 1.15) * self.scatter_size * SCATTER_SCALE.get(kind, 1.0), 2)
                    self.line('d', kind, px, y0 - 0.05, pz, float(rng.randrange(360)), sc)
                    rings.append((px, pz, 0.35))

    def text(self):
        self.dress()
        head = 'w,' + ','.join(str(v) for v in self.look)
        if self.skypic:
            head += ',%s,%s,%s' % self.skypic
        out = [head, 's,%s,%s,%s,%s' % tuple(n(v) for v in self.start),
               'r,' + ','.join(n(c) for p in self.path for c in p)]
        return '\n'.join(out + [l for l in self.lines if l]) + '\n'

    def routes(self):
        out = []
        self.flush()
        for k, r in enumerate([self.route] + self.side_routes):
            out.append('route %s %d' % (self.name, k))
            for x, y, z, kind, arg in r:
                out.append('%s %s %s %s %s' % (kind, n(x), n(y), n(z), arg))
        return out

    def check(self):
        self.flush()
        if not self.goal_put:
            self.errors.append('%s: no gate home' % self.name)
        # what looks loose is loose: none of TOYS stands as scenery within reach
        for i, l in enumerate(self.lines):
            v = l.split(',')
            if v[0] == 'd' and v[1] in TOYS and i not in self.far:
                self.errors.append('%s: a %s that cannot be picked up at %s,%s,%s' % (self.name, v[1], v[2], v[3], v[4]))
        if self.toys > TOYS_MOST:
            self.errors.append('%s: %d loose things, over %d' % (self.name, self.toys, TOYS_MOST))
        # nothing loose stands where it holds a plate or a button down
        for n, kind, _, sx, sz in self.openers:
            if kind not in ('plate', 'button'):
                continue
            for l in self.lines:
                v = l.split(',')
                at = {'toy': 2, 'break': 1, 'k': 1}.get(v[0])
                if at and abs(float(v[at + 1]) - self.opener_y[n]) < 2 and math.hypot(float(v[at]) - sx, float(v[at + 2]) - sz) < 2.6:
                    self.errors.append('%s: a %s that something loose holds down from the start' % (self.name, kind))
        # the test's player is taken to every orb, so each is shown to be
        # reachable: one it is never led to is a mistake here
        # (3.5: an orb over a coaster's rails is where a rider's middle
        # passes: the ride is its visit)
        places = [(x, z) for r in [self.route] + self.side_routes for x, _, z, _, _ in r] + self.rode
        for l in self.lines:
            v = l.split(',')
            if v[0] in ('o', 'ro') and min(math.hypot(float(v[1]) - x, float(v[3]) - z) for x, z in places) > 0.6:
                self.errors.append('%s: an orb at %s,%s,%s the way does not visit' % (self.name, v[1], v[2], v[3]))
        # nothing solid stands where something is found
        solid = [[float(q) for q in l.split(',')[1:7]] for l in self.lines if l.startswith('n,')]
        for l in self.lines:
            v = l.split(',')
            if v[0] in ('o', 'ro', 'rc') or (v[0] == 'i' and v[1] in ('key', 'pet', 'flag')):
                x, y, z = [float(q) for q in (v[1:4] if v[0] in ('o', 'ro', 'rc') else v[2:5])]
                for sx, sy, sz, sw, sh, sd in solid:
                    if abs(x - sx) < sw / 2 + 0.3 and abs(z - sz) < sd / 2 + 0.3 and abs(y - sy) < sh / 2 + 0.3 and sh < 9:
                        self.errors.append('%s: something solid where the %s at %.1f,%.1f is' % (self.name, v[1] if v[0] == 'i' else v[0], x, z))
        # a "held" domino falls only to the one before it: the first of a
        # line (or of what follows a gap's place) cannot be one
        first = set()
        for l in self.lines:
            v = l.split(',')
            if v[0] in ('dom', 'dgap') and v[1] not in first:
                first.add(v[1])
                if v[0] == 'dom' and v[-1] == 'held':
                    self.errors.append('%s: a held domino that nothing can fell' % self.name)
        # a lamp's light is off its crystal at the start, and some way of
        # turning its mirrors brings it there
        for beam in self.beams:
            start = {m: self.mirrors[m - 1][2] for m in beam[1]}
            done = {m: self.mirrors[m - 1][3] for m in beam[1]}
            if self.trace(beam, start):
                self.errors.append('%s: a light that is on its crystal from the start' % self.name)
            if not self.trace(beam, done):
                self.errors.append('%s: a light that cannot be brought to its crystal' % self.name)
        # 4.2: what was turned to look at the way does (FRONT says which
        # side of a model looks), a gun looks the other way, and nothing on
        # an isle's rim looks out over its edge or on, its back to whoever
        # comes. (This holds a turn to what was meant by it. Whether FRONT
        # is right about a model is a photograph's to say, not a check's.)
        put = {','.join(l.split(',')[:5]) + ',': l for l in self.lines if l.startswith('d,')}
        for pre, kind, ix, iz, bx, bz in self.faces:
            if pre not in put:
                continue
            v = put[pre].split(',')
            t = math.radians(float(v[5]) - FRONT.get(v[1], 0))
            inward, back = sin(t) * ix + cos(t) * iz, sin(t) * bx + cos(t) * bz
            if kind == 'way' and inward < 0.9:
                self.errors.append('%s: a %s at %s,%s,%s that does not look at the way it stands beside' % (self.name, v[1], v[2], v[3], v[4]))
            elif kind == 'gun' and inward > -0.9:
                self.errors.append('%s: a %s at %s,%s,%s that is not aimed away from the way' % (self.name, v[1], v[2], v[3], v[4]))
            elif kind == 'rim' and (inward < -0.1 or back < -0.1):
                self.errors.append("%s: a %s at %s,%s,%s on an isle's rim that looks away from it" % (self.name, v[1], v[2], v[3], v[4]))
        # a gate has its walls, they stand in nobody's way, and a bridge is
        # further across than a jump
        gates = sum(1 for l in self.lines if l.startswith(('l,', 'p,')) or (l.startswith('door,') and ',gate,' in l))
        if gates != len(self.bars) // 2:
            self.errors.append('%s: %d gates and the walls of %d: one can be jumped round' % (self.name, gates, len(self.bars) // 2))
        for x, z, bw, bd, top, bottom, h, own in self.bars:
            for i, (ox, oz, ow, od, ot, ob, oh, what) in enumerate(self.pieces):
                # the land and the neck it stands on, and what follows them
                if own - 2 <= i <= own:
                    continue
                if overlap((x, z, bw, bd, h), (ox, oz, ow, od, oh)) and ob < top and ot + 2.0 > bottom:
                    self.errors.append("%s: a gate's wall at %.1f,%.1f is in the way of %s at %.1f,%.1f,%.1f" % (self.name, x, z, what, ox, ot, oz))
        for gap, _ in self.gaps:
            if gap < 1.1 * self.reach(0.0):
                self.errors.append('%s: a bridge of %.1f m, which can be jumped' % (self.name, gap))
        # every door has what opens it: near, on its own land, in the open
        for ch, x, y, z in self.doors:
            mine = [o for o in self.openers if o[2] == ch]
            if not mine:
                self.errors.append('%s: a door nothing opens' % self.name)
            for n, kind, _, sx, sz in mine:
                if kind != 'arena' and n not in self.far_ok and (math.hypot(sx - x, sz - z) > 17 or abs(self.opener_y[n] - y) > 0.1):
                    self.errors.append('%s: a door whose %s is too far off' % (self.name, kind))
                for l in self.lines:
                    v = l.split(',')
                    if kind != 'arena' and v[0] == 'n' and abs(float(v[2]) - y) < 3 and math.hypot(float(v[1]) - sx, float(v[3]) - sz) < 1.5:
                        self.errors.append('%s: a %s with something standing in the way' % (self.name, kind))
        if any(l.startswith('door,') for l in self.lines):
            known = set(d[0] for d in self.doors)
            for l in self.lines:
                if l.startswith('door,') and int(l.split(',')[1]) not in known:
                    self.errors.append('%s: a door nothing tells of' % self.name)
        for sx, sy, sz in self.switches:
            for c, bx, by, bz, size in self.colours:
                if abs(sx - bx) < size / 2 + 1.0 and abs(sz - bz) < size / 2 + 1.0 and abs(sy - by) < 2:
                    self.errors.append('%s: a switch on or under a switch block at %.1f,%.1f' % (self.name, sx, sz))
        # 3.4: a line runs clear of the land, except where it lies on it,
        # and of every butte but the two it goes into; and a butte stands
        # on nothing that is walked
        for t in self.tracks:
            d = 1.0
            while d < t.length:
                x, z, _ = t.at(d)
                ty = t.up(d)[0]
                for px, pz, pw, pd, top, bottom, ph, what in self.pieces:
                    if top <= ty + 0.5 or bottom >= ty + 6.0 or any(lo <= d <= hi + 4.0 for lo, hi in t.bare) or any(lo - 4.0 <= d <= hi for lo, hi in t.bare):
                        continue
                    a = math.radians(ph)
                    dx, dz = x - px, z - pz
                    if abs(-sin(a) * dx - cos(a) * dz) <= pd / 2 + t.wide and abs(cos(a) * dx - sin(a) * dz) <= pw / 2 + t.wide:
                        self.errors.append('%s: track %d runs into a %s at %.1f,%.1f' % (self.name, t.number, what, x, z))
                        break
                d += 2.0
        for i, (mx, mz, mw, md, mtop, mbot, mh, mwhat) in enumerate(self.pieces):
            if mwhat != 'mesa':
                continue
            for j, (px, pz, pw, pd, top, bottom, ph, what) in enumerate(self.pieces):
                if j != i and (what != 'mesa' or j > i) and overlap((mx, mz, mw + 1.0, md + 1.0, mh), (px, pz, pw, pd, ph)):
                    self.errors.append('%s: a butte at %.1f,%.1f stands in a %s at %.1f,%.1f' % (self.name, mx, mz, what, px, pz))
        # 4.1: a cannon points where it fires, and a ship's gun at her way
        for l in self.lines:
            v = l.split(',')
            if v[0] == 'cannon':
                x, _, z, turn, tx, _, tz = [float(q) for q in v[1:8]]
                if math.hypot(tx - x, tz - z) < 1.0 or abs((math.degrees(math.atan2(tx - x, tz - z)) - turn + 180) % 360 - 180) > 1.0:
                    self.errors.append('%s: the cannon at %.1f,%.1f does not point where it fires' % (self.name, x, z))
        # 4.1: between a crate that follows and the plate it is for, no
        # train is boarded that does not wait for it ("halt,track,metres,
        # b,crate"): a train does not go back, and whoever rode on without
        # the crate could only fall on purpose to see it again
        owed = False
        for l in self.lines:
            v = l.split(',')
            if v[0] == 'k' and v[-1] == 'follow':
                owed = True
            elif v[0] == 'src' and v[1] == 'plate':
                owed = False
            elif v[0] == 'halt' and v[3] == 'b' and owed and (len(v) < 5 or v[4] != 'crate'):
                self.errors.append('%s: track %s is boarded with a crate on its way, and does not wait for it' % (self.name, v[1]))
        guns = [l.split(',') for l in self.lines if l.startswith('d,g-cannon,')]
        for l in self.lines:
            v = l.split(',')
            if v[0] != 'e' or v[1] != 'shot':
                continue
            x, y, z, tx, _, tz = [float(q) for q in v[5:11]]
            mine = [g for g in guns if math.hypot(float(g[2]) - x, float(g[4]) - z) < 0.5 and abs(float(g[3]) - y) < 4]
            if mine and abs((math.degrees(math.atan2(tx - x, tz - z)) - float(mine[0][5]) + 180) % 360 - 180) > 1.0:
                self.errors.append('%s: the gun at %.1f,%.1f does not point the way its ball goes' % (self.name, x, z))
        if self.need > 0.8 * self.orbs and self.orbs > 4:
            self.errors.append('%s: %d orbs needed of %d, which leaves too few to miss' % (self.name, self.need, self.orbs))
        if self.orbs < self.need:
            self.errors.append('%s: %d orbs, %d needed' % (self.name, self.orbs, self.need))
        return self.errors


def num_text(t):
    """Whether a word of a world's line is a number."""
    try:
        float(t)
        return True
    except ValueError:
        return False


def off_line(x, z, x1, z1, x2, z2):
    """How far a place is from the straight way between two others."""
    dx, dz = x2 - x1, z2 - z1
    length = dx * dx + dz * dz
    t = max(0.0, min(1.0, ((x - x1) * dx + (z - z1) * dz) / length)) if length else 0.0
    return math.hypot(x - x1 - t * dx, z - z1 - t * dz)


def corners(b):
    x, z, w, d, h = b
    a = math.radians(h)
    out = []
    for s, f in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        out.append((x - sin(a) * f * d / 2 + cos(a) * s * w / 2, z - cos(a) * f * d / 2 - sin(a) * s * w / 2))
    return out


def overlap(a, b):
    """Two turned boxes, seen from above: do they meet? (separating axes)"""
    pa, pb = corners(a), corners(b)
    for pts in (pa, pb):
        for i in range(4):
            ex, ez = pts[(i + 1) % 4][0] - pts[i][0], pts[(i + 1) % 4][1] - pts[i][1]
            ax, az = -ez, ex
            la = [p[0] * ax + p[1] * az for p in pa]
            lb = [p[0] * ax + p[1] * az for p in pb]
            if max(la) < min(lb) or max(lb) < min(la):
                return False
    return True


# How each world's open lands are furnished: the posts of its way in and of
# its gate, the border along its sides, and its two places (what belongs
# together: a camp, a market, an arcade ...), each round an orb.
PLANS = {
    'bay': {'posts': 'p-flag', 'border': ['p-barrel', 'p-grass', 'p-crate', 'p-grass'],
        'places': [['d-tent', 'y-logs', 'y-camp', 'y-logs', 'p-barrel'], ['p-crate', 'y-fish', 'p-chest', 'y-fish', 'p-barrel'],
                   ['p-barrel', 'p-ball', 'p-cannon', 'p-ball', 'p-barrel'], ['p-rocks', 'p-plank', 'p-boat', 'p-plank', 'p-rocks2']]},
    'castle': {'posts': 'c-lamp', 'border': ['c-hedge'],
        'places': [['y-rack', 'y-banner', 'y-statue', 'y-banner', 'y-rack'], ['c-stall', 'p-crate', 'c-cart', 'p-barrel', 'c-stall2'],
                   ['c-ball', 'c-banner', 'c-flag', 'c-banner', 'c-ball'], ['c-hedge', 'c-lamp', 'c-round', 'c-lamp', 'c-hedge']]},
    'hollow': {'posts': 'g-lamp', 'border': ['g-fence'],
        'places': [['g-stone', 'g-cross', 'y-statue', 'g-cross', 'g-stone'], ['g-pumpkin', 'g-candles', 'g-altar', 'g-candles', 'g-pumpkin2'],
                   ['g-coffin', 'g-candles', 'g-trunk', 'g-candles', 'g-coffin'], ['g-rocks', 'g-broken', 'g-obelisk', 'g-decor', 'g-rocks']]},
    'peaks': {'posts': 'f-lantern', 'border': ['f-cane', 'f-pile', 'f-cane2', 'f-pile'],
        'places': [['f-present', 'f-present2', 'f-xmas', 'f-present2', 'f-present'], ['y-logs', 'f-snowman', 'y-camp', 'f-snowman', 'f-sled'],
                   ['f-pile', 'f-bench', 'f-reindeer', 'f-bench', 'f-pile'], ['f-rocks', 'f-lantern', 'f-snowman', 'f-lantern', 'f-rocks2']]},
    'sweets': {'posts': 's-lolly', 'border': ['s-cupcake', 's-straw', 's-muffin', 's-cherry'],
        'places': [['y-gacha', 'y-bread', 'y-fruit', 'y-bread', 'y-cart'], ['s-soda', 's-fries', 's-sundae', 's-fries', 's-soda'],
                   ['s-donut', 's-cream', 's-burger', 's-cream', 's-donut2'], ['s-melon', 's-apple', 's-banana', 's-orange', 's-pine']]},
    'works': {'posts': 'w-warn', 'border': ['w-cone', 'w-box'],
        'places': [['w-hopper', 'w-machine', 'w-screen', 'w-machine2', 'w-hopper'], ['y-tank', 'y-container', 'y-open', 'y-container', 'y-tank'],
                   ['w-cog2', 'w-pipe', 'w-magnet', 'w-pipe', 'w-cog3'], ['w-cone', 'w-box', 'y-tractor', 'w-box', 'w-cone']]},
    'caverns': {'posts': 'd-column', 'border': ['d-crystal3', 'd-mush', 'd-stones', 'd-mush2'],
        'places': [['d-barrel', 'y-logs', 'd-tent', 'y-logs', 'd-barrel'], ['d-crystal3', 'd-crystal2', 'd-chest', 'd-crystal2', 'd-crystal3'],
                   ['d-wood', 'd-support', 'd-table', 'd-support', 'd-ladder'], ['d-shield', 'd-sword', 'd-banner', 'd-sword', 'd-shield']]},
    'toys': {'posts': 't-flag', 'border': ['t-cone', 't-books'],
        'places': [['t-arcade', 't-pinball', 't-claw', 't-vend', 't-arcade'], ['y-fan', 'y-board', 'y-box', 'y-board', 'y-fan2'],
                   ['t-ball', 't-brickr', 't-dance', 't-bricky', 't-ball'], ['t-cone', 't-racer', 't-info', 't-racer', 't-cone']]},
    'station': {'posts': 'x-turret', 'border': ['x-barrel', 'x-planet'],
        'places': [['x-comp', 'x-dish2', 'x-gen', 'x-dish2', 'x-comp'], ['y-tank', 'x-cont', 'x-barrel', 'x-cont', 'y-tank'],
                   ['x-rock', 'x-crater', 'x-rover', 'x-crater', 'x-rock2'], ['x-turret', 'x-barrel', 'x-ring', 'x-barrel', 'x-turret']]},
    'ruins': {'posts': 'j-broken', 'border': ['j-bush', 'j-fern', 'j-bush2', 'j-leafs', 'j-fern', 'j-flower2'],
        'places': [['j-broken', 'j-flower', 'j-head', 'j-flower', 'j-broken'], ['j-chest', 'j-planks', 'j-stand', 'j-planks', 'j-crate'],
                   ['j-pot', 'j-leafs', 'j-urn', 'j-leafs', 'j-pot2'], ['j-rock', 'j-stump', 'j-log', 'j-stump', 'j-rock']]},
    'vale': {'posts': 'v-post', 'border': ['v-fence', 'v-flower', 'v-fence', 'v-wheat'],
        'places': [['v-hay', 'v-hay2', 'c-cart', 'v-hay2', 'v-hay'], ['v-pumpkin', 'v-wheel', 'v-bench', 'v-wheel', 'v-pumpkin'],
                   ['v-flower', 'v-chick', 'v-wheat', 'v-chick', 'v-flower'], ['v-fence', 'v-corn', 'v-hay2', 'v-corn', 'v-fence']]},
    'canyon': {'posts': 'r-cactus', 'border': ['r-rock3', 'r-cactus2', 'p-barrel', 'r-fence'],
        'places': [['r-bedroll', 'y-logs', 'y-camp', 'y-logs', 'r-tent'], ['p-barrel', 'r-bucket', 'r-shelter', 'r-pick', 'p-crate'],
                   ['r-rock3', 'r-cactus2', 'r-rock', 'r-cactus2', 'r-rock3'], ['p-crate', 'r-pick', 'r-canvas', 'r-bucket', 'p-barrel']]},
    'skies': {'posts': 'g-pennant', 'border': ['p-barrel', 'p-grass', 'g-crate', 'p-grass'],
        'places': [['p-barrel', 'g-crate', 'p-chest', 'g-crate', 'p-barrel'], ['g-bottle', 'g-shovel', 'y-camp', 'g-shovel', 'g-bottle'],
                   ['p-ball', 'p-barrel', 'p-cannon', 'p-barrel', 'p-ball'], ['p-crate', 'y-fish', 'p-boat', 'y-fish', 'p-crate']]},
    'summit': {'posts': 'c-lamp', 'border': ['j-pillar', 'd-crystal3', 'c-hedge', 'd-crystal2'],
        'places': [['j-broken', 'd-crystal2', 'j-obelisk', 'd-crystal2', 'j-broken'], ['c-banner', 'y-statue', 'c-flag', 'y-statue', 'c-banner'],
                   ['d-crystal3', 'j-urn', 'j-ring', 'j-urn', 'd-crystal3'], ['c-lamp', 'j-head', 'c-fount', 'j-head', 'c-lamp']]},
}


# World 1 is built by hand in the game, and its test route is written by
# hand here: all 26 orbs, with the keys alone, ending at the gate home.
ISLAND = """
s 0 0 22
c 0 0 16.5
c -6.5 0 19.5
w -10 0 22
c -16 1.8 19.5
w -8 0 20
w 0 0 8
w 0 0 4
c 0 1 0
w 9 0 5
w 18.5 0 8
w 18.5 2 0.2
c 19.5 2 -3
w 18.5 2 -4.4
w 14.9 0 -9
w 14.9 0 -11.6
b 14.9 0.4 -14 lift
r 14.9 5.15 -14 lift
w 17.4 5 -14
c 19 5 -14.5
w 18.5 5 -15.2
b 18.5 5.2 -17.5 upper_lift
r 18.5 9 -17.5 upper_lift
w 17 9 -20.2
f 17 9 -21
c 16.5 9 -27
w 13.4 9 -21
c 11 10.4 -21
w 13 9 -25
w 10 9 -28
w 6.6 10.1 -31
c 3.4 11.3 -32.4
w 0.2 11.9 -31
b -3.4 12.2 -30.2 summit_lift
r -3.4 16.7 -30.2 summit_lift
w -2 16.7 -33.4
f -0.4 16.7 -33.6
w 0.2 16.7 -35.5
c 0.2 16.7 -39.6
w -0.2 16.7 -37
c -3.4 18.3 -37
w -7 16.7 -35.6
c -7.5 18.1 -38
w -7 16.7 -35
w -5 0 -24
w -6 0 -12
c -12 0 -14
w -15 0 -18
c -20 0.6 -22
w -15 0 -16
w -14 0 2
w -18 0 6.5
w -18 2.5 -1
c -18 3 -4.5
w -21.8 4 -7.4
w -25.4 5 -11
c -27.4 6 -15
w -26.6 7 -19.2
w -25.5 8 -23
w -22.2 9 -22.4
f -15 9 -17
c -19 9 -22
c -21 9 -23.5
w -14 9 -21
w -10.4 9 -21
w -6.4 9 -21.6
c -2.6 9 -22.2
w 0.8 9 -22.8
w 6.2 9 -23.6
w 7 0 -19
w 0 0 -12
j 0 0 -16
c 0 3.7 -19
j 0.8 3.7 -19.5
c 0.8 9 -19.5
w 7 0 -19
c 8 0 -24.5
w 12 0 -20.5
w 17 0 -19.5
g 19.5 0 -19.5
w 24 0 -18.6
w 24 0 -13.6
w 22 0 -12.8
d 22 0 -15.85
o 26 0 -21.6
c 26 0 -26
w 26 0 -21.6
w 27 0 -10
w 28.4 0 0
w 32 0 0
w 36 0 0
w 40 0 0
w 43.6 0 0
w 48 0 0
c 50.5 0 1.5
f 51.5 0 -2.2
w 47.6 0 0
w 43.6 0 0
w 40 0 0
w 36 0 0
w 32 0 0
w 28 0 0
w 0 0 8
w -22 0 8
w -28.6 0 6.4
w -32.5 0 6
w -35.5 0.6 5.4
w -38.5 1.2 4.8
w -41.5 1.8 4.2
c -45 2.4 4.5
w -41.5 1.8 4.2
w -38.5 1.2 4.8
w -35.5 0.6 5.4
w -32.5 0 6
w -28.6 0 6.4
w -14 0 8
w -5 0 -8
w 0 0 -20
w 0 0 -25.4
b 0 0.4 -27.5 sky_lift
r 0 4.5 -35.7 sky_lift
w 0 4.5 -38.8
f -3.5 4.5 -39
c 3 4.5 -40
c 4 4.5 -46.5
w 0 4.5 -38.4
b 0 4.5 -35.7 sky_lift
r 0 0.4 -27.5 sky_lift
w 0 0 -24
w -5 0 -8
w -3 0 10
w 0 0 21
w 6 0 23.2
g 6 0 25 1
w 5.36 0 25.73
d 4.15 0 27.13 1
w 5.36 0 25.73
w 0 0 27.6
o 0 0 28.6 1
w 0 0 31.5
w 0 0 34.5
w 0 0 37.5
w 0 0 40.5
f 3 0 44
q 0 0 53
w 0 0 44
w 0 0 40.5
w 0 0 37.5
w 0 0 34.5
w 0 0 31.5
w 0 0 27
w -4 0 18
h -9 0 13.5
"""


def bay():
    """World 2: a coast: a harbour, beaches under palms, a lagoon crossed on
    its piers, a pirates' camp, and cannons over the mouth of the bay."""
    w = World('Buccaneer Bay', '#a8dcf0', '#2f8fc4', '#cfc3a4', '#66788e', (40, 104), (0.4, -0.7, -0.5), -3.4, -10, 8, -1.5, 'block-grass', 2)
    w.sky('day')
    w.pave, w.wall, w.ground, w.trees = 'p-dock', 'p-dock', 'sand', ('p-palm', 'p-palm2', 'p-palm', 'p-palm2', 'tree')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot, w.foot_size = ('p-grass', 'stones', 'plant', 'p-grass', 'sprig'), ('p-rocks', 'p-rocks2', 'g-rock2'), 0.6
    plan = PLANS['bay']
    w.coast = 1
    w.opening(34, 38, 25, 4, [(s * 9, f) for s in (-1, 1) for f in (8, 16, 24, 32)])
    w.prop('p-hut', -24, -10, 0, 70, 1.1, (3, 3, 3)).prop('p-hut', -12, -11, 0, 100, 1.1, (3, 3, 3)).prop('p-tower', -30, -11, 0, 40, 1, (2.4, 6, 2.4)).prop('p-boat', -20, 14, 0, 60).prop('p-boat', -12, 15, 0, 100)
    w.sea_prop('p-ship', -14, 42, 60).sea_prop('p-fishing', -28, 30, 20).sea_prop('p-sail', 10, 36, 100)
    for s, f in ((-4, -24), (4, -24), (-4, -7), (4, -7)):
        w.prop('p-flag', f, s)
    for s, f, m in ((6.5, -18, 'p-barrel'), (7.8, -16.6, 'p-crate'), (-6, -18, 'p-barrel'), (-7, -8, 'p-crate')):
        px, pz = w.at(f, s)
        w.toy_at(m, px, w.y, pz, 25 * f)
    w.coins_row(5, -21, 1.6, -2.2).orb(-28, 4).orb(-14, 9).orb(-5, -8)
    w.lever(-3, 6)
    # the beach, and the crew that holds it
    w.land(34, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-27, 3.4)
    w.sea_prop('p-wreck', -14, 34, 40, 1, -1).sea_prop('p-rocks', -24, 28, 10)
    k = w.foes
    w.foe('walk', 'j-crab', 1.0, 1.8, -16, -7, -16, 7).foe('walk', 'g-skeleton', 1.6, 2.2, -8, 7, -8, -7).foe('walk', 'j-crab', 1.0, 1.8, -22, 5, -22, -8)
    w.coins_ring(-12, 0, 4, 8).arena(k)
    # the lagoon, and its piers
    w.field(34, 8, 0)
    w.river(16)
    w.hops(4, 2.6, 1.4, 0.0, 0.5, block='p-dock')
    w.x, w.z = w.at(0, 0.0)
    w.cw, w.cd = 34.0, 8.0
    w.field(34, 14, 0).flag(-11, 3.2).orb(-7, 8).heart(-11, -3)
    # THE HARBOUR (3.8): the Captain's galleon lies at a pier, and once the
    # player is aboard she sails the length of the harbour to the far
    # quay, its mouth open to the sea on the coast's side. A quay of crates
    # and barrels on either bank
    w.field(34, 12, 0).flag(-5, -3.4)
    for s, f, m in ((-9, -9, 'g-crate'), (-10.6, -7.6, 'p-barrel'), (-12, -10, 'g-crate'), (9, -8, 'p-barrel'), (11, -9.6, 'g-crate')):
        w.prop(m, f, s, 0, 30 * f, 1.0, (1.2, 1.2, 1.2))
    w.prop('g-cannon', -3, -12, 0, 200).prop('p-flag', -2, 3, 0, 0).prop('p-flag', -2, -3, 0, 0)
    w.river(61)
    w.pier(12)
    ship = w.ship(40, 'g-galleon')
    w.ashore(ship)
    w.cw, w.cd = 34.0, 8.0
    w.field(34, 14, 0).flag(-11, -3.2).orb(-6, -9).heart(-6, 9)
    for s, f, m in ((10, -12, 'g-crate'), (11.6, -10.6, 'p-barrel'), (-11, -6, 'p-barrel'), (-12.4, -7.4, 'g-crate')):
        w.prop(m, f, s, 0, 25 * f, 1.0, (1.2, 1.2, 1.2))
    w.prop('g-mast', -13, 14, 0, 0, 1.0).prop('p-boat', -4, 14, 0, 70)
    # inland, through the palms: the pirates' camp, and a wreck thrown up
    # on the cliff ahead to steer by
    w.landmark('p-wreck', 42, 7, 1.2, None, 7.0)
    w.bend(-90)
    w.coast = 0
    for s, f in ((-11, -27), (-7, -29), (9, -28), (12, -22), (-13, -15), (13, -9), (-10, -6), (9, -5)):
        w.prop(w.trees[(int(s) + int(f)) % 4], f, s, 0, 40 * s, 1.0, (0.8, 4.0, 0.8))
    w.prop('y-camp', -19, 7).prop('d-tent', -21, 10, 0, -60).prop('p-chest', -17, 10, 0, -90, 1.2, (1.4, 1.2, 1.0)).prop('p-cannon', -12, -9, 0, 60)
    w.coins_ring(-17, 0, 5, 10).orb(-24, -12).walker('g-skeleton', 1.6, 2.0, True, -14).item('key', -24.5, 6).pet('cat', -7, 11)
    # the crew's own treasure, cracked open by a throw or a stamp
    w.crack(-13.5, 9.5, 4, 1)
    w.locked(3.4, 4.0)
    # the fort's yard, and its crates
    w.land(34, 28, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-25, 3.4).prop('p-cannon', -24, 12, 0, -60).prop('p-cannon', -24, -12, 0, 60).coins_row(4, -20, 2.4).two_crates()
    # the mouth of the bay, and the gun over it
    w.field(34, 12, 0).heart(-9, 3)
    w.drop_edge()
    w.flush()
    cx, cz = w.at(-2.4)
    h0 = w.h
    w.river(24)
    w.cw = 34.0
    w.gaps.append((24.0, w.y))
    w.move(24)
    w.field(34, 16, 0)
    tx, tz = w.at(-9)
    # (4.1: its turn is the way it fires, as World.cannon's is)
    w.line('cannon', cx, w.y, cz, math.degrees(math.atan2(tx - cx, tz - cz)) % 360, tx, w.y, tz)
    w.pend = [p for p in w.pend if p[0] > -8]
    w.route.append((cx, w.y, cz, 'n', '%s_%s_%s' % (n(tx), n(w.y), n(tz))))
    w.flag(-5, 3.2).orb(-5, -8).orb(-5, 8)
    # THE CAPTAIN'S CLIFF (3.8): a stair of planks up to where the captain
    # keeps watch over the bay, an orb on a post beside it halfway up
    w.field(34, 6, 0)

    def foot(w, d):
        for s in (-1, 1):
            w.prop('p-barrel', 0.6, s * 3.4, 0, 30 * s, 1.0, (1.0, 1.2, 1.0)).prop('p-flag', 0.2, s * 2.8, 0, 0)
            # the captain's guns, on the cliff top: out over the bay the way
            # came up from (until 4.2 they aimed inland, breech to the sea)
            w.prop('g-cannon', d - 2.0, s * 9.0, 4.8, 20 * s)
    w.stair_up(4.8, ('wood', '.62 .44 .3'), 1, foot)
    # the captain's beach, high over the bay
    w.field(34, 34, 0).orb(-29, 8).orb(-29, -8).coins_ring(-17, 0, 9, 12)
    w.cap(34, 0.001)
    # the captain's lookout over the beach, seen from the fort's yard on
    w.landmark('p-tower', 7, 0, 1.1)
    w.pillars(('p-palm', 'p-barrel', 'p-palm2', 'p-flag'))
    w.boss('slam', 'g-skeleton', 3, 2.9, 1.8, 'Captain Bones')
    w.goal(-4)
    return w


def castle():
    """World 3: a valley walked from a village to a castle: meadows, a
    stream, a wood, the castle's yard."""
    w = World('Castle Heights', '#bfd8ee', '#6f9f5a', '#cfc6b4', '#666e84', (40, 100), (0.5, -0.8, -0.3), -2.6, -10, 11, 'none', 'block-grass', 3)
    w.sky('day', '#e4ecff')
    w.pave, w.wall, w.ground, w.trees = 'c-stone', 'c-stone', 'meadow', ('c-tree', 'c-round', 'c-tree2', 'tree', 'pine')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot = ('tuft', 'sprig', 'flowers', 'flowers-tall', 'stones', 'tuft'), ('c-rocks', 'rocks', 'y-rock')
    plan = PLANS['castle']
    # the village
    w.z = 20.0
    w.field(36, 40, 5, [(s * 9, f) for s in (-1, 1) for f in (10, 18, 26, 34)])
    w.cap(36, -40)
    sx, sz = w.at(-27)
    w.start = (sx, w.y + 1, sz, w.h % 360)
    w.pend = w.pend[1:]
    w.route = [(sx, w.y, sz, 's', '')]
    w.path = [(sx, w.y, sz)]
    for s, f, t in ((-10, -31, 80), (10, -30, -80), (-11, -20, 95), (11.5, -19, -100), (-11, -8, 85)):
        w.prop('y-house' if t > 0 else 'y-house2', f, s, 0, t, 0.95, (5.0, 4.0, 5.0))
    w.prop('c-fount', -19, -6.2, 0, 0, 0.8, (3.0, 1.0, 3.0))
    w.prop('c-stall', -14, 6.5, 0, -90, 1, (1.6, 3, 1.6)).prop('c-stall2', -10.5, 6.5, 0, -90, 1, (1.6, 3, 1.6)).prop('c-cart', -11, -6, 0, 30)
    for s, f in ((-4, -25), (4, -25), (-4, -6), (4, -6)):
        w.prop('c-lamp', f, s)
    for s, f, m in ((5.2, -16, 'p-barrel'), (6.0, -8, 'p-crate'), (-5.2, -9, 'p-barrel'), (-6.5, -15, 'p-crate')):
        px, pz = w.at(f, s)
        w.toy_at(m, px, w.y, pz, 20 * f)
    w.coins_row(4, -24, 1.2, -2.6).coins_row(4, -24, 1.2, 2.6).orb(-31, 0).orb(-15, -9).orb(-5, 9)
    w.lever(-3, 6)
    # the meadow, and its knights
    w.land(36, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-27, 3.4)
    k = w.foes
    # two files of knights up and down the meadow, and one across them
    w.foe('walk', 'c-knight', 1.7, 2.0, -25, -4, -8, -4).foe('walk', 'c-knight', 1.7, 2.0, -8, 4, -25, 4).foe('walk', 'c-knight', 1.7, 2.2, -16, -7, -16, 7)
    w.coins_ring(-12, 0, 4, 8).arena(k)
    # a stream, crossed on its stones
    w.field(36, 8, 0)
    w.river(16)
    w.cw = 36.0
    w.hops(4, 2.4, 1.6, 0.0, 0.5, block='c-stone')
    w.move(16 - 4 * 4.0)
    w.x, w.z = w.at(0, 0)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 16, 2).flag(-13, 3.4).orb(-8, 8).orb(-8, -9).heart(-4, 6)
    # the valley turns through a wood, under a windmill on the hill ahead;
    # the key lies in the wood
    w.landmark('c-wizard', 44, -7, 1.7, None, 7.0)
    w.bend(90)
    for s, f in ((-11, -27), (-6, -30), (9, -30), (13, -24), (-13, -15), (12, -12), (-9, -6), (8, -5), (14, -17), (-14, -22)):
        w.prop(w.trees[(int(s) + int(f)) % 5], f, s, 0, 40 * s, 1.1, (0.9, 4.0, 0.9))
    w.coins_ring(-18, 0, 5, 10).orb(-26, -12).walker('c-knight', 1.7, 1.8, True, -14)
    w.item('key', -24, 11)
    w.locked(3.4, 4.0)
    # the tilting yard before the castle: its portcullis rises once every
    # red coin about the yard is found in one run of the ring. The first
    # ring in the game, so all its coins lie on the ground, in a loop
    w.land(36, 30, 0, 0, plan).flag(-27, 3.4).prop('c-cat', -24, -12, 0, 160).prop('c-treb', -24, 12.5, 0, 200)
    for f in (-21, -7):
        for sd in (-3.2, 3.2):
            w.prop('c-banner', f, sd)
    w.ring_gate(-14, 0, 20, ((-20, -6, 0), (-14, -9.5, 0), (-8, -6, 0), (-6, 2, 0), (-12, 9, 0), (-20, 7, 0)))
    # the moat, and the bridge a crate raises
    w.land(36, 26, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).coins_row(4, -18, 2.4).bridge_up('c-bridge' if False else 'mv-wood')
    w.cw = 36.0
    # THE GATEHOUSE STAIR (3.8): the castle stands on its height, its
    # stair of stone between two towers, an orb on a buttress halfway
    w.field(36, 8, 0).flag(-5, 3.4).heart(-4, -3)

    def gatehouse(w, d):
        for s in (-1, 1):
            w.prop('c-banner', 0.4, s * 2.9, 0, 0).prop('c-lamp', -1.6, s * 3.6, 0, 0)
            w.prop('g-turret', d - 1.0, s * 7.5, 4.0, 0, 1.0)
    w.stair_up(4.0, ('stone', '.7 .7 .74'), -1, gatehouse)
    # the castle's yard, and the light, walls along its cliffs
    w.field(36, 8, 0).flag(-5, 3.4)
    w.prop('c-flag', -1.5, 4.4).prop('c-flag', -1.5, -4.4)
    w.land(36, 30, 0, 0, plan).place(-21.5, -9).prop('g-turret', -24, 14.5).prop('g-turret', -8, 14.5).orb(-8, 9).orb(-24, 8)
    w.foe('walk', 'c-knight', 1.7, 2.2, -20, 2, -20, 10).mirror_gate()
    w.battlements(38, every=8)
    # THE KEEP STAIR (3.8): up again, to the keep's court on the top of
    # the heights, where Sir Grimwald waits
    w.field(36, 8, 0).flag(-5, 3).heart(-5, -3).pet('pig', -4, 9)
    w.battlements(8, tower=None)

    def keepfoot(w, d):
        for s in (-1, 1):
            w.prop('c-banner', 0.4, s * 2.9, 0, 0).prop('g-turret', d - 1.4, s * 8.0, 3.2, 0, 0.9)
    w.stair_up(3.2, ('stone', '.7 .7 .74'), 1, keepfoot)
    w.field(36, 36, 0).orb(-30, 8).orb(-30, -8).coins_ring(-18, 0, 10, 14)
    w.battlements(36, every=6)
    w.cap(36, 0.001)
    # the keep, over the last field, seen from the tilting yard on
    w.landmark('g-tower', 7, 0, 1.3).landmark('g-turret', 6, -11, 1.1).landmark('g-turret', 6, 11, 1.1)
    w.pillars(('c-banner', 'g-turret', 'c-banner', 'c-lamp'))
    w.boss('charge', 'c-knight', 3, 3.0, 1.8, 'Sir Grimwald')
    w.goal(-4)
    return w


def hollow():
    """World 4: a wood by night: a graveyard, ghosts among the trees, a
    ravine only a portal crosses, pumpkin beds, the vampire's hall."""
    w = World('Haunted Hollow', '#4a3f68', '#2c2a4a', '#b9a8e8', '#5c587c', (26, 74), (0.3, -0.8, 0.5), -2.6, -10, 9, 'none', 'block-grass', 4)
    w.sky('dusk')
    w.pave, w.wall, w.ground, w.trees = 'g-wall', 'g-wall', 'wood', ('g-pine', 'g-fall', 'g-pine', 'pine', 'g-fall')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot = ('sprig', 'g-broken', 'stones', 'mushrooms', 'sprig', 'g-broken', 'stones'), ('g-rocks', 'd-rocks')
    plan = PLANS['hollow']
    # the graveyard
    w.z = 20.0
    w.field(34, 38, 4, [(s * 9, f) for s in (-1, 1) for f in (8, 16, 24, 32)])
    w.cap(34, -38)
    sx, sz = w.at(-25)
    w.start = (sx, w.y + 1, sz, w.h % 360)
    w.pend = w.pend[1:]
    w.route = [(sx, w.y, sz, 's', '')]
    w.path = [(sx, w.y, sz)]
    for row, f in enumerate((-30, -26, -22, -18)):
        for col in range(3):
            for s in (-1, 1):
                w.prop(('g-stone', 'g-cross', 'g-decor', 'g-broken')[(row + col) % 4], f, s * (6.0 + 3.2 * col), 0, 0, 1, (0.9, 1.4, 0.5))
    w.prop('g-small', -10, 11, 0, -90, 1.1, (3, 2.6, 3)).prop('g-crypt', -8, -11, 0, 90, 0.8, (4, 3, 3.4))
    for s, f in ((-3.4, -22), (3.4, -22), (-3.4, -8), (3.4, -8)):
        w.prop('g-lamp', f, s, 0, 90 if s > 0 else -90)
    w.lamp(-15, 0, 4, '#ffbe78', 14)
    for s, f in ((4.8, -13), (5.8, -11), (-4.8, -13), (-5.8, -11.4)):
        px, pz = w.at(f, s)
        w.toy_at('g-pumpkin' if s > 0 else 'g-pumpkin2', px, w.y, pz, 30 * f)
    w.coins_row(5, -20, 1.6, -2.2).orb(-28, 4.2).orb(-14, 8).orb(-5, -5)
    w.lever(-3, -6)
    # the wood: ghosts between the trees
    w.field(34, 34, 3, [(s * 8.5, f) for s in (-1, 1) for f in (8, 17, 26)]).flag(-31, 3.2)
    for i, (s, f) in enumerate(((-7, -29), (8, -28), (-12, -22), (12, -21), (6, -17), (-6, -15), (13, -11), (-13, -10), (7, -7), (-9, -5))):
        w.prop(w.trees[i % 5], f, s, 0, 37 * i, 1.0 + 0.1 * (i % 3), (0.9, 4.0, 0.9))
    k = w.foes
    w.foe('fly', 'g-ghost', 1.5, 2.2, -24, -6, -24, 6, 0.4).foe('fly', 'g-ghost', 1.5, 2.6, -11, 6, -11, -6, 0.4).foe('walk', 'g-zombie', 1.7, 1.4, -18, -4, -18, 4)
    w.orb(-19, -9.5).orb(-9, 9.5).coins_ring(-17.5, 0, 3.4, 8).heart(-4, 5).prop('g-fire', -27, 5).lamp(-27, 5, 1.6, '#ff9a50', 9)
    w.arena(k)
    # the ravine, which only a portal crosses
    w.field(34, 10, 0)
    w.drop_edge()
    w.flush()
    ax, az = w.at(-1.6)
    w.river(18)
    w.cw = 34.0
    w.gaps.append((18.0, w.y))
    w.move(18)
    w.field(34, 14, 0)
    bx, bz = w.at(-12.4)
    w.line('portal', ax, w.y, az, float((w.h + 180) % 360), bx, w.y, bz, float(w.h % 360))
    w.pend = [p for p in w.pend if p[0] > -11]
    w.route.append((ax, w.y, az, 'x', ''))
    w.flag(-6, 3.2).orb(-5, -8).orb(-5, 8)
    # the valley turns under a crooked pine; pumpkin beds
    w.landmark('g-fall', 42, 7, 3.0, None, 6.0)
    w.bend(-90)
    for i in range(12):
        s, f = -12 + 8 * (i % 4), -28 + 7.5 * (i // 4)
        if abs(s) > 2.5:
            px, pz = w.at(f, s)
            w.toy_at('g-pumpkin' if i % 2 else 'g-pumpkin2', px, w.y, pz, 40 * i)
    w.prop('g-altar', -26, -10, 0, 40).lamp(-26, -10, 1.8, '#c080ff', 10).orb(-25, 10).orb(-8, -10).pet('bunny', -8, 11)
    w.walker('g-skeleton', 1.6, 1.8, True, -16)
    w.timed(8, -8, 7.6)
    # the swamp, crossed on planks that give way
    w.field(34, 8, 0).heart(-4, -3)
    w.river(18)
    w.crumble(4, 1.4)
    w.move(18 - 4 * 3.8)
    w.cw, w.cd = 34.0, 8.0
    w.field(34, 14, 0).flag(-11, 3.2).orb(-7, 8)
    # THE HILL OF TOMBS (3.8): the vampire's hall is on a hill, and the
    # way up is a stair of old stone between lamps and leaning stones, an
    # orb on a tomb's pillar halfway, an iron fence along the cliffs above
    w.field(34, 6, 0)

    def tombs(w, d):
        for s in (-1, 1):
            w.prop('g-lamp', 0.6, s * 3.2, 0, 90 if s > 0 else -90).prop('g-candles', 0.2, s * 4.6, 0, 0)
            w.prop('g-obelisk', d - 1.6, s * 6.8, 4.4, 0, 1.0).prop('g-stone', 1.4, s * 7.2, 0, 20 * s, 1.0).prop('g-cross', 2.6, s * 9.4, 0, -30 * s, 1.0)
    w.stair_up(4.4, ('stone', '.5 .46 .6'), 1, tombs)
    w.lamp(-1, 0, 3, '#c080ff', 12)
    # THE GHOST BRIDGE (3.8): on the hill a chasm, crossed on floors that
    # come and go by turns, a lamp at either end
    w.field(34, 8, 0).flag(-4, 3.2).prop('g-lamp', -1, -2.8, 0, -90).prop('g-lamp', -1, 2.8, 0, 90)
    w.river(18)
    w.phase_hops(4, 2.8, 1.4, 0.0, 'g')
    w.move(18 - 4 * 4.2)
    w.cw, w.cd = 34.0, 8.0
    w.field(34, 10, 0).orb(-5, 8).prop('g-lamp', -8.6, -2.8, 0, -90).prop('g-lamp', -8.6, 2.8, 0, 90)
    # the old road, and two of the graveyard's lamps by its gate: both must
    # burn at once, so they are lit one after the other in one run (the
    # first torches in the game; Emerald Ruins asks for four)
    w.land(34, 30, 0, 0, plan).place(-21, 8.4).place(-21, -8.4).foe('walk', 'g-skeleton', 1.6, 2.2, -14, -5, -14, 5).coins_row(4, -20, 2.4)
    w.torches(((-6, -9), (-6, 9)), 10)
    # the hall of the vampire
    w.field(34, 8, 0).flag(-5, 3).heart(-5, -3)
    w.field(34, 34, 0).orb(-29, 8).orb(-29, -8).coins_ring(-17, 0, 9, 12)
    w.battlements(76, 'g-fence', 2.8, 'g-lamp', 5)
    w.cap(34, 0.001)
    # the vampire's tomb on the hill, a purple light over it
    w.landmark('g-crypt', 7.5, 0, 1.6, None, 8.5, 0).landmark('g-obelisk', 6.5, -7.5, 1.5).landmark('g-obelisk', 6.5, 7.5, 1.5).lamp(7, 0, 12, '#c070ff', 16)
    w.lamp(-17, 0, 6, '#c070ff', 18)
    w.pillars(('g-obelisk', 'g-column', 'g-obelisk', 'g-lamp'))
    w.boss('slam', 'g-vampire', 4, 3.0, 1.8, 'Count Nocturne')
    w.goal(-4)
    return w


def peaks():
    """World 5: a pass through the snow: a cabin village, a frozen lake, a
    wind that lifts the player up the cliff, the train's yard."""
    w = World('Frostbite Peaks', '#d6e8f6', '#c4d8e8', '#b8b2a8', '#6c7890', (36, 94), (0.5, -0.8, -0.4), -6, -10, 12, 'none', 'block-snow', 5)
    w.sky('day', '#eaf4ff')
    w.pave, w.wall, w.ground, w.trees = 'f-cabin', 'block-snow', 'snow', ('f-tree', 'pine-snow', 'f-tree2', 'tree-snow', 'f-tree')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot, w.foot_size = ('f-pile', 'stones', 'f-pile'), ('f-rocks2', 'f-rocks'), 0.7
    plan = PLANS['peaks']
    w.opening(36, 40, 27, 5, [(s * 9, f) for s in (-1, 1) for f in (10, 18, 26, 34)])
    for s, f, t in ((-11, -31, 80), (11, -30, -80), (-11.5, -19, 95), (11.5, -18, -100)):
        w.prop('y-house' if t > 0 else 'y-house2', f, s, 0, t, 0.95, (5.0, 4.0, 5.0))
    w.prop('f-xmas', -20, -6.4, 0, 0, 1.2, (1.6, 5, 1.6)).prop('f-sled', -12, -6, 0, 40).prop('f-reindeer', -9.4, -6.4, 0, 160).prop('f-bench', -24, 6, 0, -90)
    for s, f in ((-4, -25), (4, -25), (-4, -6), (4, -6)):
        w.prop('f-lantern', f, s)
    for s, f, m in ((-5.2, -19, 'f-present'), (-7.4, -18, 'f-present2'), (-6.8, -22.4, 'f-present'), (6, -13, 'f-present2'), (7, -10, 'f-present')):
        px, pz = w.at(f, s)
        w.toy_at(m, px, w.y, pz, 25 * f)
    w.coins_row(5, -24, 1.4, 2.2).orb(-31, 4).orb(-14, 9).orb(-5, -9)
    w.lever(-3, 6)
    # the snowmen's field, and the nutcrackers
    w.land(36, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-27, 3.4)
    k = w.foes
    # two that cross the field from corner to corner, and one across it
    w.foe('walk', 'f-nut', 2.0, 2, -24, -6, -9, 6).foe('walk', 'f-man', 1.6, 2.2, -9, -6, -24, 6).foe('walk', 'f-nut', 2.0, 1.8, -16, -7, -16, 7)
    w.coins_ring(-12, 0, 4, 8).arena(k)
    # a frozen lake: a strip of ice, and snowflakes that cross it
    w.field(36, 8, 0)
    w.river(22)
    w.plat(4.4, 22, 0, 0, 0, None, 1.0, 'ice').hazard('f-flake', 1.6, 2.6, 3, -15.6, 0.9).hazard('f-flake', 1.6, 3.0, 3, -6.6, 0.9).coins_row(3, -19, 4.4).orb(-11, 0)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 14, 0).flag(-11, 3.4).heart(-11, -3.4)
    # the valley turns under a great snowy pine: the fishers' camp
    w.landmark('f-tree2', 44, -7, 3.4, None, 6.0)
    w.bend(90)
    w.prop('y-camp', -20, 9).prop('y-logs', -18, 11).prop('d-tent', -22, 12, 0, -60).prop('y-fish', -17, 7.6)
    for s, f in ((-11, -28), (-13, -20), (-9, -12), (12, -8), (10, -28), (-14, -7)):
        w.prop(w.trees[(int(s) + int(f)) % 5], f, s, 0, 40 * s, 1.05, (0.9, 4.0, 0.9))
    w.orb(-26, -8).orb(-8, 9).walker('f-man', 1.6, 2.0, True, -15).coins_ring(-18, 0, 4.5, 8).pet('penguin', -9, -11)
    # the cliff, and the wind up it
    w.climb(6.0)
    w.field(36, 12, 0).flag(-9, 3.4).orb(-5, 8)
    # THE FERRY (3.8): over a frozen river too wide to jump, a raft that
    # waits at a lantern either end
    w.field(36, 6, 0).prop('f-lantern', -1, -2.6, 0, 0).prop('f-lantern', -1, 2.6, 0, 0)
    w.river(24)
    w.ferry(24 - 0.7 - 3.0, 0.0, model='mv-blue', size=(3.0, 0.7, 3.0))
    w.move(0.35)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 10, 0).flag(-5, -3.4).heart(-5, 3.4).prop('f-lantern', -1.4, -2.6, 0, 0).prop('f-lantern', -1.4, 2.6, 0, 0)
    # the plateau, its two crates
    w.land(36, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).prop('f-loco', -24, 13, 0, 90, 1.2, (2.4, 3, 5)).prop('f-wagon', -19, 14.6, 0, 90, 1.2).two_crates()
    # the train's yard, then the gorge: blocks of ice, red and blue, and a
    # switch on the near bank that swaps them. Every block is in sight
    # before the first jump; the red stand at first and lead aside to an
    # orb on a pillar of ice (the first switch blocks in the game)
    w.land(36, 26, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).coins_row(4, -18, 2.4)
    w.field(36, 8, 0).flag(-5, -3.4)
    w.river(18)
    w.pillar(10.8, 11.6, 3.4, 3.4)
    w.branch()
    w.sblock('r', 2.3, 6.4).sblock('r', 6.5, 9.4)
    w.node(*w._p(10.8, 11.6)).orb(10.8, 11.6)
    w.back()
    w.switch(-3.0, 4.0, 'blue')
    w.sblock('b', 2.3, 0).sblock('b', 6.9, -1.2).sblock('b', 11.5, 0)
    w.coins_row(3, 2.3, 4.6, 0, 1.6)
    w.move(18)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 10, 0).flag(-7, 3).heart(-7, -3)
    # THE ICE STAIR (3.8): the last climb of the pass, a stair cut in the
    # ice between candy canes and snowmen, an orb on a pillar of ice beside
    # it, up to the general's parade ground at the top of the peaks
    w.field(36, 6, 0)

    def icefoot(w, d):
        for s in (-1, 1):
            w.prop('f-cane' if s > 0 else 'f-cane2', 0.4, s * 2.9, 0, 0).prop('f-lantern', -1.4, s * 3.8, 0, 0)
            w.prop('f-snowman', 1.6, s * 7.6, 0, 180 + 30 * s, 1.0, (1.2, 1.8, 1.2)).prop('f-tree2', d - 1.6, s * 8.6, 4.8, 40 * s, 1.1)
    w.stair_up(4.8, ('ice', '.8 .9 .98'), -1, icefoot)
    # the general's parade ground
    w.field(36, 36, 0).orb(-30, 8).orb(-30, -8).coins_ring(-18, 0, 10, 14)
    w.cap(36, 0.001)
    # the general's tree, over his parade ground
    w.landmark('f-xmas', 7, 0, 2.4)
    w.pillars(('f-cane', 'f-xmas', 'f-cane2', 'f-lantern'))
    w.boss('storm', 'f-nut', 4, 3.4, 1.6, 'General Frostnut')
    w.goal(-4)
    return w


def sweets():
    """World 6: cake, pancakes, doughnuts that turn and jelly that throws."""
    w = World('Sweet Skies', '#ffd8e6', '#ffb4d0', '#b8ac9c', '#7c6676', (34, 92), (0.4, -0.8, -0.4), -12, -10, 17, -6, 's-cake', 6)
    w.sky('candy')
    pr = ('s-lolly', 's-icecream', 's-popsicle', 's-popsicle2', 's-cupcake', 's-muffin', 's-straw', 's-cherry', 's-cream')
    so = ('s-icecream', 's-cupcake', 's-muffin')
    fr = ('s-apple', 's-orange', 's-pine', 's-melon', 's-banana', 's-tomato', 's-straw', 's-mushroom')
    w.wall = 's-waffle'
    w.pave = 's-cookie'
    w.begin(15, 14, pr, 13, so)
    w.coins_row(4, -10, 2).orb(-8, 4).orb(-8, -4).prop('s-sundae', -12, 6, 0, 0, 1.4).prop('s-frappe', -12, -6, 0, 0, 1.4)
    w.land(28, 26, 1.8, 0.2, PLANS['sweets'], 'block-snow').place(-19, 8).place(-11.5, -9).foe('walk', 'f-man', 1.6, 2.2, -15, -6, -15, 6).timed(7, -11, 5)
    w.hops(4, 2.8, 1.9, 0.4, 0.6, block='s-cookie').orb_mid()
    w.island(11, 10, 2, 0.4, pr, 8, so, 's-cake2').walker('f-man', 1.6, 1.8).orb_mid(1.1, 3).coins_ring(-5, 0, 2.4, 6).flag(-2.2, -3)
    w.turner(1.5, 0.2, 30, 's-plate').turner(1.5, 0.3, -30, 's-plate').orb(-1.5, 0, 1.3)
    w.turn(45)
    w.island(10, 10, 1.6, 0.3, fr, 7, (), 's-pizza', 0.8).flag(-7, 2.6).orb(-3, -2.8).foe('walk', 'f-man', 1.6, 2.4, -5, -3, -5, 3)
    w.spring(9, 9, 4.6, 1.0, kind='mush', island=(pr, 6, so, 's-pie')).orb_mid(1.2).flag(-1.6, -2.6)
    w.branch().turn(-90)
    w.x, w.z = w.cx, w.cz
    w.move(4.5)
    w.hops(3, 2.2, 2.2, 0.5, 0.6, block='s-waffle').orb_mid()
    w.island(8, 8, 2, 0.3, pr, 5, (), 's-cake').orb(-4, 2.4).pet('bee', -4)
    w.back()
    w.turn(-45)
    w.phase_hops(5)
    w.island(11, 11, 1.6, 0.3, fr, 8, (), 's-cheese').orb(-9.4, 0).heart(-9.4, 3).foe('walk', 'f-man', 1.6, 2.2, -8, -3.6, -8, 3.6).foe('walk', 'f-man', 1.6, 2.6, -4, 3.6, -4, -3.6).orb(-6, 0, 1.2).flag(-1.8, 3)
    w.ferry(10, 2, model='s-plate', size=(3, 0.3, 3))
    w.island(9, 9, 0.35, 0, pr, 5, so, 's-cake2').orb_mid()
    w.turn(90)
    w.crumble(3, 1.5, 0.3).orb(-1.2, 0, 1.2)
    w.plat(4, 14, 1.5, 0.2, 0, 's-choc', 0.8).hazard('s-tomato', 1.3, 3, 3, -10, 0, 1.2).hazard('s-tomato', 1.3, 3.4, 3, -4.6, 0, 1.2).coins_row(3, -12.4, 4).orb(-7.4, 0)
    w.island(10, 10, 0.4, 0.2, fr, 7, (), 's-choc').flag(-7, -2.6).heart(-3, 3).orb(-3, -3)
    w.spring(8, 8, 4.8, 1.0, kind='mush', island=(pr, 5, so, 's-cake2')).orb_mid(1.2)
    w.turn(90)
    w.spring(8, 8, 4.8, 1.0, kind='mush', island=(pr, 5, so, 's-cake')).orb_mid(1.2).foe('walk', 'f-man', 1.6, 2.2, -4, -2.4, -4, 2.4)
    w.turner(1.6, 0.2, 40, 's-plate').hops(4, 2, 2.5, 0.5, 0.7, block='s-cookie').orb_mid()
    w.island(12, 11, 2, 0.4, fr, 9, (), 's-pie').foe('walk', 'f-man', 1.6, 2.8, -7.6, -4, -7.6, 4).foe('walk', 'f-man', 1.6, 2.8, -3.6, 4, -3.6, -4).orb(-5.6, 0, 1.2).flag(-1.6, -3).prop('s-hotdog', -6, 4.6, 0, 80).prop('s-taco', -6, -4.8, 0, 60)
    w.branch().turn(90)
    w.x, w.z = w.cx, w.cz
    w.move(5.5)
    w.crumble(2, 1.6, 0.4).orb(-1.2, 0, 1.2)
    w.plat(4, 4, 1.8, 0.5, 0, 's-waffle').orb_mid(1.1, 0.8).heart(-2, -0.8)
    w.back()
    w.lift(6.5, model='s-plate', size=(3, 0.3, 3))
    w.plat(5, 5, 0.35, 0, 0, 's-waffle').orb_mid()
    w.turn(-45)
    w.hops(5, 2, 2.5, 0.6, 0.8, block='s-pancakes').orb_mid()
    w.island(10, 10, 2.2, 0.3, pr, 7, so, 's-cake2').hazard('s-tomato', 1.3, 3.6, 4, None, 0, 1.2).orb(-2, 0).prop('s-soda', -8, 4, 0, 0, 1.2).prop('s-fries', -8, -4, 0, 0, 1.2)
    w.ferry(11, -1, model='s-plate', size=(3, 0.3, 3))
    w.land(26, 24, 1.6, 0.2, PLANS['sweets'], 'block-snow').place(-19, 8.4).place(-11.5, -8.4).coins_row(5, -20, 2.4).two_crates()
    w.island(9, 8, 0, 0, pr, 4, so, 's-cake').flag(-5, 2.6).heart(-5, -2.6)
    w.island(26, 26, 1.6, 0.2, (), 0, (), 'block-snow').orb(-22, 6).orb(-22, -6).coins_ring(-13, 0, 9, 12)
    w.pillars(('s-lolly', 's-cupcake', 's-popsicle', 's-icecream'))
    w.boss('charge', 'f-man', 4, 2.9, 1.8, 'Baron Gingersnap')
    w.goal(-2.6)
    # a sundae on a cake in the middle of it all: the way winds round it
    w.centerpiece('s-cake2', 14, (('s-sundae', 2.6, 0, 0, 0), ('s-lolly', 1.8, 4.5, 4.5, 0), ('s-lolly', 1.8, -4.5, -4.5, 0),
                                  ('s-cupcake', 2.0, -4.5, 4.5, 0), ('s-cupcake', 2.0, 4.5, -4.5, 0)))
    w.vistas(13, 's-cake2', ('s-lolly', 's-icecream', 's-popsicle', 's-cupcake', 's-pine', 's-fries', 's-straw'), ('s-sundae', 's-donut', 's-donut2', 's-burger', 's-bread') + ('y-shop',))
    return w


def works():
    """World 7: belts, cogs, saws, lifts, and a gate a crate must hold open."""
    w = World('Clockwork Works', '#c8c2b6', '#6a6470', '#d0bc9c', '#6c6872', (30, 84), (0.4, -0.8, -0.4), -12, -10, 17, -6, 'w-brass', 7)
    # 3.9: brass ground under a steel-blue sky; it was taupe in a brown
    # haze, the one isle with no colour of its own to set its machines off
    w.sky('day', '#d8dce4')
    pr = ('w-machine', 'w-machine2', 'w-fort', 'w-hopper', 'w-box', 'w-cone', 'w-warn', 'w-screen', 'w-screen2')
    so = ('w-machine', 'w-machine2', 'w-fort', 'w-hopper', 'w-box', 'w-screen')
    w.wall = 'w-brass'
    w.pave = 'w-piston'
    w.begin(16, 14, pr, 10, so)
    w.prop('w-crane', -10, 10, -3, 30).prop('w-arm', -6, -9.4, -2).coins_row(4, -10, 2).orb(-8, 4).orb(-8, -4)
    w.land(28, 26, 1.8, 0.2, PLANS['works']).place(-19, 8).place(-11.5, -9).flag(-23.5, -3).foe('walk', 'w-oopi', 1.5, 2, -17, -6, -17, 3).mirror_gate()
    w.belt(10, 2.2, 3).orb_mid()
    w.island(11, 10, 0, 0, pr, 6, so).walker('w-oopi', 1.5, 1.8).orb_mid(1.1, 3)
    w.turner(1.4, 0.2, 35, 'w-cog').turner(1.4, 0.3, -35, 'w-cog').turner(1.4, 0.3, 35, 'w-cog').orb(-1.5, 0, 1.3)
    w.island(10, 10, 1.5, 0.2, pr, 5, so).hazard('saw', 2.4, 3, 3.8, None, 0.6).flag(-8.4, 3).orb(-2, 0)
    w.turn(90)
    w.belt(12, -2.4, 3).orb(-2, 0)
    w.plat(5, 5, 0, 0).heart(-2.5, 1.4)
    w.lift(6, model='mv-blue', size=(3, 0.7, 3))
    w.puzzle(13, 12, 0.35, 0, pr, 5, so).orb(-9, 4).orb(-1.2, 0, 1.2)
    w.island(9, 9, 0, 0, pr, 4, so).flag(-6.4, -2.6).orb(-3, 2.6)
    w.branch().turn(90)
    w.x, w.z = w.cx, w.cz
    w.move(4.5)
    w.turner(1.5, 0.2, 45, 'w-cog').hops(2, 2.2, 2.2, 0.5, 0).orb_mid()
    w.island(8, 8, 2, 0.4, ('w-box', 'w-cone', 'w-warn'), 5).orb(-4, 2.4).pet('dog', -4)
    w.back()
    w.turn(-90)
    w.plat(4, 14, 0, 0, 0, None, 1.0).hazard('saw', 2.4, 3, 3, -10.4, 0.6).hazard('saw', 2.4, 3.4, 3, -4.6, 0.6).coins_row(3, -12.6, 4.2).orb(-7.6, 0)
    w.island(10, 10, 0, 0.2, pr, 5, so).foe('walk', 'w-oopi', 1.5, 2.2, -7, -3, -7, 3).foe('walk', 'w-oopi', 1.5, 2.2, -3, 3, -3, -3).orb(-5, 0, 1.2)
    w.spring(9, 9, 4.8, 1.0, island=(pr, 4, so)).orb_mid(1.2).flag(-2, 2.8)
    w.hops(5, 2, 2.4, 0.5, 0.6).orb_mid()
    w.turn(90)
    w.ferry(11, 2, model='mv-blue', size=(3, 0.7, 3))
    w.plat(5, 5, 0.35, 0).orb_mid().heart(-1.4, -1.4)
    w.belt(9, 3, 3, 0.3).orb_mid(1.8)
    w.plat(4, 4, 3.2, 0.3)
    w.turner(1.5, 0.3, -45, 'w-cog').crumble(2, 1.5, 0.3).orb(-1.2, 0, 1.2)
    w.island(11, 11, 1.6, 0.3, pr, 6, so).foe('fly', 'bomb', 0.9, 2.6, -8, -3.6, -8, 3.6, 0.6, 1.4).foe('walk', 'w-oopi', 1.5, 2.4, -3.4, 3.6, -3.4, -3.6).orb(-5.6, 0, 1.2).flag(-1.6, -3)
    w.branch().turn(90)
    w.x, w.z = w.cx, w.cz
    w.move(5.5)
    w.turner(1.5, 0.3, 50, 'w-cog').turner(1.5, 0.4, -50, 'w-cog').orb(-1.5, 0, 1.3)
    w.plat(4, 4, 1.6, 0.4).orb_mid().heart(-2, 1)
    w.back()
    w.turn(-90)
    w.lift(7, model='mv-blue', size=(3, 0.7, 3))
    w.plat(4, 4, 0.35, 0)
    w.plat(4, 12, 0.3, 0, 0, None, 1.0).spikes(-8.4, 4).spikes(-3.4, 4).orb(-5.8, 0).coins_row(2, -10.4, 4.6)
    w.island(10, 10, 0.3, 0, pr, 5, so).hazard('saw', 2.4, 3.4, 4, -6.4, 0.6).hazard('saw', 2.4, 3.8, 4, -2.6, 0.6).orb(-8.6, -3).flag(-8.6, 3)
    w.turner(1.5, 0.3, 40, 'w-cog').turner(1.5, 0.3, -40, 'w-cog').orb(-1.5, 0, 1.3)
    w.land(26, 24, 1.6, 0.2, PLANS['works']).place(-19, 8.4).place(-11.5, -8.4).coins_row(5, -20, 2.4).bridge_up()
    w.island(9, 8, 0, 0, pr, 4, so).flag(-5, 2.6).heart(-5, -2.6)
    w.island(26, 26, 1.6, 0.2, (), 0, ()).orb(-22, 6).orb(-22, -6).coins_ring(-13, 0, 9, 12)
    w.pillars(('w-tall', 'w-cone', 'w-hopper', 'w-warn'))
    w.boss('storm', 'w-oopi', 4, 2.8, 1.9, 'The Foreman')
    w.goal(-2.6)
    # the works' great crane, in the middle of it all
    w.centerpiece('w-brass', 14, (('w-crane', 1.4, 0, 0, 0), ('w-tall', 1.2, 4.5, 4.5, 0), ('w-tall', 1.2, -4.5, -4.5, 0), ('w-hopper', 1.6, -4.5, 4.5, 0)))
    w.vistas(13, 'w-brass', ('w-box', 'w-hopper', 'w-cog2', 'w-cog3', 'w-warn', 'w-magnet', 'w-piston', 'pipe', 'w-lift'), ('w-tall', 'w-scan', 'w-pipe', 'w-arm2', 'w-crane', 'w-arm', 'mv-conveyor') + ('y-plant', 'y-water', 'y-turbine', 'y-chimney'))
    return w


def caverns():
    """World 8: under the mountain: a miners' camp, crystal halls, a black
    river on planks that give way, light that must be led to the dark."""
    w = World('Crystal Caverns', '#1e2a3e', '#16202f', '#9ab4d0', '#62708c', (24, 70), (0.2, -0.9, 0.3), -6, -10, 9, 'none', 'd-stone', 8)
    w.sky('deep')
    w.pave, w.wall, w.ground, w.trees = 'g-wall', 'd-stone', 'cave', ('d-rocks', 'd-column', 'd-crystal', 'd-stones', 'd-crystal2')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot = ('d-crystal3', 'd-stones', 'x-rock2', 'd-mush', 'd-stones'), ('d-rocks', 'x-rock2', 'd-crystal2')
    w.CLIFF = 8.0
    plan = PLANS['caverns']
    w.opening(34, 38, 25, 4, [(s * 9, f) for s in (-1, 1) for f in (8, 16, 24, 32)])
    w.prop('d-tent', -24, 10, 0, -70, 1.1).prop('d-tent', -18, 11.5, 0, -110, 1.0).prop('d-fire', -21, 7.4).prop('d-table', -12, 9, 0, 20, 1, (2.0, 1.0, 1.2)).prop('d-cart', -13, -10, 0, 60, 1, (2, 2, 3))
    for s, f in ((-4, -24), (4, -24), (-4, -7), (4, -7)):
        w.prop('d-column', f, s, 0, 0, 1, (1, 4, 1))
    for s, f, m in ((-7, -20, 'd-crystal'), (-11, -28, 'd-crystal2'), (12, -30, 'd-crystal3'), (-12, -6, 'd-crystal2'), (12, -6, 'd-crystal')):
        w.prop(m, f, s, 0, 50 * s, 1, (1.6, 1.6, 1.6))
    for s, f, m in ((7, -14, 'd-barrel'), (8.4, -15, 'd-pot'), (-6, -15, 'd-barrel'), (-7.4, -13, 'd-potion')):
        px, pz = w.at(f, s)
        w.toy_at(m, px, w.y, pz, 25 * f)
    w.lamp(-20, 4, 5, '#ffb060', 16).lamp(-8, -6, 4, '#78d8ff', 14)
    w.coins_row(5, -21, 1.6, -2.2).orb(-28, 4).orb(-17.5, -8).orb(-5, 8)
    w.lever(-3, -6)
    # the orcs' hall
    w.land(34, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-27, 3.4).lamp(-15, 0, 6, '#b080ff', 18)
    k = w.foes
    # two orcs across the hall, and a skeleton down the middle of it
    w.foe('walk', 'y-orc', 1.7, 2, -21, -7, -21, 7).foe('walk', 'g-skeleton', 1.6, 2.2, -25, 0, -6, 0).foe('walk', 'y-orc', 1.7, 1.8, -10, 7, -10, -7)
    w.arena(k)
    # the black river
    w.field(34, 8, 0).lamp(-3, 0, 4, '#78ffd0', 12)
    w.river(20)
    w.crumble(2, 1.3).turner(1.5, 0, 40).crumble(1, 1.4)
    w.move(20 - 2 * 3.7 - 4.5 - 3.8)
    w.cw, w.cd = 34.0, 8.0
    w.field(34, 14, 0).flag(-11, 3.2).orb(-7, 8).heart(-11, -3)
    # the way turns by a lake of crystals, under a great one that glows; a
    # key lies among them, up on a ledge
    w.landmark('d-crystal3', 42, 7, 5.0, None, 7.0).lamp(42, 7, w.CLIFF + 4, '#78d8ff', 18)
    w.bend(-90)
    for i, (s, f) in enumerate(((-11, -27), (-7, -29), (9, -28), (12, -22), (-13, -15), (13, -9), (-10, -6), (9, -5))):
        w.prop(('d-crystal', 'd-crystal2', 'd-crystal3', 'd-mush2')[i % 4], f, s, 0, 50 * i, 1.2, (1.6, 2.0, 1.6))
    w.lamp(-24, 8, 4, '#78d8ff', 14).lamp(-9, -8, 4, '#ff90d0', 14)
    w.coins_ring(-17, 0, 5, 10).orb(-24, -12).walker('g-skeleton', 1.6, 1.8, True, -13).pet('fox', -7, 11)
    w.plinth(-25, 7, 1.2, 2.4).item('key', -25, 7, 0.9, '', 1.2)
    w.locked(3.4, 4.0)
    # the hall of light
    w.land(34, 30, 0, 0, plan).place(-21.5, -9).flag(-27, 3.4).lamp(-16, 0, 6, '#b080ff', 16)
    w.foe('walk', 'y-orc', 1.7, 2.0, -20, 1, -20, 9).orb(-8, 9).mirror_gate()
    # THE CRYSTAL STAIR (3.8): up through the rock to the old mine, a
    # stair lit by crystals that glow, an orb on a pillar of them halfway
    w.field(34, 6, 0)

    def glow(w, d):
        for s in (-1, 1):
            w.prop('d-crystal' if s > 0 else 'd-crystal2', 0.6, s * 3.4, 0, 30 * s, 1.0, (1.2, 1.6, 1.2)).prop('d-column', 1.6, s * 6.4, 0, 0, 1, (1, 4, 1))
            w.prop('d-crystal3', d - 1.8, s * 7.2, 4.4, 20 * s, 1.4)
        w.lamp(1.0, 0, 3.4, '#78d8ff', 12)
    w.stair_up(4.4, ('stone', '.46 .54 .72'), 1, glow)
    w.lamp(-1, 0, 3.6, '#b080ff', 12)
    # the old mine, dark: three of its lamps by the gate must burn at
    # once, eight seconds each, so they are lit in one run without a stop
    w.land(34, 28, 0, 0, plan).place(-22, 8.4).place(-22, -8.4).lamp(-14, 0, 6, '#78d8ff', 10).coins_row(3, -24, 2.4)
    w.torches(((-12, 9), (-12, -9), (-3, -9)), 8)
    w.field(34, 8, 0).flag(-5, 3).heart(-5, -3)
    # the king's hall
    w.field(34, 34, 0).orb(-29, 8).orb(-29, -8).coins_ring(-17, 0, 9, 12)
    w.battlements(70, 'd-crystal2', 3.5, 'd-crystal3', 4, 1.6)
    w.cap(34, 0.001)
    # the king's crystal, over his hall
    w.landmark('d-crystal2', 8, 0, 3.4).lamp(8, 0, 13, '#ff8060', 18)
    w.lamp(-17, 0, 7, '#ff8060', 20)
    w.pillars(('d-column', 'd-crystal2', 'd-column', 'd-crystal3'))
    w.boss('slam', 'y-orc', 4, 3.0, 1.9, 'King Marrow')
    w.goal(-4)
    return w


def toys():
    """World 9: bricks, cars that cross the road, springs, a truck to beat."""
    w = World('The Toy Box', '#bfe6ff', '#f0d8a0', '#c4bca8', '#6a7284', (34, 92), (0.4, -0.8, -0.4), -11, -10, 17, -5, 't-brick', 9)
    w.sky('day')
    cols = ('t-brick', 't-brickr', 't-bricky', 't-brickg')
    pr = ('t-arcade', 't-claw', 't-wheel', 't-pinball', 't-vend', 't-ball', 't-books', 't-tv', 't-radio', 't-cone', 't-tree', 't-flag', 't-lamp')
    so = ('t-arcade', 't-claw', 't-pinball', 't-vend', 't-tree')
    w.wall = 't-brickr'
    w.pave = 't-brickr'
    w.begin(16, 14, pr, 12, so)
    w.prop('t-loop', -6, 12, -2, 90).prop('t-castle', -10, -11, -2, 20, 1.3).coins_row(4, -10, 2).orb(-8, 4).orb(-8, -4)
    w.land(28, 26, 1.8, 0.2, PLANS['toys']).place(-19, 8).place(-11.5, -9).foe('walk', 'f-nut', 2.0, 2, -15, -6, -15, 6).timed(7, -11, 5)
    for c in cols:
        w.stairs(1, 0.8, 3.2, 2.2, 0.3, c)
    w.orb_mid()
    w.plat(5, 16, 0.4, 0.4, 0, 't-brick4', 1.0).foe('hard', 'y-kart', 1.2, 4, -12, -4.4, -12, 4.4, 0.0).foe('hard', 't-vintage', 1.0, 4.6, -5.6, 4.4, -5.6, -4.4, 0.0).coins_row(3, -14.4, 5.2).orb(-9, 0)
    w.island(11, 10, 0, 0, pr, 7, so).flag(-7, 2.8).orb(-3, -3).walker('f-nut', 2.0, 1.8)
    w.spring(9, 9, 4.6, 1.0, island=(pr, 5, so)).orb_mid(1.2)
    w.branch().turn(-90)
    w.x, w.z = w.cx, w.cz
    w.move(4.5)
    w.hops(3, 2.2, 2.2, 0.5, 0.6).orb_mid()
    w.island(8, 8, 2, 0.4, ('t-ball', 't-books', 't-radio', 't-cone'), 5).orb(-4, 2.4).pet('panda', -4)
    w.back()
    w.turn(45)
    w.hops(5, 2.2, 2.3, 0.5, 0.7, block='t-brick4').orb_mid()
    w.island(12, 11, 2, 0.3, pr, 8, so).foe('walk', 't-loco', 1.1, 1.6, -7.6, -4, -7.6, 4, 0, 0.4).foe('walk', 'f-nut', 2.0, 2, -3.6, 4, -3.6, -4).orb(-5.6, 0, 1.2).heart(-9, 4).flag(-1.6, 3)
    w.turner(1.5, 0.2, 45).turner(1.5, 0.3, -45).orb(-1.5, 0, 1.3)
    w.turn(-45)
    w.portal(13, 2, 10, 10, pr, 5, so).orb_mid()
    w.prop('t-loco', 2, 9, -3, 30).prop('t-cont', 8, 10, -3, 30)
    w.belt(10, 2.6, 3).orb_mid()
    w.plat(5, 14, 0, 0, 0, 't-brick4', 1.0).foe('hard', 't-suv', 1.2, 4.4, -10, 4.4, -10, -4.4, 0.0).foe('hard', 'y-kart', 1.2, 5, -4.4, -4.4, -4.4, 4.4, 0.0).coins_row(2, -12.4, 5).orb(-7.2, 0)
    w.island(10, 10, 0, 0.2, pr, 6, so).flag(-7, -2.8).heart(-3, 3).orb(-3, -3)
    w.turn(90)
    w.crumble(3, 1.5, 0.3).orb(-1.2, 0, 1.2)
    w.plat(5, 5, 1.6, 0.4).orb_mid(1.1, 1)
    w.spring(8, 8, 4.8, 1.0, island=(pr, 4, so)).orb_mid(1.2)
    w.hops(4, 2, 2.5, 0.6, 0.8).orb_mid()
    w.island(12, 11, 2, 0.3, pr, 8, so).foe('walk', 'f-nut', 2.0, 2.4, -7.6, 4, -7.6, -4).foe('walk', 't-loco', 1.1, 1.8, -3.4, -4, -3.4, 4, 0, 0.4).orb(-5.6, 0, 1.2).flag(-1.6, -3)
    w.branch().turn(90)
    w.x, w.z = w.cx, w.cz
    w.move(5.5)
    w.turner(1.5, 0.3, 50).crumble(2, 1.5, 0.3).orb(-1.2, 0, 1.2)
    w.plat(4, 4, 1.6, 0.4).orb_mid().heart(-2, 1)
    w.back()
    w.lift(6.5).plat(4, 4, 0.35, 0)
    w.plat(4, 12, 0.3, 0, 0, 't-brick4', 1.0).spikes(-8.4, 4).spikes(-3.4, 4).orb(-5.8, 0).coins_row(2, -10.4, 4.6)
    w.island(10, 10, 0.3, 0, pr, 6, so).foe('hard', 't-vintage', 1.0, 4.6, -5, -4, -5, 4, 0.0).orb(-2, 3).flag(-8.4, 3)
    w.turner(1.5, 0.3, 45).hops(3, 2, 2.4, 0.5, 0.7).orb_mid()
    w.plat(5, 5, 1.8, 0.3).flag(-2.5, 1.4).heart(-1.4, -1.4)
    w.land(26, 24, 1.6, 0.2, PLANS['toys']).place(-19, 8.4).place(-11.5, -8.4).coins_row(5, -20, 2.4).bridge_up(model='mv-blue')
    w.island(9, 8, 0, 0, pr, 4, so).flag(-5, 2.6).heart(-5, -2.6)
    w.island(26, 26, 1.6, 0.2, (), 0, ()).orb(-22, 6).orb(-22, -6).coins_ring(-13, 0, 9, 12)
    w.pillars(('t-flag', 't-cone', 't-tree', 't-lamp'))
    w.boss('charge', 't-truck', 5, 2.6, 1.7, 'Big Wheels')
    w.goal(-2.6)
    # the toy castle, in the middle of it all
    w.centerpiece('t-bricky', 14, (('t-castle', 2.0, 0, 0, 0), ('t-flag', 1.6, 5, 5, 0), ('t-flag', 1.6, -5, -5, 0)))
    w.vistas(13, 't-bricky', ('t-box', 't-banana', 't-ball', 't-brickg', 't-cone', 't-books', 't-radio', 'star', 'sign', 'jewel'), ('t-tank', 't-bullet', 't-hockey', 't-coaster', 't-tree', 't-stall', 't-lamp', 't-claw') + ('y-helix', 'y-bend', 'y-pipe', 'y-stand', 'y-fire', 'y-tractor', 'y-racer'))
    return w


def station():
    """World 10: high above everything, at half the weight; the last guardian."""
    w = World('Star Station', '#141428', '#141428', '#e8ecff', '#5a5e7c', (40, 110), (0.4, -0.7, -0.5), -14, -5.5, 18, 'none', 'x-floor', 10)
    w.sky('galaxy')
    pr = ('x-gen', 'x-barrel', 'x-comp', 'x-cont', 'x-dish2', 'x-planet', 'x-turret', 'x-rock2')
    so = ('x-gen', 'x-barrel', 'x-cont')
    w.wall = 'x-floor'
    w.pave = 'w-floor'
    w.begin(16, 14, pr, 10, so)
    w.prop('x-hangar', -7, 14, -2, -90, 1.4).prop('x-rocket', -10, -6, 0, 0, 1, (2.4, 4, 2.4)).prop('x-rocket2', -10, -6, 4).prop('x-rocket3', -10, -6, 8)
    w.prop('x-speeder', 10, 16, 4, 40).prop('x-cargo', 20, -18, 6, 120)
    w.coins_row(4, -10, 2).orb(-8, 4).orb(-5, -4)
    w.lamp(-7, 0, 6, '#9ab8ff', 15)
    w.land(28, 26, 1.8, 0.2, PLANS['station']).place(-19, 8).place(-11.5, -9).foe('walk', 'x-alien', 1.7, 2, -14, -6, -14, 6).lever(-8, -8)
    w.hops(3, 3, 4.2, 0.8, 0.8, block='x-floor').orb_mid()
    w.island(11, 10, 4, 0.6, pr, 6, so).walker('x-alien', 1.7, 1.8).orb_mid(1.1, 3).coins_ring(-5, 0, 2.4, 6)
    w.turner(3.4, 0.6, 30, 'x-pad').turner(3.4, 0.8, -30, 'x-pad').orb(-1.5, 0, 1.6)
    w.turn(45)
    w.island(10, 10, 4, 0.6, pr, 5, so).flag(-7, 2.6).orb(-3, -2.8).flyer('x-ufo2', 1.0, 2.6, 3.6)
    w.prop('x-meteor', 0, 11, 2).prop('x-meteor2', 6, -11, 5)
    w.hops(4, 2.4, 4.8, 1.4, 1.0, block='x-floor').orb_mid()
    w.branch().turn(90)
    w.hops(2, 2.4, 4.4, 1.0, 0, block='x-floor')
    w.island(8, 8, 4, 0.6, ('x-comp', 'x-planet', 'x-dish2'), 4).orb(-4, 2.4).orb(-6.4, -2.4).pet('tiger', -4)
    w.back()
    w.turn(-45)
    w.island(11, 11, 4.4, 1.0, pr, 5, so).foe('walk', 'x-alien', 1.7, 2.2, -7.6, -3.6, -7.6, 3.6).foe('walk', 'x-alien', 1.7, 2.2, -3.4, 3.6, -3.4, -3.6).orb(-5.4, 0, 1.2).heart(-9, 3.6).flag(-1.6, 3)
    w.ferry(14, 4, model='x-pad', size=(3, 0.4, 3))
    w.plat(5, 5, 0.35, 0).orb_mid()
    w.crumble(3, 3.6, 0.8).orb(-1.2, 0, 1.6)
    w.island(10, 10, 4, 0.8, pr, 5, so).hazard('x-meteor2', 2.2, 3, 4, None, 1.0).orb(-2, 0).flag(-8.4, -3)
    w.prop('x-glass', -4, 12, -3, -90, 1.2).prop('x-dish', -8, -10, -1, 30, 1.6)
    w.turn(-90)
    w.spring(9, 9, 8, 1.4, island=(pr, 4, so)).orb_mid(1.2)
    w.hops(5, 2.2, 5.0, 1.4, 1.2, block='x-floor').orb_mid()
    w.plat(5, 5, 4.4, 1.0).heart(-2.5, 1.4).orb_mid(1.1, -1.2)
    w.turn(45)
    w.plat(4, 16, 3, 0.4, 0, None, 0.8).hazard('x-meteor', 2.4, 3, 3.4, -11.6, 1.0).hazard('x-meteor2', 2.2, 3.4, 3.4, -5.4, 1.0).coins_row(3, -14.4, 4.6).orb(-8.4, 0)
    w.island(11, 10, 3, 0.4, pr, 5, so).flag(-7, 2.8).foe('fly', 'x-ufo', 1.2, 3, -5, -4, -5, 4, 0.5).orb(-2, -3)
    w.branch().turn(90)
    w.x, w.z = w.cx, w.cz
    w.move(5.5)
    w.turner(3.2, 0.8, 45, 'x-pad').crumble(2, 3.4, 0.8).orb(-1.2, 0, 1.6)
    w.plat(4, 4, 3.4, 0.8).orb_mid().heart(-2, 1)
    w.back()
    w.turn(-45)
    w.turner(3.4, 0.8, 40, 'x-pad').turner(3.4, 0.8, -40, 'x-pad').turner(3.4, 0.8, 40, 'x-pad').orb(-1.5, 0, 1.6)
    w.island(11, 11, 4, 0.6, pr, 5, so).foe('walk', 'x-alien', 1.7, 2.6, -7.6, 3.6, -7.6, -3.6).foe('fly', 'x-ufo2', 1.0, 3, -3.4, -3.6, -3.4, 3.6, 0.6).orb(-5.4, 0, 1.2).flag(-1.6, -3)
    w.updraft(9).orb_mid()
    w.hops(5, 2.2, 5.2, 1.4, 1.2, block='x-floor').orb_mid()
    w.plat(5, 5, 4.4, 1.0).flag(-2.5, 1.4).heart(-1.4, -1.4)
    w.land(26, 24, 1.6, 0.2, PLANS['station']).place(-19, 8.4).place(-11.5, -8.4).coins_row(5, -20, 2.4).lever(-8, 8)
    w.island(9, 8, 0, 0, pr, 4, so).flag(-5, 2.6).heart(-5, -2.6)
    w.island(26, 26, 1.6, 0.2, (), 0, ()).orb(-22, 6).orb(-22, -6).coins_ring(-13, 0, 9, 12)
    w.pillars(('x-gen', 'x-barrel', 'x-dish2', 'x-cont'))
    w.boss('mixed', 'x-ufoboss', 6, 2.6, 2.0, 'The Star Guardian')
    w.goal(-2.6)
    # a rocket on its pad, in the middle of it all, taller than anything
    w.centerpiece('x-floor', 14, (('x-rocket', 2.4, 0, 0, 0), ('x-rocket2', 2.4, 0, 0, 9.6), ('x-rocket3', 2.4, 0, 0, 19.2),
                                  ('x-dish', 1.4, 5, 5, 0)))
    w.vistas(14, 'x-floor', ('x-rock', 'x-rock2', 'x-crater', 'x-barrel', 'x-gen', 'x-dish2', 'x-cont'), ('x-racer', 'x-miner', 'x-hangar', 'x-glass', 'x-dish', 'x-struct', 'x-rocket') + ('y-tunnel', 'y-tower', 'y-arch', 'y-lasers'), -10, 10).stars(150)
    return w


def ruins():
    """World 11, the first of the far isles (3.0, rebuilt bigger in 3.2):
    a jungle valley up to a temple precinct 60 m wide and a pyramid with
    the gate home on its top. Its first half teaches one thing at a time
    where a mistake costs nothing: two torches by the camp, switch blocks
    over a chasm, a rope bridge, a see-saw and its crate. Its second half
    asks for them TOGETHER, each puzzle harder than the last: the sun
    crossing (mirrors reached in one colour of the switch blocks each, a
    switch wall in the light between them), the key on a ledge that a
    crate is the step up to, the ring of red coins, the fire crossing
    (three torches and the switch blocks' whole crossing against one
    clock) and the gate of three seals (a crystal lit, a plate held down
    and torches burning, on one gate). The Jade Idol keeps the court
    under the pyramid."""
    w = World('Emerald Ruins', '#a6dccb', '#2c8a74', '#e4e8b8', '#5c7a72', (36, 100), (0.35, -0.8, -0.45), -2.6, -10, 16, 'none', 'j-stone', 11)
    w.sky('day', '#d8ffee')
    w.pave, w.wall, w.ground, w.trees = 'g-wall', 'j-stone', 'jungle', ('j-palm', 'j-plateau', 'j-palm2', 'j-tree', 'j-palm3', 'j-fat')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot = ('j-flower', 'j-flower2', 'j-leafs', 'j-fern', 'tuft'), ('j-rock2', 'rocks')
    plan = PLANS['ruins']
    # the explorers' camp, under the cliff the boat came round. Its gate
    # teaches torches: two, side by side, with time to spare
    w.opening(36, 40, 27, 4, [(s * 9, f) for s in (-1, 1) for f in (8, 16, 24, 32)])
    w.prop('j-tent', -27, -10, 0, 70, 1.0, (3.0, 2.4, 3.0)).prop('j-canvas', -21, -11.5, 0, 95, 1.0, (2.6, 2.2, 2.0)).prop('j-fire', -23, -6.8)
    w.prop('j-stand', -23, -6.8).prop('j-bench', -14, 10.5, 0, -90, 1.0, (2.0, 1.2, 1.2)).prop('j-chest', -17, 11, 0, -100)
    w.prop('j-crate', -30, 9, 0, 10, 1.0, (1.4, 0.9, 0.9)).prop('j-planks', -27, 11.5, 0, 40).prop('j-log', -10, -11, 0, 30, 1.0, (2.6, 0.8, 0.9))
    # (the head by the start looks at the start: until 4.2 it looked south,
    # past it, and its face was only ever seen by walking back round it)
    w.prop('j-head', -33, 13, 0, 240, 1.1, (2.4, 3.4, 2.4)).prop('j-rock', -34, -13, 0, 60, 1.0, (2.4, 3.4, 2.4))
    w.prop('j-pot', -12.5, -5.2, 0, 20).prop('j-pot2', -11.4, -6.1, 0, 70).prop('j-leafs', -36, 4, 0, 30).prop('j-flower2', -35, -6, 0, 0)
    for s, f in ((-4, -24), (4, -24), (-4, -13), (4, -13)):
        w.prop('j-column', f, s, 0, 0, 0.7, (0.8, 2.8, 0.8))
    w.coins_row(5, -22, 1.8, -2.2).orb(-31, 5).orb(-19, -10).orb(-13, 9)
    w.torches(((-8, -9), (-8, 9)), 15)
    # the ruin yard, and what keeps it: the jungle's caterpillars and a
    # guard of bones (crabs keep to the water's edge, 3.2)
    w.land(36, 30, 0, 0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-27, 3.4)
    k = w.foes
    w.foe('walk', 'j-bug', 0.9, 2.4, -16, -7, -16, 7).foe('walk', 'g-skeleton', 1.6, 2.0, -8, 7, -8, -7).foe('walk', 'j-bug', 0.9, 2.2, -22, 5, -22, -8)
    w.coins_ring(-12, 0, 4, 8).arena(k)
    # the gorge: a rope bridge, a flag before it and one after; a canoe
    # drawn up on the bank, lilies on the water
    w.field(36, 8, 0).flag(-4, 3.4)
    w.prop('j-canoe', -3.6, -11.5, 0, 80, 1.0, (1.2, 0.7, 3.6))
    w.river(22)
    w.lilies(22, ((4, -9), (7, 12), (11, -13), (15, 8), (18, -6), (9, 5.5)))
    w.rope_bridge(22)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 14, 0).flag(-11, 3.2).orb(-6, 9).heart(-11, -3)
    w.prop('j-bridge', -13, -13, 0, 90, 1.0)
    w.foe('walk', 'j-crab', 1.0, 2.0, -3.4, -13, -3.4, -5)
    # the valley turns by a stone face; a monkey waits on a ledge of it
    w.landmark('j-obelisk', 42, 7, 2.4, None, 7.0)
    w.bend(-90)
    for i, (s, f) in enumerate(((-11, -27), (-7, -30), (9, -29), (13, -22), (-13, -15), (13, -9), (-10, -6), (8, -5))):
        w.prop(w.trees[i % 6], f, s, 0, 50 * i, 1.0 + 0.1 * (i % 3), (0.9, 4.0, 0.9))
    # the head in the bend's far corner looks across it, at whoever comes
    # up from the south and at whoever goes on west (until 4.2 it looked
    # east, at the cliff, and both saw the back of it)
    w.prop('j-head', -30, 0, 0, 225, 1.6, (3.6, 5.4, 3.6))
    w.coins_ring(-17, 0, 5, 10).orb(-24, -11).walker('j-bug', 0.9, 2.2, True, -13)
    w.plinth(-23, 11, 1.2, 2.4).pet('monkey', -23, 11, 1.2)
    # the switch temple's chasm. On the near bank a switch swaps the
    # blocks at no risk, and both colours' blocks are in sight: the red
    # stand (a side way on them leads to an orb on a pillar), the blue
    # are outlines over the drop
    w.field(36, 8, 0).flag(-5, -3.4)
    w.river(30)
    w.lilies(30, ((5, -12), (12, 9), (20, -10), (26, 13), (15, -14), (3, 15)))
    w.pillar(10.8, 11.6, 3.4, 3.4)
    w.branch()
    w.sblock('r', 2.3, 6.4).sblock('r', 6.5, 9.4)
    w.node(*w._p(10.8, 11.6)).orb(10.8, 11.6)
    w.back()
    w.coins_row(3, 2.3, 4.6, 0, 1.6)
    w.switch(-3.0, 4.0, 'blue')
    w.sblock('b', 2.3, 0).sblock('b', 6.9, -1.2).sblock('b', 11.5, 0)
    w.pillar(16.6, 0, 4.0, 4.0)
    w.node(*w._p(15.4, -0.8)).flag(15.2, 1.4).orb(16.6, -1.2)
    w.switch(17.7, 0.6, 'red')
    w.sblock('r', 21.2, 0).sblock('r', 25.4, -1.2)
    w.coins_row(2, 21.2, 4.2, 0, 1.6)
    w.move(30)
    w.cw, w.cd = 36.0, 8.0
    # the far bank, a crate on it, and the see-saw before the cliff
    w.field(36, 22, 0).flag(-19, 3.4).heart(-19, -3)
    w.seesaw()
    # THE SUN CROSSING (3.2), the first of the isle's combined puzzles: a
    # lamp, a mirror on an islet either side of a stone bridge, and a blue
    # wall in the light between them. Each islet is reached in one colour
    # of the switch blocks, and the light passes only in red
    w.field(36, 18, 0).orb(-12, 9).orb(-9, -9).flag(-14, 3.2)
    w.prop('j-obelisk', -15, -14, 0, 0, 1.0, (1.6, 4.6, 1.6)).prop('j-broken', -15, 14, 0, 40, 1.0, (1.0, 2.6, 1.0))
    w.prop('j-pot', -7, -15.6, 0, 10).prop('j-pot2', -5.8, -16.4, 0, 50).prop('j-urn', -8, 15.5, 0, 0).prop('j-wall', -16.6, -7.5, 0, 0, 1.0, (2.6, 1.4, 0.6))
    w.prop('j-leafs', -3, 15, 0, 0).prop('j-flower2', -2.4, -6.5, 0, 30)
    w.lilies(15, ((3, -6), (11, -4), (5, 6), (12.5, 5), (10.5, 16), (2.5, -16.5)))

    def far_bank(w):
        w.flag(-9, -3.4).orb(-5, -10)
        w.prop('j-urn', -2.6, -5.2, 0, 0).prop('j-urn', -2.6, 5.2, 0, 0).prop('j-pillar', -10, -15, 0, 0, 1.0, (1.0, 3.2, 1.0)).prop('j-debris', -7, -15.5, 0, 60)
    w.sun_crossing(dress=far_bank)
    # the valley turns again, through what is left of a house of stone.
    # The key to the plaza lies on a ledge of its wall, too high to jump
    # onto: the crate by the way is the step up
    w.landmark('j-head', 44, -7, 2.0, None, 7.0)
    w.bend(90)
    for i, (s, f) in enumerate(((10, -29), (13, -21), (12, -10), (-9, -6), (9, -5), (-13, -16))):
        w.prop(('j-column', 'j-palm', 'j-broken', 'j-palm3', 'j-obelisk', 'j-bamboo')[i % 6], f, s, 0, 40 * i, 1.0, (0.9, 4.0, 0.9))
    w.ruin_wall(-33.6, -16.0, (3.6, 3.2, 4.0, 0, 2.8, 3.4, 1.6))
    w.ruin_wall(-32.0, -16.6, (3.2, 2.4, 0, 1.6, 2.8), True)
    w.prop('j-pillar', -27.2, -6.9, 0, 0, 1.0, (1.0, 3.2, 1.0)).prop('j-debris', -25.5, -15, 0, 20).prop('j-pot', -31, -5.6, 0, 0).prop('j-leafs', -22, -15.5, 0, 0)
    w.coins_ring(-17, 0, 5, 10).orb(-25, 11).walker('j-bug', 0.9, 2.4, True, -12)
    w.crate_step(-30.0, -11.5, -1, 6.0, 4.0, 2.4, (-20.0, -4.0))
    w.locked(3.4, 4.0)
    # the plaza of the red ring: eight coins about it, three up on blocks
    w.land(36, 34, 0, 0, plan).place(-11.5, -8.4).flag(-30, 3.4)
    for f, s in ((-19, -8.4), (-3.8, -8.4), (-19, 8.4)):
        w.plinth(f, s, 1.2)
    w.ring(-27, 0, 25, ((-23, -4, 0), (-19, -8.4, 1.2), (-15.5, -2.5, 0), (-7, -4, 0), (-3.8, -8.4, 1.2), (-4.4, 6, 0), (-11.5, 8.4, 0), (-19, 8.4, 1.2)))
    w.timed(7, -14, 4.6)
    # THE FIRE CROSSING (3.2): the lagoon's switch blocks and the torches
    # in one. A torch on each bank and one in the middle, and one gate for
    # the three: the crossing is made against the first torch's time
    w.field(36, 8, 0).flag(-6, -8).heart(-6, 8)
    w.lilies(30, ((4, -8), (9, 7), (14, -9), (20, 9), (25, -8), (27, 12), (8, -14)))

    def fire_bank(w):
        w.flag(-7, -3.4).orb(-5, 11)
        w.prop('j-broken', -6, -12, 0, 0, 1.0, (1.0, 2.6, 1.0)).prop('j-pot', -2.8, -5.4, 0, 0).prop('j-pot2', -3.6, -6.4, 0, 40)
    w.fire_crossing(dress=fire_bank)
    # the valley opens into the temple's precinct, 60 m from cliff to cliff
    w.field(36, 8, 0).flag(-5, 3.4).heart(-5, -3)
    w.taper(60)
    # THE GATE OF THREE SEALS (3.2): light, weight and fire, on one gate.
    # The court's one crate stands in the light and belongs on the plate.
    # A court of flagstones between two rows of pillars
    w.field(60, 40, 0, (), lambda s, f: None if abs(s) < 2.1 else ('s' if abs(s) < 15 and 2 < f < 38 else ('g' if abs(s) < 17 and f < 40 else None)))
    w.orb(-34, 22).orb(-22, 4)
    w.colonnade(-36, -6, 27, 6.0, ('j-pillar', 'j-pillar', 'j-broken'))
    w.ruin_wall(-38.6, -28.0, (2.8, 3.4, 0, 2.2, 1.4)).ruin_wall(-38.6, 18.0, (1.6, 2.6, 0, 3.2, 2.4))
    w.prop('j-head', -4, -15.5, 0, 0, 1.5, (3.2, 5.0, 3.2)).prop('j-head', -4, 15.5, 0, 0, 1.5, (3.2, 5.0, 3.2))
    w.prop('j-pot', -30, 16, 0, 0).prop('j-pot2', -31, 17.2, 0, 30).prop('j-urn', -36, -4.6, 0, 0).prop('j-urn', -6, 21, 0, 0).prop('j-pot', -13, -27.4, 0, 0)
    w.prop('j-leafs', -20, 26, 0, 0).prop('j-flower2', -33, -25, 0, 0).prop('j-debris', -37, 14, 0, 30)
    w.foe('walk', 'g-skeleton', 1.6, 2.0, -24, 6, -24, 22).foe('walk', 'g-skeleton', 1.6, 2.2, -16, 24, -16, 8)
    w.three_seals()
    # the temple's court, and its guardian: a ring of flagstones round
    # worn gravel
    w.field(60, 8, 0).flag(-5, 3.4).heart(-5, -3)
    w.field(60, 40, 0, (), lambda s, f: None if abs(s) < 2.1 else ('g' if math.hypot(s, f - 20) < 17 else ('s' if math.hypot(s, f - 20) < 19.6 else None)))
    w.orb(-33, 14).orb(-33, -14).coins_ring(-20, 0, 12, 16)
    w.pillars(('j-column', 'j-broken', 'j-obelisk', 'j-palm'))
    w.boss('mixed', 'j-idol', 5, 3.0, 1.9, 'The Jade Idol')
    # the pyramid, on a court paved from cliff to cliff, and the gate home
    # on its top
    w.field(60, 62, 0, (), lambda s, f: None if abs(s) < 2.1 and f < 8 else 's')
    w.flag(-59, 3.4)
    for s in (-27, 27):
        w.prop('j-obelisk', -58, s, 0, 0, 1.3, (1.8, 5.6, 1.8)).prop('j-palm', -44, s + (1.2 if s > 0 else -1.2), 0, 40, 1.0, (0.9, 4.0, 0.9))
        w.prop('j-palm3', -20, s + (1.0 if s > 0 else -1.0), 0, 100, 1.1, (0.9, 4.0, 0.9)).prop('j-urn', -57, s * 0.2, 0, 0)
    w.pyramid(-30.0)
    w.cap(60, 0.001)
    w.prop('j-head', 7, 0, 6, 0, 2.8)
    return w


def vale():
    """World 12 (3.1): a farming valley under windmills. Its new piece is
    the domino, Box3D's own bodies falling one on the next: a short line
    across the farmyard, met where nothing is at stake; a giant one that
    falls across the brook as a bridge; a line that winds through the
    orchard; and last a line with one domino gone, carried back to its
    place before the line will fall. Between them the vale's great mill,
    whose sails carry the player up its cliff, and the hogs of the farms.
    Old Tusker keeps the barn."""
    w = World('Windmill Vale', '#bfe3f5', '#3f8fc4', '#fff0c8', '#6a7e8e', (40, 110), (0.45, -0.8, -0.35), -2.6, -10, 18, 'none', 'block-grass', 12)
    w.sky('day')
    # turf for what stands on its own (stones in the pond, the plinths),
    # warm sandstone for what is built: the ruins' cliff stone read as ice
    # under this sky
    w.pave, w.wall, w.ground, w.trees = 'c-stone', 'c-stone', 'farm', ('v-tree', 'v-tree2', 'c-tree', 'v-tree', 'tree', 'v-tree2')
    # 4.0: what grows on its open ground, and what lies at its cliffs' feet
    w.scatter, w.foot = ('v-flower', 'flowers', 'tuft', 'sprig', 'flowers-tall'), ('rocks', 'c-rocks', 'y-rock')
    plan = PLANS['vale']
    # the farmyard: the farmhouse behind the start, the yard's beasts and
    # its harvest about it. Its gate teaches dominoes: a short straight
    # line by the way, its plate before the gate
    w.opening(36, 40, 27, 4, [(s * 9, f) for s in (-1, 1) for f in (8, 16, 24, 32)])
    w.prop('v-house', -35, -9, 0, 90, 1.0, (4.6, 4.0, 4.6)).prop('c-cart', -33, 5.5, 0, 100, 1.0, (2.6, 1.6, 1.6))
    w.prop('y-tractor', -21, -12.5, 0, 30, 1.0, (2.4, 1.8, 1.6)).prop('c-water', -30, 13.5, 0, 90, 0.8)
    for i, (f, s) in enumerate(((-28, -14.5), (-25, -14.5), (-22, -15), (-28, -11.5), (-25, -11.5))):
        w.prop('v-corn', f, s, 0, 40 * i)
    for i, (f, s) in enumerate(((-36, 9), (-26, 3.4), (-13, -4.8), (-30, -4))):
        w.prop('v-chick', f, s, 0, 70 * i)
    w.prop('v-hay2', -14, -12, 0, 0).prop('v-hay', -16, -13.6, 0, 90)
    w.prop('v-hay', -17.5, 12, 0, 20).prop('v-hay2', -36, -2, 0, 80)
    w.orb(-14, -14.2).orb(-37, -14).orb(-31, 10.5)
    w.coins_row(4, -24, 2.0, -2.4)
    w.dominoes(((-21, 6.4), (-8.6, 6.4)), lane=(-19, 2.8))
    w.gate(w.dch).wait_gate(w.dch)
    # the orchard: a line that winds between its trees to the gate's plate
    w.land(36, 30, 0, 0, plan).place(-21, -8.4).place(-11.5, -8.4).flag(-27, 3.4)
    for f, s in ((-24, 12), (-17, 12.5), (-10, 12), (-20, 4.4), (-13, 9.4)):
        w.prop('v-tree', f, s, 0, 30 * f, 0.8, (0.8, 3.0, 0.8))
    w.foe('walk', 'v-hog', 1.2, 2.2, -16, -4, -16, 3).foe('walk', 'v-hog', 1.2, 2.0, -7, 3, -7, -4)
    w.dominoes(((-27.5, 3.2), (-23, 7.4), (-17.5, 7.0), (-14.5, 3.6), (-9.5, 3.0), (-5.6, 6.6)), lane=(-26, 0))
    w.orb(-27, 9).coins_row(3, -20, 3.0, 9.6)
    w.gate(w.dch).wait_gate(w.dch)
    # the brook, and the giant domino that crosses it
    w.field(36, 8, 0).flag(-4, -3.4)
    w.river(12)
    w.giant(12)
    w.orb(-6, 0, 1.1, 0.6)
    w.cw, w.cd = 36.0, 8.0
    w.field(36, 14, 0).flag(-11, 3.2).orb(-6, 9).heart(-11, -3)
    w.prop('v-hay2', -8, -12, 0, 30).prop('v-bench', -12, -13, 0, 90)
    # the vale turns under a windmill on the heights; the cow waits on a
    # stack of hay in the corner of the bend
    w.landmark('v-mill', 42, 7, 1.3, None, 7.0)
    w.bend(-90)
    for i, (s, f) in enumerate(((-11, -27), (-7, -30), (9, -29), (13, -22), (-13, -15), (13, -9), (-10, -6), (8, -5))):
        w.prop(('v-tree', 'v-hay', 'v-tree2', 'v-hay2', 'v-tree', 'v-corn', 'v-tree2', 'v-hay')[i], f, s, 0, 50 * i, 1.0)
    w.coins_ring(-17, 0, 5, 10).orb(-24, -11).walker('v-hog', 1.2, 2.2, True, -13)
    w.plinth(-23, 11, 1.2, 2.4).pet('cow', -23, 11, 1.2)
    w.prop('v-hay', -23, 11, 0.0, 90, 1.1)
    # the millpond: stepping stones, a turning stone and two that crack;
    # a side way over two pillars to an orb
    w.field(36, 8, 0).flag(-5, -3.4)
    w.river(24.8)
    w.pillar(4.4, 7.4, 2.6, 2.6).pillar(9.6, 11.0, 3.0, 3.0)
    w.branch()
    w.node(*w._p(4.4, 7.4)).node(*w._p(9.6, 11.0)).orb(9.6, 11.0)
    w.back()
    w.hops(2, 2.8, 2.4)
    w.turner(1.6)
    w.crumble(2, 1.4)
    w.move(2.2)
    w.cw, w.cd = 36.0, 8.0
    # the great mill's yard, and the mill at the foot of the cliff
    w.field(36, 8, 0).flag(-4, 3.4).heart(-4, -3)
    w.field(36, 20, 0)
    w.place(-12, -9.4).prop('v-hay2', -5, -14, 0, 20).prop('v-hay', -3, -11.5, 0, 70).prop('c-cart', -16, 13, 0, 200, 1.0, (2.6, 1.6, 1.6))
    w.mill(6.0)
    w.orb(-5, 9.1)
    # up on the heights: the cliff path, a mill on the next bend, and the
    # key to the last farm on a stack of hay there
    w.field(36, 16, 0).orb(-10, -9).orb(-4, 9).flag(-12, -3.2)
    # a bench at the top of the climb, looking back down on the pond
    w.prop('v-bench', -3, -13.5, 0, 0).prop('v-hay2', -13, 12.5, 0, 10).prop('v-hay', -10.5, 13.6, 0, 80)
    w.prop('v-pumpkin', -7, -12.4, 0, 30).prop('v-pumpkin', -8.2, -13.4, 0, 110)
    w.landmark('v-mill2', 44, -7, 1.6, None, 7.0)
    w.bend(90)
    # a field of wheat in the bend's far corner, in rows
    for f in (-28.0, -30.0, -32.0):
        for s in (2.5, 4.0, 5.5, 7.0):
            w.prop('v-wheat', f, s, 0, 37 * f + 11 * s)
    for i, (s, f) in enumerate(((-12, -27), (-8, -30), (10, -29), (13, -21), (-13, -14), (12, -10), (-9, -6), (9, -5))):
        w.prop(('v-tree2', 'v-corn', 'v-tree', 'v-wheat', 'v-tree2', 'v-pumpkin', 'v-tree', 'v-corn')[i], f, s, 0, 40 * i, 1.0)
    w.coins_ring(-17, 0, 5, 10).orb(-25, -11).walker('v-hog', 1.2, 2.4, True, -12)
    w.plinth(-25, 11, 1.2, 2.4).item('key', -25, 11, 0.9, '', 1.2)
    w.locked(3.4, 4.0)
    # the last farm: a line with one domino gone, which lies in the pen
    # across the way; set back in its place, the line falls to the plate
    w.land(36, 34, 0, 0, plan).place(-11.5, 8.4).flag(-30, 3.4)
    for f, s in ((-24, 12.2), (-17, 12.2)):
        w.prop('v-fence', f, s, 0, 0, 1.0, (2.6, 1.2, 0.3))
    w.prop('v-fence', -20.5, 13.6, 0, 90, 1.0, (2.6, 1.2, 0.3))
    w.dominoes(((-28, -4.2), (-20, -6.4), (-12, -6.4), (-6.0, -4.2)), gap=6, loose=(-20.5, 9.6), lane=(-26, -0.8))
    w.orb(-30, -9.4).orb(-20.5, 11.6)
    w.gate(w.dch).wait_gate(w.dch)
    # ---- 3.2: the vale opens out, and its second half asks for what the
    # first taught, together
    w.field(36, 8, 0).flag(-5, 3.4).heart(-5, -3)
    w.taper(60)
    # the market square, cobbled: stalls round it, a trough, hedges,
    # lanterns and banners, hogs loose among the stalls. The smallest
    # domino of the quay's chain lies here, by the trough
    w.field(60, 44, 0, (), lambda s, f: 's' if abs(s) < 21 and 5 < f < 40 and not (abs(s) < 2.1) else None)
    for i, (f, s, turn) in enumerate(((-36, -17, 90), (-27, -18.5, 90), (-36, 17, -90), (-27, 18.5, -90), (-13, -18.5, 90), (-13, 18.5, -90))):
        kind = ('v-stall', 'c-stall', 'c-stall2')[i % 3]
        # (the plain stall is a trestle table, with something on it to carry off)
        w.prop(kind, f, s, 0, turn, 1.0, (1.6, 0.9, 2.4) if kind == 'v-stall' else (3.0, 2.8, 2.4))
        if kind == 'v-stall':
            w.prop('v-melon' if s < 0 else 'v-pumpkin', f, s - 0.5, 0.95, 0).prop('v-pumpkin' if s < 0 else 'v-melon', f, s + 0.5, 0.95, 70)
    w.prop('v-trough', -22, -8, 0, 0, 1.0, (4.2, 1.2, 4.2))
    for f, s in ((-39, 8), (-39, -8), (-6, 9), (-6, -9)):
        w.prop('c-lamp', f, s, 0, 0, 1.0, (0.5, 3.0, 0.5))
    for s in (-25, -22.6, -20.2, 20.2, 22.6, 25):
        w.prop('c-hedge', -42.4, s, 0, 0, 1.0, (2.4, 1.6, 1.0))
    w.prop('v-banner', -41.5, -4.6, 0, 0).prop('v-banner2', -41.5, 4.6, 0, 0)
    w.prop('v-cart', -19, 15, 0, 200, 1.0, (2.8, 1.8, 1.6)).prop('v-logs', -8, -21, 0, 20, 1.0, (2.4, 1.2, 1.2))
    w.prop('v-stool', -33.5, -14.6, 0, 10).prop('v-stool', -25.2, 16, 0, 60).prop('v-stool', -14.6, -15.8, 0, 30)
    w.prop('v-melon', -29.5, -15.8, 0, 0).prop('v-melon', -28.2, -15, 0, 80).prop('v-pumpkin', -34.5, 14.8, 0, 40)
    w.prop('v-dog', -24.5, 15.4, 0, 160).prop('v-chick', -17, -4.5, 0, 30).prop('v-chick', -31, 6, 0, 200)
    w.prop('v-hay', -6, 21.5, 0, 30).prop('v-hay2', -8.4, 22.6, 0, 100)
    # the village round it: houses built of the Fantasy Town kit's walls
    # and roofs (build-game-models.py's BUILT), their doors on the square,
    # and what a market day leaves at them
    for f, s, model, long in ((-37, -26.2, 'v-townhouse', 6.6), (-25.4, -26.2, 'v-inn', 9.9), (-12, -26.2, 'v-cottage', 6.6),
                              (-38, 26.2, 'v-cottage', 6.6), (-27, 26.2, 'v-longhouse', 9.9), (-13, 26.2, 'v-townhouse', 6.6)):
        w.prop(model, f, s, 0, 90 if s < 0 else -90, 1.0, (long, 6.0, 3.3))
    w.prop('y-fruit', -32.6, -18.4, 0, 90).prop('y-bread', -23.4, 19.6, 0, -90).prop('y-fruit', -16.6, 19.4, 0, -90)
    w.prop('p-barrel', -20.6, -23.4, 0, 0).prop('p-barrel', -19.4, -22.6, 0, 40).prop('j-crate', -30.2, -23.6, 0, 15)
    w.prop('j-crate', -33.4, 23.4, 0, 60).prop('p-crate', -21.2, 23.2, 0, 20).prop('j-barrel', -9.2, -23.2, 0, 0)
    w.prop('j-pot', -40.2, -23.2, 0, 0).prop('j-pot', -16.2, 23.4, 0, 0).prop('v-flower', -14.6, -23.6, 0, 0).prop('v-flower', -35.2, 23.6, 0, 120)
    # an orb down the alley between two houses, another behind the hay
    w.orb(-32.1, -27.2).orb(-7.4, 26.6).coins_row(5, -38, 2.4, 2.8)
    w.walker('v-hog', 1.2, 2.2, True, -32).walker('v-hog', 1.2, 2.5, True, -10)
    w.flag(-4, 3.4)
    # the quay on the mill race: seven dominoes, each half as tall again
    # as the last, and the giant that falls across the water
    w.field(60, 24, 0, (), lambda s, f: 's' if abs(s) < 4.2 and not (abs(s) < 2.1) else None)
    w.prop('v-sign', -20.5, 2.6, 0, 200).prop('v-bench', -11, -8.5, 0, 90).prop('v-bench', -6, 9.5, 0, -90)
    w.prop('c-water', -4, -23, 0, 90, 1.0, (3.4, 4.6, 3.0)).prop('v-beaver', -1.6, -9, 0, 30).prop('v-logs', -3, -13, 0, 80, 1.0, (2.4, 1.2, 1.2))
    w.prop('v-stump', -8, 14, 0, 0).prop('v-stump', -15, -12.5, 0, 50).prop('v-flower', -18, 12, 0, 0).prop('v-flower', -2.4, 16, 0, 90)
    w.prop('v-cottage', -14.5, -26.2, 0, 90, 1.0, (6.6, 6.0, 3.3)).prop('j-barrel', -10.2, -24, 0, 0).prop('v-hay', -19.4, -24.4, 0, 70)
    w.prop('v-longhouse', -12, 26.2, 0, -90, 1.0, (9.9, 3.4, 3.3)).prop('p-crate', -5.8, 23.6, 0, 30).prop('v-cart', -19.6, 22, 0, 140, 1.0, (2.8, 1.8, 1.6))
    w.heart(-21, -3.4)
    w.river(10)
    w.amplifier(10, (-46, -4.4))
    w.cw, w.cd = 60.0, 8.0
    # the far bank's fields, in beds: carrots, turnips and young corn on
    # one hand, wheat gone gold and melons on the other. A ring of red
    # coins runs the lanes between the beds
    def beds(s, f):
        if 4 < f < 30 and 6 < abs(s) < 26:
            return 'h' if s > 0 and f < 18 else 'g'
        return None
    w.field(60, 34, 0, (), beds).flag(-31, 3.4)
    for k, (model, s0) in enumerate((('v-carrot', -9.0), ('v-turnip', -14.0), ('v-corn2', -19.0), ('v-corn', -24.0))):
        for j in range(15):
            for row in (-0.7, 0.7):
                w.prop(model, -28.6 + 1.7 * j + (0.4 if row > 0 else 0.0), s0 + row, 0, 37 * j + 50 * k + 90 * (row > 0))
    for i, s0 in enumerate((8.0, 10.2, 12.4, 14.6, 16.8, 19.0, 21.2, 23.4, 25.2)):
        for j in range(7):
            w.prop('v-wheat', -15.4 + 1.6 * j + (0.5 if i % 2 else 0.0), s0, 0, 53 * j + 20 * i)
    for f, s in ((-27.5, 9.5), (-24, 13), (-27, 17), (-22.5, 21), (-26, 24.5)):
        w.prop('v-melon', f, s, 0, 40 * f)
    w.prop('v-rows', -21, 11, 0, 0).prop('v-rows', -21, 19, 0, 0).prop('v-rows', -27, 14, 0, 90)
    w.prop('v-bunny', -9, -11.5, 0, 120).prop('v-bunny', -20, 11.2, 0, 300).prop('v-bunny', -3, 5, 0, 40)
    w.prop('v-gate', -32.6, -9, 0, 0, 1.0, (2.6, 1.2, 0.3)).prop('v-gate', -32.6, 9, 0, 0, 1.0, (2.6, 1.2, 0.3))
    for s in (-11.6, -14.2, -16.8, 11.6, 14.2, 16.8):
        w.prop('v-fence', -32.6, s, 0, 0, 1.0, (2.6, 1.2, 0.3))
    w.ring(-29, 0, 24, ((-25, -11.5, 0), (-16, -11.5, 0), (-7, -11.5, 0), (-3.4, -16.5, 0), (-7, -21.5, 0), (-16, -21.5, 0), (-25, -21.5, 0), (-29.6, -16.5, 0)))
    w.prop('v-cottage', -3.2, 22, 0, 180, 1.0, (6.6, 6.0, 3.3)).prop('v-hay', -5.6, 16.6, 0, 20).prop('v-hay2', -3.4, 15.2, 0, 80)
    w.prop('v-cart', -3.4, -22, 0, 60, 1.0, (2.8, 1.8, 1.6)).prop('v-logs', -2.6, -15, 0, 95, 1.0, (2.4, 1.2, 1.2))
    w.orb(-4, -27).orb(-30, 27.5).walker('v-hog', 1.2, 2.3, True, -3)
    # the lamp court: one line of dominoes, a pen of red walls, a blue
    # wall in the line, and a lamp the line's last domino stands in
    w.field(60, 8, 0).flag(-5, -3.4).heart(-5, 3)
    w.field(60, 40, 0, (), lambda s, f: 's' if 3 < f < 37 and 2.1 < abs(s) < 27 and (abs(abs(s) - 14.5) > 11 or f < 6 or f > 34) else None)
    for f, s in ((-36, 22), (-36, -24), (-4, 26), (-4, -26)):
        w.prop('c-lamp', f, s, 0, 0, 1.0, (0.5, 3.0, 0.5))
    w.prop('v-banner2', -38.5, -4.6, 0, 0).prop('v-banner', -38.5, 4.6, 0, 0)
    w.prop('v-tree2', -37, 27, 0, 0, 1.0, (0.8, 3.0, 0.8)).prop('v-tree', -20, 27.5, 0, 90, 0.8, (0.8, 3.0, 0.8)).prop('v-tree2', -3, -22, 0, 0, 1.0, (0.8, 3.0, 0.8))
    w.prop('v-wheel', -18, -26, 0, 20).prop('v-post', -12, -27, 0, 0, 1.0, (0.5, 3.0, 0.5)).prop('v-sign', -34.5, 5.2, 0, 160)
    w.prop('v-inn', -24, 26.4, 0, -90, 1.0, (9.9, 6.0, 3.3)).prop('v-townhouse', -8, -26.4, 0, 90, 1.0, (6.6, 6.0, 3.3))
    for f in (-33.6, -31.2, -28.8, -14.4, -12, -9.6):
        w.prop('c-hedge', f, 28.4 if f > -20 else -28.4, 0, 90, 1.0, (2.4, 1.6, 1.0))
    w.prop('v-bench', -14, 24.6, 0, -90).prop('j-pot', -29.6, 24.2, 0, 0).prop('p-barrel', -4.4, -24, 0, 0)
    w.orb(-16, -22).orb(-36, 16)
    w.shuttered_lamp()
    # Old Tusker's yard, before the great barn
    w.field(60, 8, 0).flag(-5, 3.4).heart(-5, -3)
    w.field(60, 40, 0, (), lambda s, f: 's' if 4 < f < 36 and abs(s) < 22 and (f - 20.0) ** 2 + s * s > 196 else None)
    w.orb(-33, 14).orb(-33, -14).coins_ring(-20, 0, 10, 14)
    w.cap(60, 0.001)
    w.landmark('v-barn', 8.5, 0, 1.5, None, 10.0, 180.0)
    w.landmark('v-mill', 7.5, -16, 1.2).landmark('v-mill', 7.5, 16, 1.2)
    w.pillars(('v-post', 'v-hay', 'v-tree', 'v-hay2'))
    w.boss('charge', 'v-hog', 5, 2.8, 2.2, 'Old Tusker')
    w.goal(-4)
    return w


def skies():
    """World 13 (3.3), Galleon Skies: harbours on rocks that float over a
    sea of cloud at sundown, and the ships that sail between them. Its
    new pieces are things that carry: a swing (a seat on two ropes, met
    first alone over a short gap, then twice with a rock between, then
    three that hand on to one another), and a great ship, every deck of
    her solid, who waits at her pier, sails when the player is aboard,
    and is fired across by guns on the rocks she passes: the waist is
    safe, her castle and her bow, where the coins are, are not. They are
    asked for together at the cargo wharf, whose gate wants a crate on
    each of two scales, one of them fetched over a swing; and on the last
    crossing, where a corsair carries the player out to a galleon lying
    in mid air and the way on is from one deck to the other. The Phantom
    Galleon, a ghost ship that floats, keeps the fort."""
    w = World('Galleon Skies', '#ffc890', '#f6d6cc', '#ffe6c0', '#7c6c80', (44, 130), (0.5, -0.62, -0.42), -16, -10, 18, -11, 'block-grass', 13)
    w.sky('morning', '#ffe4c4')
    w.pave, w.wall, w.isle = 'p-dock', 'c-stone', 'sky'
    # 4.0: what grows on its isles' tops
    w.scatter = ('sprig', 'tuft', 'v-flower', 'stones', 'j-flower2', 'sprig')
    plan = PLANS['skies']
    pr = ('g-palm', 'p-barrel', 'p-grass', 'g-crate', 'p-palm2', 'p-grass')
    so = ('g-palm', 'p-palm2')
    # Port Lantern: the harbour the way begins at, its lookout and its sheds
    w.begin(24, 24, pr, 8, so)
    # (the harbour gun looks out over the isle's edge; until 4.2 it was
    # aimed across the quay at the lookout)
    w.prop('g-tower', -17, -8, 0, 0, 1.0, (3.4, 9.0, 3.4)).prop('g-shed', -9, 8, 0, 90, 1.0).prop('p-cannon', -20, 6.5, 0, 120)
    w.prop('g-pennant', -1.2, -3.2).prop('g-pennant', -1.2, 3.2).prop('p-boat', -4.5, -8.5, 0, 30)
    for f, sd, m in ((-10.2, 9.2, 'g-crate'), (-8, 6.4, 'p-barrel'), (-13.5, -3.6, 'g-bottle'), (-6, -5, 'p-barrel')):
        px, pz = w.at(f, sd)
        w.toy_at(m, px, w.y, pz, 30 * f)
    w.coins_row(4, -12, 2.4).orb(-21, -3).orb(-9, 8).orb(-4.5, -5.6)
    # a jetty, and the first swing: nothing to it but stepping on
    w.pier(6, False, False)
    w.swings(1, 8.0)
    # Gull Rock, and its crabs
    w.island(14, 14, 0.0, 0.0, pr, 6, so).walker('j-crab', 1.0, 1.8, True, -9).orb(-7, 4.5).orb(-3, 4.5).flag(-12.4, -3).heart(-3, -4.5)
    w.prop('p-rocks2', -7, -4, 0, 40, 0.6)
    # somebody has been digging: the hole, the shovel left standing, and
    # what they were after still in it
    w.prop('g-hole', -10.4, 4.2, 0, 20).prop('g-shovel', -11.6, 5.3, 0, 30).coin(-10.4, 4.2, 0.9)
    w.corner(90)
    # two more, a rock to stand on between them: longer, and no hurry
    w.pier(6, False, False)
    w.swings(1, 9.0, 7.5)
    w.plat(3.2, 3.2, 0.0, 0.0, 0, 'c-stone', 1.2, jump=False).orb_mid()
    w.swings(1, 9.0, 7.5)
    # Lantern Quay: the first ship lies beyond its gate
    w.land(28, 26, 0.0, 0.0, plan).place(-19, 8.4).place(-11.5, -8.4).flag(-22, 3.4).orb(-22, -7.5)
    w.foe('walk', 'j-crab', 1.0, 1.9, -15, -3, -15, 9).foe('walk', 'j-crab', 1.0, 1.9, -7.5, 4, -7.5, -9)
    w.prop('g-turret', -22, -11, 0, 0, 1.0, (3.0, 6.5, 3.0)).prop('g-shed', -5, 10.5, 0, 0, 1.0)
    w.lever(-8, 8)
    w.pier(18)
    g1 = w.ship(64, 'g-galleon', guns=(0.56,))
    w.ashore(g1)
    # Crow's Rest: a tower, a gun that fires the player up to the lookout,
    # and off its far side a swing out to where the parrot is kept
    w.island(18, 18, 0.0, 0.0, pr, 6, so).flag(-15, 3.4).heart(-15, -3.4).orb(-9, -6).orb(-3, 6)
    w.prop('g-tower', -9, 6, 0, 0, 1.0, (3.4, 9.0, 3.4))
    w.branch()
    w.pier(6, False, False)
    w.swings(1, 9.0, 7.5)
    w.island(9, 9, 0.0, 0.0, ('g-palm', 'p-grass'), 2, so).orb(-4.5, 2.6).orb(-4.5, -2.6).pet('parrot', -7)
    w.back()
    w.corner(-90)
    w.cannon(26, 12, 14, 14, pr, 5, so)
    w.orb(-7, 4).orb(-11, -4).heart(-7, -4).flag(-3.4, 3.6)
    # three swings that hand on to one another
    w.pier(6, False, False)
    w.swings(3, 7.0)
    # the cargo wharf: its gate wants a crate on each scale, and the second
    # crate stands on a rock off the wharf's side, over a swing
    w.land(30, 28, 0.0, 0.0, plan).place(-21, 9).place(-13, -9).flag(-24, 3.4).orb(-24, -9)
    w.prop('g-rail', -25.6, 12.6, 0, 0, 1.0, (3.0, 2.6, 3.0)).prop('g-rail', -3.2, -12.6, 0, 90, 1.0, (3.0, 2.6, 3.0))
    ch = w.channel()
    w.flush()
    w.carry(ch, -3.6, -9.0, -19.0, -3.5)
    n2, px, pz = w.source('plate', ch, -3.6, 9.0)
    keep = (w.x, w.y, w.z, w.h, w.cx, w.cz, w.cw, w.cd, w.last)
    w.x, w.z = w.at(-9.0, 15.0)
    w.turn(90)
    w.cw, w.cd = 4.0, 4.0
    w.swings(1, 8.0)
    w.island(9, 9, 0.0, 0.0, ('p-grass', 'g-palm'), 2, so).orb(-7, 2.8)
    kx, kz = w.at(-4.5, 0)
    w.line('k', kx, w.y, kz)
    w.flush()
    w.add_node(*w._p(-6.2))
    w.route.append((kx, w.y, kz, 'g', n2))
    k = w.movers
    w.add_node(*w._p(-8.4))
    bx, bz = w.at(-9.0 - SEAT[2] / 2 - 0.05)
    ax, az = w.at(-9.0 - SEAT[2] / 2 - 0.05 - 8.0)
    w.add_node(bx, w.y, bz, 'b', k)
    w.add_node(ax, w.y, az, 'r', k)
    (w.x, w.y, w.z, w.h, w.cx, w.cz, w.cw, w.cd, w.last) = keep
    w.add_node(*w._p(-9.0, 13.6))
    a = math.radians(w.h)
    w.add_node(px + sin(a) * 3.0, w.y, pz + cos(a) * 3.0, 'w')
    w.route.append((px + sin(a) * 1.15, w.y, pz + cos(a) * 1.15, 'd', n2))
    w.add_node(px + sin(a) * 3.0, w.y, pz + cos(a) * 3.0, 'w')
    w.add_node(*w._p(-6.6))
    w.gate(ch)
    w.wait_gate(ch)
    # the last crossing: a corsair out to where a galleon lies in mid air,
    # and from deck to deck
    w.pier(18)
    c1 = w.ship(60, 'g-corsair', guns=(0.3, 0.62))
    g2 = w.ship(58, 'g-galleon', guns=(0.36, 0.7), beside=c1, rise=-6.0)
    w.ashore(g2)
    # the fort: its yard within walls, its gate, and the court beyond where
    # the Phantom Galleon waits, the pirates' flagship moored behind it
    # (the kit's wall is two metres long, 4.4 high and 2.8 through: eight
    # lengths down each side between the corner towers, four each side of
    # the gatehouse, and one box under each run for what is bumped into;
    # the gatehouse is the kit's at 1.4, its way through 3 m wide)
    w.island(26, 22, 0.0, 0.0, (), 0, ()).flag(-19, 3.4).heart(-19, -3.4).orb(-11, 7.5).orb(-11, -7.5).mark(-7.5)
    for sd in (-1, 1):
        w.prop('g-turret', -20.4, sd * 11.4, 0, 0, 1.0, (3.0, 6.5, 3.0)).prop('g-turret', -1.6, sd * 11.4, 0, 0, 1.0, (3.0, 6.5, 3.0))
        for k in range(8):
            w.prop('g-window' if k in (2, 5) else 'g-rampart', -17.6 + 2.0 * k, sd * 11.6, 0, 90)
        bx, bz = w.at(-10.6, sd * 11.6)
        w.line('n', bx, w.y + 2.2, bz, 2.8, 4.4, 16.0, float(w.h % 360))
        for k, across in enumerate((3.8, 5.8, 7.8, 9.4)):
            w.prop('g-window' if k == 1 else 'g-rampart', -1.6, sd * across, 0, 0)
        bx, bz = w.at(-1.6, sd * 6.6)
        w.line('n', bx, w.y + 2.2, bz, 7.6, 4.4, 2.8, float(w.h % 360))
        bx, bz = w.at(-2.6, sd * 2.17)
        w.line('n', bx, w.y + 3.1, bz, 1.26, 6.2, 5.0, float(w.h % 360))
        w.prop('p-cannon', -14.5, sd * 8.2, 0, sd * 90).prop('g-jolly', -7.5, sd * 3.6)
    w.prop('g-gate', -2.6, 0, 0, 0, 1.4)
    for f, sd, m in ((-16, -7, 'p-barrel'), (-17.4, -8.2, 'g-crate'), (-6, 8, 'p-barrel'), (-5, 6.4, 'g-bottle'), (-15, 7.5, 'g-crate')):
        px, pz = w.at(f, sd)
        w.toy_at(m, px, w.y, pz, 30 * f)
    w.coins_row(4, -14, 3.0)
    w.island(32, 32, 1.6, 0.2, (), 0, ()).orb(-28, 8).orb(-28, -8).coins_ring(-16, 0, 11, 14)
    w.pillars(('g-pennant', 'p-barrel', 'g-jolly', 'p-ball'))
    w.prop('g-tower', 1.5, -13, -3.0, 0, 1.3).prop('g-tower', 1.5, 13, -3.0, 0, 1.3)
    fx, fz = w.at(16, 0)
    w.decor_at('g-flagship', fx, w.y - 9.0, fz, w.h + 90, 2.2, far=True)
    w.boss('mixed', 'g-blackship', 6, 5.0, 1.0, 'The Phantom Galleon', oval=(1.7, 3.1), hover=0.35)
    w.goal(-3)
    # ships far off in the evening, sailing nowhere the player goes
    for k, (x, y, z, m, sc) in enumerate(((-42, 6, -70, 'g-sloop', 1.6), (108, 16, 12, 'p-ship', 1.4), (118, 3, -92, 'g-sloop', 1.4),
                                          (236, 10, -58, 'p-ship', 1.5), (112, 22, -205, 'p-ghost', 1.3), (242, 16, -250, 'g-sloop', 1.5),
                                          (126, 1, -312, 'p-ship', 1.3), (62, 12, -142, 'g-sloop', 1.3))):
        w.decor_at(m, x, y, z, 50.0 * k + 20, sc, far=True)
    w.vistas(16, 'block-grass', ('g-palm', 'p-palm2', 'p-rocks2', 'g-rock', 'p-grass', 'p-rocks'),
             ('g-turret', 'p-tower', 'g-shed', 'p-wreck', 'g-mast'), -10, 8)
    w.cloudsea(110, -11.0, 12)
    return w


def canyon():
    """World 14 (3.4), Copper Canyon: red buttes standing in a river, and
    the railway that runs between them on timber trestles and through
    tunnels. Its new thing is the train, and each meeting with one asks
    more. A line is crossed on foot when its bell is quiet. A train is
    ridden from one platform to another. A lever calls the next one out
    of its tunnel, and its roofs carry coins under beams that sweep them.
    At Junction Rock a lever throws the points, and the freight that
    passed by comes in to stand on a siding: it is the bridge. Pillars
    are hopped among cactus and buzzards. The way then goes ALONG a
    trestle that an express runs, from bay to bay between its passings.
    And a crate is carried aboard one train, across to another out over
    the river, and on to the plate that opens the roundhouse yard, where
    Big Iron waits."""
    w = World('Copper Canyon', '#9fd4f2', '#3f9aa2', '#fff0d0', '#8c6e72', (50, 150), (0.45, -0.7, -0.4), -21, -10, 18, -18, 'r-block', 14)
    w.sky('day', '#fff4e6')
    w.pave, w.wall, w.isle = 'p-dock', 'r-block', 'mesa'
    # 4.0: what lies on its buttes' tops: sandstone and dry brush, at two
    # fifths of Kenney's size
    w.scatter, w.scatter_size = ('r-rock3', 'r-weed', 'r-rock3', 'r-rock2', 'r-weed'), 0.4
    plan = PLANS['canyon']
    pr = ('r-cactus', 'p-barrel', 'r-rock3', 'r-cactus2', 'p-crate', 'r-rock3')
    so = ('r-cactus', 'r-cactus2')
    # Whistle Stop: the depot the way begins at, its water tower and camp
    w.begin(26, 26, pr, 8, so)
    w.prop('y-water', -19.5, -8.5, 0, 0, 1.0, (3.0, 7.0, 3.0)).prop('r-shelter', -9, 8.6, 0, 90, 1.0).prop('r-tent', -20, 7.5, 0, -30, 1.0, (2.6, 1.8, 2.6))
    w.prop('r-fence', -3.0, -8.0, 0, 0).prop('r-fence', -3.0, 8.0, 0, 0).prop('r-bedroll', -17.6, 5.2, 0, 40).prop('r-bucket', -17.8, -5.6)
    for f, sd, m in ((-10.4, 9.6, 'p-crate'), (-8.0, 6.6, 'p-barrel'), (-13.0, -4.0, 'p-barrel'), (-6.5, -5.5, 'p-crate')):
        px, pz = w.at(f, sd)
        w.toy_at(m, px, w.y, pz, 30 * f)
    w.coins_row(4, -14, 2.6).orb(-22.5, -3.5).orb(-9, 8.6).orb(-5, -6)
    # the first train is met on foot: a line crosses the way out (an
    # express of containers, blue and green: the brightest train first)
    w.crossing(('r-loco', 'r-cont2', 'r-cont3'))
    # Dry Wells: prickly pear to jump, and a javelina
    w.island(16, 18, 0.0, 0.0, pr, 6, so).flag(-15, 3.4).spikes(-9.5, 6, 1.3, 'r-prickle').orb(-4, 4.5).orb(-4, -4.5)
    w.walker('v-hog', 1.2, 1.8, True, -5.5)
    w.prop('r-rock', -12.5, -5.6, 0, 30, 0.8).prop('r-pick', -11.6, -4.2, 0, 20)
    # the first ride: nothing to it but stepping aboard and holding on
    w.ride([('s', 56.0)], ('r-loco', 'r-deck', 'r-box'), 1, 1)
    # Cactus Flats: tumbleweed bowls across it, a buzzard keeps the camp,
    # and the lever by the way out calls the next train from its tunnel
    w.land(26, 26, 0.0, 0.0, plan).place(-18.5, 8.4).place(-11, -8.4).flag(-22.5, 3.4).orb(-22.5, -8)
    w.hazard('r-weed', 1.5, 3.4, 10.5, -14.8, 0.75).foe('fly', 'r-buzzard', 1.1, 2.6, -7, -9, -7, 9, 1.3)
    ch = w.channel()
    _, lx, lz = w.source('lever', ch, -3.4, -6.0, float((w.h + 90) % 360))
    w.far_ok.add(w.sources)
    a = w.at(-4.7, -6.0)
    w.flush_to(-4.8)
    w.add_node(a[0], w.y, a[1], 'v', w.sources)
    w.flush()
    # the canyon run: round a bend under three beams; the roofs have coins
    w.ride([('s', 44.0), ('c', 90), ('s', 44.0)], ('r-loco', 'r-cont', 'r-lumber', 'r-deck'), 3, -1, held=ch, gap=11.0,
           beams=(0.2, 0.52, 0.86), high=((0.26, 0.44), (0.6, 0.78)))
    # Junction Rock: the freight goes by, until the points are thrown
    w.land(24, 24, 0.0, 0.0, plan).place(-16.5, -8.4).place(-9, 8.4).flag(-20.5, 3.4)
    w.siding(side=1, land=12.0)
    # the Hoodoos: pillars of rock to hop, a cactus on every other one
    w.island(12, 12, 0.0, 0.0, pr, 2, so).flag(-9, 2.6).orb(-5, -3.4)
    w.hops(5, 3.2, 2.6, 0.5, 1.3, True, None, 3.0)
    w.island(9, 9, 2.6, 0.5, ('r-cactus2', 'r-rock3'), 2, so).orb(-4.5, 2.6).heart(-4.5, -2.6)
    w.hops(4, 3.2, 2.8, -0.6, 1.3, True, None, 3.0)
    w.island(16, 16, 2.6, -0.6, pr, 4, so).flag(-13, 3.4).orb(-8, -5).foe('fly', 'r-buzzard', 1.1, 2.8, -6, -6.5, -6, 6.5, 1.3)
    w.branch()
    w.corner(90)
    w.hops(3, 3.0, 2.8, 0.7, 1.2, True, None, 3.0)
    w.island(9, 9, 2.6, 0.7, ('r-cactus', 'r-rock3'), 2, so).orb(-4.5, 2.6).orb(-4.5, -2.6).pet('deer', -7)
    w.back()
    # the trestle: along the line itself, from bay to bay
    w.trestle_walk(5, 13.0, -1, orb=(2, 4))
    # Tank Town: a crate is wanted beyond two trains
    w.land(26, 24, 0.0, 0.0, plan).place(-17, 8.4).place(-10, -8.4).flag(-20.5, 3.4).orb(-20.5, -8)
    w.crate_here(-5.0, 6.0)
    w.change(46.0, 52.0, ('r-loco', 'r-deck', 'r-coal'), ('r-loco', 'r-deck', 'r-tank'), 1, 1, 1)
    # the roundhouse yard's gate, and the plate the crate is for
    w.island(22, 20, 0.0, 0.0, pr, 4, so).flag(-17, 3.4).heart(-17, -3.4).orb(-10, 6.5).orb(-10, -6.5)
    ch = w.channel()
    w.plate_here(ch, -5.0, -6.0)
    w.gate(ch)
    w.wait_gate(ch)
    # the yard: rails to nowhere, sheds, and Big Iron
    w.island(34, 34, 1.6, 0.2, (), 0, ()).orb(-30, 9).orb(-30, -9).coins_ring(-17, 0, 12, 14)
    w.pillars(('r-cactus', 'p-barrel', 'r-rock3', 'r-fence'))
    w.boss('mixed', 'r-iron', 7, 5.0, 1.0, 'Big Iron', oval=(1.4, 3.2), hover=0.0)
    w.goal(-3)
    w.trestles()
    w.vistas(14, 'r-block', ('r-cactus', 'r-cactus2', 'r-rock', 'r-rock2', 'r-rock3'), ('r-spire',), -9, 6)
    return w


def fair():
    """World 15 (3.5), Starlight Pier: a funfair at night on a pier out
    over the sea, built of Kenney's Coaster Kit. Its new thing is the
    ride. A prize crate is carried through the bumper cars, three karts
    that each drive a ring the way goes through, to the plate that opens
    the rides. The Little Dipper is a wooden coaster ridden on its carts'
    tops: drawn slowly up its lift, then down the drop and over a hill.
    The fun house is belts that run the wrong way, floors that turn, fall
    and come and go. A striker throws the player up to the big wheel,
    whose gondolas are boarded from the deck: a quarter of the way round
    is the gantry the way goes on from, and at the very top the lion is
    waiting. The Comet, of steel, falls from the gantry to the sea's edge
    round a banked turn. And in the Big Top the Dodgem King."""
    w = World('Starlight Pier', '#1b2350', '#1a2b5c', '#e4e8ff', '#6c6a94', (46, 140), (0.4, -0.7, -0.5), -10.5, -10, 18, -7.5, 'p-dock', 15)
    w.sky('night')
    w.pave, w.wall, w.isle = None, 'p-dock', 'pier'
    pr = ('a-bench', 'a-tree', 'a-trash', 'a-flowers', 'a-tree', 'p-barrel')
    so = ('a-tree',)
    # the Gate: the park's arch, its ticket machines and the first stalls
    w.begin(24, 24, pr, 6, so)
    w.prop('a-gate', -4.5, 0, 0, 0, 1.0).prop('a-ticket', -9.5, -6.0, 0, 90, 1.0, (0.9, 2.4, 0.9)).prop('a-ticket', -9.5, 6.0, 0, -90, 1.0, (0.9, 2.4, 0.9))
    w.prop('a-drinks', -17.5, -8.4, 0, 90, 1.0, (2.6, 3.0, 2.6)).prop('t-stall', -17.5, 8.4, 0, -90, 1.0, (2.2, 3.0, 2.2))
    w.prop('a-light', -22, -10, 0, 45, 1.0).prop('a-light', -22, 10, 0, -45, 1.0)
    w.coins_row(4, -15, 2.6).orb(-20.5, 0).orb(-12.5, 8.6).orb(-12.5, -8.6)
    w.lamp(-12, 0, 5.0, '#ffd9a0', 14)
    # the Midway: games down both sides, crabs up from the sea, gulls
    # (the tents stand well back: nearer the middle their roofs were
    # between the camera and the player)
    w.island(18, 30, 0.0, 0.0, (), 0, ()).flag(-27, 2.6)
    for i, (m, box) in enumerate((('a-hoops', (2.0, 2.6, 3.0)), ('a-slots', (1.5, 2.4, 1.5)), ('a-prizes', (2.8, 2.6, 1.4)), ('t-claw', (1.4, 2.6, 1.4)))):
        for sd in (-1, 1):
            f = -24.0 + 6.4 * i + (0 if sd < 0 else 3.2)
            w.prop('a-tent' if (i + (sd > 0)) % 2 else 'a-tent2', f, sd * 6.8, 0, 90 * sd, 1.0)
            w.prop(m if sd < 0 else ('t-pinball', 'a-prizes', 'a-hoops', 'a-slots')[i], f, sd * 7.2, 0, -90 * sd, 1.0, box)
    w.walker('j-crab', 1.0, 1.9, True, -19).walker('j-crab', 1.0, 2.3, True, -9)
    w.foe('fly', 'a-gull', 1.0, 2.6, -14, -5, -14, 5, 1.4)
    w.coins_row(6, -24, 3.4).orb(-14, 0, 1.1).orb(-27.5, -5.6).orb(-1.4, -5.6).heart(-4.5, 2.4)
    w.lamp(-22, 0, 5.0, '#ffb0d0', 12).lamp(-8, 0, 5.0, '#a0e0ff', 12)
    w.crate_here(-3.2, -2.6)
    # the bumper cars
    w.dodgems(3)
    for f in (-37.5, -25, -12.5, -0.5):
        for sd in (-1, 1):
            w.prop('a-barrier' if (f + sd) % 2 else 'a-barrier2', f, sd * 7.3, 0, 90, 1.0)
    w.prop('a-light', -38.5, -7.2, 0, 45, 1.0).prop('a-light', -38.5, 7.2, 0, -45, 1.0).prop('a-light', -1.5, -7.2, 0, 135, 1.0).prop('a-light', -1.5, 7.2, 0, -135, 1.0)
    w.lamp(-32, 0, 6.0, '#ffe2a8', 14).lamp(-20, 0, 6.0, '#ffe2a8', 14).lamp(-8, 0, 6.0, '#ffe2a8', 14)
    # the plate the prize is for, and the gate to the rides
    w.island(16, 14, 0.0, 0.0, pr, 4, so).flag(-11, 2.6).orb(-8, -5.6)
    ch = w.channel()
    w.plate_here(ch, -5.0, 5.0)
    w.gate(ch)
    w.wait_gate(ch)
    # the Little Dipper
    w.coaster([('s', 4.0), ('v', 3.5), ('h', (26.0, 8.0)), ('s', 1.5), ('a', 0), ('s', 1.5), ('v', 9.0), ('h', (26.0, -8.0)), ('h', (14.0, 2.5)), ('h', (14.0, -2.5)), ('s', 6.0)],
              'wood', ('a-cart1', 'a-cart', 'a-cart'), 1, 1, name='Little Dipper', orbs=(0.36,))
    # the fun house: belts the wrong way, floors that turn, fall, and
    # come and go
    w.island(12, 12, 0.0, 0.0, pr, 2, so).flag(-9, 2.6).orb(-5, -3.6).prop('a-ride', -6, 4.4, 0, -90, 1.0, (2.6, 3.4, 2.6))
    w.belt(9, -2.2, 3.0, 0.0, 0.0, 2)
    w.turner(1.4, 0.4).turner(1.5, 0.4, -40)
    w.crumble(3, 1.4, 0.3)
    # (a deck to stand on and watch the next floors come and go: a floor
    # that falls does not wait for one that is not there yet)
    w.plat(3.2, 3.2, 1.4, 0.3)
    w.phase_hops(3, 2.8, 1.5, 0.3)
    w.island(12, 12, 1.5, 0.3, pr, 2, so).flag(-9, 2.6).orb(-5, 3.6).orb(-2.5, -3.6).heart(-5, -3.6)
    # the high striker: up to the wheel's deck
    w.spring(8, 8, 5.0, 1.0)
    w.orb(-4, 2.4).orb(-4, -2.4)

    def mast(m):
        # the mast: a crow's nest at the top of the wheel, and the lion
        m.plat(3.6, 3.6, 0.6, 0.0, 0, 'p-plank', 0.4)
        m.post_under(m.cx, m.cz, m.y - 0.4)
        m.orb(-2.7, 0).pet('lion', -1.1)
    w.wheel(10.0, 8, 40.0, 1, top=mast, gantry=(6.0, 6.0))
    # the Comet (a flag first: who runs out of hearts on it rides the
    # Comet again, not the wheel)
    w.flag(-3.2, 2.0).orb(-3.2, -1.6)
    # (the Comet has what the Dipper has not: bars across its track to
    # jump, two alone first, then two in one jump, then both in a row)
    w.coaster([('s', 2.0), ('a', 0), ('s', 2.0), ('v', 9.0), ('h', (30.0, -10.0)),
               ('s', 9.0), ('x', 1), ('s', 14.0), ('x', 1), ('s', 9.0),
               ('h', (18.0, 3.5)), ('h', (18.0, -3.5)),
               ('s', 9.0), ('x', 2), ('s', 16.0), ('x', 1), ('s', 7.0),
               ('c', -90), ('h', (18.0, -4.3)),
               ('s', 9.0), ('x', 1), ('s', 14.0), ('x', 2), ('s', 12.0)],
              'steel', ('a-cart2', 'a-cart2', 'a-cart2'), 1, 1, name='Comet', orbs=(0.33,))
    # the Big Top
    w.island(16, 14, 0.0, 0.0, pr, 4, so).flag(-11, 2.6).heart(-11, -2.6).orb(-6, 5.6).orb(-6, -5.6)
    # (the circus's elephant, by the way in)
    w.prop('a-jumbo', -2.6, -5.0, 0, 60, 1.0, (1.8, 2.6, 2.6))
    w.island(34, 34, 1.6, 0.2, (), 0, ()).orb(-30, 9).orb(-30, -9).coins_ring(-17, 0, 12, 14)
    w.pillars(('a-tent', 'a-light', 'a-banner', 'a-tent2'))
    w.boss('mixed', 'a-king', 7, 5.2, 1.0, 'The Dodgem King', oval=(1.9, 2.8), hover=0.0)
    w.goal(-3)
    w.trestles()
    w.stars(60)
    return w


def summit():
    """World 16 (3.7), Orb Summit: the last isle, a citadel of rock and
    stone that floats high over a sea of cloud under the nebula, where
    every far isle's piece is asked for once more, harder, on the way up:
    a swing out from the Lantern Gate, floors that come and go, a cannon
    up to the garden, a gate of torches to be lit in one run, a sky ship
    across to the citadel (fired across, as the galleons are), the big
    wheel up its keep, and last the Comet's bars on the long ride to the
    top. On the summit Lord Gloom, who keeps the light from the isles,
    fights in three shapes; when he falls the night over the summit
    breaks into morning. The elephant is rescued here."""
    w = World('Orb Summit', '#2a2a66', '#3a3c78', '#e8e2ff', '#5c5a8c', (48, 150), (0.45, -0.66, -0.5), -16, -10, 24, -11, 'block-grass', 16)
    w.sky('nebula')
    w.pave, w.wall, w.isle = 'stones', 'c-stone', 'sky'
    # 4.0: what grows on its isles' tops
    w.scatter = ('sprig', 'tuft', 'v-flower', 'stones', 'mushrooms', 'sprig')
    plan = PLANS['summit']
    pr = ('c-lamp', 'd-crystal3', 'j-pillar', 'c-hedge', 'd-crystal2', 'j-urn')
    so = ('c-tree', 'c-tree2')
    # the Lantern Gate: where the way up begins, under two towers
    w.begin(24, 24, pr, 8, so)
    w.prop('g-turret', -18, -8.5, 0, 0, 1.0, (3.0, 6.5, 3.0)).prop('g-turret', -18, 8.5, 0, 0, 1.0, (3.0, 6.5, 3.0))
    w.prop('j-obelisk', -9, -7, 0, 0).prop('j-obelisk', -9, 7, 0, 0).prop('c-banner', -2, -3.4).prop('c-banner', -2, 3.4)
    w.coins_row(4, -14, 2.4).orb(-20.5, 0).orb(-9, -9.6).orb(-5, 6).orb(-14, 9.6)
    w.lamp(-12, 0, 5.0, '#c8b4ff', 14)
    # a jetty, and a swing out over the clouds
    w.pier(6, False, False)
    w.swings(1, 8.5)
    # the Hanging Garden: crystals and urns, a crab-free rock
    w.island(16, 16, 0.0, 0.0, pr, 6, so).flag(-13, -3).heart(-3, -4.5).orb(-8, 5).orb(-3, 5)
    w.foe('fly', 'x-ufo', 1.2, 2.4, -9, -6, -9, 6, 1.5)
    # floors that come and go, then a cannon up to the next rock
    w.phase_hops(4, 2.8, 1.5, 0.3)
    w.island(12, 12, 1.5, 0.3, pr, 3, so).flag(-9, 2.6).orb(-5, -3.6).orb(-5, 3.6)
    w.cannon(26, 10, 16, 16, pr, 5, so)
    w.orb(-7, 4).orb(-11, -4).heart(-7, -4).flag(-3.4, 3.6)
    # the Court of Torches: four burn at once, or the gate stays shut
    w.land(30, 28, 0.0, 0.0, plan).place(-20, 9).place(-20, -9).flag(-24, 3.4).orb(-25.5, -4)
    w.foe('walk', 'g-skeleton', 1.6, 2.2, -16, -6, -16, 6).orb(-14, 0)
    w.torches(((-12, -9), (-9, 9), (-6, -9), (-3, 9)), 12)
    # the sky ship across to the citadel, guns on the rocks it passes
    w.pier(18)
    g1 = w.ship(64, 'g-galleon', guns=(0.4, 0.7))
    w.ashore(g1)
    # the Citadel's yard, and off its side, over two swings, the elephant
    w.island(20, 20, 0.0, 0.0, pr, 6, so).flag(-17, 3.4).heart(-17, -3.4).orb(-10, -7).orb(-3, 7).orb(-12, 7)
    w.branch()
    w.pier(6, False, False)
    w.swings(1, 9.0, 7.5)
    w.plat(3.2, 3.2, 0.0, 0.0, 0, 'c-stone', 1.2, jump=False).orb_mid()
    w.swings(1, 9.0, 7.5)
    w.island(10, 10, 0.0, 0.0, ('c-lamp', 'd-crystal2'), 2, so).orb(-5, 2.8).orb(-5, -2.8).pet('elephant', -7)
    w.back()
    w.corner(90)
    # the keep: the striker throws the player up to the wheel's deck
    w.spring(8, 8, 5.0, 1.0)
    w.orb(-4, 2.4).orb(-4, -2.4)

    def mast(m):
        m.plat(3.6, 3.6, 0.6, 0.0, 0, 'c-stone', 0.4)
        m.post_under(m.cx, m.cz, m.y - 0.4)
        m.orb(-2.7, 0).orb(-1.1, 0)
    w.wheel(10.0, 8, 40.0, 1, top=mast, gantry=(6.0, 6.0))
    w.flag(-3.2, 2.0).orb(-3.2, -1.6)
    # the last ride: the Comet's bars, all the way up to the summit
    w.coaster([('s', 2.0), ('a', 0), ('s', 2.0), ('v', 9.0), ('h', (30.0, 6.0)),
               ('s', 9.0), ('x', 1), ('s', 14.0), ('x', 2), ('s', 9.0),
               ('h', (18.0, 4.0)), ('s', 9.0), ('x', 1), ('s', 12.0), ('x', 1), ('s', 7.0),
               ('c', -90), ('h', (18.0, 4.0)),
               ('s', 9.0), ('x', 2), ('s', 14.0), ('x', 1), ('s', 12.0)],
              'steel', ('a-cart2', 'a-cart2', 'a-cart2'), 1, 1, name='Last Ride', orbs=(0.42,))
    # the summit: Lord Gloom's court
    w.island(16, 14, 0.0, 0.0, pr, 4, so).flag(-11, 2.6).heart(-11, -2.6).orb(-6, 5.6).orb(-6, -5.6)
    w.island(36, 36, 1.6, 0.2, (), 0, ()).orb(-31, 9).orb(-31, -9).coins_ring(-18, 0, 12, 14)
    # (towers at its corners, crystals between: the summit is seen from
    # far down the way, the highest thing on the isle)
    w.pillars(('g-turret', 'd-crystal3', 'j-obelisk', 'd-crystal2'))
    w.boss('final', 'z-gloom', 9, 4.3, 1.8, 'Lord Gloom', oval=(1.5, 1.5), hover=0.6)
    w.goal(-3)
    # the Gate of Light: a great stone ring standing past the gate home
    gx, gz = w.at(7.0)
    w.decor_at('j-ring', gx, w.y - 1.0, gz, w.h, 4.0, far=True)
    w.trestles()
    # the Great Lantern: one big rock in the middle of the way, with a
    # tower and crystals on it, seen from nearly everywhere
    w.centerpiece('block-grass', 18.0, (('c-wizard', 2.6, 0.0, 0.0, 0.0), ('d-crystal3', 3.2, 4.5, 3.0, 0.0),
                                        ('d-crystal2', 2.8, -4.0, -3.0, 0.0), ('d-crystal3', 2.4, 3.5, -4.5, 0.0),
                                        ('c-lamp', 2.6, -4.5, 4.0, 0.0)), up=6.0, low=12.0)
    w.vistas(16, 'block-grass', ('d-crystal3', 'j-pillar', 'c-tree', 'j-rock', 'd-crystal2', 'c-rocks'),
             ('g-turret', 'j-obelisk', 'g-tower', 'c-wizard', 'j-head'), -10, 8)
    w.cloudsea(110, -11.0, 12)
    w.stars(80)
    return w


def make_worlds():
    return [bay(), castle(), hollow(), peaks(), sweets(), works(), caverns(), toys(), station(), ruins(), vale(), skies(), canyon(), fair(), summit()]


def packed(text):
    data = base64.b64encode(gzip.compress(text.encode('ascii'), 9, mtime=0)).decode('ascii')
    return [data[i:i + CHUNK] for i in range(0, len(data), CHUNK)]


def block(worlds):
    out = [BEGIN + ': generated by box3dxt/tools/build-game-worlds.py; rerun the tool, never edit here.',
           '-- oiWorldData(n) is the text of world n (oiWorldBuild reads it), gzipped and',
           '-- base64ed; oiThumbData(n) is its picture on the map, a JPEG base64ed.',
           'private function oiWorldData pWorld', '   local tData', '   put empty into tData', '   switch pWorld']
    for i, w in enumerate(worlds):
        out.append('      case %d' % (i + 2))
        out += ['         put "%s" after tData' % c for c in packed(w.text())]
        out.append('         break')
    out += ['   end switch', '   return tData', 'end oiWorldData', '',
            'private function oiThumbData pWorld', '   local tData', '   put empty into tData', '   switch pWorld']
    for i in range(1, len(worlds) + 2):
        p = os.path.join(THUMBS, 'world-%02d.jpg' % i)
        out.append('      case %d' % i)
        if os.path.exists(p):
            data = base64.b64encode(open(p, 'rb').read()).decode('ascii')
            out += ['         put "%s" after tData' % data[k:k + CHUNK] for k in range(0, len(data), CHUNK)]
        out.append('         break')
    out += ['   end switch', '   return tData', 'end oiThumbData', END]
    return '\n'.join(out) + '\n'


def unpacked(text):
    """The block with its gzipped worlds unpacked: deflate's bytes are not
    the same on every machine, the worlds are (as build-game-models.py)."""
    out, data = [], []

    def flush():
        if data:
            raw = base64.b64decode(''.join(data))
            out.append(repr(gzip.decompress(raw)) if raw[:2] == b'\x1f\x8b' else repr(raw))
            data.clear()
    for line in text.split('\n'):
        t = line.strip()
        if t.startswith('put "') and t.endswith('" after tData'):
            data.append(t[5:-len('" after tData')])
        else:
            flush()
            out.append(t)
    return '\n'.join(out)


def main():
    worlds = make_worlds()
    bad = [e for w in worlds for e in w.check()]
    for e in bad:
        print('build-game-worlds: ' + e)
    if bad and '--force' not in sys.argv:
        return 1
    game = open(GAME, encoding='ascii').read()
    a, b = game.find(BEGIN), game.find(END)
    if a < 0 or b < a:
        raise SystemExit('build-game-worlds: no GAME WORLDS block in the game')
    b = game.index('\n', b) + 1
    made = block(worlds)
    routes = '\n'.join(['route Orb Island 0'] + [l + ' ' for l in ISLAND.strip().split('\n')]
                       + [l for w in worlds for l in w.routes()]) + '\n'
    have_routes = open(ROUTES, encoding='ascii').read() if os.path.exists(ROUTES) else ''
    if '--check' in sys.argv:
        if unpacked(game[a:b]) != unpacked(made) or have_routes != routes:
            print('build-game-worlds: STALE: run python3 tools/build-game-worlds.py')
            return 1
        print('build-game-worlds: OK (%d worlds)' % len(worlds))
        return 0
    open(GAME, 'w', encoding='ascii', newline='\n').write(game[:a] + made + game[b:])
    open(ROUTES, 'w', encoding='ascii', newline='\n').write(routes)
    for w in worlds:
        length = sum(math.dist(w.path[i], w.path[i + 1]) for i in range(len(w.path) - 1))
        print('%-18s %4d pieces, %2d orbs, %3d coins, path %.0f m, top %.1f m'
              % (w.name, len(w.lines), w.orbs, w.coins, length, max(p[1] for p in w.path)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
