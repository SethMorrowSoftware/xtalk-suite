#!/usr/bin/env python3
"""build-game-models.py - carry Orb Island's 3D models into the game script.

Orb Island is ONE paste-and-run file that must also play in a web page,
where a stack has no folder of files beside it. Its models therefore
travel inside the script: this tool reads the source models in
examples/models/ (Kenney's CC0 glTF binaries and their shared palette
picture, see examples/models/README.md), turns each into OBJ text with a
material (.mtl) text, gzips and base64s them, and writes them into the
game between the GAME MODELS markers as one function, oiModelData.

Why bake the colours: Kenney's models colour themselves by pointing each
triangle at a cell of one palette picture (colormap.png). render3dxt can
texture a model, but in a web page there is no picture file to load, and
a texture lookup per pixel costs more than a flat colour. So each
triangle takes the colour of its palette cell, near colours are merged,
and the model becomes a few flat materials, lit per vertex like the rest
of the island.

Why fit each model to a box: the game draws a model in place of a
physics shape (b3kSetLook), whose centre is the body's. Each entry names
the box the model must fill, so the picture and the shape agree without
any offset in the game.

Standard library only (the PNG and glTF readers are below), so the gate
runs wherever python3 does.

    python3 tools/build-game-models.py          # rewrite the block
    python3 tools/build-game-models.py --check  # the gate: the block matches
"""
import base64
import gzip
import hashlib
import json
import os
import struct
import sys
import zipfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'examples', 'models')
GAME = os.path.join(ROOT, 'examples', 'box3dxt-orb-island.livecodescript')
BEGIN = '-- BEGIN GAME MODELS'
END = '-- END GAME MODELS'

# name: (source file, the box it fills as w,h,d metres, centred on the
# origin, or None to keep its size; "uniform" keeps its proportions, fitting
# the box's height), and optionally a dict of choices:
#   palette  the palette picture its kit paints with (each Kenney kit has
#            its own colormap.png; the default is the Platformer kit's)
#   turn     degrees about y it is turned first (a wall long in x made to
#            stand long in z)
#   ground   a height: triangles wholly at or below it are left out (a
#            City Builder tile's square of ground under its trees, which
#            the island's own grass replaces)
MODELS = [
    ('flag', 'flag.glb', (None, 2.4, None), 'uniform'),
    ('platform', 'platform.glb', (3.0, 0.6, 3.0), 'box'),
    ('crumble', 'platform-falling.glb', (2.4, 0.5, 2.4), 'box'),
    ('cloud', 'cloud.glb', (7.0, 3.2, 5.0), 'box'),
    ('plate', 'platform.glb', (2.2, 0.24, 2.2), 'box'),
    ('gate', 'brick.glb', (5.0, 3.2, 0.6), 'box'),
    ('trees', 'grass-trees-tall.glb', (3.8, 4.2, 3.8), 'box', {'ground': 0.065}),
    ('grove', 'grass-trees.glb', (3.6, 3.4, 3.6), 'box', {'ground': 0.065}),
    ('tuft', 'grass.glb', (0.9, 0.55, 0.9), 'box'),
    ('isle', 'platform-grass-large-round.glb', (12.0, 1.0, 12.0), 'box'),
    ('roundtop', 'platform-grass-large-round.glb', (3.4, 0.4, 3.4), 'box'),
    ('lift', 'platform-medium.glb', (2.6, 0.4, 2.6), 'box'),
    ('wall-x', 'wall-high.glb', (5.6, 3.2, 0.6), 'box', {'palette': 'colormap-fps.png'}),
    ('wall-z', 'wall-high.glb', (0.6, 3.2, 5.6), 'box', {'palette': 'colormap-fps.png', 'turn': 90}),
    # version 1.4's two upper levels (2026-11-27)
    ('terrace', 'platform-large-grass.glb', (10.0, 1.2, 10.0), 'box', {'palette': 'colormap-fps.png'}),
    ('slab', 'platform-large.glb', (3.2, 0.5, 3.2), 'box'),
    ('enemy', 'enemy-flying.glb', (None, 1.3, None), 'uniform', {'palette': 'colormap-fps.png'}),
    ('fountain', 'pavement-fountain.glb', (4.4, 1.6, 4.4), 'box'),
    ('coinblock', 'block-coin.glb', (1.4, 1.4, 1.4), 'box'),
    ('sprig', 'grass-small.glb', (0.7, 0.45, 0.7), 'box'),
]
# a model drawn as moving parts with its own animations (b3kAddLookPart and
# b3kPoseLookPart): name, source, the height it fits (centred, like a
# shape), frames a second the animations are sampled at
PARTED = [
    ('character', 'character.glb', 1.6, 30),
]
# Version 2's worlds (2026-11-29): models from twenty-five of Kenney's kits,
# in examples/models/kits.zip (each kit's folder holds its .glb files and its
# own palette). One line a model: name, kit, file, how it is fitted, size.
#   u   stretched to a cube one metre a side about the origin: a block the
#       game stretches to any size
#   h   its height made the size, its foot on y 0
#   w   its longer side across made the size, its foot on y 0
#   c   its longest side made the size, centred on the origin
#   b   stretched to a box w,h,d centred on the origin: a moving platform
#   k   size "s,x,y,z": scaled by s, the model's own point x,y,z made the
#       origin (3.3's sky ships: the middle of the deck the game moves)
# A last "#rrggbb" paints it in shades of that colour (a white toy brick).
KITS = os.path.join(SRC, 'kits.zip')
PACK = '''
# name kit file mode size
# --- every world
block-grass platformer block-grass-large u
block-snow platformer block-snow-large u
block-hex platformer block-grass-hexagon u
coin platformer coin-gold c 0.75
heart platformer heart c 0.9
key platformer key c 1.0
lock platformer lock c 1.5
spring platformer spring w 1.5
goal toy gate-finish h 4.2
flag2 platformer flag h 2.4
saw platformer saw c 2.4
spikeblock platformer spike-block c 1.7
spikes platformer trap-spikes-large w 1.5
crate platformer crate-strong c 1.0
barrel platformer barrel h 1.1
bomb platformer bomb h 0.9
star platformer star c 1.0
jewel platformer jewel c 0.9
x-star platformer jewel c 0.35 #ffffff
sign platformer arrow h 1.6
mushrooms platformer mushrooms w 1.5
flowers platformer flowers w 1.6
flowers-tall platformer flowers-tall w 1.4
rocks platformer rocks w 1.8
stones platformer stones w 1.6
plant platformer plant w 1.2
fence platformer fence-straight w 2.6
hedge platformer hedge w 2.6
tree platformer tree h 4.2
pine platformer tree-pine h 4.6
pine-snow platformer tree-pine-snow h 4.6
tree-snow platformer tree-snow h 4.2
pipe platformer pipe w 2.2
mv-wood platformer block-moving-large b 3,0.6,3
mv-blue platformer block-moving-blue b 3,0.7,3
mv-conveyor platformer conveyor-belt b 3,0.5,3
door platformer brick b 4,3.2,0.8
# --- pirates
p-palm pirate palm-straight h 6
p-palm2 pirate palm-bend h 5.4
p-sand pirate patch-sand-foliage w 7
p-barrel pirate barrel h 1.3
p-crate pirate crate-bottles h 1.2
p-cannon pirate cannon-mobile w 2.6
p-chest pirate chest h 1.3
p-rocks pirate rocks-sand-a w 5
p-rocks2 pirate rocks-sand-b w 4.4
p-ship pirate ship-pirate-medium h 12
p-ghost pirate ship-ghost h 12
p-wreck pirate ship-wreck h 10
p-flag pirate flag-pirate-high h 4
p-hut pirate structure-roof w 4
p-grass pirate grass-patch w 1.6
p-boat pirate boat-row-large w 3
p-mast pirate mast-ropes h 8
p-tower pirate tower-watch h 7
p-sail watercraft boat-sail-a h 6
p-fishing watercraft boat-fishing-small w 4.5
p-plank pirate platform b 3,0.4,3
p-dock pirate structure-platform-dock u
p-ball pirate cannon-ball c 1.1
# --- castle
c-tower castle tower-square h 8
c-roof castle tower-square-top-roof-high h 4
c-hex castle tower-hexagon-base h 6
c-wall castle wall w 4
c-arch castle tower-square-arch h 4.4
c-flag castle flag-wide h 3
c-banner castle flag-banner-long h 4
c-cat castle siege-catapult w 4
c-treb castle siege-trebuchet w 4.4
c-ball castle siege-ballista w 3.6
c-tree castle tree-large h 5
c-tree2 castle tree-small h 3.6
c-rocks castle rocks-large w 3
c-stone castle tower-square-base u
c-bridge castle bridge-draw b 3,0.4,3
c-mill fantasy windmill h 8
c-water fantasy watermill h 4.6
c-stall fantasy stall-red h 3
c-stall2 fantasy stall-green h 3
c-cart fantasy cart w 3
c-fount fantasy fountain-round-detail w 5
c-lamp fantasy lantern h 3
c-hedge fantasy hedge-large w 2.4
c-round fantasy tree-high-round h 6
c-knight arena character-soldier h 1.7
c-house hexagon building-house w 5
c-wizard hexagon building-wizard-tower w 6
# --- haunted
g-crypt graveyard crypt-large w 6
g-roof graveyard crypt-large-roof w 6.4
g-small graveyard crypt-small w 4
g-stone graveyard gravestone-round h 1.4
g-cross graveyard gravestone-cross h 1.9
g-decor graveyard gravestone-decorative h 1.5
g-broken graveyard gravestone-broken h 1.1
g-pine graveyard pine-crooked h 5.2
g-fall graveyard pine-fall-crooked h 4.8
g-pumpkin graveyard pumpkin-carved h 1.0
g-pumpkin2 graveyard pumpkin-tall-carved h 1.1
g-lamp graveyard lightpost-single h 3.2
g-fence graveyard iron-fence w 2.8
g-coffin graveyard coffin w 2.2
g-column graveyard column-large h 3.4
g-obelisk graveyard pillar-obelisk h 4
g-candles graveyard candle-multiple h 0.6
g-fire graveyard fire-basket w 1.2
g-altar graveyard altar-stone w 2.8
g-trunk graveyard trunk-long h 2.6
g-rocks graveyard rocks-tall w 2.8
g-ghost graveyard character-ghost h 1.5
g-skeleton graveyard character-skeleton h 1.6
g-zombie graveyard character-zombie h 1.7
g-vampire graveyard character-vampire h 1.7
g-wall graveyard stone-wall u
# --- frost
f-tree holiday tree-snow-a h 4.6
f-tree2 holiday tree-snow-b h 4
f-xmas holiday tree-decorated-snow h 5.6
f-snowman holiday snowman-hat h 2.2
f-cane holiday candy-cane-red h 2.4
f-cane2 holiday candy-cane-green h 2.4
f-present holiday present-a-cube h 1.2
f-present2 holiday present-b-round h 1.1
f-lantern holiday lantern h 2.6
f-rocks holiday rocks-large w 5
f-rocks2 holiday rocks-medium w 3.4
f-pile holiday snow-pile w 2.2
f-sled holiday sled w 2.2
f-reindeer holiday reindeer h 2.2
f-nut holiday nutcracker h 2.2
f-wreath holiday wreath h 1.4
f-man holiday gingerbread-man h 1.6
f-loco holiday train-locomotive w 5
f-wagon holiday train-wagon-short w 3
f-cabin holiday cabin-window-a u
f-roof holiday cabin-roof-snow w 5
f-flake holiday snowflake-a c 1.6
f-bench holiday bench w 2
# --- sweets
s-cake food cake u
s-cake2 food cake-birthday u
s-pie food pie u
s-pizza food pizza u
s-donut food donut-sprinkles w 3.4
s-donut2 food donut-chocolate w 3.4
s-cookie food cookie-chocolate u
s-pancakes food pancakes u
s-waffle food waffle u
s-bread food loaf-round u
s-burger food burger-cheese u
s-cheese food cheese u
s-choc food chocolate u
s-icecream food ice-cream h 4
s-lolly food lollypop h 3.6
s-popsicle food popsicle h 3.2
s-popsicle2 food popsicle-chocolate h 3.2
s-cupcake food cupcake h 2.6
s-muffin food muffin h 2
s-straw food strawberry h 1.8
s-cherry food cherries h 1.6
s-apple food apple h 1.6
s-orange food orange h 1.5
s-banana food banana w 2.6
s-pine food pineapple h 2.8
s-melon food pumpkin h 1.6
s-fries food fries h 2.4
s-soda food soda-can h 2
s-sundae food sundae h 3.4
s-cream food whipped-cream h 1.6
s-taco food taco w 2.6
s-hotdog food hot-dog w 3
s-egg food egg h 1.2
s-frappe food frappe h 2.8
s-tomato food tomato h 1.3
s-croissant food croissant w 2.4
s-plate food plate b 3,0.3,3
s-mushroom food mushroom h 1.4
# --- factory
w-floor station floor-panel u - #9a8f84
# 3.9: the same panel in brass, Clockwork Works' ground (w-floor stays
# the grey of Star Station's paths)
w-brass station floor-panel u - #b4935e
w-cog factory cog-a b 3.2,0.6,3.2
w-cog2 factory cog-c w 3
w-cog3 factory cog-e w 2.2
w-machine factory machine w 3
w-machine2 factory machine-window w 3.2
w-fort factory machine-fortified w 3.2
w-pipe factory pipe-large-bend w 4
w-hopper factory hopper-round h 2.6
w-arm factory robot-arm-a h 5
w-arm2 factory robot-arm-b h 4.6
w-screen factory screen-wide w 2.2
w-crane factory crane h 8
w-magnet factory crane-magnet h 1.6
w-cone factory cone h 0.9
w-warn factory warning-orange h 2
w-box factory box-small w 1.4
w-tall factory structure-yellow-tall h 5
w-scan factory scanner-high h 4
w-piston factory piston-square u
w-oopi factory oopi h 1.5
w-belt factory conveyor-long u
w-lift factory top-large-checkerboard w 3
w-screen2 factory screen-panel-wide w 2.4
# --- caverns
d-stone dungeon dirt u - #8d96b0
d-wall dungeon wall w 3
d-column dungeon column h 4
d-rocks dungeon rocks w 2.4
d-stones dungeon stones w 2
d-chest dungeon chest h 1.2
d-barrel dungeon barrel h 1.2
d-pot dungeon pot h 1
d-potion dungeon potion h 1
d-banner dungeon banner h 2.4
d-table dungeon table w 2.2
d-wood dungeon wood-structure w 3
d-support dungeon wood-support w 3
d-shield dungeon shield-round h 1.2
d-sword dungeon weapon-sword h 1.4
d-crystal space rock_crystalsLargeA w 3.4
d-crystal2 space rock_crystalsLargeB w 2.6
d-crystal3 space rock_crystals w 2
d-mush nature mushroom_redGroup w 2
d-mush2 nature mushroom_tanTall h 2.2
d-fire nature campfire_stones w 1.4
d-ladder forest ladder h 3
d-tent forest tent w 3
d-arch nature statue_block h 2
d-cart train train-carriage-coal w 4
# --- toy box
t-brick brick bevel-hq-brick-2x2 u - #4f9fe0
t-brickr brick bevel-hq-brick-2x2 u - #e0574a
t-bricky brick bevel-hq-brick-2x2 u - #f0c040
t-brickg brick bevel-hq-brick-2x2 u - #58b868
t-brick4 brick bevel-hq-brick-2x4 u - #e0574a
t-brick4b brick bevel-hq-brick-2x4 u - #4f9fe0
t-brick4y brick bevel-hq-brick-2x4 u - #f0c040
t-loop toy track-narrow-looping h 8
t-racer toy vehicle-racer w 2.4
t-truck toy vehicle-monster-truck w 2.6
t-suv toy vehicle-suv w 2.4
t-vintage toy vehicle-vintage-racer w 2.4
t-cone toy item-cone h 1
t-box toy item-box c 1.4
t-banana toy item-banana w 1.2
t-loco train train-locomotive-a w 6
t-tank train train-carriage-tank w 5
t-cont train train-carriage-container-red w 5
t-bullet train train-electric-bullet-a w 6
t-arcade arcade arcade-machine h 2.6
t-claw arcade claw-machine h 2.8
t-wheel arcade prize-wheel h 2.8
t-pinball arcade pinball h 2.4
t-vend arcade vending-machine h 2.6
t-hockey arcade air-hockey w 3
t-dance arcade dance-machine w 3
t-books furniture books h 1.4
t-lamp furniture lampRoundFloor h 4
t-tv furniture televisionVintage h 2
t-radio furniture radio h 1.6
t-tree coaster tree-large h 4.6
t-stall coaster stall-food h 4
t-info coaster stall-information h 3.6
t-coaster coaster coaster-train-front w 3.4
t-castle golf castle w 5
t-flag golf flag-red h 4
t-ball golf ball-red c 1.4
t-mill golf windmill h 6
# --- star station
x-floor station floor-panel u
x-struct space structure u
x-alien space alien h 1.7
x-astro space astronautA h 1.8
x-rover space rover w 2.4
x-dish space satelliteDish_large w 3
x-dish2 space satelliteDish w 2
x-hangar space hangar_roundA w 7
x-hangar2 space hangar_largeA w 6
x-glass space hangar_roundGlass w 6
x-gen space machine_generatorLarge w 3
x-barrel space barrels w 2
x-rock space rock_largeA w 3.4
x-rock2 space rocks_smallA w 2.4
x-crater space craterLarge w 4
x-meteor space meteor_detailed c 2.6
x-meteor2 space meteor c 2.2
x-speeder space craft_speederA w 5
x-racer space craft_racer w 4
x-miner space craft_miner w 5
x-cargo space craft_cargoA w 6
x-turret space turret_double w 2.4
x-rocket space rocket_baseA h 4
x-rocket2 space rocket_sidesA h 4
x-rocket3 space rocket_topA h 3.2
x-ring space pipe_ring h 2.6
x-comp station computer h 2
x-cont station container-tall h 1.8
x-planet station table-display-planet h 2
x-ufo towerdefense enemy-ufo-a w 2.2
x-ufo2 towerdefense enemy-ufo-c w 2
x-ufoboss towerdefense enemy-ufo-d w 2.2
x-pad space platform_small b 3,0.4,3
# --- version 2.1: fifteen more kits
y-camp survival campfire-pit w 1.6
y-fish survival fish-large w 2
y-sign survival signpost h 1.7
y-logs survival resource-wood w 1.6
y-rock survival rock-b w 3
y-open survival barrel-open h 1.2
y-trophy arena trophy h 1.8
y-statue arena statue h 3.4
y-rack arena weapon-rack w 2
y-column arena column h 4
y-banner arena banner h 3
y-soldier arena character-soldier h 1.7
y-house suburb building-type-a w 6
y-house2 suburb building-type-k w 6
y-tower city building-skyscraper-e h 13
y-shop city building-a h 7
y-plant industry building-h w 6
y-water industry water-tower h 7
y-turbine industry windmill h 9
y-chimney industry chimney-large h 8
y-tank industry detail-tank h 3
y-container industry shipping-container-a w 3
y-tractor cars tractor w 2.6
y-fire cars firetruck w 3.6
y-kart cars kart-oobi w 2.2
y-helix marble helix-large-half-right w 6
y-bend marble bend-large w 4
y-orc minidungeon character-orc h 1.7
y-gacha shop gacha-machine h 2
y-fruit shop display-fruit w 2.2
y-bread shop display-bread w 2.2
y-cart shop shopping-cart w 1.8
y-pipe skate half-pipe w 4
y-box skate obstacle-box w 2.4
y-board skate skateboard w 1.8
y-rockgate cave gate-rock w 5
y-cavegate cave gate-metal-bars w 5
y-crypt moddungeon gate-door w 5
y-lasers modspace gate-lasers w 5
y-tunnel modspace corridor w 6
y-checker racing flagCheckers h 4
y-stand racing grandStandAwning w 6
y-racer racing raceCarRed w 3
y-arch racing overheadLights w 6
y-fan people character-female-a h 1.7
y-fan2 people character-male-a h 1.7
# --- version 3.0: the far isles' puzzle pieces (2026-12-03)
red platformer coin-gold c 0.75 #ff4433
torch nature statue_column h 1.45
saw-plank survival floor-old b 2.4,0.3,7
saw-post nature statue_column h 1.8
rope-plank survival floor b 2.4,0.2,1.2
rope-post platformer poles h 1.5
# --- emerald ruins (Nature Kit, Survival Kit and Cube Pets)
j-stone nature cliff_block_stone u
j-palm nature tree_palmTall h 6
j-palm2 nature tree_palmBend h 5.4
j-palm3 nature tree_palmDetailedTall h 6.6
j-fat nature tree_fat_darkh h 5
j-plateau nature tree_plateau_dark h 6.4
j-tree nature tree_detailed_dark h 5.6
j-bush nature plant_bushLarge w 2.4
j-bush2 nature plant_bushDetailed w 2
j-fern nature plant_flatTall w 1.6
j-head nature statue_head h 3.4
j-idol nature statue_head h 1.7 #3fc98e
j-column nature statue_column h 3.8
j-broken nature statue_columnDamaged h 2.6
j-obelisk nature statue_obelisk h 4.6
j-ring nature statue_ring h 3
j-log nature log_large w 2.8
j-stump nature stump_oldTall h 2.2
j-bamboo nature crops_bambooStageB h 3.2
j-flower nature flower_redA h 1.1
j-rock nature rock_tallA h 3.6
j-fire nature campfire_logs w 1.4
j-tent nature tent_detailedOpen w 3.2
j-bridge nature bridge_wood w 4
j-crate survival box-large w 1.4
j-barrel survival barrel h 1.2
j-canvas survival tent-canvas w 2.8
j-stand survival campfire-stand w 1.8
j-chest survival chest h 1.0
j-planks survival resource-planks w 1.8
j-bench survival workbench w 2.2
j-crab pets animal-crab h 1.0
j-parrot pets animal-parrot h 1.0
# 3.2: the temple's own things: pots and urns to carry (they hold a plate
# down as well as a crate does), a broken wall, a square pillar, rubble,
# lilies on the streams, a canoe by the camp, more of the jungle's floor,
# and a caterpillar for the yards (crabs keep to the water's edge)
j-pot nature pot_large h 1.0
j-pot2 nature pot_small h 0.75
j-urn graveyard urn-round h 1.1
j-wall graveyard stone-wall-damaged w 2.6
j-pillar graveyard pillar-square h 3.2
j-debris graveyard debris w 1.8
j-lily nature lily_large w 1.7
j-canoe nature canoe w 3.8
j-leafs nature grass_leafsLarge w 1.7
j-flower2 nature flower_purpleA h 1.1
j-rock2 nature rock_largeA w 2.6
j-bug pets animal-caterpillar h 0.9
# --- windmill vale (3.1: Fantasy Town, Hexagon, Minigolf, Graveyard,
# Nature and Castle kits, and Cube Pets): the great mill's tower, cap and
# the sails that turn on it (centred on their hub), the vale's mills,
# farm, hay, crops and beasts
v-sails fantasy windmill c 3.12
v-tower castle tower-hexagon-base h 7.4
v-cap castle tower-hexagon-roof h 4.2 #b85a3c
v-mill golf structure-windmill h 9
v-mill2 hexagon unit-mill h 7
v-house hexagon unit-house h 5.6
v-barn hexagon unit-house w 9 #c0482f
v-hay graveyard hay-bale w 2.2
v-hay2 graveyard hay-bale-bundled w 2.2
v-corn nature crops_cornStageD h 2.6
v-wheat nature crops_wheatStageB h 1.3 #e2b13c
v-pumpkin nature crop_pumpkin w 1.1
v-flower nature flower_yellowA h 1.3
v-fence fantasy fence w 2.6
v-tree fantasy tree-high-round h 6.5
v-tree2 fantasy tree h 5
v-post fantasy pillar-wood h 3
v-bench fantasy stall-bench w 2
v-wheel fantasy wheel h 1.4
v-hog pets animal-hog h 1.2
v-chick pets animal-chick h 0.7
# (the vale rebuilt, 2026-12-04: a market's stall, stool, cart and banners,
# a trough and a field gate from the Fantasy Town Kit; carrots, turnips,
# melons, tilled rows, young corn, a sign, logs and a stump from the Nature
# Kit; a bunny, a dog and a beaver from Cube Pets)
v-stall fantasy stall h 0.9
v-stool fantasy stall-stool h 0.8
v-gate fantasy fence-gate w 2.6
v-cart fantasy cart-high w 3
v-banner fantasy banner-red h 3.4
v-banner2 fantasy banner-green h 3.4
v-trough fantasy fountain-square-detail w 4.4
v-carrot nature crop_carrot h 0.8
v-turnip nature crop_turnip h 0.7
v-melon nature crop_melon w 1.0
v-rows nature crops_dirtDoubleRow w 2.6
v-sign nature sign h 1.6
v-logs nature log_stackLarge w 2.6
v-stump nature stump_old h 0.9
v-corn2 nature crops_cornStageB h 1.6
v-bunny pets animal-bunny h 0.8
v-dog pets animal-dog h 1.1
v-beaver pets animal-beaver h 0.9
# the vale's village (3.2): houses BUILT of the Fantasy Town kit's walls
# and roofs (see BUILT below), 3.3 m a storey
v-cottage fantasy =cottage w 6.9
v-townhouse fantasy =townhouse w 6.9
v-inn fantasy =inn w 10.2
v-longhouse fantasy =longhouse w 10.2
# --- galleon skies (3.3: the Pirate Kit and Cube Pets): the sky ships, the
# merchant galleon and the pirates' (fitted to the middle of the deck the
# game moves, the waist behind the mainmast: see build-game-worlds.py's
# ship()), the flagship over the last isle, docks, a lookout tower, the
# swings' seats and the deck's cargo
g-galleon pirate =galleon k 1.6,0,1.94375,-1.25
g-corsair pirate =corsair k 1.6,0,1.94375,-1.25
g-flagship pirate ship-pirate-large h 16
g-pennant pirate flag-high-pennant h 5
g-dock pirate structure-platform-dock-small w 3.2
g-tower pirate tower-complete-large h 9
g-crate pirate crate h 1.1
g-cannon pirate cannon w 2.2
g-seat pirate platform-planks b 2.4,0.35,2
g-blackship pirate ship-ghost h 5.2
g-rampart pirate castle-wall w 2
g-gate pirate castle-gate w 4
g-window pirate castle-window w 2
g-rock pirate rocks-a w 3.4
g-rock2 pirate rocks-b w 3
g-sloop pirate ship-small h 9
g-turret pirate tower-complete-small h 6.5
g-bottle pirate bottle-large h 0.9
g-hole pirate hole w 2.4
g-shovel pirate tool-shovel h 1.3
g-palm pirate palm-detailed-straight h 6.5
g-shed pirate structure w 4
g-rail pirate structure-fence w 3
g-jolly pirate flag-pirate-pennant h 3.4
g-mast pirate mast h 9
# --- copper canyon (3.4: the Train Kit, with the Nature Kit's cacti and the
# Survival Kit's red rocks and camp): the trains the player rides, each
# car three times its size and fitted to the middle of the deck slab the
# game moves (its deck is at 0.46 of the kit's metres over the rails, the
# slab half a metre thick: see build-game-worlds.py's CARS); the track,
# its rails' top at y 0 and its beginning at the origin, heading +z; and
# the canyon's own things
r-loco train train-locomotive-a k 3,0,0.376667,0
r-flat train train-carriage-flatbed k 3,0,0.376667,0
r-deck train train-carriage-flatbed-wood k 3,0,0.376667,0
r-lumber train train-carriage-lumber k 3,0,0.376667,0
r-cont train train-carriage-container-red k 3,0,0.376667,0
r-cont2 train train-carriage-container-blue k 3,0,0.376667,0
r-cont3 train train-carriage-container-green k 3,0,0.376667,0
r-box train train-carriage-box k 3,0,0.376667,0
r-coal train train-carriage-coal k 3,0,0.376667,0
r-tank train train-carriage-tank k 3,0,0.376667,0
r-block nature cliff_block_stone u - #c9744a
r-rail train railroad-straight k 3,0,-0.9,0
r-bend train railroad-corner-large k 3,0,-0.9,0
r-iron train train-locomotive-c h 5
r-cactus nature cactus_tall h 3.4
r-cactus2 nature cactus_short h 2.2
r-prickle nature cactus_short h 0.95
r-weed nature plant_bushDetailed c 1.5 #b8935a
r-buzzard pets animal-parrot h 1.1 #4e3f3a
r-spire nature rock_tallB h 6 #c8683e
r-rock survival rock-sand-b w 3.2
r-rock2 survival rock-sand-c w 2.6
r-rock3 survival rock-sand-a w 1.8
r-tent survival tent w 3.4
r-shelter survival structure-roof w 3.2
r-canvas survival structure-canvas w 3
r-fence survival fence w 3
r-pick survival tool-pickaxe h 1.3
r-bucket survival bucket h 0.7
r-bedroll survival bedroll w 0.9
# --- starlight pier (3.5: the Coaster Kit, with the Racing Kit's tents and
# floodlights, more of the Mini Arcade and the Car Kit's karts). The
# coaster is laid at three times the kit's size, as the railway is. A
# track's y 0 is what a cart's wheels stand on (the board down the middle
# of the wooden one, the rails of the steel one) and it begins at the
# origin, heading +z; a hill is laid in single units of it, each with its
# two ties, the origin at its middle. A cart, a gondola and a kart are
# moved by the middle of the slab that is stood on (or bumps): see
# build-game-worlds.py's CART, GONDOLA and KART
a-rail coaster coaster-wood-straight k 3,0,-0.9,0
a-bend coaster coaster-wood-corner-large k 3,0,-0.9,0
a-hill coaster =woodhill k 3,0,0.1,0
a-rail2 coaster coaster-steel-straight k 3,0,-0.71,0
a-bend2 coaster coaster-steel-corner-large k 3,0,-0.71,0
a-hill2 coaster =steelhill k 3,0,0.29,0
a-cart1 coaster coaster-train-front k 3,0,0.516667,0
a-cart coaster coaster-train k 3,0,0.516667,0
a-cart2 coaster coaster-train-safety k 3,0,0.516667,0
a-gondola coaster =gondola k 2.8,0,0.010714,0
a-post coaster support-large u
a-gate coaster park-entrance w 15
a-ride coaster ride-entrance h 4.5
a-drinks coaster stall-drinks h 5
a-bench coaster bench w 2.2
a-trash coaster trash h 1.2
a-tree coaster tree h 3.4
a-flowers coaster flowers w 1.6
a-tent racing tent w 5
a-tent2 racing tentClosed w 5
a-light racing lightPostLarge h 7
a-banner racing bannerTowerRed h 7
a-barrier racing barrierRed w 2.4
a-barrier2 racing barrierWhite w 2.4
a-bar racing barrierWall u
a-arch racing overheadRoundColored w 9
a-hoops arcade basketball-game h 2.8
a-ticket arcade ticket-machine h 2.6
a-prizes arcade prizes h 2.8
a-slots arcade gambling-machine h 2.6
a-kart cars kart-oobi k 2,0,0.35,0.115
a-kart2 cars kart-oodi k 2,0,0.35,0.115
a-kart3 cars kart-ooli k 2,0,0.35,0.115
a-king cars kart-oozi h 5.2
a-jumbo pets animal-elephant h 3
a-gull pets animal-parrot h 1.0 #f2f2f6
# --- 3.7, Orb Summit: Lord Gloom, a shadow in three shapes (the ghost, in
# shades of violet, then of rose as he is angered, then of night)
z-gloom graveyard character-ghost h 2.4 #9a7cff
z-gloom2 graveyard character-ghost h 2.4 #ff6a9a
z-gloom3 graveyard character-ghost h 2.4 #4c34b0
'''
# the pets to rescue, drawn in moving parts as the hero is
PETS = [(p, 'pets/animal-%s.glb' % p, 1.6, 12) for p in
        'cat dog bunny panda penguin fox tiger bee pig monkey cow parrot deer lion elephant'.split()]
PET_ANIMS = ('idle', 'walk')
# a part's poses are kept only for the animations the game plays
MERGE = 26          # colours nearer than this (RGB distance) become one
PLACES = 3          # decimals kept in the OBJ text
CHUNK = 760         # base64 characters a script line


def house(fronts, roof, chimney=None):
    """A house of the Fantasy Town kit's pieces, one cell deep. The kit is
    a box of walls and roofs a metre a side, not of houses: a wall stands
    on its cell's +x edge, a gable roof's ridge runs along x. `fronts` is
    one tuple a storey, the ground's first, of the front wall's pieces left
    to right (a door, a window ...): the back and the ends are that
    storey's plain wall, stone ("wall") or timber ("wall-wood") as its
    front's first piece is. `roof` is the gable piece each cell is roofed
    with, and `chimney` the cell whose back slope a chimney stands in.
    Returns [(file, x, y, z, turn)]: the turn in degrees about y, made
    before the move, both as chosen() and build() read them."""
    n, floors, out = len(fronts[0]), len(fronts), []
    for k, row in enumerate(fronts):
        plain = 'wall-wood' if row[0].startswith('wall-wood') else 'wall'
        for i, piece in enumerate(row):
            x = i - (n - 1) / 2.0
            out.append((piece, x, k, 0.0, 270))     # the front faces +z
            out.append((plain, x, k, 0.0, 90))
        out.append((plain, -(n - 1) / 2.0, k, 0.0, 180))
        out.append((plain, (n - 1) / 2.0, k, 0.0, 0))
    for i in range(n):
        out.append((roof, i - (n - 1) / 2.0, floors, 0.0, 0))
    if chimney is not None:
        # its pot a third of a metre over the ridge, whichever roof
        y = floors + (1.11 if 'high' in roof else 0.57) - 1.3
        x = chimney - (n - 1) / 2.0
        out.append(('chimney', x, y, 0.0, 90))
        out.append(('chimney-top', x, y + 1.0, 0.0, 90))
    return out


# what both great ships carry on deck: see BUILT, and SHIP_PARTS in
# build-game-worlds.py, which makes each of these solid
CARGO = [('platform-planks', -0.05, 2.30, -1.885, 0, (0.705, 0.17, 0.545)),
         ('barrel', -1.35, 2.10, -0.95, 0, (0.45, 0.45, 0.45)),
         ('crate', 1.3, 2.10, -0.9, 0, (0.6, 0.6, 0.6))]


# Models BUILT of a kit's pieces (3.2): a PACK line whose file is "=name"
# takes its triangles from the recipe here, so a house is ONE model to
# draw where its walls and roofs put as props would be twenty
BUILT = {
    'cottage': house([('wall-door', 'wall-window-shutters')], 'roof-high-gable', 1),
    'townhouse': house([('wall-window-shutters', 'wall-door'),
                        ('wall-wood-window-shutters', 'wall-wood-detail-cross')], 'roof-high-gable', 0),
    'inn': house([('wall-window-glass', 'wall-doorway-round', 'wall-window-glass'),
                  ('wall-wood-window-shutters', 'wall-wood-detail-cross', 'wall-wood-window-shutters')], 'roof-gable', 2),
    'longhouse': house([('wall-wood-door', 'wall-wood-window-glass', 'wall-wood-detail-cross')], 'roof-gable', 0),
    # galleon skies: the kit's two great ships with their cargo hatch
    # battened down (the kit's is an open pit in the middle of the deck a
    # player rides on) and a barrel and a crate lashed by the rails.
    # A piece may end with its scale, "x,y,z" of its own size
    'galleon': [('ship-large', 0.0, 0.0, 0.0, 0)] + CARGO,
    'corsair': [('ship-pirate-large', 0.0, 0.0, 0.0, 0)] + CARGO,
    # starlight pier: a unit of coaster track with the two ties a unit of
    # the kit's own straight has under it
    'woodhill': [('coaster-wood-track', 0.0, 0.0, 0.0, 0), ('coaster-wood-segment', 0.0, 0.0, -0.25, 0),
                 ('coaster-wood-segment', 0.0, 0.0, 0.25, 0)],
    'steelhill': [('coaster-steel-track', 0.0, 0.0, 0.0, 0), ('coaster-steel-segment', 0.0, 0.0, -0.25, 0),
                  ('coaster-steel-segment', 0.0, 0.0, 0.25, 0)],
    # the big wheel's gondola: the kit's fenced walk, its fences turned
    # to the two ends it swings by, and a handle over it (two of the
    # kit's posts and a bar) that the wheel's pin goes through
    'gondola': [('queue-straight', 0.0, 0.0, 0.0, 90), ('support-small', 0.0, 0.1, -0.46, 0, (0.3, 0.8, 0.3)),
                ('support-small', 0.0, 0.1, 0.46, 0, (0.3, 0.8, 0.3)), ('support-small-horizontal', 0.0, 0.84, 0.0, 0, (0.5, 0.5, 1.0))],
}


# ---------------------------------------------------------------- PNG

def read_file(path):
    """A model or a palette: a file, or a member of kits.zip ("kit/file")."""
    if os.path.exists(path):
        return open(path, 'rb').read()
    with zipfile.ZipFile(KITS) as z:
        return z.read(os.path.relpath(path, SRC).replace(os.sep, '/'))


def read_png(path):
    """8-bit RGB, RGBA or palette, not interlaced: what colormap.png is."""
    data = read_file(path)
    plte = b''
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise SystemExit('build-game-models: %s is not a PNG' % path)
    pos, idat, width = 8, b'', 0
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b'PLTE':
            plte = body
        if kind == b'IHDR':
            width, height, depth, ctype, _, _, inter = struct.unpack('>IIBBBBB', body)
            if depth != 8 or ctype not in (2, 3, 6) or inter:
                raise SystemExit('build-game-models: %s: only 8-bit RGB(A) or palette, not interlaced' % path)
            bpp = {2: 3, 3: 1, 6: 4}[ctype]
        elif kind == b'IDAT':
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * bpp
    rows, prev, at = [], bytearray(stride), 0
    for _ in range(height):
        ftype = raw[at]
        line = bytearray(raw[at + 1:at + 1 + stride])
        at += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ftype == 1:
                line[i] = (line[i] + a) & 255
            elif ftype == 2:
                line[i] = (line[i] + b) & 255
            elif ftype == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif ftype == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        rows.append(line)
        prev = line
    if ctype == 3:
        return width, height, lambda x, y: tuple(plte[rows[y][x] * 3:rows[y][x] * 3 + 3])
    return width, height, lambda x, y: tuple(rows[y][x * bpp:x * bpp + 3])


# ---------------------------------------------------------------- glTF

FMT = {5120: 'b', 5121: 'B', 5122: 'h', 5123: 'H', 5125: 'I', 5126: 'f'}
COUNT = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def read_glb(path):
    data = read_file(path)
    if data[:4] != b'glTF':
        raise SystemExit('build-game-models: %s is not a binary glTF' % path)
    pos, doc, blob = 12, None, b''
    while pos < len(data):
        length, kind = struct.unpack_from('<II', data, pos)
        chunk = data[pos + 8:pos + 8 + length]
        if kind == 0x4E4F534A:
            doc = json.loads(chunk)
        elif kind == 0x004E4942:
            blob = chunk
        pos += 8 + length
    return doc, blob


def accessor(doc, blob, index):
    acc = doc['accessors'][index]
    view = doc['bufferViews'][acc['bufferView']]
    n, f = COUNT[acc['type']], FMT[acc['componentType']]
    size = struct.calcsize(f)
    stride = view.get('byteStride', size * n)
    base = view.get('byteOffset', 0) + acc.get('byteOffset', 0)
    return [struct.unpack_from('<' + f * n, blob, base + k * stride) for k in range(acc['count'])]


def matmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def node_matrix(node):
    if 'matrix' in node:
        m = node['matrix']
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    x, y, z, w = node.get('rotation', [0, 0, 0, 1])
    sx, sy, sz = node.get('scale', [1, 1, 1])
    tx, ty, tz = node.get('translation', [0, 0, 0])
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[r[0][0] * sx, r[0][1] * sy, r[0][2] * sz, tx],
            [r[1][0] * sx, r[1][1] * sy, r[1][2] * sz, ty],
            [r[2][0] * sx, r[2][1] * sy, r[2][2] * sz, tz],
            [0, 0, 0, 1]]


def flat_color(doc, prim):
    """The colour of a material without a picture, or None.

    glTF calls baseColorFactor linear, but Kenney's kits of flat colours
    (Nature, Space, Furniture, Racing) carry the colour as it is to be SEEN:
    the Nature Kit's leaves are 0.16, 0.79, 0.67, the teal green of its own
    Preview.png. Until 2026-12-03 this made them sRGB a second time, and
    every such model was drawn washed out: pale cyan palms on peach trunks,
    peach rocks, a pumpkin the colour of sand (three crops were tinted by
    hand to hide it)."""
    if 'material' not in prim:
        return (255, 255, 255)
    pbr = doc['materials'][prim['material']].get('pbrMetallicRoughness', {})
    if 'baseColorTexture' in pbr:
        return None
    return tuple(max(0, min(255, int(round(c * 255)))) for c in pbr.get('baseColorFactor', [1, 1, 1, 1])[:3])


def triangles(path, palette):
    """[(three (x,y,z), three (nx,ny,nz), rgb)] in the model's own space."""
    doc, blob = read_glb(path)
    width, height, pixel = palette
    parent = {}
    for i, node in enumerate(doc['nodes']):
        for child in node.get('children', []):
            parent[child] = i
    out = []
    for i, node in enumerate(doc['nodes']):
        if 'mesh' not in node:
            continue
        m, j = node_matrix(node), i
        while j in parent:
            j = parent[j]
            m = matmul(node_matrix(doc['nodes'][j]), m)
        for prim in doc['meshes'][node['mesh']]['primitives']:
            pts = accessor(doc, blob, prim['attributes']['POSITION'])
            nrm = accessor(doc, blob, prim['attributes']['NORMAL'])
            flat = flat_color(doc, prim)
            uvs = accessor(doc, blob, prim['attributes']['TEXCOORD_0']) if flat is None else None
            idx = ([v[0] for v in accessor(doc, blob, prim['indices'])] if 'indices' in prim
                   else list(range(len(pts))))
            for t in range(0, len(idx), 3):
                tri = idx[t:t + 3]
                rgb = flat
                if flat is None:
                    u = sum(uvs[k][0] for k in tri) / 3 % 1.0
                    v = sum(uvs[k][1] for k in tri) / 3 % 1.0
                    rgb = pixel(min(width - 1, max(0, int(u * width))), min(height - 1, max(0, int(v * height))))
                ps, ns = [], []
                for k in tri:
                    x, y, z = pts[k]
                    ps.append(tuple(m[r][0] * x + m[r][1] * y + m[r][2] * z + m[r][3] for r in range(3)))
                    a, b, c = nrm[k]
                    n = [m[r][0] * a + m[r][1] * b + m[r][2] * c for r in range(3)]
                    length = sum(q * q for q in n) ** 0.5 or 1.0
                    ns.append(tuple(q / length for q in n))
                out.append((ps, ns, rgb))
    return out


def chosen(tris, choice):
    """The triangles with a MODELS entry's turn and ground applied."""
    import math
    out = tris
    if 'ground' in choice:
        out = [t for t in out if max(p[1] for p in t[0]) > choice['ground']]
    if choice.get('turn'):
        a = math.radians(choice['turn'])
        c, s = math.cos(a), math.sin(a)

        def turn(v):
            return (v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c)
        out = [([turn(p) for p in t[0]], [turn(n) for n in t[1]], t[2]) for t in out]
    return out


# ---------------------------------------------------------------- OBJ

def num(value, places=PLACES):
    text = ('%.' + str(places) + 'f') % value
    text = text.rstrip('0').rstrip('.')
    return '0' if text in ('-0', '') else text


def tinted(tris, tint):
    """The same triangles in shades of one colour, "#rrggbb"."""
    want = [int(tint[i:i + 2], 16) for i in (1, 3, 5)]
    light = max(sum(t[2]) for t in tris) or 1
    return [(ps, ns, tuple(int(round(c * sum(rgb) / light)) for c in want)) for ps, ns, rgb in tris]


def fitted(mode, size, tris):
    """A PACK line's triangles, moved and scaled as its mode says."""
    lo = [min(p[a] for t in tris for p in t[0]) for a in range(3)]
    hi = [max(p[a] for t in tris for p in t[0]) for a in range(3)]
    span = [max(1e-6, hi[a] - lo[a]) for a in range(3)]
    mid = [(lo[a] + hi[a]) / 2 for a in range(3)]
    if mode == 'u':
        scale = [1 / span[a] for a in range(3)]
    elif mode == 'b':
        want = [float(v) for v in size.split(',')]
        scale = [want[a] / span[a] for a in range(3)]
    elif mode == 'k':
        want = [float(v) for v in size.split(',')]
        scale = [want[0]] * 3
        mid = want[1:4]
    else:
        across = {'h': span[1], 'w': max(span[0], span[2]), 'c': max(span)}[mode]
        scale = [float(size) / across] * 3
        if mode in 'hw':
            mid[1] = lo[1]
    out = []
    for ps, ns, rgb in tris:
        qs = [tuple((p[a] - mid[a]) * scale[a] for a in range(3)) for p in ps]
        ms = []
        for n in ns:
            n = [n[a] / scale[a] for a in range(3)]
            length = sum(q * q for q in n) ** 0.5 or 1.0
            ms.append(tuple(q / length for q in n))
        out.append((qs, ms, rgb))
    return out


def build(fit, mode, tris):
    lo = [min(p[a] for t in tris for p in t[0]) for a in range(3)]
    hi = [max(p[a] for t in tris for p in t[0]) for a in range(3)]
    span = [max(1e-6, hi[a] - lo[a]) for a in range(3)]
    mid = [(lo[a] + hi[a]) / 2 for a in range(3)]
    places = PLACES
    if mode == 'keep':
        # placed by fitted() already; a big model needs fewer decimals
        scale, mid = [1.0] * 3, [0.0] * 3
        places = 2 if max(span) > 2.5 else 3
    elif isinstance(mode, tuple):
        # a part: a set scale about its own origin, which it turns about
        scale = [mode[1]] * 3
        mid = [0.0, 0.0, 0.0]
    elif mode == 'uniform':
        k = fit[1] / span[1]
        scale = [k, k, k]
    else:
        scale = [fit[a] / span[a] for a in range(3)]
    # colours, most used first, each merged into the first near one
    use = {}
    for t in tris:
        use[t[2]] = use.get(t[2], 0) + 1
    keep = []
    for rgb in sorted(use, key=lambda c: (-use[c], c)):
        if not any(sum((rgb[i] - k[i]) ** 2 for i in range(3)) ** 0.5 < MERGE for k in keep):
            keep.append(rgb)

    def nearest(rgb):
        return min(range(len(keep)), key=lambda i: (sum((rgb[j] - keep[i][j]) ** 2 for j in range(3)), i))

    verts, vindex, norms, nindex, faces = [], {}, [], {}, {}
    for ps, ns, rgb in tris:
        corner = []
        for p, n in zip(ps, ns):
            # non-uniform scaling bends normals by the inverse scale
            n = [n[a] / scale[a] for a in range(3)]
            length = sum(q * q for q in n) ** 0.5 or 1.0
            vk = ' '.join(num((p[a] - mid[a]) * scale[a], places) for a in range(3))
            nk = ' '.join(num(round(q / length, 1 if mode == 'keep' else 2)) for q in n)
            if vk not in vindex:
                vindex[vk] = len(verts) + 1
                verts.append(vk)
            if nk not in nindex:
                nindex[nk] = len(norms) + 1
                norms.append(nk)
            corner.append('%d//%d' % (vindex[vk], nindex[nk]))
        faces.setdefault(nearest(rgb), []).append(' '.join(corner))
    # fast_obj reads a material file only when the model names one; the
    # text given beside the model is what render3dxt hands it
    obj = ['mtllib model.mtl'] + ['v ' + v for v in verts] + ['vn ' + n for n in norms]
    mtl = []
    for slot in sorted(faces):
        obj.append('usemtl c%d' % slot)
        obj += ['f ' + f for f in faces[slot]]
        mtl.append('newmtl c%d' % slot)
        mtl.append('Kd %s %s %s' % tuple(num(c / 255.0) for c in keep[slot]))
    return '\n'.join(obj) + '\n', '\n'.join(mtl) + '\n'


# ------------------------------------------------------- parts and poses

def mat_trs(t, r, s):
    return node_matrix({'translation': t, 'rotation': r, 'scale': s})


def quat_of(m):
    """A rotation matrix (3 x 3, no scale) as a quaternion (x, y, z, w)."""
    tr = m[0][0] + m[1][1] + m[2][2]
    if tr > 0:
        k = (tr + 1.0) ** 0.5 * 2
        return ((m[2][1] - m[1][2]) / k, (m[0][2] - m[2][0]) / k, (m[1][0] - m[0][1]) / k, 0.25 * k)
    if m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        k = (1.0 + m[0][0] - m[1][1] - m[2][2]) ** 0.5 * 2
        return (0.25 * k, (m[0][1] + m[1][0]) / k, (m[0][2] + m[2][0]) / k, (m[2][1] - m[1][2]) / k)
    if m[1][1] > m[2][2]:
        k = (1.0 + m[1][1] - m[0][0] - m[2][2]) ** 0.5 * 2
        return ((m[0][1] + m[1][0]) / k, 0.25 * k, (m[1][2] + m[2][1]) / k, (m[0][2] - m[2][0]) / k)
    k = (1.0 + m[2][2] - m[0][0] - m[1][1]) ** 0.5 * 2
    return ((m[0][2] + m[2][0]) / k, (m[1][2] + m[2][1]) / k, 0.25 * k, (m[1][0] - m[0][1]) / k)


def euler_of(q):
    """Degrees about x, then y, then z: the Kit's b3kQuatEuler, inverted."""
    import math
    x, y, z, w = q
    rx = math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y))
    ry = math.asin(max(-1.0, min(1.0, 2 * (w * y - z * x))))
    rz = math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))
    return [math.degrees(a) for a in (rx, ry, rz)]


def sample(times, values, at, path):
    if at <= times[0]:
        return list(values[0])
    for i in range(1, len(times)):
        if at <= times[i]:
            f = (at - times[i - 1]) / ((times[i] - times[i - 1]) or 1)
            a, b = values[i - 1], values[i]
            if path == 'rotation':
                dot = sum(a[k] * b[k] for k in range(4))
                if dot < 0:
                    b = [-v for v in b]
                v = [a[k] + (b[k] - a[k]) * f for k in range(4)]
                n = sum(c * c for c in v) ** 0.5 or 1.0
                return [c / n for c in v]
            return [a[k] + (b[k] - a[k]) * f for k in range(len(a))]
    return list(values[-1])


def parted(source, height, fps, palette, only=None, places=PLACES):
    """{part: (obj, mtl)} and the animation text."""
    doc, blob = read_glb(os.path.join(SRC, source))
    nodes = doc['nodes']
    parent = {}
    for i, node in enumerate(nodes):
        for child in node.get('children', []):
            parent[child] = i
    rest = {i: (n.get('translation', [0, 0, 0]), n.get('rotation', [0, 0, 0, 1]), n.get('scale', [1, 1, 1]))
            for i, n in enumerate(nodes)}

    def worlds(local):
        out = {}
        for i in range(len(nodes)):
            m, j = mat_trs(*local[i]), i
            while j in parent:
                j = parent[j]
                m = matmul(mat_trs(*local[j]), m)
            out[i] = m
        return out

    # each part's triangles in its own frame; the rest pose's bounds fit it
    width, hgt, pixel = palette
    parts, rest_world = {}, worlds(rest)
    lo, hi = [1e9] * 3, [-1e9] * 3
    for i, node in enumerate(nodes):
        if 'mesh' not in node:
            continue
        tris = []
        for prim in doc['meshes'][node['mesh']]['primitives']:
            pts = accessor(doc, blob, prim['attributes']['POSITION'])
            nrm = accessor(doc, blob, prim['attributes']['NORMAL'])
            uvs = accessor(doc, blob, prim['attributes']['TEXCOORD_0'])
            idx = [v[0] for v in accessor(doc, blob, prim['indices'])]
            for t in range(0, len(idx), 3):
                tri = idx[t:t + 3]
                u = sum(uvs[k][0] for k in tri) / 3
                v = sum(uvs[k][1] for k in tri) / 3
                rgb = pixel(min(width - 1, max(0, int(u * width))), min(hgt - 1, max(0, int(v * hgt))))
                tris.append(([tuple(pts[k]) for k in tri], [tuple(nrm[k]) for k in tri], rgb))
                m = rest_world[i]
                for k in tri:
                    x, y, z = pts[k]
                    for a in range(3):
                        w = m[a][0] * x + m[a][1] * y + m[a][2] * z + m[a][3]
                        lo[a], hi[a] = min(lo[a], w), max(hi[a], w)
        parts[i] = tris
    k = height / (hi[1] - lo[1])
    mid = [(lo[a] + hi[a]) / 2 for a in range(3)]
    models = {}
    for i, tris in parts.items():
        models[nodes[i]['name']] = build(None, ('scale', k), tris)
    # the animations, sampled; each part's pose in the look's space
    lines = []
    for anim in doc.get('animations', []):
        if only and anim['name'] not in only:
            continue
        chans = []
        for c in anim['channels']:
            smp = anim['samplers'][c['sampler']]
            times = [t[0] for t in accessor(doc, blob, smp['input'])]
            values = accessor(doc, blob, smp['output'])
            chans.append((c['target']['node'], c['target']['path'], times, values))
        length = max(ch[2][-1] for ch in chans)
        frames = max(2, int(round(length * fps)) + 1)
        last = {}
        lines.append('anim %s %d %s' % (anim['name'], frames, num(length)))
        for f in range(frames):
            at = length * f / (frames - 1)
            local = {i: list(map(list, rest[i])) for i in rest}
            for node, path, times, values in chans:
                slot = {'translation': 0, 'rotation': 1, 'scale': 2}[path]
                local[node][slot] = sample(times, values, at, path)
            world = worlds(local)
            for i in parts:
                m = world[i]
                sc = [sum(m[r][c] ** 2 for r in range(3)) ** 0.5 for c in range(3)]
                rot = [[m[r][c] / (sc[c] or 1) for c in range(3)] for r in range(3)]
                eu = euler_of(quat_of(rot))
                # unwrap: each angle the nearest to the last frame's
                prev = last.get(i)
                if prev:
                    eu = [e + 360 * round((p - e) / 360) for e, p in zip(eu, prev)]
                last[i] = eu
                pos = [(m[a][3] - mid[a]) * k for a in range(3)]
                lines.append('%d %s %s' % (f + 1, nodes[i]['name'],
                                           ','.join(num(v, places) for v in pos + eu + sc)))
    return models, '\n'.join(lines) + '\n'


def packed(text):
    # mtime 0: the same model always packs to the same bytes
    return base64.b64encode(gzip.compress(text.encode('ascii'), 9, mtime=0)).decode('ascii')


def pack_triangles(kit, model, pal):
    """A PACK line's triangles: a kit's file, or ("=name") a BUILT recipe's
    pieces put together."""
    if not model.startswith('='):
        return triangles(os.path.join(SRC, 'kits', kit, model + '.glb'), pal)
    out = []
    for piece, x, y, z, turn, *more in BUILT[model[1:]]:
        tris = chosen(triangles(os.path.join(SRC, 'kits', kit, piece + '.glb'), pal), {'turn': turn})
        sx, sy, sz = more[0] if more else (1.0, 1.0, 1.0)
        out += [([(p[0] * sx + x, p[1] * sy + y, p[2] * sz + z) for p in ps], ns, rgb) for ps, ns, rgb in tris]
    return out


def kit_palette(kit, cache):
    """A kit's palette picture, or None for a kit of flat colours."""
    key = 'kits/%s' % kit
    if key not in cache:
        try:
            cache[key] = read_png(os.path.join(SRC, 'kits', kit, 'colormap.png'))
        except KeyError:
            cache[key] = (1, 1, lambda x, y: (255, 255, 255))
    return cache[key]


def twice_named():
    """Names that two models share. The game finds a model's text in one
    switch, where the first case of a name is the only one ever reached:
    on 2026-12-04 three rows of Galleon Skies took names the graveyard's
    had (the ghost ship was drawn as the little ghost), and nothing said."""
    names = [entry[0] for entry in MODELS]
    names += [line.split()[0] for line in PACK.strip().split('\n') if line.split() and not line.startswith('#')]
    return sorted(set(n for n in names if names.count(n) > 1))


def block():
    palettes, cache, lines = {}, {}, []
    if twice_named():
        raise SystemExit('build-game-models: two models share a name, and the game would only ever draw the first: %s'
                         % ', '.join(twice_named()))

    def palette_of(name):
        if name not in palettes:
            palettes[name] = read_png(os.path.join(SRC, name))
        return palettes[name]
    palette = palette_of('colormap.png')
    lines.append(BEGIN + ': generated by box3dxt/tools/build-game-models.py from')
    lines.append('-- box3dxt/examples/models/ (Kenney, kenney.nl, CC0); rerun the tool, never edit here.')
    lines.append('-- oiModelData(name) is a model\'s OBJ text ("<name>.obj") or its materials')
    lines.append('-- ("<name>.mtl"), gzipped and base64ed: oiModel unpacks them.')
    lines.append('private function oiModelData pName')
    lines.append('   local tData')
    lines.append('   put empty into tData')
    lines.append('   switch pName')
    for entry in MODELS:
        name, source, fit, mode = entry[:4]
        choice = entry[4] if len(entry) > 4 else {}
        key = (source, choice.get('palette', 'colormap.png'))
        if key not in cache:
            cache[key] = triangles(os.path.join(SRC, source), palette_of(key[1]))
        obj, mtl = build(fit, mode, chosen(cache[key], choice))
        for suffix, text in (('obj', obj), ('mtl', mtl)):
            data = packed(text)
            lines.append('      case "%s.%s"' % (name, suffix))
            for at in range(0, len(data), CHUNK):
                lines.append('         put "%s" after tData' % data[at:at + CHUNK])
            lines.append('         break')
    worlds = []
    for line in PACK.strip().split('\n'):
        f = line.split()
        if not f or f[0].startswith('#'):
            continue
        name, kit, model, mode, size = (f + ['-'])[:5]
        pal = kit_palette(kit, palettes)
        tris = pack_triangles(kit, model, pal)
        if len(f) > 5:
            tris = tinted(tris, f[5])
        obj, mtl = build(None, 'keep', fitted(mode, size, tris))
        for suffix, text in (('obj', obj), ('mtl', mtl)):
            worlds.append(('%s.%s' % (name, suffix), text))
    for key, text in worlds:
        data = packed(text)
        lines.append('      case "%s"' % key)
        for at in range(0, len(data), CHUNK):
            lines.append('         put "%s" after tData' % data[at:at + CHUNK])
        lines.append('         break')
    jobs = [(n, s, h, f, palette, None, PLACES) for n, s, h, f in PARTED]
    jobs += [(n, 'kits/' + s, h, f, kit_palette('pets', palettes), PET_ANIMS, 2) for n, s, h, f in PETS]
    for name, source, height, fps, pal, only, places in jobs:
        models, anim = parted(source, height, fps, pal, only, places)
        texts = []
        for part in sorted(models):
            texts.append(('%s-%s.obj' % (name, part), models[part][0]))
            texts.append(('%s-%s.mtl' % (name, part), models[part][1]))
        texts.append(('%s.parts' % name, '\n'.join(sorted(models)) + '\n'))
        texts.append(('%s.anim' % name, anim))
        for key, text in texts:
            data = packed(text)
            lines.append('      case "%s"' % key)
            for at in range(0, len(data), CHUNK):
                lines.append('         put "%s" after tData' % data[at:at + CHUNK])
            lines.append('         break')
    lines.append('   end switch')
    lines.append('   return tData')
    lines.append('end oiModelData')
    lines.append(END)
    return '\n'.join(lines) + '\n'


def unpacked(text):
    # The block with every model's chunks put back together and unzipped:
    # what the game reads. Deflate's BYTES are not a contract (zlib, zlib-ng
    # and their versions pack the same text differently, and a CI runner's
    # Python failed this gate on 2026-11-26 for that alone), so --check
    # compares this, and a model whose TEXT moved still fails.
    out, case, data = [], None, []

    def flush():
        if case is not None:
            raw = gzip.decompress(base64.b64decode(''.join(data)))
            out.append('%s %s' % (case, hashlib.sha256(raw).hexdigest()))
    for line in text.split('\n'):
        t = line.strip()
        if t.startswith('case "'):
            flush()
            case, data = t, []
        elif case is not None and t.startswith('put "') and t.endswith('" after tData'):
            data.append(t[len('put "'):-len('" after tData')])
        else:
            if t == 'break' or t == 'end switch':
                flush()
                case, data = None, []
            out.append(line)
    flush()
    return '\n'.join(out)


def main():
    check = '--check' in sys.argv[1:]
    game = open(GAME, encoding='ascii').read()
    a, b = game.find(BEGIN), game.find(END)
    if a < 0 or b < a:
        raise SystemExit('build-game-models: no "%s" ... "%s" block in %s' % (BEGIN, END, GAME))
    b = game.index('\n', b) + 1
    made = block()
    want = game[:a] + made + game[b:]
    same = want == game
    if not same and check:
        same = (game[:a] == want[:a] and game[b:] == want[a + len(made):]
                and unpacked(game[a:b]) == unpacked(made))
    if same:
        print('build-game-models: OK (%d model(s) and %d in parts carried, each matching examples/models/)'
              % (len(MODELS) + sum(1 for l in PACK.strip().split('\n') if not l.startswith('#')), len(PARTED) + len(PETS)))
        return 0
    if check:
        # name the first line that differs, so a runner that disagrees says where
        have = unpacked(game[a:b]).split('\n')
        made_lines = unpacked(made).split('\n')
        for n, (x, y) in enumerate(zip(have, made_lines)):
            if x != y:
                print('build-game-models: block line %d differs:\n  carried: %s\n  made:    %s' % (n + 1, x[:120], y[:120]))
                break
        else:
            if len(have) != len(made_lines):
                print('build-game-models: the block has %d lines, the models make %d' % (len(have), len(made_lines)))
        print('build-game-models: STALE: the GAME MODELS block in %s is not what examples/models/ makes;'
              ' run python3 tools/build-game-models.py' % os.path.relpath(GAME, ROOT))
        return 1
    open(GAME, 'w', encoding='ascii', newline='\n').write(want)
    print('build-game-models: wrote %d model(s) into %s' % (len(MODELS), os.path.relpath(GAME, ROOT)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
