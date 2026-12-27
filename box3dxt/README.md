# box3dxt

**Box3D - 3D rigid-body physics - for OpenXTalk / the xTalk family.**

[Box3D](https://github.com/erincatto/box3d) is Erin Catto's 3D physics engine, the 3D
successor of Box2D: rigid bodies, convex and mesh shapes, eight kinds of joint, ray casts and
contact events, written in C17 and released under the MIT license. box3dxt binds it behind the
family's flat C shim and a thin LCB layer, the way box2dxt binds Box2D:

```
Box3D (pinned to a commit, static)                the physics
   |- C shim   src/box3d_shim.c  ->  box3dxt.{so,dll,dylib}     (ABI: b3x_*, v2)
        |- LCB binding  src/box3dxt.lcb     (org.openxtalk.library.boxthreed; public b3*)
```

It moves bodies and tells you where they are, and it can SHOW them: a small software
renderer inside the library paints a world into the imageData of an image, with no graphics
library and no drawing code in the stack. It is there to see a simulation, not to be a game
renderer (no textures; one light). The suite's render3dxt is the textured one, and the two
count cameras, pictures and rays the same way.

## What it can do

- **Worlds and bodies.** Any number of worlds (128 at once); static, kinematic and dynamic
  bodies; forces, impulses, damping, gravity scale, sleeping, motion locks, bullets.
- **Shapes.** Sphere, capsule, box, cylinder, cone, convex hull (from points), triangle mesh
  and height field (static bodies), with density, friction, restitution, rolling resistance,
  collision filters and sensors.
- **Joints.** Revolute, prismatic, spherical, weld, distance, wheel, motor and parallel, with
  their limits, springs and motors, plus a filter joint that only stops two bodies colliding.
- **Queries.** Ray casts (all hits or the closest), a swept sphere, box and sphere overlaps,
  each through an optional category filter.
- **A picture of the world.** `b3RenderWorld` draws every shape, solid, lit and depth-tested
  (or as a wireframe, or with outlines), into a picture up to 2048 pixels each way;
  `b3RenderPixels` is that picture as imageData. A pixel names the shape drawn there and its
  distance, a world point projects into the picture, and a click becomes a ray for
  `b3CastRayClosest`. `b3ShapeTrianglesText` hands any shape to another renderer as triangles.
- **Events.** Contact begin / end / hit, sensor enter / leave, the bodies that moved in the
  last step, and joints pushed past a force threshold: all read by polling after a step, so no
  callback ever runs script.
- **The family's rules.** Nothing runs on a foreign thread into script (rule 1); every export
  validates before it calls Box3D and none can throw across the boundary (rule 2: the shim is
  C, so there is nothing to throw, and Box3D's asserts are counted, not fatal); results that
  are several numbers cross as one short text (rule 3); every handle is a generation-tagged
  integer, and a stale one is a harmless no-op (rule 4).

## Quick taste

```livecodescript
local sWorld, sBall

on startDrop
   put b3WorldCreate(0, -10, 0, 1) into sWorld                -- gravity x y z, worker threads
   get b3ShapeAddBox(b3BodyCreate(sWorld, 0, 0, -1, 0), 20, 1, 20, 0, 0.6, 0)   -- a static floor
   put b3BodyCreate(sWorld, 2, 0, 5, 0) into sBall            -- 2 = dynamic, at x y z
   get b3ShapeAddSphere(sBall, 0, 0, 0, 0.5, 1, 0.6, 0.4)     -- centre, radius, density, friction, bounce
   send "dropFrame" to me in 16 milliseconds
end startDrop

on dropFrame
   b3WorldStep sWorld, 1/60, 4
   put b3BodyPosition(sBall) into field "where"               -- "x,y,z" in metres
   if b3BodyIsAwake(sBall) then send "dropFrame" to me in 16 milliseconds
end dropFrame
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## The game Kit (`b3k...`)

For making games rather than simulations, `src/box3dxt-kit.livecodescript` is a pure-script
toolkit over the binding, the 3D sibling of box2dxt's b2k Kit. You work in metres and degrees
with y up; the Kit runs the world on a fixed step, draws it into one image, moves an orbiting
camera, reads the keyboard, walks a player about, and sends your script `b3kFrame`,
`b3kContact`, `b3kSensorEnter` and `b3kFell`. It draws with the suite's render3dxt when that
extension is loaded (textured, lit, smooth edges) and with box3dxt's own renderer when it is
not; the game code is the same either way.

```livecodescript
on openCard
   b3kQuickStart                          -- world, view, ground, camera, go
   b3kSpawnBox 0, 4, 0, 1, 1, 1, "orange"
   b3kPlayerMake 0, 1, 3                  -- arrows or WASD walk, space jumps
end openCard

on closeCard
   b3kTeardown
end closeCard
```

[docs/kit-guide.md](docs/kit-guide.md) teaches it; [docs/kit-reference.md](docs/kit-reference.md)
lists every handler. `examples/box3dxt-orb-island.livecodescript` is a game on it, one file to
paste into a stack: ten worlds of orbs to find, from a floating island to a space station.

## Status

Joined the suite on 2026-11-20. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim and checks what
  comes back, clean under ASan/UBSan with Box3D's own asserts switched on; a random-call test
  (`tests/fuzz_test.c`) throws valid, stale and hostile arguments at every export and audits
  the worlds as it goes. Both also pass as a 32-bit build and as WebAssembly under node.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library. It loaded the module,
  passed the ABI check, dropped and stacked bodies, cast rays, read events and joints, and
  called every public handler once.
- **In the desktop IDE**, the same day: OXT-Beyond's IDE on 64-bit Linux (engine
  9.7.1-BeyondEngine build 25923; Ubuntu 24.04) loaded a library built on that machine from
  the suite's commit 144d529, by `load extension` and a `revLibraryMapping` line, not as an
  installed extension. A stack built there dropped twelve boxes and spheres in a `send in`
  frame loop: they fell as gravity says, landed at the right height and slept, a ray cast
  found the ground, contact events arrived, a reset repeated the run exactly, and Box3D
  counted no assert. That is one stack on one machine, not the release library.
- **A real model** (2026-11-20): the Utah teapot, 3644 points and 6320 triangles, is loaded
  as a static mesh and as falling hulls by the smoke test, which checks rays at it against
  a ray-triangle test of its own, and from its `.obj` file by the engine self-test.
- **The sky** (ABI 3, 2026-11-21): `b3RenderSetSky` paints the picture behind the shapes
  from one colour at the top to another at the bottom; `b3RenderSetBackground` is unchanged.
  Held natively by hand-worked rows and on the headless Linux server engine, over a locally
  built library and then over the committed `x86_64-linux` one (below); no IDE has drawn one
  yet: verified statically; needs an OXT pass.
- **The renderer** (ABI 2, 2026-11-20): the smoke test holds a picture to Box3D itself (the
  shape and the distance at a pixel against a ray cast through it, over every shape kind and
  the teapot, from five cameras) and to arithmetic done by hand for one square-on box; the
  random-call test renders thousands of small pictures of whatever the other calls left and
  reads every byte. On the server engine the self-test takes the picture as binary data and
  reads its bytes. In OXT-Beyond's desktop IDE on 64-bit Linux the same day (a library built
  on that machine from 9b7b59a, loaded by hand as above) a stack showed the teapot scene in
  an image, the right way up and in the right colours, in all three modes; a click through
  `b3RenderShapeAt` and `b3RenderRay` named the body under it; about 30 frames a second
  solid at 640 by 400 with the engine's default paintCompression and about 48 with "rle"
  (`docs/getting-started.md`, "Seeing the world");
  four minutes with up to 150 spheres counted no assert. One stack on one machine. On
  Windows the renderer has run in the IDE from script, its picture read as data and never
  shown (below); in a window there, and on macOS, it is verified statically; needs an OXT
  pass.
- **The game Kit and Orb Island** (2026-11-21): `tests/engine-kit.lc` runs the Kit as a
  library on the headless Linux server engine (9.7.1-OXT, a locally built library) and checks
  it scene by scene, hand-stepped so every number is reproducible, with box3dxt's renderer and
  again with render3dxt (built from its pull request); `tests/engine-demo.lc` builds Orb
  Island's window there and plays the game through, both ways and with no extension loaded.
  Orb Island has also played in a browser once (2026-11-21, Chromium): a web engine built
  locally from OXT-Beyond's pull request 606, with the committed web archives of box3dxt and
  render3dxt linked in (each SHA-256 checked against its pin), opened it and ran its frame
  loop, render3dxt drawing about 12 pictures a second, the orb counter and timer running and
  nothing in the console; its keys were not driven. The same day it played in a published
  player, the web-2026.11.21 pre-release's Stack Player (box3dxt's ABI 2 web archive, no
  render3dxt), in Chromium, built into a stack file for the community gallery: the window
  built at its size, W walked to an orb that was counted, C dropped crates, V said render3dxt
  was not loaded, a click knocked crates over and a drag turned the camera. Neither has run
  in an IDE: a real window, keyboard and mouse there are verified statically; needs an OXT
  pass (the game's header lists what to look at).
- **Orb Island 3.0, the far isles' first stage** (2026-12-03; the Kit is unchanged): a second
  page of the map, Emerald Ruins (world 11) with torches, switch blocks, a ring of red coins,
  a rope bridge and a see-saw on Box3D's hinges, the monkey as a hero, an eleven-character
  progress code, and full screen. On OXT-Beyond's Linux server engine with the committed
  `x86_64-linux` library, on one build of the file: `tests/engine-worlds.lc` won all eleven
  worlds and reached every orb with its keys-only player; the see-saw lifted it to its cliff
  only with the heavy crate on its high end (without the crate, and from on top of it, the
  cliff was out of reach); `tests/engine-demo.lc` passed with box3dxt and with no extension,
  its full-screen checks laying the window out as a 16:9 screen and a 4:3 one would have it
  and putting it back. The same day in OXT-Beyond Experimental's IDE on 64-bit Windows
  (9.7.1-BeyondEngine, the committed libraries, render3dxt drawing on the processor): the window
  built, the map turned to the far isles, Emerald Ruins played at about 36 pictures a second, and
  full screen (called from script) covered the whole screen, 1821 by 960 as Windows reports it,
  with an 865 by 456 view scaled up and the readout in its corner. F11, Esc and Alt+Return from
  the keyboard there, and the isle's puzzles by hand: verified statically; needs an OXT pass.
  Later that day the first ten isles were reworked to the same rules (each land furnished its
  own way, landmarks at bends and ends, the ground isles' own puzzles: a ring gate, lamps, ice
  switch blocks; hint lines for the pieces a player rides): on the same Linux server engine
  `tests/engine-worlds.lc` won worlds 2 to 11 and reached every orb, and `tests/engine-demo.lc`
  passed with box3dxt (474 checks) and with no extension. Played by hand: verified statically;
  needs an OXT pass.
- **Orb Island 3.1, the second far isle** (2026-12-03; the Kit is unchanged): Windmill Vale
  (world 12), a farming valley whose puzzle is the domino, Box3D's own bodies falling one on
  the next (a line by the farmyard's gate, a winding one in the orchard, a giant that falls
  across the brook as a bridge, a line with one domino gone that the player carries back),
  and a great mill whose turning sails carry four platforms up a cliff, resting at each
  quarter; the cow as a hero, Old Tusker as the boss, and eighteen more of Kenney's models.
  On OXT-Beyond's Linux server engine with the committed `x86_64-linux` library:
  `tests/engine-worlds.lc` won all twelve worlds and reached every orb with its keys-only
  player (Windmill Vale with no falls), and `tests/engine-demo.lc` passed with box3dxt (474
  checks) and with no extension. render3dxt's pictures of the vale, drawn on that engine,
  showed the sails pointing at the platforms as they go round. Played by hand in an IDE:
  verified statically; needs an OXT pass.
- **Orb Island 3.2, the look and the cast** (2026-12-03; the Kit gains `b3kTexture` and
  `b3kTextures`, pictures by name for models given as text, and `b3kShowTextures` and
  `b3kTexturesShown`, which hide and show them at once): the card, the boss's bar and the
  hint are Kenney's interface art with the keys drawn as keys, carried in the file between
  `GAME ART` markers (`tools/build-game-art.py` from `examples/models/art.zip`); an isle won
  leads on to the next by itself; every scenery model of a loose kind is a toy to pick up, at
  one size per kind, and the world builder refuses one left within reach as scenery; knights
  are soldiers, gingerbread men walk where eggs did and toy engines where a bear's head on a
  plaque did, and the bay has a skeleton pirate; the flat-coloured kits are drawn in their own
  colours (the model builder had lightened them). Where render3dxt draws, the ground and the
  water of every isle wear tiles of Kenney's Voxel Pack, kept as patterns over each material's
  own colour, and the first island has rock down its sides to a sea of tiles; "fast" draws
  without them, and "auto", when frames have been slow for three seconds (never while an
  isle's ground is still being made), measures what the pictures and the smooth edges cost
  on that machine and gives up whichever costs more, or neither if neither costs a good
  part of a picture. An isle seen for the first time in a launch opens with its tour: the
  camera in four shots with cuts between them (the hero close, the stretch of the way with
  the most on it, the gate home, and round the hero to where the game's own camera stands),
  the isle's name on the ribbon along the top of the view and what to do at its foot; a key
  of play, a click on the view or a button of the pad ends it, the keys do not have the hero
  until it is over, its time is not time played, and a shot waits for ground render3dxt has
  not made yet. And a title too long for the ribbon is made smaller on its one line: in
  Kenney's Future an isle's "complete!" had wrapped under the ribbon and was cut off (seen
  in the Windows IDE, 2026-12-03).
  On OXT-Beyond's Linux server engine with the committed `x86_64-linux` library:
  `tests/engine-worlds.lc` won all twelve worlds and reached every orb with its keys-only
  player, `tests/engine-demo.lc` passed with box3dxt (537 checks), over render3dxt (551,
  where hiding the pictures changed the grass and left it as bright, and every tour was
  stepped to its end with no frame of its camera behind rock) and with no extension, and
  `tests/engine-kit.lc` passed without render3dxt (265 checks) and with it (323), where a
  model wore the picture its material named and lost it and had it back. The overlays were
  drawn on that engine as a snapshot of the card, in the window's own font.
  In OXT-Beyond's IDE on 64-bit Windows (9.7.1-BeyondEngine, 2026-12-03, driven from script
  and looked at in pictures of the card): the opening card drew with its ribbon and title in
  Kenney's Future, the hint with the F and X keys' pictures, and the first island and
  Buccaneer Bay with their tiles, at 36 to 38 pictures a second with the processor drawing
  (render3dxt 0.1.0), where the tiles cost 1.4 ms of a 26.9 ms frame. The same evening, with
  render3dxt 0.2.0 drawing on the graphics card, the first island's tour was stepped from
  script and looked at in pictures: its name on the ribbon along the top of the view in
  Kenney's Future, the hero close, the gate home, each shot's words at the foot of the view
  beside the Space key's picture, and the clock at 0.0 s; and "Clockwork Works complete!" drew
  on its one line at size 16, 333 of the ribbon's 344 pixels. Everything played by
  hand, a tour in its own time and ended by a key, and what "auto" does on a machine it finds
  slow: verified statically; needs an OXT pass.
- **Orb Island 3.2, Emerald Ruins rebuilt** (2026-12-04; the Kit is unchanged): the first far
  isle is the longest of the game now. Its valley widens into temple courts 60 m across under
  a pyramid of four tiers with the gate home on its top, in real masonry (blocks of any size
  papered with the art's brick tile: bridges, ledges, islets, colonnades, the pyramid) and
  twelve more of Kenney's models. Its first half still teaches one thing at a time; its
  second asks for several at once, each harder than the last: the sun crossing (two mirrors,
  each on an islet reached in one colour of the switch blocks, and a blue wall standing in
  the light between them), a key on a ledge too high to jump, which a crate at its wall is
  the step up to, the fire crossing (three torches and the switch blocks' whole crossing
  against one clock) and the gate of three seals (a crystal lit by two mirrors, a plate held
  down by the big crate that stood in that light, and two torches lit last). None needed a
  new kind of thing in the game: a gate has always opened when every source of its channel
  is on, and light has always been a ray that anything solid stops. What is new is small: a
  gate with seals of more than one kind names the ones still wanted, a key out of a jump's
  reach says what a crate is for, a crate can be made 1.4 m (tall enough to stand in the
  light), and the tour's shot of a gate home on a monument stands back to show it whole.
  On OXT-Beyond's Linux server engine with the committed `x86_64-linux` library, on one build
  of the file: `tests/engine-worlds.lc` won all twelve worlds and reached every orb with its
  keys-only player, which in Emerald Ruins turned each mirror, carried each crate and lit
  each torch itself (396 s of play, one fall); `tests/engine-demo.lc` passed with box3dxt
  (558 checks), over render3dxt (572) and with no extension. Its new section holds the
  pieces to what the isle rests on: a switch wall stops the light only while its colour
  stands, a crate of 1.4 m stops it and a crate of one metre does not, a gate of three kinds
  of seal opens only with all three and then stays open; four of its checks were seen to
  fail with the game changed (the crate's size ignored, the seals' words taken out, the
  key's hint, a blue wall that always stands). render3dxt's pictures of the isle and of its
  tour were drawn on that engine and looked at. In the Windows IDE of 3.2's record above,
  the same day, driven from script and looked at in pictures of the card, render3dxt 0.2.0
  drawing on the graphics card: the isle built in 1.6 s with its 22 orbs, and the sun
  crossing's islet and the pyramid's foot drew in their masonry, with the sun's shadows, at
  51 to 56 pictures a second. The stack there, saved with an older file's window, still
  showed the isle's old picture on the map: a window now takes the map's pictures of the
  file it carries (`oiMapPicsFresh`), which `tests/engine-demo.lc` holds (seen to fail
  without it) and which was seen on Windows with the next build (the vale's record below).
  Played by hand in an IDE, and how hard its puzzles are for a person: verified statically;
  needs an OXT pass.
- **Orb Island 3.2, Windmill Vale rebuilt** (2026-12-04; the Kit is unchanged): the second far
  isle's second half is a village now, and the longest stretch of the game. Past the last
  farm the valley widens to 60 m: a cobbled market square with six houses round it, a quay on
  the mill race, crop fields in beds on the far bank, a lamp court and a wider yard for Old
  Tusker. The houses are Kenney's Fantasy Town kit, which is a box of walls and roofs a metre
  a side: `tools/build-game-models.py` puts them together (its `BUILT` table) into a cottage,
  a town house, an inn and a long house, each ONE model in the game. Its two new puzzles take
  the dominoes further, and ask for several things at once. The chain on the quay is seven
  dominoes, each half as tall again as the last, from one a metre high to a giant of twelve
  that falls across the water and is the bridge; only the smallest can be pushed (the rest
  are "held", each felled by the one before), and it lies back in the market. The lamp
  court's gate wants two things of one line: its last domino on the plate, and a lamp's
  light on the crystal, which that domino stands in until it falls; the line has a domino
  gone, shut in a cage of red switch bars, and a blue switch wall across it further on, so
  the cage opens only in blue and the line runs only in red. What is new in the game is
  small: a domino can be "held", every domino of a line that is down is made fast where it
  lies (the giants alone were), a line stopped by a switch wall says so when it stands up
  again, and a domino behind bars says to find the switch. The chain's gap was measured on
  the engine before it was laid (seven fell in about eleven seconds at 0.65 to 0.75 of each
  one's height before the next; at 0.45 the first leant on the second and stopped), and
  the builder refuses a chain at any other. On OXT-Beyond's Linux server engine with the
  committed `x86_64-linux` library, on one build of the file: `tests/engine-worlds.lc` won
  all twelve worlds and reached every orb with its keys-only player, which in the vale
  fetched both dominoes, stepped on the switch twice, turned the mirror and pushed both
  lines itself (496 s of play, one fall, in Old Tusker's yard); `tests/engine-demo.lc` passed with box3dxt (574
  checks), over render3dxt (588) and with no extension. Its new section holds what the two
  puzzles rest on; four of its checks were seen to fail with the game changed (a held
  domino pushed like any other, the giants alone made fast, a wall in a line never seen,
  the cage's hint taken out). render3dxt's pictures of the village and of both lines,
  standing and fallen, were drawn on that engine and looked at. In the Windows IDE of 3.2's
  record above, the same day, driven from script and looked at in pictures of the card,
  render3dxt 0.2.0 drawing on the graphics card: the isle built in 1.7 s with its 27 orbs
  and six lines of dominoes, the market square drew with its houses and their shadows at
  37 pictures a second, and the map showed Emerald Ruins' new picture in the window kept
  from the older file (`oiMapPicsFresh`, now seen on Windows). Played by hand in an IDE,
  the chain's fall and the lamp court on Windows, and how hard the puzzles are for a
  person: verified statically; needs an OXT pass.
- **Orb Island 3.3, Galleon Skies** (2026-12-04; the Kit gains `b3kAddPartBox`, one more
  solid box on a thing's one body, and its `b3kCamShake` counts the world's clock, not the
  wall's): the third far isle (world 13) is harbours on rocks that
  float over a sea of cloud at sundown, and the ships that sail between them. Its new pieces
  carry the player. A swing is a seat on two ropes: one alone over a short gap, then two
  with a rock between, then three that hand on to one another. A great ship is Kenney's
  galleon with every deck, stair and rail of her solid: ONE platform of some fifty boxes,
  measured off the model, so the Kit glides one thing however many decks she has. She waits
  at her pier, rings her bell when the player is aboard, sails, and does not leave her far
  pier until they have stepped off. Guns on the rocks she passes fire across her: over the
  heads of whoever keeps to the waist, through whoever stands on her castle or her bow,
  where the coins are. The cargo wharf's gate wants a crate on each of two scales, one of
  them fetched over a swing, and the last crossing is from one ship's deck to another's in
  mid air. The Phantom Galleon, a ghost ship that floats, keeps the pirates' fort: a boss
  may now be longer than it is wide (touched within an oval that turns as it turns; a round
  boss is touched within the circle it always was) and may float. The land is new as well:
  an isle is a rock the game makes for its size, with Kenney's grass over it, earth down
  its sides and stone drawing in to a point underneath, and the mist under the world is a
  sea of his clouds. How hard a swing may push was measured on the engine before one was
  laid (a seat of span 8 m on ropes of 7 carried the player at 4.4 and 6.9 m/s2 under the
  feet and threw them off at 9.9), and the builder refuses a swing over 6. The parrot is
  rescued here, and is a hero. On OXT-Beyond's Linux server engine with the committed
  `x86_64-linux` libraries (render3dxt 0.3.0, merged from main the same day), on one build
  of the file: `tests/engine-worlds.lc` won all thirteen worlds and reached every orb with
  its keys-only player, which in Galleon Skies rode every swing and all three ships, carried
  both crates and beat the Phantom Galleon (375 s of play, 23 of 23 orbs, one fall, to the
  boss); `tests/engine-demo.lc` passed with box3dxt (624 checks), over render3dxt (638) and
  with no extension (6); `tests/engine-kit.lc` passed with box3dxt's renderer (278) and
  over render3dxt (337), its new case standing boxes on a part, on a turned thing's part
  and on one that glides. The game's new section stands the player on places all over a
  ship against the heights of the model, rides a swing end to end, boards, sails and lands,
  stands in a gun's fire and under it, and holds the oval and the float of a boss; seven of
  its checks' reasons were put wrong one at a time and each was seen to fail (a ship that
  does not wait, parts laid in the wrong frame, a shot that turns back like a saw, an oval
  that does not turn, a boss that floats while dizzy, a far isle made solid, a seed
  ignored). render3dxt's pictures of the isle (the swings, a galleon at her pier, the fort,
  the Phantom Galleon in its court, an isle from below) were drawn on that engine and
  looked at; the first set showed the ghost ship drawn as the graveyard's little ghost,
  two models having shared a name, which `tools/build-game-models.py` now refuses. No IDE
  has run this isle: its swings and ships by hand, the guns' timing for a person, and the
  halo and the orbs' lamps over it on a graphics card are verified statically; needs an
  OXT pass. Five things were put right the same day, after that build. The Windows IDE
  (OXT-Beyond with render3dxt 0.2.0) was handed the file as the script of a stack saved by
  3.2: the window's stamp had not been bumped with the thirteenth isle, so the window of
  twelve tiles was kept and the map threw for want of the thirteenth; setting the script
  emptied its locals, so a game that had been muted played again; and the footer said
  "Twelve isles". A window is now this file's only with a tile for every isle
  (`oiWindowBuilt`), M's and N's choices are kept with the stack and read each time the
  sound starts (`oiSoundKept`), and the footer asks the game how many isles it has. And
  CI's first run of the thirteen worlds lost Windmill Vale: its player ran out of the 70 s
  every boss fight was given, Old Tusker's charges ending the width of his yard away and
  his three and a half seconds of dizziness being over before the run to him was (six
  plays here: the four with no fall took 47 to 55 s of fighting, and three of the six left
  the player one heart). Every boss, on every isle, now stays dizzy for the run to it at
  6 m/s and a second where that is longer than its own time, and never more than two
  seconds longer (`oiBossDizzyMs`); the test gives a boss 23 s for each blow it can take
  and prints how long each fight was. CI's next run lost Windmill Vale again, at a line of
  dominoes this time, where no play here had: the isle played differently from run to run
  (three plays on an idle and a busy machine: three lengths). The Kit's camera shake
  lasted its time on the wall clock and drew three random numbers each frame it lasted,
  so a run stepped by hand on a busy machine drew fewer than one on an idle machine, and
  whatever asked for a random number next got another. `b3kCamShake` now counts the
  world's own clock (the same three plays: one length), and the Phantom Galleon's float
  the game's. On the Linux server engine, on the build that carries all five: all thirteen
  worlds won, and won again with every isle's frames and counts the same as the first
  time (Old Tusker in 43 s; before the clock's fix but with the boss's change, in 42 to
  51 s in each of eight plays, none with a fall); `tests/engine-demo.lc` passed with
  box3dxt (636 checks), over render3dxt (650), with no extension (6) and, for the
  sound's checks, which no CI lane runs, with render3dxt, gamepadxt and audioxt loaded
  together, audioxt on its silent device (700); `tests/engine-kit.lc` passed with
  box3dxt's renderer (282) and over render3dxt (341), its camera case now stepping a
  shake slowly and quickly; eleven of the new checks' reasons were put wrong one at a
  time and each was seen to fail. The Windows IDE then took the builds as they came,
  from script and with no game started: the sound engine freed first and none left
  alive; the window of twelve tiles found not to be the file's and built again in 0.6 s;
  and on this build the map shown on the Far Isles with Galleon Skies' picture and the
  parrot, the footer reading "Thirteen isles", the window kept as the file's own. Nobody
  has played the build there: the kept sound choices, a boss's longer dizziness and the
  isle itself by hand are verified statically; needs an OXT pass.
- **Orb Island 3.4, Copper Canyon** (2026-12-04; the Kit's `b3kGlideTo` takes a sixth
  word, a heading, and a platform then turns as it glides and carries what stands on it
  round): the fourth far isle (world 14) is red buttes standing in a green river, and the
  railway that threads them. Its trains are Kenney's Train Kit on tracks of straights and
  quarter turns of 12 m: an engine and its cars, each a platform told every frame where it
  will be a tenth of a second on and which way it will head. A train takes up its speed
  and loses it at 2.5 m/s2, waits at its platform until the player is aboard, blows its
  whistle, and does not leave where it sets them down until they have stepped off. It is
  met first on foot, at a crossing whose bell rings while the express is coming; then it
  is ridden; then ridden past low beams, with coins up on a load of logs and a container,
  once a lever has turned its signal green; then a lever throws the points and sends a
  freight up a siding, whose flat cars are the bridge; then a trestle is walked from bay
  to bay between the express's runs; and last a crate is taken through a change of trains
  to the plate of the gate. Big Iron, an engine off its rails, keeps the roundhouse. The
  land is a butte, banded rock down into the river, which the stepping pillars are made of
  too; lines go into buttes by timbered mouths and over the deep on trestles. The deer is
  rescued here, and is a hero. On OXT-Beyond's Linux server engine with the committed
  `x86_64-linux` libraries, on one build of the file: `tests/engine-worlds.lc` won all
  fourteen worlds and reached every orb with its keys-only player, which in Copper Canyon
  waited at each bell until it was quiet, rode four trains, pulled both levers, crossed
  the freight's flat cars, walked the trestle, carried the crate through the change of
  trains and beat Big Iron (440 s of play, 24 of 24 orbs; two plays, the same frames; it
  never fell, and twice lost its three hearts to Big Iron, which took 54 s of fighting);
  `tests/engine-demo.lc` passed with box3dxt (678 checks), over render3dxt (692), with
  no extension (6) and with render3dxt, gamepadxt and audioxt loaded together, audioxt on
  its silent device (742); `tests/engine-kit.lc` passed with box3dxt's renderer (292) and
  over render3dxt (351), its new case turning a platform as it glides, a box and the
  player on it. The game's new section runs a train round an oval at the express's 9 m/s
  with the player and a loose crate on a deck, stands the player beside a line, on the
  front of an engine and before one, and holds a signal, points, a line's end, a treadle,
  two bells and a tunnel's jump to what they should do; twenty-eight of its checks'
  reasons were put wrong one at a time, and each was seen to fail, two of them only after
  their checks were made stricter (a bell that rang on long after a train had passed, and
  cargo that stopped being cargo once it had come back). Writing that section found four
  things, each put right the same day: a train's hit did not throw the player clear (the
  knock's sideways speed is steered away within a few frames, half a metre on, and the
  engine then pushed them along the line), so the throw is now kept up for 380 ms; a bell
  would have rung for a train that had turned off at points before reaching it; a crate
  set down on a deck slid off the back of every train, because the game's crates are
  damped against the world, so a crate over a car is not damped; and a crate lost beyond
  the trains could not be fetched again, no train going back, so that crate comes back at
  the player's last flag. A step of the game on the isle, as the tests step it, took
  15.7 ms on that engine with box3dxt's renderer, against 28.4 on Windmill Vale and 11.8
  on Galleon Skies: a train too far off to see is placed every eighth frame, not driven.
  render3dxt's pictures of the isle (the camp, the crossing, a station, the siding's
  curve, the pillars, the trestle with the express on it, Big Iron's yard) were drawn on
  that engine and looked at. No IDE has run this isle: riding by hand, the trestle's
  timing and the beams for a person, the whistle and the bell as sounds, and the look of
  it on a graphics card are verified statically; needs an OXT pass.
- **Orb Island 3.4.1, a jump rides** (2026-12-04; the Kit's player gains the `airCarry` knob
  and a second setting of `carry`, neither in force unless it is asked for): until this
  version the air steered a moving deck's speed away, and a deck that turned sent whoever
  stood on it the way its middle went. Measured with 3.4 on OXT-Beyond's Linux server
  engine, on a train at 9 m/s round a curve of 12 m: a jump on a deck came down some 10 m
  behind where it left, off the train; and who stood 3 m from a car's middle slid 2.5 m in
  a second and off its side. With `airCarry` 1 the platform last stood on goes on lending
  its speed, as it is at each moment, until the feet find other ground; with `carry` 2 a
  platform also lends what its turning adds where the player stands. The game sets both,
  for every isle: a train, a ship's deck, a swing, a ferry. On that engine with the
  committed `x86_64-linux` libraries, on one build of the file: `tests/engine-kit.lc`
  passed with box3dxt's renderer (305) and over render3dxt (364), its new case jumping on
  a platform that runs, on one whose way changes under the jump and on one that turns,
  each with its knob and without, and five of its reasons were put wrong one at a time and
  seen to fail; `tests/engine-demo.lc` passed with box3dxt (680 checks), over render3dxt
  (694), with no extension (6) and with render3dxt, gamepadxt and audioxt together (744),
  its railway section standing the player at a deck's end round the turn and jumping
  there at the train's full speed, each seen to fail with its knob taken out of the game;
  and `tests/engine-worlds.lc` won all fourteen worlds with its keys-only player. No
  desktop IDE has played it: verified statically; needs an OXT pass.
- **Orb Island 3.5, Starlight Pier** (2026-12-04; the Kit gains `b3kDecorPose`, which says
  where a piece of scenery is, and nothing it did before changes): the fifth far isle (world
  15) is a funfair at night on a pier out over the sea, built of Kenney's Coaster Kit. Its new
  thing is the ride. A track may have hills, each a straight that climbs half a wave of a
  cosine and is level at both its ends, and marks that say how fast a train may run from there
  on: a coaster is drawn up its lift at 3.5 m/s and runs down its drop at 9. Its carts are
  ridden standing on their tops; they tip with the slope and lean into a turn. The Little
  Dipper, of wood, is only ridden. The Comet, of steel, falls from the big wheel's gantry to
  the sea's edge round a turn, and has striped bars across its track just over the carts: six
  jumps, two of them over two bars at once. A bar that is touched costs a heart and leaves the
  rider aboard, because who is hurt on a deck that moves is now knocked with the deck and not
  off it. The bumper cars are three karts that each drive a ring the way goes through, by turns
  one way round and the other, each faster than the last; a kart knocks whoever stands in its
  way, and a prize crate is carried through them to the plate that opens the rides. The fun
  house is belts that run the wrong way, floors that turn, floors that fall and floors that
  come and go. A striker throws the player up to the big wheel, whose eight gondolas hang from
  pins on its rim and stop a moment at every place: one is boarded from the deck and left a
  quarter of the way round at a gantry, or ridden to the very top, where the lion is rescued,
  and is a hero. The land is a pier: decks of planks on piles that go down into the sea. The
  Dodgem King keeps the Big Top. On OXT-Beyond's Linux server engine with the committed
  `x86_64-linux` libraries, on one build of the file: `tests/engine-worlds.lc` won all fifteen
  worlds and reached every orb with its keys-only player, which on Starlight Pier carried the
  crate through the karts, waiting at each ring until none was coming, rode both coasters,
  jumped every bar of the Comet, rode a gondola to the top and another to the gantry, and beat
  the Dodgem King (321 s of play; it lost its three hearts once, to the Dodgem King, whom it
  then beat in 52 s of fighting, and a ride of the Comet by itself kept all three hearts past
  every bar); `tests/engine-demo.lc` passed with box3dxt (699 checks), over render3dxt (713),
  with no extension (6) and with render3dxt, gamepadxt and audioxt loaded together, audioxt on
  its silent device (763); `tests/engine-kit.lc` passed with box3dxt's renderer (308) and over
  render3dxt (367). The game's new section lays a track with two hills and a turn and holds its
  places and slopes to worked numbers, rides a cart up a lift and down a drop, stands the
  player on it through both, takes a bar standing and jumps the next, drives a kart round its
  ring into the player, and builds a pier and a wheel of four gondolas; thirteen of its checks'
  reasons were put wrong one at a time, and each was seen to fail. The worlds' builder refuses
  a hill too fast to stand on, a bar or an arch where the track is not straight and level, bars
  one jump does not clear, a second turn, a ring with no room to come back down and one laid
  into the land behind it; fifty-nine faults were planted in it one at a time, and its fixture
  test failed for each. Writing and playing the isle found seven things, each put right the
  same day: a coaster's rails on a hill were drawn level, because the game read a command's
  result after a function call had replaced it, and the tip was never applied; the carts leaned
  out of a turn, not into it; a rider hurt by a bar was knocked off the train and into the sea;
  the camera passed through the beam of the park's gate, and the roofs of the Midway's tents
  stood between it and the player, so the gate is larger and the tents stand further back; a
  floor that falls led straight on to floors that come and go, which it does not wait for, so
  there is a deck to stand on between them; the test's player turned its camera after a landing
  place as it came down on it and then stood bringing it back, and so fell from crumbling
  floors about one time in three (on the first island too), which it no longer does; and the
  model builder's fixture test took every built model for a house of the Fantasy Town Kit, and
  stopped at the coaster kit's. render3dxt's pictures of the isle (the gate, the Midway, the
  bumper cars, both coasters from a rider's eye, the fun house, the big wheel) were drawn on
  that engine and looked at. No IDE has run this isle: riding by hand, the bars' timing for a
  person, the karts and the wheel at a person's pace, the sounds and the look of it on a
  graphics card are verified statically; needs an OXT pass.
- **Orb Island 3.6, painted skies** (2026-12-04; render3dxt 0.4.0 gains a sky and the Kit
  `b3kSetSky` and `b3kSky`, and nothing either did before changes): every isle has one of
  Kenney's painted skies (his Skyboxes and Skyboxes Space packs, CC0), a picture of the whole
  sky drawn behind everything, turned so that its sun or moon stands where the isle's light
  comes from and tinted to the isle, and an isle's mist is the sky's own colour at its
  horizon. With an older render3dxt, or box3dxt's own renderer, an isle has that colour for
  its sky, as before. A film of the game was made that day from its own pictures (the game
  stepped by hand, a picture kept every second step: the isles' tours, and stretches of play
  by the worlds test's keys-only player), and it showed two things a tour did badly, both
  mended: in full screen the corner's readout lay over the ribbon with the isle's name, so
  it is out of sight until the tour is over; and where the stretch of the way a tour shows
  goes aboard a ship, the camera kept behind it down her keel, through her sails and into
  her hold, so she is now looked at whole, from abeam on the side her quay is not.
  `oiFullEnter` takes a second parameter that lays the game out at a film's own size without
  asking for the screen. On OXT-Beyond's Linux server engine, on one build of the file:
  `tests/engine-worlds.lc` won all fifteen worlds and reached every orb with its keys-only
  player; `tests/engine-demo.lc` passed with box3dxt (708 checks), over the render3dxt
  committed that day, which was still ABI 3 and has no sky (722), over a render3dxt 0.4.0
  built there (722), with no extension (6), and with render3dxt, gamepadxt and audioxt
  together (772); `tests/engine-kit.lc` passed with box3dxt's renderer (315), over that
  committed render3dxt (386) and over 0.4.0 (395). The readout, the ship found, the side
  she is shot from and the film's layout were each put wrong in a copy of the game, and each
  copy failed its check. One desktop IDE has drawn 3.6 on a graphics card (2026-12-05 UTC):
  OXT-Beyond 0.2.8-dp.4 on 64-bit Windows, render3dxt 0.4.0's `x86_64-win32` library from
  the member's own lane (run 47417517616) installed as an extension, an NVIDIA GeForce GTX
  1650 SUPER, the game in a hidden stack with its sound off, stepped by hand at 1280 by 720.
  All fifteen isles' tours ran to their ends and no frame threw; the keys-only player rode
  the Comet past every bar with its three hearts, boarded and rode a galleon and the
  canyon's train, toppled a line of dominoes, rode Orb Island's lifts and fought two bosses;
  the pictures were kept and looked at, shadows, glow and skies in them. That run showed one
  fault: the Kit's mouse look read the mouse wherever it was, so a game whose window was
  hidden, or under another window, turned its camera when something else was dragged over
  the place its view had (the suite's `docs/WORK-PLAN.md`). Mended in the Kit the same day:
  a drag begins only when `b3kMouseOverView()` answers true, the view's own window shown and
  the one under the pointer (verified statically; needs an OXT pass for the drag itself). An older OXT-Beyond on that
  machine closed by itself twice during earlier filming, with nothing in Windows' record of
  crashes; why is not known. Nobody has played 3.6 by hand in a window: the skies and the
  mended tours at a person's pace are verified statically; needs an OXT pass.
- **Orb Island 4.2, the first ten isles audited** (2026-12-07; the Kit and the game's own code are
  unchanged, the worlds are not): asked for by the maintainer the day after 4.1 ("go over the first
  ten episodes with the same skeptical view"). `tests/engine-worlds.lc` with DEATHS `all` found no
  place on them that a death leaves unwinnable, and every crate, key and gate of worlds 2 to 10 was
  read for an opener that can be left behind: each puzzle and its gate share one land, each key lies
  beside its lock, and a crate that is lost comes home. What the audit found is in how the isles
  look, on all fifteen that are built. Kenney's models are not all made the same way round, and
  nothing knew which side of one is its front: every set piece of every plan (`place`) had its back
  to the way, so a statue was a plinth and a neck, a row of arcade cabinets a row of grey boxes and
  a snowman a pile of snow to whoever walked past. All 338 models the worlds use were drawn alone,
  high over an isle, from +z and from -z (and the doubtful from four sides), and
  `tools/build-game-worlds.py` has a `FRONT` table of the ones whose front is not on +z: fifteen
  made back to front (a stall, a screen, a stone head, a windmill, a turret, a tall house ...),
  twelve with it on -x (a hedge, a fence and a gate, which run along z; a banner's cloth, a
  lollipop's disc, a cart wheel, a bench, the second windmill), and a ballista that aims along +x.
  The turn a world asks for now says where a model's front looks, a set piece looks at the way, and
  a gun (`GUNS`) away from it. With that: Castle Heights' and Orb Summit's hedges and Windmill
  Vale's fences, which stood end-on to their borders like the teeth of a comb (their unseen boxes
  lying along the border, as written), run along them; a banner, a flag and Sweet Skies' lollipops
  show their faces to whoever walks up and not their edges; the tall houses of Castle Heights and
  Frostbite Peaks, Clockwork Works' screens, Starlight Pier's two stalls and its ride, Star
  Station's gate turrets and Emerald Ruins' camp tent look at the way. What stands round an isle's
  rim took the four quarters in turn, so every other pair of machines, cabinets or screens had its
  back to its isle: a pair looks in, or back at whoever comes. Turned by hand: Buccaneer Bay's two
  cliff-top guns (aimed inland; out over the bay now), Galleon Skies' harbour gun (across its own
  quay; out over the edge), Emerald Ruins' head at the bend (at the cliff; across the bend) and the
  one by its start (past the start; at it). A landmark on the cliff tops looks back down the way by
  default: the windmills and the stone head already did, by a turn that suited models made back to
  front, while Windmill Vale's second mill showed its sails to the cliff and the Bay's lookout its
  blind wall. The builder's `check` refuses a set piece that does not look at the way, a gun that
  does, and anything on a rim that looks out, and `tools/test-build-game-worlds.py` turns each about
  to see that it does. Whether `FRONT` is right about a model no check can say: after the change
  every kind of set piece of every isle (51), every landmark, the borders, the guns and the start of
  every isle whose rim changed were photographed from the way, and each shows its front. The test's
  player was mended on the way, not the game: on the first isle it fell alive off the north bridge
  to the ground and gave the isle up, and on Frostbite Peaks it carried the wrong crate to a plate;
  with DEATHS it now begins a place again from the flag when it cannot reach it (twice at most, and
  says how often: once on the first isle while it was being mended, and never in the round that
  follows), and neither picks up a second crate nor carries one to a plate that is already held
  down. On OXT-Beyond's Linux server engine (9.7.1-OXT, v0.2.7-rc.6) with the committed
  `x86_64-linux` library and the game as committed, `all` won every one of the sixteen isles with
  every orb, after 1831 deaths on purpose in all (Orb Island 154, Buccaneer Bay 89, Castle Heights
  100, Haunted Hollow 76, Frostbite Peaks 92, Sweet Skies 115, Clockwork Works 118, Crystal Caverns
  70, The Toy Box 111, Star Station 94, Emerald Ruins 178, Windmill Vale 139, Galleon Skies 123,
  Copper Canyon 143, Starlight Pier 117, Orb Summit 112); `rides` won the six far isles; played
  without dying on purpose and with render3dxt loaded, all sixteen were won with every orb, and
  `tests/engine-demo.lc` passed with box3dxt (711 checks), over render3dxt (732) and with no
  extension (6). The first isle is built by hand of the platformer kit's pieces, none of which has a
  front. No IDE has shown any of it: verified statically; needs an OXT pass.
- **Orb Island 4.1, the last six isles audited** (2026-12-06; the Kit is unchanged): asked for
  by the maintainer after playing them (a cannon on the last isle faced the wrong way, and
  "the trains do not respawn if you die, so the game becomes unwinnable"). Found and mended:
  every cannon that is climbed into (Buccaneer Bay's, Galleon Skies', Orb Summit's) stood breech
  first, drawn at the turn its path had and not at where it fires: `oiCannonMake` turns it from
  its two places, the builder writes that turn, and its `check` refuses a cannon, or a ship's
  gun, that points anywhere else (both of Kenney's cannons have the muzzle along +z, measured
  from the models, and each mended one was looked at in a picture). A train, coaster or ship
  that waits to be boarded went on round its ring without whoever died on it and was back in up
  to 55 seconds (measured on Orb Summit's Last Ride with the 4.0 game), an empty platform for
  most of a minute: at a death each is back where it is boarded at once (`oiRidesHome`), and
  what is not boarded keeps its own time. Copper Canyon had a real dead end: its crate is
  wanted beyond two trains and no train goes back, so whoever crossed without it could only
  fall on purpose. The two trains wait for the crate now (a halt `b,crate`, which the builder
  writes between a crate that follows and its plate and whose absence its `check` refuses), a
  train stays at its far halt while such a crate stands on its deck (and for no other crate:
  the first form of this held for any, and `tests/engine-demo.lc`'s railway, whose train
  carries a loose crate round its oval, caught its train never coming round again; it checks
  both now), a crate that follows comes to the flag with whoever dies (`oiCratesFollow`), and
  one lost in the river beyond the trains is at the next flag that is taken
  (`oiCratesToFlag`). F picked up the planks of Emerald Ruins'
  rope bridge and Windmill Vale's standing dominoes, all but the last made of each: they were
  told by name, and the Kit keeps a name for one thing (`oiCanCarry` asks the game's own lists
  now). And a ring of red coins ran on over a fall, so the run begun again from the flag was
  out of time half way round: a fall calls it off. The audit's instrument is new:
  `tests/engine-worlds.lc` takes DEATHS, `rides` or `all`, and its player dies on purpose, once
  at each place of an isle's way and half way through every ride, flight and fight, then must
  still win the isle; it also boards a crate train without the crate, throws the crate
  overboard beyond the trains, and checks that no plank or standing domino can be carried and
  that every cannon points at its target. On OXT-Beyond's Linux server engine (9.7.1-OXT,
  v0.2.7-rc.6) with the committed `x86_64-linux` library and the game as committed, `all` won
  each of the six isles with every orb: Emerald Ruins after 178 deaths on purpose, Windmill
  Vale 139, Galleon Skies 123, Copper Canyon 143, Starlight Pier 117 and Orb Summit 112. `rides`,
  which the lane now runs on the far isles at every change, won all six; with render3dxt
  loaded `tests/engine-worlds.lc` won all sixteen isles with every orb (none failed), and
  `tests/engine-demo.lc` passed with box3dxt (711 checks), over render3dxt (732) and with no
  extension (6). Every train, coaster and ship was drawn where it waits (render3dxt's
  pictures) and faces the way it goes. The first ten isles were run through `rides` once that
  evening, on builds before the committed one, and won; they were not audited with `all`. No
  IDE has shown any of it: verified statically; needs an OXT pass.
- **Orb Island 4.0, every isle dressed** (2026-12-06; the Kit is unchanged): one more polish
  pass over every isle, from pictures taken along each one's way. The valleys' open grass was
  bare between the things laid on it: the builder's `dress` grows each isle's own small things
  there now, in clumps of one to four (sea grass and stones on Buccaneer Bay's sand, flowers in
  Castle Heights and Windmill Vale, broken stone and a few mushrooms in Haunted Hollow, snow
  piles on Frostbite Peaks, crystals in Crystal Caverns, ferns and jungle flowers in Emerald
  Ruins), kept off the way, off whatever stands there and off paving, with rocks fallen at the
  feet of the cliffs, about three hundred to a valley; the tops of Galleon Skies' and Orb
  Summit's floating isles have flowers, and Copper Canyon's buttes sandstone and dry brush at two
  fifths of Kenney's size. It is scenery alone: nothing in it is solid or moves, and every route
  is the same, which `tools/test-build-game-worlds.py` holds (every world, dressed, keeps every
  line it had and only adds scenery, none of it on the way, and a stone put on the way is seen).
  The first isle's grass has flowers and stones too (`oiIsleDress`, where a ray from above meets
  the grass first), and the rocks under its floating isles, which faced away from the sun and
  were black cones from below, are craggy rock in its cliffs' picture with normals that lean
  out as a cliff's do (`oiSpireObj`, a look on the same cone). The Nature Kit's single
  flowers, as tall as the hero at their fitted size, grow at half of it on open ground. The
  air's motes no longer drift into the camera: one within 3 m of its eye is put out of sight
  (in ten seconds at the Bay's start, 114 times a mote had been drawn that close, a big white
  square across the view; now none). On OXT-Beyond's Linux server engine (9.7.1-OXT,
  v0.2.7-rc.6) the dressing cost Windmill Vale's and Castle Heights' frames nothing measurable
  and the first isle's about a tenth (its whole island is in sight at once, so it has the
  lightest flowers); with the committed `x86_64-linux` libraries and render3dxt loaded,
  `tests/engine-worlds.lc` won all sixteen isles with every orb (none failed), and
  `tests/engine-demo.lc` passed with box3dxt (709 checks), over render3dxt (730) and with no
  extension (6). No IDE has shown it: verified statically; needs an OXT pass.
- **Orb Island 3.9, the Works in brass** (2026-12-05; the Kit is unchanged): the polish pass
  carried on to the floating isles. Sweet Skies, the Toy Box and Star Station were drawn along
  their ways in render3dxt's pictures, looked at and kept. Clockwork Works was taupe slabs in a
  brown haze, the one isle with no colour of its own: its ground is brass now (`w-brass`, the
  floor panel `w-floor` tinted, which stays grey for Star Station's paths) under a steel-blue
  sky, its navy machines set off against both, and the map's picture of it is new. Nothing in
  it moved: its route is the same. On OXT-Beyond's Linux server engine (9.7.1-OXT,
  v0.2.7-rc.6) with the committed `x86_64-linux` libraries and render3dxt loaded,
  `tests/engine-worlds.lc` won Clockwork Works with every orb (40 checks, none failed);
  `tests/engine-demo.lc` passed with box3dxt (709 checks), over render3dxt (730) and with no
  extension (6). No IDE has shown it: verified statically; needs an OXT pass.
- **Orb Island 3.8, the near isles climb** (2026-12-05; the Kit is unchanged): a polish pass
  over the near isles, which were flat valleys walked end to end at one height and laid out
  alike. Each now climbs by a stair of masonry up a cliff across its valley (steps of 0.8 m at
  most, an orb on a pillar a jump up from halfway; the builder's `stair_up`), and each has a
  piece of its own. Buccaneer Bay: the Captain's galleon, boarded at a pier, sails the length
  of a harbour open to the sea on the coast's side, and a stair of planks climbs to his cliff.
  Castle Heights: the castle stands on two heights, a stone stair between two turrets up to
  its yard and another up to the keep's court, with ramparts and turrets along the cliff tops
  (`battlements`; the Pirate Kit's grey stone, because the Castle Kit's square tower and wall
  are plain tan blocks without their tops). Haunted Hollow: the vampire's hall on a hill of
  tombs, and on the hill a chasm crossed on a ghost's floors, pale blocks that come and go (a
  `phase` line's style `g`). Frostbite Peaks: a ferry over a frozen river, and a stair of ice
  up to the general's parade ground, 10.8 m over the start. Crystal Caverns: a stair lit by
  crystals up to the old mine. Orb Island's plain blocks (the plateau, the tower, the west
  steps, the standing stones, the stepping stones over the sea) wear brick, stone, rock and
  wood as the far isles' masonry does, and the map shows Buccaneer Bay's galleon and Castle
  Heights' gatehouse. On OXT-Beyond's Linux server engine (9.7.1-OXT, v0.2.7-rc.6) with the
  committed `x86_64-linux` libraries and render3dxt loaded, `tests/engine-worlds.lc` won all
  sixteen worlds on the last build and reached every orb with its keys-only player (Buccaneer
  Bay 15 of 15 in 207 s, Castle Heights 18 in 202 s, Haunted Hollow 16 in 170 s, Frostbite
  Peaks 17 in 218 s, Crystal Caverns 14 in 167 s, Orb Island 26 in 288 s).
  `tests/engine-demo.lc` passed with box3dxt (709 checks), over render3dxt (730) and
  with no extension (6). render3dxt's pictures of each new piece were drawn on that engine and
  looked at. No IDE has played them: the climbs at a person's pace are verified statically;
  needs an OXT pass.
- **Orb Island 3.7, Orb Summit** (2026-12-05; the Kit is unchanged): the last isle (world
  16), a citadel of rock and stone floating high over a sea of cloud under the nebula, where
  each far isle's piece is asked for once more on the way up: a swing out from the Lantern
  Gate, floors that come and go, a cannon up to the garden, four torches lit in one run, a sky
  ship fired across by the guns on the rocks it passes, two swings out to the elephant (the
  sixth far friend, a hero to play as), the striker and the big wheel up the keep, and the
  Last Ride, a steel coaster with six bar jumps that climbs fourteen metres to the summit. The
  Great Lantern, a rock with a tower and crystals on it, floats in the middle of the way, and
  a great stone ring, the Gate of Light, stands past the gate home. Lord Gloom, the last boss,
  fights in three shapes, a third of his strength each: he charges and slams; at two thirds
  he swells into his second shape and bombs fall too; at a third the night comes down over
  the summit (the sky goes deep and the sun all but out) and he takes his last, quicker than
  any boss before him. When he falls the night breaks into morning. The last isle's gate home
  begins the ending: every friend found gathers round the player, hopping, forty fireworks go
  up, the camera goes slowly round, and four cards say what the game is and who made it
  before the map comes up. Codes read as they did: their far half always had room for ten
  isles and ten friends. On OXT-Beyond's Linux server engine (9.7.1-OXT, the v0.2.7-rc.6
  release CI pins) with the committed `x86_64-linux` libraries: `tests/engine-worlds.lc` won
  all sixteen worlds and reached every orb with its keys-only player, with render3dxt loaded
  so every piece of scenery was made (on the build before the summit's towers, ring and Great
  Lantern were put up; Orb Summit and Orb Island were played again on the last build, with
  box3dxt alone); on Orb Summit it took all 30 orbs in 426 s of play,
  rode the ship, the wheel and the Last Ride past every bar, and beat Lord Gloom in 64 s of
  fighting, falling twice from his arena on the way. Its new checks see him take all three
  shapes, the morning's sky after him, the friends gathered and the ending's four cards, then
  the map. `tests/engine-demo.lc` passed with box3dxt (709 checks), over render3dxt (730) and with
  no extension (6); its last-isle check now follows the ending's cards to the map.
  `tests/engine-kit.lc` passed with box3dxt's renderer (316) and over render3dxt (396).
  render3dxt's pictures of the isle (the gate, the garden, the court, the ship, the wheel, the
  ride from a rider's eye, the Great Lantern from the wheel and the coaster, the summit with
  Lord Gloom under the Gate of Light) were drawn on that engine and looked at; the first ones
  showed the Castle Kit's square tower as a peach slab at night, and the summit's towers are
  the Pirate Kit's turrets since. No IDE has run this isle: Lord Gloom at a person's pace, the
  night and the morning on a graphics card, the ending's sounds and its camera are verified
  statically; needs an OXT pass.
- **Orb Island 2.3** (2026-11-29; the Kit is unchanged): five worlds on the ground, light and
  mirrors, portals, wind, cannons, blocks that come and go, and a player who runs only where it
  is told. On OXT-Beyond's Windows server engine (9.7.1-BeyondEngine, 64-bit) with the committed
  libraries, on one build of the file: `tests/engine-worlds.lc` won all ten worlds and reached
  all 220 orbs with its keys-only player, found every door shut at the start and every gate's
  rays blocked; a scripted jumper got past none of the 28 gates in 168 tries;
  `tests/engine-demo.lc` passed with every extension, with render3dxt, with box3dxt alone and
  with none. In the gallery's Stack Player (web-2026.11.28.2's engine, headless Chrome on the
  same machine, 1252 by 699) the ten worlds drew 24 to 32 pictures a second, and, with real key
  events, Space after a click on "Drop crates" jumped and dropped nothing, and w let go of with
  Shift down stopped the player (2.2 dropped five more, and walked on). The same in a desktop
  window, the new puzzles by hand and the bosses by feel: verified statically; needs an OXT pass.
- **The graphics card** (2026-11-30, render3dxt 0.2.0): `b3kUseGpu "auto"` asks render3dxt to
  draw on a real graphics card (every pixel lit, the sun's shadows, `b3kSetShadows`);
  `b3kGpuDraws` and `b3kGpuAvailable` say what is there. Nothing changes until a game asks:
  the processor draws the same picture (`tests/engine-kit.lc` holds it to the byte), and with
  an older render3dxt or none every call is harmless. Orb Island offers it as Graphics: gpu
  (G), only where a real card can draw. `tests/engine-kit.lc` passed 317 checks over Mesa's
  llvmpipe through EGL with `RENDER3DXT_REQUIRE_GPU=1` (the shadow darkening the ground), 308
  with the GPU turned off, 306 with render3dxt 0.1 and 259 without it; `tests/engine-demo.lc`
  passed with render3dxt and without. A real graphics card first drew the game on
  2026-12-03: in OXT-Beyond's IDE on 64-bit Windows (9.7.1-BeyondEngine, a screen scaled
  2.25 times) with render3dxt 0.2.0 from the suite's v2026.12.01.5 package, Orb Island 3.2
  began on Graphics: gpu by itself, named the card (NVIDIA GeForce GTX 1650 SUPER) in its
  status line and drew the first island with the sun's shadows at 39 to 47 pictures a
  second, against 33 to 36 with the processor drawing. A picture took the card 7.3 ms and
  the processor 18.8; a whole frame 22.5 ms and 26.7, of which about 10 ms is the engine
  setting and scaling the picture for that screen and 4.7 ms the game's own script. The
  Kit's own GPU checks (`tests/engine-kit.lc`) have not run on a real card: verified
  statically; needs an OXT pass.
- **Orb Island 2.0 and the Kit's decor and ledge help** (2026-11-29): ten worlds, a crate that
  is carried and a plate it stays on, easier jumps with the keys, and, in the Kit,
  `b3kAddDecor` and the opt-in `ledgeHelp` knob. Every level and hero is open from the start
  (`kOiAllOpen`). Quitting OXT-Beyond with the game open crashed in audioxt's unloaded library
  29 times of 30 (9.7.1-BeyondEngine on 64-bit Windows, `-ui`); the game now frees its sound as
  the program quits, whichever stack is in front, and 20 quits of 20 were clean. Quitting the
  IDE itself that way: needs an OXT pass; audioxt's own half came with its 0.1.2. On OXT-Beyond's Windows server engine
  (9.7.1-BeyondEngine, 64-bit) with the committed libraries: `tests/engine-worlds.lc` won all
  ten worlds and reached all 247 orbs with a player made of script that holds the game's keys
  and nothing else (it knows the way and where every foe is, and answers within a frame: it
  proves the levels can be finished, not how hard they are for a person); `tests/engine-kit.lc` and
  `tests/engine-demo.lc` passed with render3dxt and without, the latter with gamepadxt and
  audioxt too. In OXT-Beyond 0.2.8-dp.1's IDE on 64-bit Windows, at 225 per cent scaling on
  six cores, the nine new worlds drew 40 to 48 pictures a second and the island 35 to 43
  (1.6 drew 36 there); the map, Play and travel between worlds were driven from script and
  looked at. In the gallery's Stack Player (web-2026.11.28.2's engine, headless Chrome on the
  same machine) the map, the code, the keys and travel worked, at 25 pictures a second on the
  island and 29 to 43 in the new worlds. A person's hands on the keys, a real gamepad and the
  new music by ear: verified statically; needs an OXT pass.
- **Orb Island 1.6 and the Kit's quicker poses** (2026-11-28): an orb bobs only while the
  camera can see it, one farther than 24 m every fourth frame, the Kit places a posed
  thing with less script (about a seventh less per thing on the server engine), and in a web
  page the game asks audioxt (0.1.1) for an 80 ms sound buffer. On the same
  Linux server engine and libraries as 1.5: `tests/engine-kit.lc` passed 278 checks with
  render3dxt and 238 without, and `tests/engine-demo.lc` 289 with render3dxt and audioxt,
  264 with box3dxt alone and 6 with no extension. In the gallery's Stack Player with
  OXT-Beyond's short waits (web-2026.11.22's player patched locally as its pull request 650
  does, headless Chromium), 1.6 drew 23 to 31 pictures a second and 1.5 25 to 31: the same
  within the runs' spread, as there the picture sets the pace, not the script. In an IDE and
  by ear: verified statically; needs an OXT pass.
- **Orb Island 1.5 and the Kit's detail, still poses and browser turns** (2026-11-27): a
  living island (four gulls, five songbirds that fly up into the trees when the player
  comes near and come back down, five butterflies, two fish that leap with a splash,
  drifting clouds, the birds' calls made once as samples), `b3kSetDetail` (round things
  with fewer sides), still posed things no longer placed again each picture, and
  `b3kSetBrowserTurns`, which stopped the music and footsteps crackling in a web page while
  the player walked. On OXT-Beyond 0.2.8-dp.2.1's Linux server engine (9.7.1-BeyondEngine)
  with locally built libraries: `tests/engine-kit.lc` passed 278 checks with render3dxt and
  238 without, and `tests/engine-demo.lc` 287 with render3dxt and audioxt (its silent
  device), 262 with box3dxt alone and 6 with no extension. In the gallery's web Stack Player
  (web-2026.11.22, headless Chromium) the page's sound callbacks ran on time through two
  runs of walking (3 to 5 late in ten seconds before) at 22 to 25 pictures a second, where
  1.4 drew 24 to 27. Heard by ear, and in a desktop IDE: verified statically; needs an OXT
  pass.
- **Orb Island 1.4** (2026-11-27): three levels in height on the one island (the shore,
  terraces at 9 m, a summit at 17 m), 26 orbs, two flying enemies, a feather that gives a
  double jump, two more lifts, a second jump pad, six more of Kenney's CC0 models, and a tune
  audioxt composes each session in an offline engine. On OXT-Beyond 0.2.8-dp.2.1's Linux
  server engine (9.7.1-BeyondEngine) with locally built libraries: `tests/engine-demo.lc` passed
  263 checks with render3dxt and audioxt (its silent device), 242 with box3dxt alone and 6
  with no extension. In a web
  page, a desktop IDE and by ear: verified statically; needs an OXT pass.
- **Orb Island 1.2 and the Kit's glow, lamps and looks** (2026-11-26): the island four
  times the size, sixteen orbs, a pressure plate and vault, crumbling and turning platforms,
  checkpoint flags, Kenney's CC0 models from three of his kits (`examples/models/`), a
  character animated in parts (`b3kAddLookPart`, `b3kPoseLookPart`, `b3kSetLookPose`),
  `b3kSetGlow`, `b3kAddLamp`, `b3kSetLook` and a coloured sun, and the game playing gamepadxt
  and audioxt when they are loaded. On OXT-Beyond 0.2.8-dp.2.1's Linux server engine
  (9.7.1-BeyondEngine) with the committed `x86_64-linux` libraries of all four:
  `tests/engine-kit.lc` passed 250 checks with render3dxt and 222 without, and
  `tests/engine-demo.lc` 207 with render3dxt, gamepadxt (a virtual pad) and audioxt (its
  silent device), 202 with gamepadxt and audioxt but no render3dxt, 187 with render3dxt
  alone beside box3dxt, 182 with box3dxt alone and 6 with no extension. In the gallery's web
  Stack Player (web-2026.11.22, headless Chromium) it built, walked to an orb, found both
  extensions and drew 30 pictures a second where 1.1 drew 36 on the same machine. A real gamepad, the sound heard and an IDE
  window are verified statically; needs an OXT pass.
- **On Windows, the release library** (2026-11-21): OXT-Beyond 0.2.8-dp.1's IDE on the
  maintainer's Windows PC (engine 9.7.1-BeyondEngine build 25923, x86_64), with box3dxt
  installed as an extension from the ABI 2 files then on the suite's main branch: the file
  the IDE had loaded was the committed `x86_64-win32/box3dxt.dll` of release run 44806507517
  (its SHA-256 read there, 257e576f...). From script in a hidden stack: `b3ABIVersion()` 2
  and `b3LibraryVersion()` "box3dxt ABI 2; Box3D 0.2.0"; a 0.5 m ball dropped on a box floor
  fell 1.26 m in 30 steps of 1/60 s, moving at 5 m/s, and rested at a height of 0.49993
  after 270; a ray straight down hit a box and then the floor; a ball with events on gave one
  begin-touch event naming it; a 200 by 100 picture crossed as 80,000 bytes of data, its
  centre pixel named the box at 9 m, a corner landed where the arithmetic says and the ray
  through a pixel found the shape that pixel showed; Box3D counted no assert. The steps ran
  in a loop, not on a timer, and nothing was drawn in a window.
- **As people install it**: the package from the suite's extensions site (`v2026.12.26.7`)
  passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server engines for Windows, Linux
  (x86_64 and ARM) and macOS (Apple silicon, and as an Intel program), 2026-12-26: 107 checks
  on each, none failed (the suite's run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE
  on Windows, macOS and Linux (x86_64 and ARM) installed it, and it loaded, answered one call
  and was there again after a restart (run 52034978284). The suite repeats both after every
  release.
- **Not yet:** no released web engine has run it (the one browser run is above); on Windows
  and macOS only checks from script have run (no window, frame loop or game) and on Android
  one call (below): beyond those it is verified statically; needs an OXT pass. Of the ABI 2
  libraries committed on 2026-11-20 (six desktop platforms, four Android ABIs, a web archive)
  three met an engine: the web archive in that browser, the `x86_64-win32` one in that
  Windows IDE, and the `x86_64-android` one, which answered `b3LibraryVersion()` ("box3dxt
  ABI 2; Box3D 0.2.0") in an app that OXT-Beyond's pull request 606 built and ran on x86_64
  emulators (Android 13, and Android 16 with 16 KB pages; its run 44863595033). The libraries
  committed now are ABI 3, from release run 44914775780 on 2026-11-21 (the web archive built
  separately), tested where they were built; no engine has loaded the 32-bit or the Android
  ones. The `x86_64-linux` library was the first to meet one: the same day OXT-Beyond
  0.2.8-dp.1's Linux server engine loaded it (its SHA-256 as committed, dc3280f7...) and
  passed with it the engine self-test (107 checks, the sky's among them), the Kit's test (204
  with render3dxt, 193 without) and Orb Island's (102 with render3dxt, 99 without).

Box3D itself is young (no tagged release yet; `b3LibraryVersion()` reports what it calls itself), which is why this member pins
it to a commit and why the shim holds every argument to stated limits before Box3D sees it.

## Building and testing

```sh
cmake -S . -B build -DBOX3DXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DBOX3DXT_BUILD_TESTS=ON -DBOX3DXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C17 compiler and CMake 3.22 are all it needs; Box3D is fetched at configure time.
[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - units, the frame loop, the limits, the
  rules that decide whether a scene works.
- [docs/api-reference.md](docs/api-reference.md) - every `b3*` handler, generated from the
  binding's doc blocks.
- [docs/kit-guide.md](docs/kit-guide.md) - the game Kit, from an empty stack to a game.
- [docs/kit-reference.md](docs/kit-reference.md) - every `b3k*` handler, generated from the
  Kit's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

box3dxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`box3dxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/box3dxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `box3dxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port box3dxt --ref pull/<n>/head`, keeping its
author - but a commit made here directly holds up the next publish until
it has been ported, because publishing never overwrites work it did not
write. The suite's `docs/MEMBER-REPO-SPLIT.md` is the whole workflow.

**Suite-level paths cited from here.** This member's `CLAUDE.md` and
`docs/` cite files that live at the suite root, not in this tree:
`docs/OXT-ENGINE-NOTES.md` (engine behaviour, the authoritative list),
`docs/OXT-PASS-RUNBOOK.md`, `tools/build-all.sh`,
`tests/suite-selftest.livecodescript` and the suite-level `docs/`
index. Read them at `https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/<path>`. A path of the
form `../<member>/...` names a sibling member of the suite; each has its
own repository, listed in `tools/member-registry.py` there.

**Sibling members this member's gates need beside it.** None: `bash
tools/run-gates.sh` (this member's own gate list, the one CI runs)
needs nothing but this checkout and Python 3.

**Carried copies inside this member, and where their masters are.**
Every runnable stack here is one paste-and-run file, so it carries what
it needs verbatim between marker lines. The masters, and the drift gates
that hold every copy byte-identical to them, live in the suite and do
not travel with this member; refresh a copy from the suite (the marker
lines name the master) rather than editing inside the markers.

- The demo UI kit (`tools/ui-kit.livecodescript`; gate `tools/check-ui-kit-drift.py`) in `examples/box3dxt-orb-island.livecodescript`.
- `tools/check-livecodescript.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

**What this repository cannot check on its own.** The suite-wide gates -
cross-library name disjointness (`tools/check-cross-library-names.py`),
the carried-copy drift gates above, embed freshness, the cross-member
handler-call and typed-boundary checks (`tools/check-handler-calls.py`,
`tools/check-lcb-call-types.py`), the timer-pin closure, and the suite
paste's coverage ratchet (`tools/check-suite-coverage.py`) - run only in
the suite. `tools/run-gates.sh` here is this member's own list, and the
suite's `tools/build-all.sh` runs that same script, so the two cannot
disagree about what this member's gates are.

<!-- ==== SUITE RELATIONSHIP END ==== -->

## License

MIT (see [LICENSE](LICENSE)). Box3D is Erin Catto's, also MIT; its notice is in the same file.
