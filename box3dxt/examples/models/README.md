# Orb Island's models

The game's character, checkpoint flags, platforms, gate, clouds, trees,
grass, round isles, lift pads, vault walls, terraces, slabs, flying
enemies, fountain and coin blocks are built from these models
by [Kenney](https://kenney.nl), from three of his starter kits:

| Kit | Commit |
|---|---|
| [Starter Kit 3D Platformer](https://github.com/KenneyNL/Starter-Kit-3D-Platformer) | 3fa8a04b1c01ab23db43123d4ce814a34c3fc7f0 |
| [Starter Kit City Builder](https://github.com/KenneyNL/Starter-Kit-City-Builder) | 4535092b740b378b700efd9df9e27a631815b84a |
| [Starter Kit FPS](https://github.com/KenneyNL/Starter-Kit-FPS) | 185fd2326d74a5cf858cffc616f87cf9696f9cc0 |

Each kit's README says its 3D models are licensed
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public
domain). The kits' code is MIT; none of their code is used here.

| File | Used as |
|---|---|
| `character.glb` | the player |
| `flag.glb` | the checkpoint flags |
| `platform.glb` | the moving and turning platforms, and the pressure plates |
| `platform-falling.glb` | the crumbling platforms |
| `cloud.glb` | the clouds |
| `brick.glb` | the gate the plates open |
| `grass-trees-tall.glb`, `grass-trees.glb` | the stands of trees (City Builder; their square of ground left out) |
| `grass.glb` | the grass tufts |
| `platform-grass-large-round.glb` | the sky isle, the east islet and the floating platform |
| `platform-medium.glb` | the two lifts |
| `wall-high.glb` | the vault's walls (FPS) |
| `platform-large-grass.glb` | the two terraces of the second level (FPS) |
| `platform-large.glb` | the slabs of the west stair, the bridge and the climb to the summit |
| `enemy-flying.glb` | the two flying enemies (FPS) |
| `pavement-fountain.glb` | the fountain on the summit (City Builder) |
| `block-coin.glb` | the coin blocks |
| `grass-small.glb` | the small tufts on the upper levels |
| `colormap.png` | the palette the Platformer and City Builder models take their colours from (the two kits share it) |
| `colormap-fps.png` | the FPS kit's palette, renamed from its `colormap.png` |

Version 2.0's nine new worlds and the heroes that can be found in them are
built from models of twenty-five of Kenney's kits, out of his Game Assets
All-in-1 3.8.0, every one of them CC0 1.0: Platformer, Pirate, Castle,
Fantasy Town, Hexagon, Graveyard, Holiday, Food, Factory, Mini Dungeon, Mini
Forest, Nature, Space, Space Station, Tower Defense, Toy Car, Train, Brick,
Coaster, Mini Arcade, Minigolf, Furniture, Blaster, Watercraft and Cube Pets.
`kits.zip` holds the ones that are used, each kit in a folder with its own
palette; `tools/build-game-models.py` lists them (`PACK` and `PETS`) with
the name the game gives each and how it is fitted. `thumbs/` holds the
map's pictures of the worlds, made from the game itself.

Version 3.0's far isles add models from the same All-in-1 3.8.0, CC0 1.0
as well: for Emerald Ruins, jungle trees, ferns, ruined columns, stone
heads, an obelisk and a log bridge from the Nature Kit; a camp's tents,
fire, chest, planks and workbench, and the old boards of the see-saw and
the rope bridge, from the Survival Kit, which 3.0 adds to `kits.zip`;
the poles of the rope bridge from the Platformer Kit; and a crab, a
parrot and a monkey (the new hero) from Cube Pets. The torches are the
Nature Kit's column with a flame of the game's own.

Version 3.1's Windmill Vale adds eighteen more files of the same pack to
`kits.zip`: the great mill's hexagonal tower and its roof from the Castle
Kit, under the Fantasy Town Kit's windmill sails (whose sails turn); a
windmill from the Minigolf Kit and a mill and houses from the Hexagon Kit
(the barn is the house, tinted red); hay bales from the Graveyard Kit;
corn, wheat, a pumpkin and a flower from the Nature Kit, tinted the
colours of a harvest; a fence, a tree, wooden posts, a bench and a
wheel from the Fantasy Town Kit; and a cow (the new hero), a hog (Old
Tusker and the farms' hogs) and a chick from Cube Pets.

Version 3.2 changes the cast and adds no kit: the knights are the Mini
Arena's soldier (a graveyard keeper stood in before), Sweet Skies'
walkers are gingerbread men where eggs walked, the Toy Box's are toy
engines where a bear's head on a plaque did, and Buccaneer Bay has a
skeleton pirate and the Survival Kit's barrel. The flat-coloured kits (Nature, Space, Furniture, Racing)
keep the colours their files give: the builder had read them as linear
light and lightened every one.

The Emerald Ruins rebuilt on 2026-12-04 (still 3.2) take twelve more
files of the same pack: from the Nature Kit two clay pots, a lily pad, a
canoe, a clump of broad leaves, a purple flower and a large rock; from
the Graveyard Kit an urn, a square pillar, a damaged stone wall and a
heap of debris; and a caterpillar from Cube Pets, which keeps the ruin
yard where a crab did (crabs keep to the water's edge now). The pots and
the urn are loose things, to pick up and throw. The isle's masonry (its
bridges, ledges, islets and pyramid) is no model: the game makes each
block and papers it with `art.zip`'s brick tile.

Windmill Vale's second half, rebuilt the same day (still 3.2), takes
thirty more files of the same pack. From the Fantasy Town Kit: a plain
stall (a trestle table), a stool, a fence gate, a high cart, two banners
and the square fountain (the market's trough); and fourteen of its walls
and roofs (plain, with doors, with shuttered and glazed windows and with
cross timbers, in stone and in timber; two gable roofs; a chimney and its
pot). The kit is a box of walls and roofs a metre a side, not of houses:
`tools/build-game-models.py` puts them together (its `BUILT` table) into
the village's four houses, a cottage, a town house, an inn and a long
house, each ONE model in the game. From the Nature Kit: a carrot, a
turnip, a melon, young corn, tilled rows, a sign, a stack of logs and an
old stump. And a beaver from Cube Pets, by the mill race. The stools and
the melons are loose things, to pick up and throw.

Version 3.3's Galleon Skies is built of the Pirate Kit, with more of its
files than the bay took: the two great ships (the merchant's and the
pirates', one hull), the small ship and the ghost ship, a dock, planks (a
swing's seat), the large and the small tower, the castle's wall, its
window and its gate, two pennants, a mast, a cannon, a crate, a large
bottle, two heaps of rocks (hung where a swing's ropes are made fast), a
straight palm, the open shed and the fenced one, and a hole with a shovel
left in it. The great ships are `BUILT` as the vale's houses are: the
kit's hull has an open cargo hatch amidships, so each is carried with
planks over it and a barrel and a crate on deck, its origin at the middle
of the deck the game moves (the `PACK` mode `k`). What is walked on aboard
is not the model: `tools/build-game-worlds.py` holds her decks, stairs and
rails as boxes measured off it (`SHIP_PARTS`), and `tests/engine-demo.lc`
stands the player on places all over her to see that the two agree. The
isles and the clouds under them are no new files: an isle is a rock the
game makes for its size (`oiIsleMake`) wearing `art.zip`'s grass, dirt and
rock, and the sea of cloud is the first island's cloud, larger. The crate
and the bottle are loose things. Two models may not share a name (the game
would only ever draw the first): the builder refuses that since
2026-12-04, when three of this isle's rows had taken names the graveyard's
had and the ghost ship was drawn as the little ghost.

Version 3.4's Copper Canyon is built of the Train Kit, with more of its
files than the Toy Box took: an engine and nine cars (two flat cars, one
of them decked with planks; a car of logs; red, blue and green
containers; a box car, a coal car and a tank car), the straight rail and
the large corner, and a second engine, which is Big Iron. Each car is
carried with its origin at the middle of its deck, at three times the
kit's size (the `PACK` mode `k`), and what is walked on is not the model:
`tools/build-game-worlds.py` holds each car's deck and load as boxes
measured off it (`CARS`). The straight rail is one piece 12 m long,
stretched to the straight it lies on; the corner is a quarter turn of 12 m
and turns one way only, so a turn the other way is the same piece laid
from its far end. From the Nature Kit: the tall cactus and the short one
(which, small, is also the prickly pear that hurts), a tall rock tinted
red for the spires on the buttes, a bush tinted straw for the tumbleweed,
and the cliff block tinted red. From the Survival Kit, the prospectors'
camps: three sand rocks, a tent, a roof on posts, a canvas, a fence, a
pickaxe, a bucket and a bedroll. From Cube Pets: the deer, who is rescued
here, and the parrot again, tinted dark, as the buzzards. The buttes, the
trestles, the tunnels' timbered mouths, the crossing bells and the signal
posts are no files: the game makes them (`oiIsleObj`'s "mesa",
`oiTrestleMake`, `oiTunnelMake`, `oiBellMake`, `oiSignalMake`), the buttes
wearing `art.zip`'s sand, dirt and rock. The dock planks, barrels, crates,
lanterns, the water tower and the hog are models earlier isles brought.

Version 3.5's Starlight Pier is built of the Coaster Kit, with more of its
files than the Toy Box took. The two coasters' rails are its wooden and
its steel track: the straight, stretched to the straight it lies on; the
large corner, a quarter turn of 12 m laid from its far end where the turn
is the other way; and for a hill a short length the builder puts together
(`BUILT`) of the kit's bare track and two of its segments, tipped to its
own slope. The carts are the front car, the car, and for the Comet the
car with its safety bar, each carried with its origin at the middle of
its top, at three times the kit's size (the `PACK` mode `k`), because
the top is what is ridden. A gondola of the big wheel is `BUILT` too: the
kit's fenced walk, with two of its small supports and a crosspiece as the
hanger. Its large support, stretched, is every steel post: under the
Comet, the gantry, the arches and beside the bars. And the park's gate,
the ride's entrance, a drinks stall, a bench, a bin, a tree and a bed of
flowers. From the Racing Kit: two tents, the tall light, a banner tower,
a red and a white barrier, the round overhead sign (the arches of lights
over the coasters) and the striped barrier wall (the bars the Comet's
riders jump). From the Mini Arcade: a basketball game, a ticket machine,
a prize stand and a slot machine. From the Toy Car Kit three more karts:
with the one the Toy Box had, the three bumper cars, and at more than
twice their size the Dodgem King. From Cube Pets: the lion, who is
rescued here, an elephant, and the parrot again, tinted white, as the
gulls. The pier's decks and piles and the big wheel's rims, spokes and
frame are no files: the game makes them (`oiPierMake`, `oiWheelMake`),
the decks wearing `art.zip`'s `tex/wood.png`, which 3.5 adds. The claw
machine, the pinball table, the food stall, the lamps, the barrel and
the crab are models earlier isles brought.

Version 3.7's Orb Summit adds no file to `kits.zip`: the last isle is
built of what the far isles brought. Two `PACK` rows are new over files
already there. The elephant of Cube Pets, which 3.5 brought as the
circus's, is a friend to rescue and play as (`PETS`, drawn in moving
parts as the others are). Lord Gloom, the last boss, is the Graveyard
Kit's ghost at 2.4 m, in three tints, one a shape (`z-gloom`, violet;
`z-gloom2`, rose; `z-gloom3`, the blue of night). The summit's towers
are the Pirate Kit's turrets, the Great Lantern is the Hexagon Kit's
wizard tower among the Space Kit's crystals, and the Gate of Light is
the Nature Kit's stone ring at four times its size. Its map picture,
`thumbs/world-16.jpg`, was taken from the game on OXT-Beyond's Linux
server engine with render3dxt: Lord Gloom asleep under the Gate of Light.

## The game's art: `art.zip`

Version 3.2's overlays, key pictures, title font and ground pictures are
Kenney's too, from the same All-in-1 3.8.0 and CC0 1.0 like the models.
`art.zip` holds them at the sizes the game shows them, and
`tools/build-game-art.py` carries every file into the game between the
`GAME ART` markers (gzipped and base64ed, as the sounds are); its `--check`
is one of the member's gates.

| Files | From | Made by |
|---|---|---|
| `ui/hint.png`, `ui/bar.png`, `ui/card.png`, `ui/chip.png` | UI Pack - Adventure, `PNG/Double`: `panel_grey_dark`, `panel_grey_bolts_dark`, `panel_brown`, `button_brown` | stretched to 640 x 46, 480 x 44, 500 x 160 and 132 x 40 with their corners kept (20, 20, 30 and 14 pixels) |
| `ui/ribbon.png`, `ui/pip-on.png`, `ui/pip-off.png` | the same pack: `banner_hanging`, `progress_red_small`, `progress_transparent_small` | scaled to 400 x 100 and 24 x 24 |
| `ui/star.png`, `ui/jewel.png` | the same pack: `minimap_icon_star_yellow`, `minimap_icon_jewel_red` | as they are |
| `key/*.png` | Input Prompts, `Keyboard & Mouse/Default`: `keyboard_<key>`, and `mouse_left` as `mouse` | scaled to 32 x 32 |
| `pad/*.png` | Input Prompts, `Xbox Series/Default`: `xbox_button_color_<button>` | scaled to 32 x 32 |
| `font/future.ttf`, `font/narrow.ttf` | Kenney Fonts: Kenney Future, Kenney Future Narrow | as they are |
| `tex/*.png` | Voxel Pack, `PNG/Tiles`, 128 x 128: `grass_top` (as `grass`), `leaves`, `dirt`, `sand`, `snow`, `stone`, `greystone` (`rock`), `gravel_stone` (`gravel`), `gravel_dirt` (`track`), `brick_grey` (`brick`), `ice`, `water`, `wood` (since 3.5) | made patterns: every pixel divided by its tile's mean colour and scaled to 0.9, then held in a palette of 32 colours |
| `sky/*.jpg` (since 3.6) | Skyboxes, `Skyboxes`: `skybox-day` (as `day`), `skybox-morning` (`morning`), `skybox-night` (`night`), `skybox-alien` (`candy`); Skyboxes Space, `Skyboxes`: `skybox-space-day` (`dusk`), `skybox-space-dark` (`deep`), `skybox-space-galaxy` (`galaxy`), `skybox-space-nebula` (`nebula`) | each a painted panorama, 4096 x 2048, scaled to 2048 x 1024 and saved as a JPEG at quality 86 with its colours at full size |

Scaling was done with Pillow's Lanczos filter in a script kept outside the
repository (the tools here use only Python's standard library). The ground
pictures are patterns and not colours because the game's ground already
has its colours, a set to each kind of isle: a tile's mean is 0.9 of white
in every channel, the game names each to the Kit with that mean
(`b3kTexture`'s fifth parameter), and a material wearing one draws the
colour it always drew, patterned. Hidden (`b3kShowTextures false`, the
game's "fast"), the same material is its colour alone.

The skies are the whole sky of an isle, drawn behind everything by
render3dxt 0.4.0 (`b3kSetSky`); box3dxt's own renderer and an older
render3dxt draw the colour the isle always had. Each isle names its sky
in `tools/build-game-worlds.py`, which also turns it so the painted sun
(or moon) stands where the isle's light comes from: Kenney paints it at
bearing 150 and 50 degrees up (the candy sky's at 152), and the four
space skies have none. An isle's fog and far colour are the sky's own
colour at its horizon, which the same table holds, so the far edge of an
isle fades into the picture behind it.

The game is one paste-and-run file that also plays in a web page, so it
cannot load these files. `tools/build-game-models.py` turns them into OBJ
text with flat colours and writes that text into the game between the
`GAME MODELS` markers. If you change a file here, run the tool again; its
`--check` is one of the member's gates.
