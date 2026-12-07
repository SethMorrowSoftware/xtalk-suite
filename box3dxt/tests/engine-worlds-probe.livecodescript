-- engine-worlds-probe.livecodescript - the checks of tests/engine-worlds.lc.
--
-- This is the script of a button on the card of the Orb Island stack, as
-- engine-demo-probe.livecodescript is. It PLAYS all eleven worlds from their
-- start to their gate home with nothing but keys: W, A, S and D held to
-- walk as the camera sees it, Q and E to turn the camera, Space to jump (all
-- through b3kInputInject, which the Kit reads in place of the keyboard), and
-- F sent to the stack as the engine sends a key. The camera and the player
-- are never placed, aimed or pushed from here (until 2026-11-29's second
-- draft this set the camera itself and called the pick-up). It goes along
-- the way tests/orb-routes.txt gives: it walks, jumps, rides, climbs,
-- carries a crate, fetches keys, jumps on foes, waits for saws, steps on
-- the switches of the switch blocks, lights torches, runs the rings of red
-- coins, crosses rope bridges, sets a crate on a see-saw, and beats the
-- guardians. A world is winnable when the game itself says it is won.
--
-- What it has that a person has not: it knows the way and where every foe
-- and ferry is to the centimetre, it answers within a frame, and each frame
-- is a sixtieth of a second. So it proves that a level CAN be finished with
-- the keys, not how hard that is for a person.
--
-- The player it plays is a patient one, not a clever one: it looks where
-- the next place is, jumps when the ground ahead ends or rises, and is put
-- back by the game's own flags when it falls. Falls are counted: a world
-- that throws it off too often is too hard for a person.

global gPrOut, gPrPassed, gPrFailed, gPrRoutes, gPrWorlds, gPrTrace, gPrDeaths, gPrFrom

local sRoute          -- [world name][route] -> its lines
local sFrames         -- frames played in this world
local sStuckAt, sStuckX, sStuckZ, sStuckN
local sSteps          -- frames hand-stepped in all
local sWhere          -- the place the player is after, for the report
local sAway, sCameAt  -- whether a ferry was seen away, and when it came in
local sLastX, sLastZ  -- where the player was a frame ago, at a portal
local sHold           -- frames Space is still to be held
local sFight          -- frames of the fight with the boss, every try of it
-- 4.1's deaths (gPrDeaths, see prDie): the places died at on purpose
local sDied           -- [route line number] -> true, on the way itself
local sDiedAt         -- [a line's text] -> true: half way through a ride, a flight, a fight, a side way
local sDeaths         -- how many times in this world
local sWaits          -- the long waits for something to ride, a line each
local sCarry          -- the "g" line of what is being carried to its "d", empty when nothing is
local sSideDone       -- [side way] -> true once it has been walked out and back
local sNoDie          -- true on a see-saw's stretch of the way (see prRoute)
local sCrateTrain     -- [route line number] -> true once prCrateTrain has been played there
local sMirrorWant     -- [mirror] -> how it stands when the way's turns of it are done
local sOverboard      -- [route line number] -> true once prCrateOverboard has been played there; "wait" while its flag is walked to
local sAgain          -- [route line number] -> how many times it was begun again from the flag (see prRoute)
local sAgains         -- how many times in this world

command prCheck pName, pOk, pDetail
   if pOk is true then
      add 1 to gPrPassed
      put "PASS " & pName & return after gPrOut
   else
      add 1 to gPrFailed
      put "FAIL " & pName & " - " & pDetail & return after gPrOut
      put "::error title=Orb Island worlds test::" & pName & " - " & pDetail & return after gPrOut
   end if
end prCheck

command prInfo pText
   put "INFO " & pText & return after gPrOut
end prInfo

command prRunAll pR3, pB3
   local tErr, tWorld
   put empty into gPrOut
   put 0 into gPrPassed
   put 0 into gPrFailed
   put 0 into sSteps
   set the randomSeed to 20261129
   prRead
   -- the worlds are played from their first frame: no isle opens with its
   -- tour here (tests/engine-demo.lc holds the tours)
   oiSetSweeps false
   dispatch "openStack" to stack "OrbIsland"
   prCheck "the map greets the player, and the game waits behind it", oiMapOn() and b3kIsPaused(), oiMapOn() && b3kIsPaused()
   prCheck "a locked world does not open", prLocked(), oiWorld()
   prHero
   prCode
   -- every hero's models load and are drawn, all of them open as the game
   -- comes; then the worlds are played the other way, each opening the next
   prHeroes
   if gPrWorlds is not empty and item 1 of gPrWorlds is not 1 then oiOpenAll 2
   if gPrWorlds is empty then put "1,2,3,4,5,6,7,8,9,10,11,12" into gPrWorlds
   repeat for each item tWorld in gPrWorlds
      if not oiWorldOpen(tWorld) then oiOpenAll tWorld
      prBuild tWorld
      prPlay tWorld
   end repeat
   -- a far isle beaten: the code grows its second half, and reads back
   if 11 is among the items of gPrWorlds or 12 is among the items of gPrWorlds then
      put oiCode() into tErr
      prCheck "a far isle beaten makes the code eleven letters, and it reads back", the number of chars of tErr is 11 and char 6 of tErr is "-" and oiCodeUse(tErr) is true, tErr
   end if
   prCheck "no frame of the game threw", b3kFrameError() is empty, b3kFrameError()
   b3kInputInjectOff
   b3kTeardown
   prInfo "frames played: " & sSteps
end prRunAll

function prLocked
   oiSetAllOpen false
   oiGoWorld 5
   return oiWorld() is 1
end prLocked

-- each hero, chosen as its button on the map is pressed: its parts are there
-- and no frame throws
command prHeroes
   local tHero, tModel
   oiSetAllOpen true
   oiMapHide
   b3kPause
   repeat for each item tHero in "cat,dog,bunny,panda,penguin,fox,tiger,bee,pig,monkey,cow,elephant,explorer"
      -- the far isles' friends are on the map's second page
      if (tHero is among the items of "monkey,cow,elephant") is not (oiMapPage() is 2) then dispatch "mouseUp" to button "oiMapPage" of card 1 of stack "OrbIsland" with 1
      dispatch "mouseUp" to button ("oiHero" & tHero) of card 1 of stack "OrbIsland" with 1
      put oiHeroModel() into tModel
      b3kInputInject "w"
      prFrames 12
      b3kInputInject empty
      prCheck "the " & tHero & " can be played", (tModel is tHero or (tHero is "explorer" and tModel is "character")) and \
            b3kFrameError() is empty and the number of lines of oiModel(tModel & ".parts") >= 4, tModel && b3kFrameError()
   end repeat
   prCheck "and every level starts from the map", prEveryLevel(), oiWorld()
   oiSetAllOpen false
   oiGoWorld 1
   b3kPause
end prHeroes

function prEveryLevel
   local tI
   repeat with tI = 1 to 11
      oiMapShow
      -- the isle's page of the map turned to, as a player turns it
      if oiMapPage() is not oiMapPageOf(tI) then dispatch "mouseUp" to button "oiMapPage" of card 1 of stack "OrbIsland" with 1
      if oiMapPage() is not oiMapPageOf(tI) or not the visible of button ("oiMapGo" & tI) of card 1 of stack "OrbIsland" then return false
      dispatch "mouseUp" to button ("oiMapGo" & tI) of card 1 of stack "OrbIsland" with 1
      if oiWorld() is not tI or b3kPlayer() is empty or b3kFrameError() is not empty then return false
      b3kPause
   end repeat
   return true
end prEveryLevel

-- the code on the map brings back what was beaten and found
command prCode
   local tEmpty
   put oiCode() into tEmpty
   prCheck "a new player's code has five letters", the number of chars of tEmpty is 5, tEmpty
   prCheck "a wrong code is refused", oiCodeUse("AAAAA") is false and oiCodeUse("22") is false and oiCodeUse(empty) is false, empty
   prCheck "the code reads back", oiCodeUse(tEmpty) is true, tEmpty
end prCode

-- a pet that has not been found cannot be played
command prHero
   prCheck "only the explorer can be played at first", oiHeroOpen("explorer") and not oiHeroOpen("cat"), empty
   oiSetHero "cat"
   prCheck "a hidden friend cannot be chosen", oiHeroModel() is "character", oiHeroModel()
   oiPetFound "cat"
   oiSetHero "cat"
   prCheck "a found one can", oiHeroModel() is "cat", oiHeroModel()
   oiSetHero "explorer"
   prCheck "and the explorer again", oiHeroModel() is "character", oiHeroModel()
end prHero

-- the routes file: "route NAME N", then "kind x y z arg" a line
command prRead
   local tLine, tName, tN
   put empty into sRoute
   repeat for each line tLine in URL ("file:" & gPrRoutes)
      if word 1 of tLine is "route" then
         put word 2 to -2 of tLine into tName
         put word -1 of tLine into tN
         put empty into sRoute[tName][tN]
      else
         put tLine & return after sRoute[tName][tN]
      end if
   end repeat
end prRead

command prBuild pWorld
   local tT0, tName
   put the milliseconds into tT0
   oiGoWorld pWorld
   put oiWorldTitle(pWorld) into tName
   prCheck tName & " is built", oiWorld() is pWorld and b3kPlayer() is not empty, oiWorld() && b3kLastError()
   prInfo tName & " built in " & (the milliseconds - tT0) & " ms: " & b3kThingCount() & " things, " & b3kDecorCount() & " pieces of scenery in " & \
         oiState("cells") & " cells, " & oiState("orbs") & " orbs, " & oiState("coincount") & " coins"
   prCheck tName & " has more orbs than its gate home needs", oiState("orbs") >= oiState("need"), oiState("orbs") && oiState("need")
   prCheck tName & " has its way for the camera to follow", the number of items of oiState("path") > 60 or pWorld is 1, the number of items of oiState("path")
   -- 3.6: every isle has a painted sky, and its picture is one the game carries
   set the itemDelimiter to comma
   prCheck tName & " has its sky", b3kSky() is not empty and item 1 of b3kSky() is among the lines of b3kTextures(), b3kSky()
   prCheck tName & " is listed with its test route", sRoute[tName][0] is not empty, tName
   prCannons tName
   prFixed tName
   b3kPause
   b3kUseRenderer "none"
   b3kInputInject empty
   prShut tName
   -- from the start again
   oiGoWorld pWorld
   b3kPause
   b3kUseRenderer "none"
   b3kInputInject empty
end prBuild

-- 4.1: every cannon of the world points at the place it throws the player
-- to (the way its model's muzzle is turned, against the way from the one
-- place to the other)
command prCannons pName
   local tLine, tN, tA, tDx, tDz, tD, tBad
   put 0 into tN
   put empty into tBad
   set the itemDelimiter to comma
   repeat for each line tLine in oiCannons()
      add 1 to tN
      put oiCannonYaw(tN) * pi / 180 into tA
      put item 5 of tLine - item 1 of tLine into tDx
      put item 7 of tLine - item 3 of tLine into tDz
      put sqrt(tDx * tDx + tDz * tDz) into tD
      if oiCannonYaw(tN) is not a number or tD < 1 or (sin(tA) * tDx + cos(tA) * tDz) / tD < 0.999 then put item 1 to 3 of tLine && "turned" && oiCannonYaw(tN) & "; " after tBad
   end repeat
   if tN > 0 then prCheck pName & ": every cannon points where it fires", tBad is empty, tBad
end prCannons

-- 4.1: what is part of the world is not picked up: no plank of a rope
-- bridge, and no domino that stands in its line (F took either, until
-- the game stopped knowing them by a name only one of them had)
command prFixed pName
   local tThing, tLine, tN, tBad
   put 0 into tN
   put empty into tBad
   repeat for each line tThing in oiRopePlanks()
      if not b3kIsThing(tThing) then next repeat
      add 1 to tN
      if oiCanCarry(tThing) then put "plank at " & b3kPosition(tThing) & "; " after tBad
   end repeat
   repeat for each line tLine in oiDominoLines()
      repeat for each line tThing in oiDominoThings(tLine)
         if not b3kIsThing(tThing) then next repeat
         add 1 to tN
         if oiCanCarry(tThing) then put "domino at " & b3kPosition(tThing) & "; " after tBad
      end repeat
   end repeat
   if tN > 0 then prCheck pName & ": no plank of a bridge and no domino in its line can be picked up (" & tN & ")", tBad is empty, char 1 to 300 of tBad
   -- and what IS there to carry can be
   put empty into tBad
   repeat for each line tThing in oiCrates()
      if b3kIsThing(tThing) and not oiCanCarry(tThing) then put b3kPosition(tThing) & "; " after tBad
   end repeat
   if oiCrates() is not empty then prCheck pName & ": every crate and loose domino can be picked up", tBad is empty, tBad
end prFixed

-- a shut gate holds: along its line, as far out as a jump can carry and as
-- high as one can climb, a ray through it meets something that does not move
command prWalls pName
   local tLine, tS, tH, tX, tZ, tA, tHit, tMiss, tN, tRays
   put empty into tMiss
   put 0 into tN
   put 0 into tRays
   set the itemDelimiter to comma
   repeat for each line tLine in oiState("bars")
      add 1 to tN
      put item 4 of tLine * pi / 180 into tA
      put 0 - item 5 of tLine into tS
      repeat while tS <= item 5 of tLine
         repeat for each item tH in "0.4,1.4,2.6,3.6,5,7,8.6"
            add 1 to tRays
            -- from two metres before the line to two metres behind it
            put item 1 of tLine + tS * cos(tA) + 2 * sin(tA) into tX
            put item 3 of tLine - tS * sin(tA) + 2 * cos(tA) into tZ
            put b3kRayHit(tX, item 2 of tLine + tH, tZ, -4 * sin(tA), 0, -4 * cos(tA)) into tHit
            if tHit is empty or b3kType(tHit) is "dynamic" or b3kKind(tHit) is "sensor" then
               put item 1 to 3 of tLine && "at" && tS && "up" && tH & "; " after tMiss
            end if
         end repeat
         add 0.5 to tS
      end repeat
   end repeat
   prCheck pName & ": no shut gate can be jumped round or over", tMiss is empty, char 1 to 300 of tMiss
   prInfo pName & ": " & tN & " gates, " & tRays & " rays at their walls"
end prWalls

-- every door of the world is shut until something is done about it. The
-- switches are only looked at near the player, so it is held high over each
-- gate in turn, where it touches nothing.
command prShut pName
   local tLine, tOpen, tN
   put empty into tOpen
   put 0 into tN
   set the itemDelimiter to comma
   repeat for each line tLine in oiState("gates")
      add 1 to tN
      repeat 30 times
         b3kPlayerRespawn item 2 of tLine, item 3 of tLine + 12, item 4 of tLine
         b3kStepOnce
      end repeat
      if oiChannel(item 5 of tLine) then put tLine & "; " after tOpen
   end repeat
   prCheck pName & ": every door is shut at the start", tOpen is empty, tOpen
   prWalls pName
   prInfo pName & ": " & tN & " doors"
end prShut

-- ---------------------------------------------------------------------
-- The player
-- ---------------------------------------------------------------------
command prPlay pWorld
   local tName, tDone, tLine, tFalls, tPet, tSecs, tDom, tEnd
   put oiWorldTitle(pWorld) into tName
   put 0 into sFrames
   put 0 into sHold
   put empty into sWhere
   put empty into sDied
   put empty into sDiedAt
   put 0 into sDeaths
   put empty into sAgain
   put 0 into sAgains
   put empty into sWaits
   put empty into sCarry
   put empty into sSideDone
   put false into sNoDie
   put empty into sCrateTrain
   put empty into sMirrorWant
   put empty into sOverboard
   prRoute tName, 0
   put oiState("falls") into tFalls
   put round(sFrames / 60) into tSecs
   prCheck tName & " can be won with the keys alone", oiState("won") is true, \
         "stopped at " & sWhere & ", player " & b3kPosition(b3kPlayer()) & ", orbs " & oiState("found") & " of " & oiState("need") & ", falls " & tFalls
   prCheck tName & " is marked as beaten, so the next opens", oiState("beaten") is true, empty
   if gPrDeaths is empty then
      prCheck tName & " can be won with few falls", tFalls <= 6, tFalls
   else
      -- (the falls nobody asked for are counted as they always are)
      prCheck tName & " can be won whatever place the player dies at", oiState("won") is true and sDeaths > 5, sDeaths
      prCheck tName & " can be won with few falls beside those", tFalls - sDeaths <= 12, tFalls - sDeaths
      prInfo tName & ": died on purpose " & sDeaths & " times, fell " & (tFalls - sDeaths) & " times beside"
      if sAgains > 0 then prInfo tName & ": " & sAgains & " of those deaths were to begin a place again that was not reached"
      prCheck tName & ": nothing to ride kept the player waiting over 20 s after a death", sWaits is empty, sWaits
   end if
   prInfo tName & ": " & tSecs & " s of play, " & oiState("found") & " of " & oiState("orbs") & " orbs, " & oiState("coins") & " of " & \
         oiState("coincount") & " coins, " & tFalls & " falls, hearts " & oiState("hearts")
   prCheck tName & ": every orb of it can be reached", oiState("found") is oiState("orbs"), oiState("found") & " of " & oiState("orbs") & ": " & prLeft()
   -- 3.1's dominoes: every line was brought down on the way (each opens a
   -- gate or is a bridge, so a win without one would be a way round it)
   put oiState("dominoes") into tDom
   if item 1 of tDom > 0 then
      prCheck tName & ": every line of dominoes came down", item 2 of tDom is item 1 of tDom, item 2 of tDom & " of " & item 1 of tDom
   end if
   -- 3.7's last isle: Lord Gloom's three shapes, the morning when he
   -- falls, and the ending (the friends found gathered round, its four
   -- cards, then the map)
   if oiState("bossstyle") is "final" then
      prCheck tName & ": Lord Gloom took all three of his shapes", oiState("bossphase") is 3, oiState("bossphase")
      prCheck tName & ": the morning came when he fell", item 1 of b3kSky() is "sky/morning.jpg", b3kSky()
      prFrames 240
      put oiEndState() into tEnd
      prCheck tName & ": the ending gathers the friends found round the player", item 2 of tEnd >= 1 and item 3 of tEnd is true, tEnd
      prFrames 1200
      prCheck tName & ": the ending's four cards were shown, then the map came up", item 1 of oiEndState() is 5 and oiMapOn() and b3kFrameError() is empty, \
            oiEndState() && oiMapOn() && b3kFrameError()
   end if
end prPlay

-- the orbs nobody reached, and where they are
function prLeft
   local tThing, tOut
   repeat for each line tThing in b3kThings()
      if b3kNameOf(tThing) begins with "orb " then put b3kNameOf(tThing) & " at " & b3kPosition(tThing) & "; " after tOut
   end repeat
   return tOut
end prLeft

-- one route from its first place to its last; a side way ("y n") is walked
-- out and back. A fall puts the player at the last flag: the route goes on
-- from the place nearest that flag.
command prRoute pName, pN
   local tLines, tI, tFalls, tK, tBack, tSide, tJ, tOut
   put sRoute[pName][pN] into tLines
   put 1 into tI
   put oiState("falls") into tFalls
   repeat while tI < the number of lines of tLines
      add 1 to tI
      if oiState("won") is true then exit repeat
      if word 1 of line tI of tLines is "y" then
         -- (once: who is sent back past a side way does not walk it again)
         if sSideDone[word 5 of line tI of tLines] is not true then
            prSide pName, word 5 of line tI of tLines
         end if
      else
         -- 4.1: a train that is for a crate, boarded from its platform
         -- with the crate in hand: first (once) it is boarded WITHOUT it
         if word 1 of line tI of tLines is "b" and word 1 of line tI - 1 of tLines is "w" and sCrateTrain[tI] is not true and oiHeld() is not empty then
            if oiTrainWantsCrate(prMover(word 5 of line tI of tLines)) then
               put true into sCrateTrain[tI]
               prCrateTrain line tI - 1 of tLines, line tI of tLines
            end if
         end if
         put prTo(line tI of tLines, line tI + 1 of tLines) into tOut
         -- 4.2: a place not reached by who is alive, where deaths are
         -- asked for: the way to it is walked a dozen times and more, each
         -- at another moment of whatever swings, patrols or gives way on
         -- it, and once in those the player is knocked off a bridge to the
         -- ground under it (the first isle's north bridge, 2026-12-07:
         -- nobody is stuck there, but this player knows one way). It
         -- begins again from the flag, twice at most for a place: what a
         -- death really left out of reach is out of reach then too
         if tOut is "lost" and gPrDeaths is not empty and sDeaths > 0 and oiState("won") is not true and sAgain[tI] is not 2 then
            add 1 to sAgain[tI]
            add 1 to sAgains
            prDie "to begin again for " & line tI of tLines
            put "again" into tOut
         end if
         if tOut is "lost" then exit repeat
         -- what is carried, from where it is picked up to where it is set down
         if tOut is "ok" and word 1 of line tI of tLines is "g" then put line tI of tLines into sCarry
         if tOut is "ok" and word 1 of line tI of tLines is among the items of "d,e" then put empty into sCarry
         -- (4.1) and picked up again, by who lost it and comes on it
         if tOut is "ok" and sCarry is not empty then prFetch
         -- 4.1: off the last of the trains that are for a crate, with the
         -- crate in hand: (once) it goes overboard there, where no train
         -- goes back, and must be at the flag that is reached next
         if tOut is "ok" and word 1 of line tI of tLines is "r" and word 1 of line tI + 1 of tLines is not "b" and sOverboard[tI] is not true and oiHeld() is not empty then
            if oiTrainWantsCrate(prMover(word 5 of line tI of tLines)) then
               put true into sOverboard[tI]
               prCrateOverboard
            end if
         end if
         if tOut is "ok" and sOverboard["wait"] is true and word 1 of line tI of tLines is "f" then
            put false into sOverboard["wait"]
            prFrames 20
            prCheck "and comes on to the flag that is reached next", prCrateBy(4) or oiHeld() is not empty, "crate " & prCrateNear(b3kX(b3kPlayer()), b3kZ(b3kPlayer())) & ", player " & b3kPosition(b3kPlayer())
            prFetch
         end if
         -- (no death is asked for on a see-saw, from its crate to the flag
         -- over it: the plank lies as the crate left it, which the game
         -- is built for and this player's one way up it is not)
         if word 5 of line tI of tLines is "saw" or sOverboard["wait"] is true then put true into sNoDie
         if word 1 of line tI of tLines is "f" then put false into sNoDie
         -- 4.1: the place is reached, and (once) the player dies there
         if tOut is "ok" and not sNoDie and prDiesAt(line tI of tLines) and sDied[tI] is not true and oiState("won") is not true and oiState("falls") is tFalls and (gPrFrom is empty or tI >= gPrFrom) then
            put true into sDied[tI]
            prDie "at " & line tI of tLines
         end if
      end if
      if oiState("falls") > tFalls then
         put oiState("falls") into tFalls
         if tFalls - sDeaths > 14 then exit repeat
         put min(tI, prNearLine(tLines)) into tI
         -- (a crate that follows is by the flag: taken up again there)
         if sCarry is not empty then
            prFrames 3
            prFetch
         end if
      end if
   end repeat
end prRoute

-- 4.1: the crate is set down on the platform, the train boarded without
-- it and stood on for five seconds: it has not left. Then back to the
-- platform, the crate taken up, and the way goes on (aboard, with it)
-- 4.1: the crate that follows goes overboard beyond the trains (it is
-- set down, and put under the place a fall ends at: the game finds it
-- fallen as it finds any). Nobody can walk back to the flag it is made
-- again at, so it must come on to the next: the check of that is
-- prRoute's, at the flag, and nobody dies on purpose until then
command prCrateOverboard
   local tCrate, tP, tN, tCheck, tAt
   put oiHeld() into tCrate
   prPressF
   prFrames 30
   if oiHeld() is not empty or not b3kIsThing(tCrate) then exit prCrateOverboard
   put b3kPosition(tCrate) into tP
   set the itemDelimiter to comma
   b3kMoveTo tCrate, item 1 of tP, item 2 of tP - 60, item 3 of tP
   put oiState("check") into tCheck
   repeat with tN = 1 to 240
      prFrames 1
      put prCrateNear(item 1 of tCheck, item 3 of tCheck) into tAt
      if tAt is not empty then
         if (item 1 of tAt - item 1 of tCheck) ^ 2 + (item 3 of tAt - item 3 of tCheck) ^ 2 < 16 then exit repeat
      end if
   end repeat
   prCheck "a crate lost beyond the trains is made again at the flag behind", tN <= 240, "nearest to the flag " & tAt & ", flag " & tCheck
   put true into sOverboard["wait"]
   put true into sNoDie
end prCrateOverboard

-- is a crate within so many metres of the player?
function prCrateBy pMetres
   local tP, tAt
   put b3kPosition(b3kPlayer()) into tP
   set the itemDelimiter to comma
   put prCrateNear(item 1 of tP, item 3 of tP) into tAt
   if tAt is empty then return false
   return (item 1 of tAt - item 1 of tP) ^ 2 + (item 3 of tAt - item 3 of tP) ^ 2 < pMetres * pMetres
end prCrateBy

command prCrateTrain pPlatform, pBoard
   local tMover, tFalls
   put prMover(word 5 of pBoard) into tMover
   put oiState("falls") into tFalls
   prPressF
   prFrames 40
   if oiHeld() is not empty then exit prCrateTrain
   if prTo(pBoard, empty) is "ok" then
      prStand
      prFrames 300
      prCheck "a train that is for a crate does not leave without it", oiMoverWaits(tMover) and oiState("falls") is tFalls, \
            oiMoverWaits(tMover) && b3kPosition(tMover)
   end if
   get prTo(pPlatform, empty)
   prFetch
   prCheck "and the crate is taken up again from its platform", oiHeld() is not empty, b3kPosition(b3kPlayer())
end prCrateTrain

-- 4.1: who was carrying something and is not (a death put it down, or
-- sent it to the flag) picks it up again when it lies within four metres
command prFetch
   local tAt, tP
   if oiHeld() is not empty or prPlateOn(word 5 of sCarry) then exit prFetch
   set the itemDelimiter to comma
   put b3kPosition(b3kPlayer()) into tP
   put prCrateNear(item 1 of tP, item 3 of tP) into tAt
   if tAt is empty then exit prFetch
   if (item 1 of tAt - item 1 of tP) ^ 2 + (item 3 of tAt - item 3 of tP) ^ 2 > 16 or abs(item 2 of tAt - item 2 of tP) > 2 then exit prFetch
   if gPrTrace is true then prInfo "fetches the crate at " & tAt & " from " & tP
   get prTo("g" && item 1 of tAt && (item 2 of tP - 0.8) && item 3 of tAt && word 5 of sCarry, empty)
   -- (and back to where it was fetched from, the place on the way: what
   -- is set down next is set down in front of who walks the way's own
   -- line to its place, not in front of who comes at it from the crate)
   if oiHeld() is not empty then get prTo("w" && item 1 of tP && (item 2 of tP - 0.8) && item 3 of tP, empty)
end prFetch

-- 4.1: THE DEATHS. With gPrDeaths set the player of this test dies on
-- purpose, once at each place of the way it reaches ("all") or once at
-- each place where something is ridden, carried, thrown or fought
-- ("rides"), and half way through every ride, flight and fight; it is put
-- back at its last flag as anybody is, and goes on from there. A world
-- that can still be won so has nothing in it that a death leaves where
-- the way cannot go on: a train gone from its station, a crate out of
-- reach, a gate shut again behind what opened it. (Until this was
-- written the test fell only where it happened to, three or four times
-- an isle, and seth's game of 2026-12-06 was the first to die on a train.)
function prDiesAt pLine
   if gPrDeaths is empty then return false
   if word 1 of pLine is "h" then return false
   if gPrDeaths is "all" then return true
   return word 1 of pLine is among the items of "b,r,rj,n,j,g,d,v,p,i,z,e,o,m,t,u,x,k,a"
end prDiesAt

-- the death itself: the game is told what the Kit tells it when the
-- player is under the world's floor, so what follows is the game's own
command prDie pWhy
   local tAt, tFalls
   put b3kPosition(b3kPlayer()) into tAt
   put oiState("falls") into tFalls
   b3kInputInject empty
   put 0 into sHold
   dispatch "b3kFell" to stack "OrbIsland" with b3kPlayer()
   prFrames 2
   if oiState("falls") > tFalls then add 1 to sDeaths
   if gPrTrace is true then prInfo "died " & pWhy & ", from " & tAt & " to " & b3kPosition(b3kPlayer())
end prDie

-- a side way, out and back along the same places
command prSide pName, pN
   local tLines, tI, tBack, tTries, tFalls, tOut, tAll
   put sRoute[pName][pN] into tLines
   put empty into tBack
   repeat with tI = the number of lines of tLines down to 1
      -- (what carried the player out carries them back: where it was
      -- ridden to, it is boarded; where it was boarded, it is ridden to)
      if word 1 of line tI of tLines is "r" then
         put "b " & word 2 to -1 of line tI of tLines & return after tBack
      else if word 1 of line tI of tLines is "b" then
         put "r " & word 2 to -1 of line tI of tLines & return after tBack
      else
         put "w " & word 2 to -1 of line tI of tLines & return after tBack
      end if
   end repeat
   put tLines & tBack into tAll
   repeat 3 times
      put oiState("falls") into tFalls
      put true into tOut
      repeat with tI = 2 to the number of lines of tAll
         if prTo(line tI of tAll, line tI + 1 of tAll) is "lost" then exit repeat
         if oiState("falls") > tFalls then exit repeat
         -- 4.1: at the side way's far end, once, the player dies
         if gPrDeaths is not empty and tI is the number of lines of tLines and sDiedAt["side" && pName && pN] is not true then
            put true into sDiedAt["side" && pName && pN]
            prDie "at the end of side way " & pN
            exit repeat
         end if
      end repeat
      if oiState("falls") is tFalls then
         put true into sSideDone[pN]
         exit prSide
      end if
      -- fell: from the flag to the side way's start, and again
      prWalkBack pName, line 1 of tLines
   end repeat
end prSide

-- along the main route from the flag to a place
command prWalkBack pName, pLine
   local tLines, tI, tD, tBest, tNear, tFrom
   put sRoute[pName][0] into tLines
   put prNearLine(tLines) into tFrom
   put 1e9 into tNear
   repeat with tI = 1 to the number of lines of tLines
      if word 1 of line tI of tLines is "y" then next repeat
      put (word 2 of line tI of tLines - word 2 of pLine) ^ 2 + (word 3 of line tI of tLines - word 3 of pLine) ^ 2 + \
            (word 4 of line tI of tLines - word 4 of pLine) ^ 2 into tD
      if tD < tNear then
         put tD into tNear
         put tI into tBest
      end if
   end repeat
   repeat with tI = tFrom + 1 to tBest
      if word 1 of line tI of tLines is "y" then next repeat
      if prTo(line tI of tLines, line tI + 1 of tLines) is "lost" then exit prWalkBack
   end repeat
end prWalkBack

-- the line of a route nearest where the player is
function prNearLine pLines
   local tI, tD, tBest, tNear, tP, tLine
   set the itemDelimiter to comma
   put b3kPosition(b3kPlayer()) into tP
   put 1e9 into tNear
   put 1 into tBest
   repeat with tI = 1 to the number of lines of pLines
      put line tI of pLines into tLine
      if word 1 of tLine is "y" then next repeat
      put (word 2 of tLine - item 1 of tP) ^ 2 + (word 3 of tLine + 0.8 - item 2 of tP) ^ 2 * 4 + (word 4 of tLine - item 3 of tP) ^ 2 into tD
      if tD < tNear then
         put tD into tNear
         put tI into tBest
      end if
   end repeat
   return tBest
end prNearLine

-- a ferry or a lift: a number in the worlds, a name (with its spaces as
-- underscores) on the island
function prMover pName
   if pName is an integer then return b3kThingNamed("mover " & pName)
   replace "_" with space in pName
   return b3kThingNamed(pName)
end prMover

-- the mover a "b" or an "r" line means: the one it names or, with a count
-- after the name (3.5: a big wheel's gondolas, where whichever comes is
-- taken), the one of that many from it on that is nearest a place
function prMoverNear pLine, pX, pY, pZ
   local tI, tM, tAt, tD, tBest, tNear
   if word 6 of pLine is not an integer then return prMover(word 5 of pLine)
   put 1e9 into tNear
   repeat with tI = word 5 of pLine to word 5 of pLine + word 6 of pLine - 1
      put prMover(tI) into tM
      put b3kPosition(tM) into tAt
      put (item 1 of tAt - pX) ^ 2 + (item 2 of tAt - pY) ^ 2 + (item 3 of tAt - pZ) ^ 2 into tD
      if tD < tNear then
         put tD into tNear
         put tM into tBest
      end if
   end repeat
   return tBest
end prMoverNear

-- play until one place is reached: "ok", "fell" or "lost"
function prTo pLine, pNext
   local tKind, tX, tY, tZ, tFalls, tMax, tN, tP, tDx, tDz, tD, tMover, tM, tGo, tOut, tV, tGround, tFoe, tRide0, tWaited, tOff
   put word 1 of pLine into tKind
   put word 2 of pLine into tX
   put word 3 of pLine into tY
   put word 4 of pLine into tZ
   put pLine into sWhere
   put oiState("falls") into tFalls
   put 1500 into tMax
   -- a boss is given 23 seconds for each blow it can take: the first
   -- bosses take three, in the 4200 frames every boss once had, and Old
   -- Tusker, who takes five and tires only at every other charge once he is
   -- angry, was beaten in 2800 to 3300 frames of them here and in more
   -- than 4200 in CI (2026-12-04)
   if tKind is "q" then
      put oiState("bossmax") into tMax
      if tMax is not a number or tMax < 3 then put 3 into tMax
      multiply tMax by 1400
   end if
   if tKind is "b" or tKind is "r" or tKind is "rj" then put 2400 into tMax
   -- (4.1: who died on a ride waits for it to come back, however long:
   -- the wait is what is measured, below)
   if gPrDeaths is not empty and tKind is "b" then put 9000 into tMax
   put 0 into tWaited
   put 0 into tOff
   put empty into tRide0
   put empty into sAway
   put empty into sLastX
   put 0 into sCameAt
   put 0 into sStuckN
   put sFrames into sStuckAt
   put empty into sStuckX
   set the itemDelimiter to comma
   if tKind is "b" or tKind is "r" or tKind is "rj" then put prMover(word 5 of pLine) into tMover
   repeat with tN = 1 to tMax
      if oiState("falls") > tFalls then
         prInfo "fell going to " & pLine & ", last at " & tP
         return "fell"
      end if
      if oiState("won") is true then return "ok"
      put b3kPosition(b3kPlayer()) into tP
      put tX - item 1 of tP into tDx
      put tZ - item 3 of tP into tDz
      put sqrt(tDx * tDx + tDz * tDz) into tD
      put b3kPlayerOnGround() into tGround
      switch tKind
         case "b"
            -- wait until it is here, then step or jump on, and stand on it
            if word 6 of pLine is an integer then put prMoverNear(pLine, tX, tY, tZ) into tMover
            put b3kPosition(tMover) into tM
            put sqrt((item 1 of tM - item 1 of tP) ^ 2 + (item 3 of tM - item 3 of tP) ^ 2) into tD
            if tD < 0.5 and tGround and item 2 of tP > item 2 of tM then
               -- 4.1: how long the player stood where it is boarded
               if gPrDeaths is not empty and tWaited > 1200 and oiRideHomes(tMover) then put pLine & ": " & round(tWaited / 60) & " s; " after sWaits
               return "ok"
            end if
            if tDx * tDx + tDz * tDz < 16 then add 1 to tWaited
            if tD < 1.7 and item 2 of tP > item 2 of tM + 0.5 then
               prSteer item 1 of tM, tY, item 3 of tM, "ride"
            else
               -- only when it has just come in: seen away, then here. (A
               -- ship that waits for whoever comes is here, and stays)
               if oiMoverWaits(tMover) then
                  put false into sAway
                  put sFrames into sCameAt
               else if sqrt((item 1 of tM - tX) ^ 2 + (item 2 of tM - tY) ^ 2 + (item 3 of tM - tZ) ^ 2) < 0.6 then
                  if sAway is true then
                     put false into sAway
                     put sFrames into sCameAt
                  end if
               else
                  put true into sAway
               end if
               if sAway is false and (sFrames - sCameAt < 40 or not tGround) then
                  prSteer item 1 of tM, tY, item 3 of tM, empty
               else if tDx * tDx + tDz * tDz > 0.09 then
                  -- wait looking where it comes in, so the camera is round
                  -- already when it does: a wheel's seat rests only a
                  -- moment, and the keys walk only once the camera is round
                  prHold empty, tDx / sqrt(tDx * tDx + tDz * tDz), tDz / sqrt(tDx * tDx + tDz * tDz), false
               else
                  prStand
               end if
            end if
            next repeat
         case "r"
            if word 6 of pLine is an integer then put prMoverNear(pLine, item 1 of tP, item 2 of tP - 0.8, item 3 of tP) into tMover
            put b3kPosition(tMover) into tM
            put sqrt((item 1 of tM - tX) ^ 2 + (item 2 of tM - tY) ^ 2 + (item 3 of tM - tZ) ^ 2) into tD
            if tD < 0.45 and tGround then return "ok"
            -- 4.1: half way there, once, the player dies
            if gPrDeaths is not empty and sDiedAt[pLine] is not true then
               if tRide0 is empty then put tD into tRide0
               if tRide0 > 8 and tD < tRide0 / 2 then
                  put true into sDiedAt[pLine]
                  prDie "half way along " & pLine
                  -- what is boarded is where it is boarded again, at once
                  if oiRideHomes(tMover) then
                     prFrames 30
                     prCheck "after a death on it, what was ridden to " & word 2 to 4 of pLine & " waits where it is boarded", oiMoverWaits(tMover), \
                           b3kPosition(tMover)
                  end if
                  next repeat
               end if
            end if
            prSteer item 1 of tM, item 2 of tM, item 3 of tM, "ride"
            next repeat
         case "rj"
            -- 3.5: riding, a bar across the track is coming: when the
            -- cart is here it is time to jump, and Space is held so the
            -- jump is a whole one
            put b3kPosition(tMover) into tM
            if sqrt((item 1 of tM - tX) ^ 2 + (item 3 of tM - tZ) ^ 2) < 0.5 and tGround then
               put 24 into sHold
               return "ok"
            end if
            prSteer item 1 of tM, item 2 of tM, item 3 of tM, "ride"
            next repeat
         case "j"
            -- onto the spring, and thrown
            if item 2 of b3kVelocity(b3kPlayer()) > 6 then return "ok"
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "l"
            -- the run-up to a jump over spikes
            if tD < 0.5 and tGround then
               put 24 into sHold
               prSteer word 2 of pNext, word 3 of pNext, word 4 of pNext, "jump"
               return "ok"
            end if
            break
         case "q"
            -- (the fight's length is printed, every try of it added up: a
            -- player knocked out comes back to a boss as hurt as it was)
            if oiState("boss") is true then
               prInfo oiState("bossname") & " was beaten in " & round(sFight / 60) & " s of fighting; the test gives " & round(tMax / 60) & " s a try"
               return "ok"
            end if
            add 1 to sFight
            -- 4.1: seven seconds into the fight, once, the player dies
            if gPrDeaths is not empty and sDiedAt[pLine] is not true and tN > 420 and oiState("bossstate") is not "sleep" then
               put true into sDiedAt[pLine]
               prDie "in the fight"
               next repeat
            end if
            prBoss word 2 of pLine, word 4 of pLine
            next repeat
         case "m"
            -- a mirror, turned as often as the way says
            if tD < 0.5 and tGround then
               put word 5 of pLine into tM
               set the itemDelimiter to "-"
               put item 1 of tM into tGo
               put item 2 of tM into tM
               set the itemDelimiter to comma
               -- (4.1: until it stands as the way wants it, which is so
               -- many turns on from how it stood when first come to: who
               -- died after turning it finds it turned, and a second
               -- turning would put it wrong)
               if sMirrorWant[tGo] is empty then put (oiMirrorAt(tGo) + tM) mod 4 into sMirrorWant[tGo]
               repeat 4 times
                  if oiMirrorAt(tGo) is sMirrorWant[tGo] then exit repeat
                  prPressF
                  prFrames 20
               end repeat
               return "ok"
            end if
            break
         case "x"
            -- a portal: through, and out of the other
            if sLastX is not empty and (item 1 of tP - sLastX) ^ 2 + (item 3 of tP - sLastZ) ^ 2 > 9 then
               put empty into sLastX
               prFrames 10
               return "ok"
            end if
            put item 1 of tP into sLastX
            put item 3 of tP into sLastZ
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "n"
            -- a cannon: in, and wait to come down
            if oiFlying() then
               put true into sAway
               -- 4.1: in the air, once, the player dies
               if gPrDeaths is not empty and sDiedAt[pLine] is not true and not tGround and item 2 of tP - 0.8 > tY + 2.5 then
                  put true into sDiedAt[pLine]
                  prDie "in the air from " & pLine
                  next repeat
               end if
               prStand
               next repeat
            end if
            if sAway is true then
               if tGround then
                  put word 5 of pLine into tM
                  set the itemDelimiter to "_"
                  put sqrt((item 1 of tM - b3kX(b3kPlayer())) ^ 2 + (item 3 of tM - b3kZ(b3kPlayer())) ^ 2) into tD
                  set the itemDelimiter to comma
                  if tD < 3.5 then return "ok"
                  put false into sAway
               else
                  prStand
                  next repeat
               end if
            end if
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "u"
            -- a column of wind: up in its middle
            if item 2 of tP - 0.8 > tY + 0.15 then return "ok"
            prSteer tX, tY, tZ, "ride"
            next repeat
         case "t"
            -- a block on a beat: gone to as it comes
            if tD < 0.6 and tGround and abs(item 2 of tP - 0.8 - tY) < 0.7 then return "ok"
            if tGround and tD > 1.6 and sHold is 0 then
               if oiPhaseAt(word 5 of pLine) < 0 or oiPhaseAt(word 5 of pLine) > 450 then
                  prStand
                  next repeat
               end if
               put 24 into sHold
               prSteer tX, tY, tZ, "jump"
               next repeat
            end if
            prSteer tX, tY, tZ, empty
            next repeat
         case "p"
            -- a switch of the switch blocks: stepped on until the colour
            -- the way needs stands (already so after a fall, perhaps)
            if oiTogState() is word 5 of pLine then return "ok"
            -- 4.1: who stands on it already (sent back to it by a death,
            -- with nothing to fetch on the way) steps off toward where
            -- the way goes next, and on again: a switch is stepped ON
            if tOff > 0 then
               subtract 1 from tOff
               if word 2 of pNext is a number then
                  prSteer word 2 of pNext, tY, word 4 of pNext, "nojump"
               else
                  prSteer tX + 3, tY, tZ, "nojump"
               end if
               next repeat
            end if
            if tD < 0.35 and tGround then put 45 into tOff
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "i"
            -- a ring of red coins: through it, and its coins come out
            if item 1 of oiRingState() is not 0 or item 3 of oiRingState() >= word 5 of pLine then return "ok"
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "v"
            if oiSourceOn(word 5 of pLine) then return "ok"
            if tD < 0.5 then
               prPressF
               prFrames 20
            end if
            break
         case "a"
            put prArena(word 5 of pLine, tX, tZ) into tFoe
            if tFoe is empty then return "ok"
            prStomp tFoe
            if oiFoeAt(tFoe) is not empty then prSteer item 1 of oiFoeAt(tFoe), tY, item 3 of oiFoeAt(tFoe), "nojump"
            next repeat
         case "g"
            -- after a fall the crate may stand on the plate already
            if prPlateOn(word 5 of pLine) then return "ok"
            -- 4.2: or be in hand already, taken up on the way here from
            -- where a death left it (prFetch)
            if gPrDeaths is not empty and sDeaths > 0 and oiHeld() is not empty then return "ok"
            -- where it is now, if something has pushed it
            put prCrateNear(tX, tZ) into tFoe
            if tFoe is not empty then
               put item 1 of tFoe into tX
               put item 3 of tFoe into tZ
               put sqrt((tX - item 1 of tP) ^ 2 + (tZ - item 3 of tP) ^ 2) into tD
            else if gPrDeaths is not empty and sDeaths > 0 then
               -- 4.1: not where it stood: it lies where a death left it,
               -- further on, and is taken up there (prFetch)
               return "ok"
            end if
            -- walk at the crate until it is in reach, and pick it up
            if tD < 1.35 then
               b3kInputInject empty
               prFrames 10
               prPressF
               if oiHeld() is not empty then return "ok"
            end if
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "d"
            if oiHeld() is empty and prPlateOn(word 5 of pLine) then return "ok"
            -- 4.2: a plate that is held down already, seen from off it,
            -- wants nothing set down on it. What is in hand is another
            -- plate's crate, taken up where a death left it by the way to
            -- this one (Frostbite Peaks' two crates lie either side of one
            -- path), and it is carried on: set down here it stood on the
            -- first crate, and its own plate was never held down
            if gPrDeaths is not empty and sDeaths > 0 and tD > 1.7 and prPlateOn(word 5 of pLine) then return "ok"
            -- 4.1: set down here before a death, and here still
            if oiHeld() is empty and gPrDeaths is not empty and sDeaths > 0 then
               put prCrateNear(tX, tZ) into tFoe
               if tFoe is not empty then
                  if (item 1 of tFoe - tX) ^ 2 + (item 3 of tFoe - tZ) ^ 2 < 4 then return "ok"
               end if
            end if
            if tD < 0.3 then
               b3kInputInject empty
               prFrames 12
               prPressF
               prFrames 60
               return "ok"
            end if
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "z"
            -- 3.1's dominoes: walked into from behind until the first goes
            -- over, then watched until the line is down where it is for
            if item 3 of oiDominoState(word 5 of pLine) is true then return "ok"
            if item 2 of oiDominoState(word 5 of pLine) > 0 then
               prStand
               next repeat
            end if
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "e"
            -- a domino out of its line, carried here and put down by its
            -- outline: it stands in its place
            if oiDominoGapFilled(word 5 of pLine) then return "ok"
            if tD < 0.3 and oiHeld() is not empty then
               b3kInputInject empty
               prFrames 12
               prPressF
               prFrames 30
               if oiDominoGapFilled(word 5 of pLine) then return "ok"
            end if
            prSteer tX, tY, tZ, "nojump"
            next repeat
         case "o"
            if tD < 0.6 then
               if prGateOpen(word 5 of pLine) then
                  b3kInputInject empty
                  prFrames 90
                  return "ok"
               end if
               prStand
               next repeat
            end if
            break
         case "k"
            if tD < 0.6 and tGround then return "ok"
            break
         case "bell"
            -- 3.4: a railway's bell: stand by it until it is quiet, and
            -- only then go on over (or along) the line
            -- ("4-3": two bells, both quiet)
            if tD < 0.5 and tGround then
               put word 5 of pLine into tM
               set the itemDelimiter to "-"
               put (oiBellOn(item 1 of tM) or (item 2 of tM is not empty and oiBellOn(item 2 of tM))) into tGo
               set the itemDelimiter to comma
               if not tGo then return "ok"
               prStand
               next repeat
            end if
            break
         case "h"
            -- into the gate home
            if tD < 0.4 then
               prStand
               next repeat
            end if
            break
         case "c"
            if tD < 0.5 and abs(item 2 of tP - 0.8 - tY) < 0.8 then return "ok"
            break
         default
            if tD < 0.55 and tGround and abs(item 2 of tP - 0.8 - tY) < 0.7 then return "ok"
            -- (4.1: or on a crate that a death left lying on the place)
            if gPrDeaths is not empty and tD < 0.55 and tGround and item 2 of tP - 0.8 - tY > 0 and item 2 of tP - 0.8 - tY < 1.6 then
               if prCrateNear(item 1 of tP, item 3 of tP) is not empty then
                  if (item 1 of prCrateNear(item 1 of tP, item 3 of tP) - item 1 of tP) ^ 2 + (item 3 of prCrateNear(item 1 of tP, item 3 of tP) - item 3 of tP) ^ 2 < 1.5 then return "ok"
               end if
            end if
      end switch
      -- a foe that can be jumped on, close ahead, is
      put prFoeNear(tP, tDx, tDz, tD) into tFoe
      if tFoe is not empty then
         prStomp tFoe
         next repeat
      end if
      if prSawAhead(tP, tDx, tDz, tD) then
         prStand
         next repeat
      end if
      -- a plank that has given way is waited for, from where it is safe
      if tGround and (tKind is "w" or tKind is "c") and tD < 9 and tD > 0.6 then
         if not prGroundAt(tX, tY + 0.6, tZ, 1.4) and prOnSolid() then
            prStand
            next repeat
         end if
      end if
      prSteer tX, tY, tZ, empty
   end repeat
   prInfo "gave up on " & pLine & " at " & tP
   if gPrTrace is true then prInfo "nearest crate " & prCrateNear(item 1 of tP, item 3 of tP) & "; held " & oiHeld()
   -- a line of dominoes that stopped: where each stands, to see where
   if tKind is "z" then prInfo "line " & word 5 of pLine & " (up,down,done) " & oiDominoState(word 5 of pLine) & ": " & prDominoes(word 5 of pLine)
   -- a gate that never opened: which of the world's openers are on, and
   -- how its mirrors stand (3.2's gates want several things at once)
   if tKind is "o" then prInfo "gate " & word 5 of pLine & " shut: openers on " & prSources() & "; mirrors " & prMirrors() & "; blocks " & oiTogState()
   return "lost"
end prTo

function prSources
   local tI, tOut
   repeat with tI = 1 to oiState("sources")
      put tI & ":" & oiSourceOn(tI) & " " after tOut
   end repeat
   return tOut
end prSources

function prMirrors
   local tI, tOut
   repeat with tI = 1 to oiState("mirrors")
      put tI & ":" & oiMirrorAt(tI) & " " after tOut
   end repeat
   return tOut
end prMirrors

-- a line's dominoes as "x z upright", in their order
function prDominoes pLine
   local tThing, tOut
   repeat for each line tThing in oiDominoThings(pLine)
      if not b3kIsThing(tThing) then next repeat
      put format("%.1f %.1f %.2f; ", b3kX(tThing), b3kZ(tThing), oiUpright(tThing)) after tOut
   end repeat
   return tOut
end prDominoes

command prStand
   b3kInputInject empty
   prFrames 1
end prStand

-- F, as the engine sends it (the game answers it only while it runs)
command prPressF
   b3kInputInject empty
   prFrames 2
   b3kResume
   dispatch "keyDown" to stack "OrbIsland" with "f"
   b3kPause
end prPressF

-- how far the camera would have to turn to look along pFx,pFz: degrees,
-- above 0 to the left
function prOff pFx, pFz
   local tOff
   put atan2(0 - pFx, 0 - pFz) * 180 / pi - b3kCamYaw() into tOff
   return ((tOff mod 360) + 540) mod 360 - 180
end prOff

-- of the eight ways the walking keys give, how far the nearest to pOff is
-- from it, degrees
function prSlip pOff
   return pOff - 45 * round(pOff / 45)
end prSlip

-- one frame with keys held: pWay "w" to go along pFx,pFz, "s" to go the
-- other way, empty to stay; pSpace holds the jump. The walking keys are the
-- pair nearest to that way as the camera sees it, and Q or E is held until
-- the camera looks along it (not with pStill: the camera is left alone).
command prHold pWay, pFx, pFz, pSpace, pStill
   local tKeys, tOff
   put empty into tKeys
   if pFx is not 0 or pFz is not 0 then
      put prOff(pFx, pFz) into tOff
      if tOff > 1.5 and pStill is not true then put "q," into tKeys
      if tOff < -1.5 and pStill is not true then put "e," into tKeys
      if pWay is not empty then
         put round(tOff / 45) into tOff
         if pWay is "s" then add 4 to tOff
         set the itemDelimiter to ";"
         put item (((tOff mod 8) + 8) mod 8) + 1 of "w;w,a;a;s,a;s;s,d;d;w,d" & comma after tKeys
         set the itemDelimiter to comma
      end if
   end if
   if pSpace is true then put "space," after tKeys
   delete the last char of tKeys
   b3kInputInject tKeys
   prFrames 1
end prHold

command prFrames pN
   repeat pN times
      b3kStepOnce
      add 1 to sFrames
      add 1 to sSteps
   end repeat
end prFrames

-- one frame of going to a place: the camera turned toward it, the walking
-- keys held, Space when the ground ahead ends or steps up. pHow: "nojump", "jump", "ride".
command prSteer pX, pY, pZ, pHow
   local tP, tDx, tDz, tD, tWay, tV, tSpeed, tFeet, tFx, tFz, tAhead, tGround, tJump, tTo, tT, tOver, tTrue, tStill
   set the itemDelimiter to comma
   put b3kPosition(b3kPlayer()) into tP
   put b3kVelocity(b3kPlayer()) into tV
   put pX - item 1 of tP into tDx
   put pZ - item 3 of tP into tDz
   put sqrt(tDx * tDx + tDz * tDz) into tD
   put item 2 of tP - 0.8 into tFeet
   put b3kPlayerOnGround() into tGround
   put empty into tWay
   if tD > 0.02 then
      put tDx / tD into tFx
      put tDz / tD into tFz
   else
      put 0 into tFx
      put 0 into tFz
   end if
   put item 1 of tV * tFx + item 3 of tV * tFz into tSpeed
   if pHow is "ride" then
      -- keep to the middle of what carries (and jump on it where the way
      -- said to: an "rj" place leaves Space to be held)
      if tD > 0.35 then put "w" into tWay
      prHold tWay, tFx, tFz, (sHold > 0)
      if sHold > 0 then subtract 1 from sHold
      exit prSteer
   end if
   if tGround then
      if tD > 0.12 + max(0, tSpeed) * max(0, tSpeed) / 88 then put "w" into tWay
      put false into tJump
      if pHow is "jump" then put true into tJump
      if pHow is empty and tD > 0.4 then
         -- a step up ahead, or a wall lower than a jump
         put b3kRayHit(item 1 of tP, tFeet + 0.25, item 3 of tP, 1.1 * tFx, 0, 1.1 * tFz) into tAhead
         if tAhead is not empty and b3kKind(tAhead) is not "sensor" and b3kType(tAhead) is not "dynamic" and tD > 0.9 then put true into tJump
         -- no ground a stride ahead, and the place is beyond it
         put 0.35 + max(0, tSpeed) * 0.07 into tTo
         if tD > tTo and not prGroundAt(item 1 of tP + tTo * tFx, tFeet + 0.3, item 3 of tP + tTo * tFz, 1.1) then put true into tJump
      end if
      -- a step or a jump only once the keys point the right way: until the
      -- camera has come round, stand
      put (abs(prSlip(prOff(tFx, tFz))) < 8) into tTrue
      if tD < 1 then put (abs(prSlip(prOff(tFx, tFz))) < 16) into tTrue
      if tJump and tTrue and sHold is 0 then
         put 26 into sHold
      end if
      if not tTrue and sHold is 0 then
         put empty into tWay
      end if
   else
      -- in the air: make for the place, and arrive there slowly
      put true into tOver
      if pY > tFeet + 0.25 and pY - tFeet < 12 then
         -- under its top still: do not push against its side from below
         if tD < 2.6 and pY - tFeet > 1.2 then put false into tOver
      end if
      if tOver then
         if tD > 0.25 then
            put sqrt(2 * 26 * max(0, tD - 0.1)) into tT
            if tSpeed < tT then
               put "w" into tWay
            else if tSpeed > tT + 1.2 then
               put "s" into tWay
            end if
         end if
      end if
      -- pushed past it, or a spring's throw: hold still
      if tSpeed > 0.5 and not tOver then put "s" into tWay
   end if
   -- no nearer for a second and a half: something is in the way, so jump
   -- and go round it, first on one side, then the other
   if sStuckX is empty then
      put item 1 of tP into sStuckX
      put item 3 of tP into sStuckZ
      put sFrames into sStuckAt
   end if
   if sFrames - sStuckAt > 90 then
      if (item 1 of tP - sStuckX) ^ 2 + (item 3 of tP - sStuckZ) ^ 2 < 0.35 and tD > 0.8 then
         add 1 to sStuckN
         if sStuckN mod 2 is 1 then
            b3kInputInject "w,d,space"
         else
            b3kInputInject "w,a,space"
         end if
         prFrames 22 + 6 * min(6, sStuckN)
      end if
      put b3kX(b3kPlayer()) into sStuckX
      put b3kZ(b3kPlayer()) into sStuckZ
      put sFrames into sStuckAt
   end if
   -- (3.5) coming down on the place, the camera is left as it is: the way
   -- to a place half a metre off swings right round as it is passed, and a
   -- camera turned after it looked sideways at the landing. The player
   -- then stood a quarter of a second and more bringing it back before it
   -- could walk on, which a floor that crumbles does not wait for: it fell
   -- from the fun house's about one time in three, and from isle 1's
   put (not tGround and tD < 0.7) into tStill
   if sHold > 0 then
      subtract 1 from sHold
      prHold tWay, tFx, tFz, true, tStill
   else
      prHold tWay, tFx, tFz, false, tStill
   end if
end prSteer

-- true when what the player stands on does not give way
function prOnSolid
   local tHit
   put b3kRayHit(b3kX(b3kPlayer()), b3kY(b3kPlayer()) - 0.5, b3kZ(b3kPlayer()), 0, -1, 0) into tHit
   if tHit is empty then return false
   return not (b3kNameOf(tHit) begins with "crumble")
end prOnSolid

-- ground at most pDown under a point (a sensor is no ground)
function prGroundAt pX, pY, pZ, pDown
   local tHit, tN
   put 0 into tN
   put b3kRayHit(pX, pY, pZ, 0, 0 - pDown, 0) into tHit
   repeat while tHit is not empty and tN < 3 and b3kKind(tHit) is "sensor"
      add 1 to tN
      put b3kRayHit(pX, item 2 of b3kHitPoint() - 0.02, pZ, 0, 0 - pDown, 0) into tHit
   end repeat
   return tHit is not empty and b3kKind(tHit) is not "sensor"
end prGroundAt

-- the nearest foe that can be jumped on, within three metres and not far
-- off the way: its number
function prFoeNear pP, pDx, pDz, pD
   local tI, tF, tBest, tNear, tDx, tDz, tD
   put 3.4 into tNear
   put empty into tBest
   repeat for each line tI in oiFoes()
      put oiFoeAt(tI) into tF
      if item 5 of tF is "hard" or item 5 of tF is "boss" then next repeat
      if abs(item 2 of tF - item 2 of pP + 0.8) > 1.6 then next repeat
      put item 1 of tF - item 1 of pP into tDx
      put item 3 of tF - item 3 of pP into tDz
      put sqrt(tDx * tDx + tDz * tDz) into tD
      if tD < tNear then
         put tD into tNear
         put tI into tBest
      end if
   end repeat
   return tBest
end prFoeNear

-- jump at a foe and come down on it
command prStomp pFoe
   local tN, tF, tFalls
   put oiState("falls") into tFalls
   repeat with tN = 1 to 90
      put oiFoeAt(pFoe) into tF
      if tF is empty or oiState("falls") > tFalls then exit repeat
      prAtFoe tF
      if tN > 20 and b3kPlayerOnGround() and sHold is 0 then
         if (item 1 of tF - b3kX(b3kPlayer())) ^ 2 + (item 3 of tF - b3kZ(b3kPlayer())) ^ 2 > 25 then exit repeat
      end if
   end repeat
end prStomp

-- a frame of it: on the ground, jump when it is near; in the air, over it
command prAtFoe pF
   local tP, tDx, tDz, tD, tWay, tV, tSpeed, tFx, tFz, tWant
   put b3kPosition(b3kPlayer()) into tP
   put b3kVelocity(b3kPlayer()) into tV
   put item 1 of pF - item 1 of tP into tDx
   put item 3 of pF - item 3 of tP into tDz
   put max(0.001, sqrt(tDx * tDx + tDz * tDz)) into tD
   put tDx / tD into tFx
   put tDz / tD into tFz
   put item 1 of tV * tFx + item 3 of tV * tFz into tSpeed
   put empty into tWay
   if b3kPlayerOnGround() then
      if tD < 1.2 then
         -- too near to jump on: back off
         put "s" into tWay
      else if tD < 3.2 then
         put 26 into sHold
         put "w" into tWay
      else
         put "w" into tWay
      end if
      -- never over an edge for it
      if tWay is "w" and sHold is 0 then
         if not prGroundAt(item 1 of tP + 0.8 * tFx, item 2 of tP - 0.5, item 3 of tP + 0.8 * tFz, 1.2) then put empty into tWay
      end if
      if tWay is "s" then
         if not prGroundAt(item 1 of tP - 0.8 * tFx, item 2 of tP - 0.5, item 3 of tP - 0.8 * tFz, 1.2) then put empty into tWay
      end if
   else
      put sqrt(2 * 24 * max(0, tD - 0.05)) into tWant
      if tSpeed < tWant then
         put "w" into tWay
      else if tSpeed > tWant + 1 then
         put "s" into tWay
      end if
   end if
   if sHold > 0 then
      subtract 1 from sHold
      prHold tWay, tFx, tFz, true
   else
      prHold tWay, tFx, tFz, false
   end if
end prAtFoe

-- where the heavy crate nearest a place is, within eight metres of it
function prCrateNear pX, pZ
   local tThing, tP, tD, tNear, tBest
   put 64 into tNear
   -- (4.1: what the game itself lists as there to carry. Until then
   -- this went by the names "heavy crate" and "loose domino", which only
   -- the last made of each has: the Kit keeps a name for one thing)
   repeat for each line tThing in oiCrates()
      if not b3kIsThing(tThing) then next repeat
      put b3kPosition(tThing) into tP
      put (item 1 of tP - pX) ^ 2 + (item 3 of tP - pZ) ^ 2 into tD
      if tD < tNear then
         put tD into tNear
         put tP into tBest
      end if
   end repeat
   return tBest
end prCrateNear

-- a plate of the island (no number) or a numbered source
function prPlateOn pN
   if pN is empty then return oiPlateIsDown()
   return oiSourceOn(pN)
end prPlateOn

function prGateOpen pChan
   if pChan is empty then return oiPlateIsDown()
   return oiChannel(pChan)
end prGateOpen

-- the nearest foe of an arena, "first-last"
function prArena pRange
   local tI, tF, tD, tNear, tBest
   put 1e9 into tNear
   put empty into tBest
   set the itemDelimiter to "-"
   put item 2 of pRange into tF
   put item 1 of pRange into tI
   set the itemDelimiter to comma
   repeat with tI = tI to tF
      if oiFoeAt(tI) is empty then next repeat
      put (item 1 of oiFoeAt(tI) - b3kX(b3kPlayer())) ^ 2 + (item 3 of oiFoeAt(tI) - b3kZ(b3kPlayer())) ^ 2 into tD
      if tD < tNear then
         put tD into tNear
         put tI into tBest
      end if
   end repeat
   return tBest
end prArena

-- a frame of the fight: dizzy, it is jumped on; else the player keeps off,
-- goes aside of a charge and from under a leap and the bombs' marks, and
-- jumps the ring
command prBoss pX, pZ
   local tB, tH, tR, tDx, tDz, tD, tFx, tFz, tSx, tSz, tOut, tS
   set the itemDelimiter to comma
   put oiState("bossat") into tB
   put oiState("bosshome") into tH
   put oiState("bossstate") into tS
   if tB is empty or tS is "sleep" then
      prSteer item 1 of tH, item 2 of tH, item 3 of tH, "nojump"
      exit prBoss
   end if
   if tS is "dizzy" and sHold is 0 or tS is "dizzy" and not b3kPlayerOnGround() then
      prAtFoe tB
      exit prBoss
   end if
   put b3kX(b3kPlayer()) - item 1 of tB into tDx
   put b3kZ(b3kPlayer()) - item 3 of tB into tDz
   put max(0.01, sqrt(tDx * tDx + tDz * tDz)) into tD
   -- the ring: jump as it comes
   put oiState("ring") into tR
   if item 1 of tR is a number then
      put sqrt((b3kX(b3kPlayer()) - item 2 of tR) ^ 2 + (b3kZ(b3kPlayer()) - item 3 of tR) ^ 2) - item 1 of tR into tOut
      if tOut > 0 and tOut < 1.7 and b3kPlayerOnGround() then put 26 into sHold
   end if
   -- away from it and round it, and in from the edge
   put tDx / tD into tFx
   put tDz / tD into tFz
   put 0 - tFz into tSx
   put tFx into tSz
   if tS is "charge" or tS is "tell" or tS is "storm" then
      put tSx into tFx
      put tSz into tFz
   else if tD > 6 then
      put 0.8 * tSx into tFx
      put 0.8 * tSz into tFz
   end if
   put b3kX(b3kPlayer()) - item 1 of tH into tDx
   put b3kZ(b3kPlayer()) - item 3 of tH into tDz
   put sqrt(tDx * tDx + tDz * tDz) into tOut
   if tOut > item 4 of tH - 3 then
      subtract 1.6 * tDx / tOut from tFx
      subtract 1.6 * tDz / tOut from tFz
   end if
   put max(0.01, sqrt(tFx * tFx + tFz * tFz)) into tOut
   divide tFx by tOut
   divide tFz by tOut
   if sHold > 0 then
      subtract 1 from sHold
      prHold "w", tFx, tFz, true
   else
      prHold "w", tFx, tFz, false
   end if
end prBoss

-- a saw, a ball or a car crossing a little ahead: wait for it to go by
function prSawAhead pP, pDx, pDz, pD
   local tI, tF, tAx, tAz, tNear, tAway
   if not b3kPlayerOnGround() or pD < 0.3 then return false
   repeat for each line tI in oiFoes()
      put oiFoeAt(tI) into tF
      if item 5 of tF is not "hard" then next repeat
      if abs(item 2 of tF - item 2 of pP) > 2.4 then next repeat
      put item 1 of tF - item 1 of pP into tAx
      put item 3 of tF - item 3 of pP into tAz
      put sqrt(tAx * tAx + tAz * tAz) into tAway
      if tAway > 6.5 then next repeat
      put prSawLine(tI, pP, pDx / pD, pDz / pD) into tNear
      if tNear is empty then next repeat
      -- metres ahead the foe's line crosses the way, and how far from the
      -- crossing it is: stop short of it until it has gone by and away
      if item 1 of tNear > 1.0 and item 1 of tNear < 2.6 and item 2 of tNear < 2.2 then return true
   end repeat
   return false
end prSawAhead

-- "how far ahead the line of foe pFoe crosses the way,how far off the foe is
-- from there"
function prSawLine pFoe, pP, pFx, pFz
   local tF, tG, tAx, tAz, tD, tAhead, tSide
   put oiFoeAt(pFoe) into tF
   put item 1 of tF - item 1 of pP into tAx
   put item 3 of tF - item 3 of pP into tAz
   put tAx * pFx + tAz * pFz into tAhead
   put abs(tAx * pFz - tAz * pFx) into tSide
   return tAhead & comma & tSide
end prSawLine
