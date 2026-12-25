# Changelog

All notable changes to Box2Dxt are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

The native shim's ABI is tracked separately by `b2Version()` (currently `4`).

## [Unreleased]

- **The Windows libraries need no Visual C++ runtime** (2026-12-25). Both
  DLLs now link it in, as the suite's other libraries do, so they load on a
  PC that never had Microsoft's Visual C++ Redistributable, and a package
  carries none of its files. No handler and no result changed.

- **The platformer: a second act in every level from 1 to 7** (2026-12-08).
  Past where each level's flag used to stand there is now a run of puzzle
  rooms on the level's own ground, and the flag at their far end: a crate
  for a switch, three torches to light, a bridge lent by a timer block over
  lava, a bomb for a cracked wall, a key up a step that a ! block makes
  solid, slime and spike halls between, and a lift to the flag. The acts
  grow with the levels, from two gentle rooms in Green Hills to six in the
  Cavern; the Stone Keep's act is its ramparts, out over the east wall at
  the top of the climb. The first acts are not changed. The engine test
  walks every act through with keys alone, and still dies on purpose after
  every pickup of every level. Played on the headless server engine only;
  needs an OXT pass in an IDE window.

- **The platformer grows into a puzzle platformer: three new levels, ten in
  all** (2026-12-07). Levels 8 to 10 are built on two and three storeys,
  with the camera on the storey the hero stands in, and are made of
  puzzles: floor plates held by the hero or a pushed crate, coloured gates
  and bridges that a switch opens or swaps, "!" blocks to headbutt (a flip,
  or a timer that blinks before it runs out), keys and locks, torches to
  light, lifts that need power, bombs to push against cracked walls,
  ladders and a flooded hall to swim. A sign at each puzzle says what it
  wants, in a new hint bar. WHISPERING WOODS runs out along the forest
  floor and home through its caves; SUNKEN TEMPLE hides a key under water;
  SKY CITADEL climbs from a cellar to a cloud deck, and its flag is now the
  win. The puzzle parts are game code (THE PUZZLE KIT in the game file); no
  Kit handler changed. The engine test walks each new level through with
  keys alone, every puzzle in order and every coin, and the headless model
  plays all ten. A stack saved by an earlier build imports its art again
  once (`kPfMediaV` 2). Played on the headless server engine only; needs an
  OXT pass in an IDE window.

- **The platformer, played through on a real engine and polished**
  (2026-12-07). A new engine test (`tests/engine-platformer.lc`, run by
  `native-box2dxt.yml`'s `engine` job) plays every level on OXT-Beyond's
  headless Linux server engine: dying on purpose after every pickup, door
  and switch, reaching every pickup with keys alone, the whole run to the
  win screen with and without art. What it found is fixed: a respawn now
  puts woken mimics back to sleep, stops sliding shells and sends the
  ghost home; a mimic's lunge is leashed; the L3 slime, the L5 boulder and
  mimic, and the L6 block slime and lift keep clear of the checkpoints; L2's
  falling weight stays on its chain. Gamepad support through gamepadxt,
  when it is loaded (stick or d-pad, A jumps, X or B dashes, Start pauses,
  Back restarts). The look: real sky colours in place of white, styled
  Pause and Restart buttons, a clearer win card, plank-topped lifts, a
  rippled goo pool, and the cave and keep backdrops without hard seams.
  Verified on that engine; needs an OXT IDE pass with a real pad.

- **No two Kit controls share a name** (2026-12-07). A sprite, spawn,
  frame or flip was named from the millisecond and one random draw, unchecked;
  two made in one millisecond with one draw shared a name, the second's
  long id was the first's, and removing it deleted the other. Each maker
  now draws again while the name is taken. Harness v37: `stTestSprites`
  adds two assertions that fail without the fix (424/0 on OXT-Beyond
  0.2.7-rc.6's Linux server engine).

- **A spawn no longer flashes at the card's middle** (2026-11-03).
  `b2kSpawnBox`, `b2kSpawnBall` and `b2kSpawnCapsule` made their graphic at
  the engine's default size and place and only then sized and placed it, so
  each new shape showed for a moment in the card's middle (a burst of
  spawns flickered). Each now locks the screen from making the control to
  placing it and unlocks it once: the caller's own lock is as it was. What
  a spawn makes and returns is unchanged; `stTestSpawnScreenLock` adds four
  assertions (415/415 on OXT-Beyond 0.2.7-rc.6.12's Linux engine).

- **The Kit's camera works in a viewport away from the card's corner**
  (2026-11-03). `b2kCamOn "270,140,700,620"` used to open scrolled by the
  viewport's own left and top, and on a visual-semantics engine every
  control it drew sat that far outside the view (a spawn at world x 80
  reported -190). World 0,0 is now the viewport's top-left wherever it is:
  the view opens there, `b2kCamShiftX/Y` subtract the viewport's left and
  top, and the `b2kAdd...` handlers read a control's WORLD centre (its loc
  plus that shift). A viewport at the card's 0,0 (every game here) computes
  exactly what it did before; the self-test's other 405 assertions are
  unchanged and `stTestCamOffsetView` adds six (411/411 on OXT-Beyond
  0.2.7-rc.6.12's Linux engine). Also: the follow's "never off-screen" snap
  centred the view on the target's loc, not its world x; it now uses the
  world x. The "content" loc model is unobserved and keeps a shift of 0.
- **The platformer's walkers face the way they walk** (2026-10-14). Every
  walker in both enemy sheets faces LEFT, but the slimes, mice, worms and
  bats were set to the opposite polarity (gotcha 26) and walked backwards;
  the ladybug carried a per-call inversion and the spider flipped the wrong
  way. Every facing row is now true (the art faces left), and
  `tools/check-platformer-levels.py` watches every enemy sprite for 8 frames
  of moving one way while facing the other, on every level, with a seeded
  fixture (the old slime polarity) in `tools/test-platformer-levels.py`.
- **Platformer review fixes** (2026-10-14), each verified statically +
  headless (all three level-gate profiles green); needs an OXT play pass:
  - A floor hazard (lava, goo, a spike strip) keeps hurting while the hero
    stays in it. Its sensor reports only the entry, so a hero knocked back
    into the L2 lava could wade the floor under the lift bay; `pfTickHazards`
    now polls the hazards each frame, and `pfOuch`'s mercy window still
    limits it to one heart a knockback. **Behaviour change**: wading lava no
    longer works.
  - R and the Reset button do nothing while a level clears or on the win
    screen: a restart there banked that level's totals a second time.
    **Behaviour change.**
  - The level clock no longer counts a pause.
  - A banner left from the level before (LEVEL n CLEAR!, a Locked notice)
    is hidden when a level starts, not when its intro ends.
  - A stomp, kick or spring sound is no longer cut off a frame later by the
    jump chirp of its own bounce (one audio clip plays at a time):
    `pfBoostHero` holds the chirp back for 250 ms.
  - `send "pfNextLevel"` is quoted: a bare name works only while it is not
    declared, and the IDE's explicitVariables compile refuses it. Quoted,
    `tools/check-timer-stack-pin.py` sees the timer and found that
    `pfNextLevel` reached `pfStartGame`'s unqualified controls with no pin:
    it now pins the defaultStack, as `pfCardFadeStep` does.

- **Every platformer level is now built and played by a gate** (2026-10-08).
  `tools/check-platformer-levels.py` runs the shipped game headlessly on a
  model of the engine over the committed Linux library (real Box2D), three
  ways: the first-run import with the art and its save, that saved stack
  reopened with no art folder (it must read no file), and Cancel at the
  folder prompt. Each plays L1 to the L7 win, taking every key, door,
  switch, coin, gem, star, checkpoint, ?-box and brick, and fails a level
  built twice or out of order, a level picker `menuPick`, an IDE-facing
  message sent mid-build with messages unlocked, an error no `try` catches
  or an undesigned caught one (a silent frame throw above all), a tripped
  sound system, or a build that never ends (a statement budget stops it in
  seconds, naming the handler). `tools/test-platformer-levels.py` seeds a
  defect of each class into a copy of the game, the old level-4 loop and the
  double build among them, and requires each to fail by name. Both run in
  `tools/run-gates.sh`, which now needs the riptide and nostrxt members
  beside this one. All three runs are green on the shipped game.
- **The no-art build is quiet too** (2026-10-08). With Cancel at the folder
  prompt, every level build made the placeholder hero's source image again
  and re-sliced it with messages on (`pfEmbedPlaceholder` ran above the
  build's `lock messages`): a `newImage` and a `deleteImage` for each old
  slice, each answered by the IDE (engine note 5.15). It now runs under the
  lock. Found by the level gate's first run. Verified statically + headless;
  needs an OXT pass.
- **Level 4 no longer freezes the IDE as it builds** (2026-10-08).
  `pfL4Scene` tiles the ground with `repeat while tX <= 6592` and skipped
  the lava pit with `if <in the pit> then next repeat`; in a `repeat while`
  that skips the rest of the body, so the `add 64 to tX` below it never ran
  once x reached the pit, and the build looped for ever under the cover
  card whenever the art was loaded (since the first-run import, always).
  The pit now guards the tile instead (gotcha 32). A scan of every
  `.livecodescript` in the suite for a `next repeat` in a `repeat while` or
  `until` loop found no other in box2dxt. Reported on an engine; the fix is
  verified statically and needs an OXT pass.
- **The platformer builds each level once, quietly** (2026-10-08). Every
  flag that advanced a level built the next one TWICE: the end of
  `pfStartGame` synced the level picker by setting its `menuHistory`, an
  option menu sends `menuPick` when that changes it, and the picker's
  `menuPick` jumps (`pfJumpToLevel`), which zeroed the run's banks and
  rebuilt the level from scratch. So the card stayed up for two builds,
  "Play again" did the same, and the win screen's run totals counted only
  the last level. The sync now runs with messages locked, while
  `gBuilding` still turns a jump away. The teardown and the build also run
  with messages locked and the screen locked: in the IDE every control a
  script creates, renames or deletes runs the IDE's front and back scripts
  and queues an IDE broadcast for after the build (an open project browser
  walks every row it lists on each), per the LiveCode 9 IDE source OXT grew
  from, and an unlocked screen repainted after each delete under the card.
  The lock is lifted around the sheet load, whose folder prompt is a
  dialog; the first-run import makes its images the same way. The cost: an
  open project browser keeps listing the controls it last heard of until
  it is reopened. The debug overlay (`) shows the last level start's build
  time and time to its first frame.
  Engine notes 5.14 and 5.15. Example-only (no Kit change, harness stays
  v33). Verified statically; needs an OXT pass.
- **The platformer imports all of its media on its first run** (2026-10-08).
  The first open of `examples/box2dxt-platformer` asks once for the art
  folder, slices every frame of the atlases the seven levels draw from (of
  the backgrounds, only the scenes they use) and the mirrors of everything
  that turns, synthesizes every sound, stamps the stack and
  offers to save it. A saved copy opens straight to the title with no art
  folder, no prompt and no re-import. A Cancel at the folder prompt now
  holds for the session (it used to re-prompt on every level rebuild);
  Shift+Reset clears the stamp and imports again. The title's hero preview
  draws from a view of its own ("hero"), so the title no longer rescales
  "chars", which deleted every sliced hero frame twice a launch. A level's
  BUILD is not saved: its Box2D world lives in the native library, so each
  level start still makes its bodies and controls, from art already in the
  stack. Verified statically; needs an OXT pass.
- **Kit: a saved stack's atlases and sounds need no asset files**
  (2026-10-08). Persisting (`b2kSheetPersist`), `b2kSheetLoadAtlas` stamps
  its regions on the sheet's source image (the rows of the new
  `b2kSheetAtlasRows`) and a later load from the same paths adopts that
  stamp before it touches the disk (the internal `b2kSheetAdoptAtlas`).
  Before, it read the XML first, so a saved stack whose art folder had
  moved registered nothing, though `docs/kit-guide.md` said it would.
  `b2kSound`, `b2kSoundLoop` and `b2kSoundIsLoaded` now find a tone saved
  in the stack by its clip name (the new `b2kSoundClip`), where the
  script-local registry came back empty after a reopen.
  `b2kSpriteSweepOrphans` deletes in one backward pass instead of
  restarting its scan after every delete, which was quadratic over a
  stack's hundreds of cached frames. 316 Kit handlers. Harness **v33**
  adds `stTestSheetAdopt` (20 assertions; 405 expected in a green run).
  Verified statically; needs an OXT pass.
- `examples/box2dxt-selftest` **v32** (2026-09-24): `stTestCallerDelimiter`
  drives all ten handlers of the 2026-09-09 delimiter fix under a caller's
  tab (11 assertions; 385 expected in a green run), and prints whether a
  caller's delimiter reaches a called handler on that engine at all - if it
  does not, the section says it passed without exercising the fix. First run
  the same day, on Win32 in the suite paste: 385/0, and a caller's tab does
  NOT reach a called handler there, so the section said exactly that
  (CLAUDE.md section 12). On Linux x86_64 on 2026-09-25: 385/0 and the same
  answer, with the `playLoudness` readback (v30's one Linux FAIL) printed as
  a note; on Win32 again the same day: 385/0, the same answer, and the
  readback exact.
- **The reference pages are complete** (2026-09-24): `docs/api-reference.md`
  names all 376 public `b2...` handlers (every per-joint accessor, the shape
  geometry readers, the Linux loader trio) and `docs/kit-reference.md` all 313
  `b2k...` handlers (the player controller's own steps, and the Kit's
  internals in a section of their own). The new gate
  `tools/check-reference-docs.py` holds both. Two old errors went with the
  rewrite: `b2DistanceLength` is the REST length, and sounds SURVIVE
  `b2kTeardown`.
- `dist/INSTALL.md` describes the boot title screen (hero select 1-5 lives
  there only) and the full control set; the spike's and the self-test's
  headers no longer cite deleted design docs or state records the ledger
  contradicts.

- **Committed Windows DLLs rebuilt by the suite's `release-binaries.yml`**
  (2026-09-12, run 34657390798 from `0f17ab5`, commit `421bab3`). The Linux
  libraries and the `universal-mac` dylib were rebuilt too and came out
  byte-identical to the committed ones (the installer reported them
  `(unchanged)`), so git shows no change for them. Not yet loaded by an engine
  when committed; the `x86_64-win32` DLL first loaded on 2026-09-24 (the suite
  paste, harness v32 385/0, by the maintainer's account, which named the bitness
  64-bit on 2026-09-26; again 2026-09-25), and the `x86_64-linux` library, on the
  record, on 2026-09-25 (the suite paste, 385/0, 64-bit by the maintainer's
  account; that file is run 12's, and the 2026-08-27 paste, which may have loaded
  it first, recorded no platform).
- **Kit: ten handlers no longer assume the caller's `itemDelimiter`**
  (2026-09-09, `51ac525`). `b2kAddBox`, `b2kAddBall`, `b2kAddCapsule`,
  `b2kAddPolygon`, `b2kReshape`, `b2kHinge`, `b2kWeld`, `b2kSlider`,
  `b2kWheel` and `b2kDrawPoly` now set comma before they read an `"x,y"`.
  Under a caller's tab, `item 1 of the loc` was the whole `"512,246"`, a hard
  throw rather than a wrong number; the contraption builder's Images panel
  reached it one call chain deep. Eight contraption-builder handlers that
  leaked a borrowed delimiter (`serializeText`, `refreshImagePanel`,
  `fireEmitter` among them) now restore it around the narrowest span. The
  trigger was found statically. The self-test assertion for it came with
  harness v32 (2026-09-24), which passed on Win32 that day and on Linux and
  Win32 on 2026-09-25 without exercising the fix: on both a caller's tab does
  not reach a called handler, so that trigger could not have fired (CLAUDE.md
  gotcha 5). The fix on macOS, and the eight builder restores: verified
  statically; needs an OXT pass.
- **Committed Linux and Windows libraries from the first release dispatch to
  land** (2026-08-27, run 33025459610 from `6ac064c`, commit `cec1e85`).
  `x86_64-linux` keeps the glibc 2.17 floor; `x86-linux`, built on a stock
  Ubuntu 24.04 multilib runner, now requires glibc 2.34. The `universal-mac`
  dylib was rebuilt byte-identical (reported `(unchanged)`).
- **`tests/smoke_test.c`: the world/joint/query/chain/event-register sweep**
  (2026-08-23). The 176 exports the 2026-08-17 measurement left dark - the
  world, joint, query, mouse, chain and contact/sensor-register families - are
  now driven and asserted across three more fixture worlds. Re-measured with
  gcov, same convention: **370 of 370 `LC_API` exports executed; none dark.**
  Green under Release ctest and the sanitize lane's ASan/UBSan flags (304
  checks). Shallow by design, like the 2026-08-17 sweep, and the banner says
  so; shim LINE coverage sits at ~92% (the remainder is guard and
  allocation-failure branches).
- **Platformer: two stale still-to-come slice comments corrected**
  (2026-08-23, comments only, no behavior change). The L6 banner claimed the
  block slime and conveyor "land in the next slices" when both ship in L6
  itself, and the L7 verify list still pointed at "slice 3" for the multi-key/
  switch puzzles that shipped into L2 (the `docs/REMAINING-WORK.md` item 1
  class: labels flip both ways).
- `examples/box2dxt-selftest` **v31** (2026-08-21): the `playLoudness`
  check asserts only that the property is READABLE and prints what it read
  (exact / ordered but not exact / does not track). Linux reads it back as a
  constant 0 whatever is written, so v30's ordering assertion went red on a
  healthy platform; nothing in the Kit reads the value back. 374 expected.
- **Platformer and slingshot: delayed handlers pin the defaultStack**
  (2026-08-19 `pfCardFadeStep` and `sgCardFadeStep`; 2026-08-20
  `sgNextLevel`). A handler arriving by `send ... in` resolves unqualified
  controls against whatever stack is in front, so the card fade could write
  to the wrong stack or to nothing. Found by the suite's
  `tools/check-timer-stack-pin.py`; verified statically, needs an OXT pass.
- `examples/box2dxt-selftest` **v30** (2026-08-18): the exact `playLoudness`
  readback (the one red of the 2026-08-18 Linux pass, 373/1 at v29) became a
  two-point ordered probe that prints its values. 375 expected.
- **Kit: `b2kPlayerDuckSet` / `b2kPlayerStandUp` no longer drop the shape's
  collision filter** (2026-08-17). `b2kReshape` resetting the material AND the
  filter is documented contract, and a hand-written reshape gets to re-apply
  both - but the duck fires from inside `b2kPlayerTick`, so the game has no hook
  there, and these two internal callers honoured only half of it: friction and
  bounce were re-set from the day the crawl shipped, the filter never was. Every
  duck and every stand-up (including the forced one in `b2kPlayerRespawn`) put a
  layered player back on the default category with a collide-with-everything
  mask. Both handlers now capture category/mask/group off the old shape and
  write them back beside the friction/bounce restores, with the 2^53 shim-guard
  clamp `b2kPlayerDropStart` already carried. `b2kReshape`'s own contract is
  unchanged.
- `examples/box2dxt-selftest` **v29**: `stTestDuckFilter`, a duck/stand filter
  round-trip staged as one fall over three obstacles, so the resting y names
  which of category, mask or group was lost.
- **Kit: `b2kReshape` takes optional explicit pixel dims**, `b2kReshape
  pControl, pShape, pW, pH` (2026-08-17, harness v28). OXT does not resize a
  polygon graphic by a height-set, so the player's duck rebuilt the capsule at
  full height and the crawl wedged under a low ceiling; and re-reading a
  redrawn rect grew it 2 px per rebuild. `b2kPlayerAttach` now captures the
  capsule's dims before the first draw, and duck and stand-up rebuild from
  them. The crawl assertion went green at v29 (Windows 2026-08-17, Linux
  2026-08-18).
- **Kit: the filter-mask clamp** (2026-08-17, harness v27). Box2D's default
  mask reads back as 2^64-1, above the shim's 2^53-1 guard, so
  `b2SetShapeFilter` refused the whole call silently whenever a wrapper passed
  that readback straight back in. `b2kSetCategory`, `b2kSetMask` and
  `b2kSetCollisionGroup` now clamp every readback they write back to
  4294967295 (`b2kSetCollisionGroup` had been a no-op for every body whose
  mask was never lowered). `b2kNoCollide` was never affected.
- **`tests/smoke_test.c`: the body + shape accessor sweep** (2026-08-17). 134
  `LC_API` exports that had never been executed - the whole `b2lc_body_*` and
  `b2lc_shape_*` surface plus the AABB, mass-data, polygon-builder and
  one-shot-shape-def registers - are now driven and asserted under ASan/UBSan.
  Measured with gcov, not grep: **53 of 370 exports executed before, 194 after**
  (the grep answer had been 60, because the file declared six exports it never
  called). The remaining 176 are the world, joint, query, mouse, chain and
  contact/sensor-register families.
- **New gate `tools/check-lcb-signatures.py`** (2026-08-17): holds all 370
  `binds to "c:box2dxt>...!cdecl"` declarations in `src/box2dxt.lcb` to the
  `LC_API` definitions in `src/box2d_lc.c` for return type, arity and each
  parameter type, and reports a bind with no definition or an export with no
  bind. Green today; each refusal class is mutation-tested. Not yet in
  `tools/build-all.sh`. [Corrected: it was wired into `tools/build-all.sh`'s
  `run_gates` in this same 2026-08-17 change; the sentence was wrong when
  written.]
- **Kit: every sprite entry point no-ops on an empty ref** (2026-08-16,
  harness v25 and v26). `b2kSpritePlay` (v25), then `b2kSpriteFlipH`,
  `b2kSpriteStop`, `b2kSpriteSetFrame`, `b2kSpriteFPS`, `b2kSpriteOnFinish`,
  `b2kSpriteBind`, `b2kSpriteUnbind` and `b2kSpriteMoveTo` (v26):
  `b2kPlayerShowState`'s facing latch fires on its first call, so a player
  with no art bound reached a deref of empty and threw.
- **Kit: all eight event-buffer readers are count-guarded** (2026-08-16,
  harness v25). `b2kEventsReset` zeroes the counts and leaves the entry
  arrays, so an out-of-range index answered the STALE control from the last
  real event; it now answers empty.
- `examples/box2dxt-selftest` **v23-v25** (2026-08-16): folded into the suite's
  generated self-test (v23), with 13 shallow "Kit API coverage" sections that
  name all 313 public `b2k*` handlers; v24 and v25 corrected test bugs the
  first engine runs exposed (half-extents are the control's real size,
  `b2kRayHit` returns the hit control or empty, `b2kImpulse` is y-DOWN).
- Folded into the xtalk-suite monorepo (2026-08-14): the unified suite checker
  replaced the local copy (an ~1550-violation ASCII sweep followed, including 29
  real `repeat ... step` loop bugs in the platformer, rewritten), all five
  committed binaries pinned by a new `src/code/MANIFEST.sha256`, three stacks
  trimmed to the family's 720p budget, and suite-root CI
  (`native-box2dxt.yml`).
- `examples/box2dxt-selftest`: `stRunAll` now probes the native library in a
  guarded try and SKIPS cleanly when box2dxt is absent (fold prerequisite;
  2026-08-14).

## [0.3.0] - 2026-06-22

### Added

- **Slingshot: a transition COVER between levels (carrying the platformer's transition-card lesson across).**
- **Platformer: ILLUSTRATED biome cards (real game art on the transition card).**
- **Platformer: TRANSITION CARD + boot TITLE screen + recomposed WIN card (the polish pass's headline - `docs/platformer-polish-plan.md` §2 / §2.4).**
- **Platformer: CHARACTER SELECT + a hero portrait (asset-expansion Phase G).**
- **Platformer: COLLECTIBLES - coin tiers + a hidden star per level (asset-expansion Phase F, completing it).**
- **Platformer: HEALTH - a forgiving five-heart buffer (asset-expansion Phase F).**
- **Platformer: the GOO SERPENT in a slime-pool beat + the serpent generalized (asset-expansion Phase E, continued).**
- **Platformer: the LAVA SERPENT + a widened L4 lava pit (asset-expansion Phase E).**
- **Platformer: SNAKES - the slither movement type (asset-expansion Phase E).**
- **Platformer: spook slime/snake sprites sit ON the ground (alignment fix).**
- **Platformer: defeat-animation juice (asset-expansion Phase D).**
- **Platformer: a stomp DUST-POOF** — four little pale motes arc out of a squashed foe.
- **Platformer: a defeat POP + second SKINS** — the squashed art pops up on an ease-out arc as it fades, and the bestiary gains green/blue slime variants and a ring worm.
- **Platformer: MULTI-KEY doors + a two-key puzzle in L2 (asset-expansion Phase C, slice 3 - part 1).**
- **Platformer: latching SWITCH-GATES + a switch puzzle in L2 (Phase C slice 3 - part 2).**
- **Platformer: LEVEL 7 "STONE KEEP" expanded to a blade-and-warden gauntlet (the length + variety pass, vertical edition).**
- **Platformer: LEVEL 5 "SCORCHED DUNES" expanded to a full three-act level (the length + variety pass, second of the audit).**
- **Platformer: multi-checkpoint activation fix.**
- **Platformer: LEVEL 6 "CAVERN DEPTHS" expanded to a full three-act level (the length + variety pass).**
- **Platformer: the SPINNER - a spinning-blade hazard (asset-expansion Phase C, slice 2).**
- **Platformer: a LEVEL PICKER (dev/test convenience).**
- **Platformer: LEVEL 7 "STONE KEEP" - a VERTICAL climbing tower (asset-expansion Phase C, slice 1).**
- **Platformer: the CONVEYOR BELT - a carried surface (asset-expansion Phase B, slice 3).**
- **Platformer: the BLOCK SLIME - a hopping cube (asset-expansion Phase B, slice 2).**
- **Platformer: LEVEL 6 "CAVERN DEPTHS" - the DIRT biome (asset-expansion Phase B, slice 1).**
- **Platformer: FISH in the swim pool.**
- **Platformer: GEM bonus pickups.**
- **Platformer: a PARALLAX biome backdrop.**
- **Platformer Wave 7 (biomes): a new desert Level 5, "Scorched Dunes."**
- **Platformer Wave 6 (bestiary II): frog, barnacle, and spider — woven into L1/L2/L4, all example-side (no Kit change, no harness bump).**
- **Kit: a persistent spritesheet cache (`b2kSheetPersist`) — load atlases once, not per level (statically verified + harness v14).**
- **Wave 5 (player actions II) — five new player-controller moves (statically verified + harness v13).**
- **Wave 4 (liquids) — SWIM, the Kit's first new player-action since Wave 2 (statically verified + harness v12; user play-tested in the platformer).**
- **The platformer's L1 GREEN HILLS gains a HILLTOP POOL** — the swim showcase, in the level the game is actually play-tested in.
- **The COLLAPSING BRIDGE — Wave 4's last named mechanic — is now built.**
- **Platformer SHOWCASE polish round (statically verified; awaiting the OXT pass).**
- **Wave 3 — bestiary I + HAUNTED HOLLOW (statically verified; awaiting the OXT pass).**
- **Wave 2 closed (user-verified 2026-06-13; harness v10 all-pass) + the level SPACING pass.**
- **New example: the SLINGSHOT** (`examples/box2dxt-slingshot.livecodescript`) — an angry-birds-style tower-knockdown game.
- **Wave 2 — player actions I (statically verified; awaiting the OXT pass).**
- **Wave 1 closed (user-verified 2026-06-12); Wave 2 designed.**
- **The platformer is now a THREE-LEVEL game** (user direction: "we need three distinct levels for this demo to show off all features").
- **Wave 1 — the iconic-feel base: the platformer learns the classics.**
- **Wave 0: the asset pack catalogued; the content roadmap expanded.**
- **`b2kOverlapMoving` — the presence poll done right (the plate's last stand).**
- **Documentation sweep + the expansion plan (the green-board close).**
- **The harness doubles its reach (engine-surprise insurance).**
- **The micro-game's actual bug: it never set `b2kContactTarget`.**
- **Self-test round 4: ground-snap + wake-on-SetVelocity.**
- **Self-test round 3: landing hysteresis.**
- **Self-test round 2: the player landed springy.**
- **First self-test run: two real Kit bugs found and fixed.**
- **The Kit self-test harness** — `examples/box2dxt-selftest.livecodescript`: one click in OXT, ~30 seconds, a PASS/FAIL report.
- **The pressure plate is polled, not counted.**
- **Frame-exact physics events (the "flaky collisions" root cause) + `b2kKillFloor`.**
- **Hot-path performance pass (engine-limitation aware).**
- **The micro-game (Game Kit Phase 5 exit artifact):** `examples/box2dxt-microgame.livecodescript` — a COMPLETE game in one pasteable file.
- **Kit Sound module (Game Kit Phase 5 begins).**
- **Sheets beyond the Kenney format: custom grids and hand-named regions.**
- **The platformer is now a collect-them-ALL puzzle platformer** on a rebuilt, half-again-longer level.
- **Kit Player module (Game Kit Phase 3 — the headline feature).**
- **Kit Camera module (Game Kit Phase 4, pulled forward).**
- **The platformer demo (release candidate).**
- **Camera hardening (from the demo's OXT runs).**
- **Kit Sprite module (Game Kit Phase 2).**
- **Kit Input module (Game Kit Phase 1).**
- **Paced simulation loop.**
- **`examples/box2dxt-platformer.livecodescript`** — Game Kit Phase 1's playable example.
- **Keyboard support in the contraption builder.**
- **Generation-tagged handles (C shim).**
- **ABI fail-fast in the LCB binding.**
- **A root `README.md`** — project overview, quick start, doc map, and build instructions on the repository landing page.
- **Showcase pass — every Kit capability is now reachable from the builder.**
- **Per-part collision filter (contraption builder).**
- **Per-part sensor toggle (contraption builder).**
- **Categorised Examples gallery.**
- **Enable/disable parts.**
- **Comprehensive part inspector.**
- **Three more example machines (contraption builder).**
- **Cannon example recipe (contraption builder).**
- **Draw-your-own terrain (contraption builder).**
- **World feel presets (contraption builder).**
- **Servo joint (contraption builder).**
- **Sensor trigger zones (contraption builder).**
- **Collision layers (contraption builder).**
- **Smooth, rolling hills (contraption builder + Kit).**
- **Full Box2D v3.1.0 live-object API.**
- **Kit completeness pass.**
- **Multiply tool.**
- **Drop-in vehicles.**
- **Scrolling tool palette.**
- **Ramp facing.**
- **Terrain objects in the Contraption Builder.**
- **"Terrain Run" example recipe** — a ball rolls down a ramp, over a hill and onto a platform, showing the new pieces in one click.
- **Continuous integration** (`.github/workflows/build.yml`).
- **Single-source Kit + drift check** (`tools/sync-embedded-kit.py`).
- **Contraption Builder overhaul — a polished, beginner-friendly sandbox.**
- **Rebuilt the demo on top of the Kit.**
- **Kit per-frame hook:** `b2kFrameTarget obj` delivers an `on b2kFrame` message once per simulated frame, for app logic, motors, input, and custom drawing.
- **Kit getter:** `b2kBodyCount()` returns how many bodies the Kit is tracking.
- **Kit additions:** `b2kWall x1, y1, x2, y2` builds a static collision segment between two screen points.
- **Kit shape resizing:** `b2kReshape ctrl, "box"|"ball"|"capsule"|"poly"` re-fits a body's collision shape to the control's current size in place on the same body.
- **Much broader Kit coverage of the engine.**
- **Rotating image support in the Kit.**
- `LICENSE` (MIT, with the bundled Box2D MIT notice).
- `CONTRIBUTING.md` and `CODE_OF_CONDUCT.md`.
- New documentation set under `docs/`: getting-started, building, api-reference, kit-reference, and architecture.
- This changelog.

### Changed

- **Input validation across the whole shim surface.**
- **Collision filter bits widened and made safe.**
- **Kit hardening: a missing body is never a script error.**
- **Sturdier bridges and more natural chains (contraption builder).**
- **Examples now embed the current Kit.**
- **ABI bumped 2 → 3** (`b2Version()` now returns `3`).
- **Slicker tool palette.**
- **Contraption joints skip redrawing settled markers.**
- **Less redundant work in hot paths.**
- **Vehicle is now a coin-run.**
- **Light gamification.**
- **Smoother rendering.**
- **Demo polish & Lidar fix.**
- **Rebranded from LiveCode to OpenXTalk (OXT) / xTalk.**
- **Reorganized the repository** for a public release: source in `src/`, the demo in `examples/`, guides in `docs/`, tests in `tests/`, native libraries bundled in the extension at `src/code/`.
- Renamed `box2d-helper.livecodescript` → `src/box2dxt-kit.livecodescript` and `box2d-demo.livecodescript` → `examples/box2dxt-demo.livecodescript`.
- Renamed the test build option `BOX2DLC_BUILD_TESTS` → `BOX2DXT_BUILD_TESTS`.

### Fixed

- **Platformer: flying movers (bee/fly/fish/ladybug) no longer face backwards.**
- **Platformer: GROUND ladybugs + frogs no longer face backwards either.**
- **Platformer: spike pits now align FLUSH with the pit edges (all levels).**
- **Platformer (OXT round 6): five polish fixes for a solid state.**
- **Platformer: the L5 thorn pit fits its spikes and the final coin is off the flag.**
- **Platformer (OXT round 4): the collapsing-bridge planks now actually DROP.**
- **Platformer: the L1 swim basin has a KILL FLOOR under the water.**
- **Platformer (OXT round 3): the ROOT cause of the drifting coins and flags — cast sprites were born scroll-shifted.**
- **Platformer (OXT round 2): the L3 wall-jump shaft reads as a real beat now.**
- **Platformer: removed the L5 spider + its floating sand overhang.**
- **Platformer: the flag/checkpoint plant was raised 8px → 16px** after an OXT pass showed flags still hovering at 8px.
- **Platformer: the L4 COLLAPSING BRIDGE was crammed into a 128px lava slot between two crushers — rebuilt with room to read.**
- **Platformer: flags/checkpoints that read as "floating" on the user's engine are now PLANTED.**
- **Platformer: scenery no longer spawns on top of enemies or coins.**
- **Platformer: three coins sat *on* a wall — lifted clear (a measured-alpha audit of every coin/flag in all four levels).**
- **Kit: commands called with function syntax never worked in OXT.**
- **Kit: an invalid colour name no longer aborts a spawn.**
- **Docs: `b2AddSegment` / `b2kWall` segments are two-sided.**
- **Platformer: levels now hug their CONTENT, so the hero can no longer walk off into dead ground at either end.**
- **Placed parts now show up immediately, not "only after I press Run".**
- **Popups no longer glitch over a running sim (contraption builder).**
- **Inspector text no longer overlaps the settings rows (contraption builder).**
- **Parts can no longer be parked overlapping the chrome (contraption builder).**
- **Signal wires no longer churn the renderer (contraption builder).**
- **Geometry getters no longer leak the previous shape's values.**
- **An aborted `b2kAddSensor` / `b2kReshape` no longer leaks one-shot shapedef flags.**
- **`b2kPruneDeadRefs` now clears every parallel table** (shape, render, verts, radius, image-angle, static, spawned, sensor) like `b2kRemove` does.
- **`b2kDefineLayer` refuses a 33rd layer** instead of overflowing xTalk's 32-bit `bitOr` into a collide-with-nothing category.
- Stale ABI-`3` references in the demo header, getting-started, kit-reference, and changelog preamble now read `4`.
- **Every inspector setting is reachable again.**
- **Collision settings survive a reshape.**
- **Drawn ground now collides and is clearly visible.**
- **Drawn terrain saves where you last dragged it.**
- **Tidied the smooth-hill outline locals.**
- **Kit collision-layer handlers no longer trip an OpenXTalk reserved word.**
- **Contraption motors no longer stay dead after a pressure plate + rebuild.**
- **`b2kReshape` no longer leaves a body shapeless — and keeps it sensor-aware.**
- **Demo's first FPS reading is no longer bogus.**
- **Bridge & Chain spans ignore Bouncy mode.**
- **Duplicating a rotated part keeps its size.**
- **Kit no longer leaks image-angle cache entries across teardowns.**
- **No more divide-by-zero after editing the demo script.**
- **Playground see-saw now tilts.**
- **`b2kRemove` now deletes kit-spawned controls**, so removing a body never leaves a dead graphic behind.
- **Newton's cradle no longer explodes on launch.**

### Removed

- **The micro-game example (`box2dxt-microgame.livecodescript`) was retired.**

## [0.2.0]

- Box2D Kit (`b2k…`): a batteries-included pure-script helper toolkit.
- Demo rebuilt as a self-building, multi-scene interactive testbed (Playground,
  Pyramid, Newton, Bridge, Vehicle, Lidar) with major rendering optimizations.
- Full low-level `b2…` binding over Box2D v3.1.0: world, bodies, shapes, joints
  (revolute, distance, weld, prismatic, wheel, mouse), ray casts, point picks,
  and contact events.
- Cross-platform CMake build (fetches and pins Box2D v3.1.0), runtime smoke test,
  and CI that builds and releases native libraries for Linux, macOS, and Windows.
