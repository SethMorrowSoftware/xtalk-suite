-- engine-platformer-probe.livecodescript - the checks of tests/engine-platformer.lc.
--
-- APPENDED to the game's own script by engine-platformer.lc, not a stack of
-- its own: the game keeps its state in script locals (gLevel, gCoins, ...),
-- which only a handler of the same script can read. Nothing in the game is
-- changed for it; every name here begins "pr" so none can meet one of the
-- game's or the Kit's.
--
-- The game runs on its own clock (the milliseconds), so it is played in REAL
-- time: the probe waits with messages and the Kit's own loop steps the world.

global gPrOut, gPrPassed, gPrFailed, gPrLevels, gPrDeaths, gPrTrace, gPrPad, gPrKeys

local sPrDied, sPrLevelDeaths, sPrKeysMissed, sPrKeysMade

command prCheck pName, pOk, pDetail
   if pOk is true then
      add 1 to gPrPassed
      if gPrTrace is true then
         put "PASS " & pName & return after gPrOut
      end if
   else
      add 1 to gPrFailed
      put "FAIL " & pName & " - " & pDetail & return after gPrOut
      put "::error title=Platformer engine test::" & pName & " - " & pDetail & return after gPrOut
   end if
end prCheck

command prInfo pText
   put "INFO " & pText & return after gPrOut
end prInfo

-- frames of real time, the loop stepping meanwhile
command prFrames pN
   wait (pN * 16) milliseconds with messages
end prFrames

-- wait at most pN frames for pCond (an expression in this script's terms)
function prUntil pCond, pN
   local tI
   repeat with tI = 0 to pN
      if value(pCond) is true then return true
      wait 16 milliseconds with messages
   end repeat
   return false
end prUntil

-- what stands near the hero: every foe of the slime family within 240px,
-- with its kind, for a failure's detail
function prNear
   local tI, tAt, tOut, tHX
   set the itemDelimiter to comma
   put item 1 of b2kPosition(gHero) into tHX
   repeat with tI = 1 to gSlimeN
      if gSlimeB[tI] is empty then next repeat
      put b2kPosition(gSlimeB[tI]) into tAt
      if tAt is empty then next repeat
      if abs(item 1 of tAt - tHX) < 240 then put " / foe " & tI && gSlimeKind[tI] && "at" && round(item 1 of tAt) & "," & round(item 2 of tAt) after tOut
   end repeat
   repeat with tI = 1 to gBoulderN
      if gBoulderB[tI] is empty then next repeat
      put b2kPosition(gBoulderB[tI]) into tAt
      if abs(item 1 of tAt - tHX) < 240 then put " / boulder " & tI && "at" && round(item 1 of tAt) & "," & round(item 2 of tAt) after tOut
   end repeat
   return tOut
end prNear

function prHeroAt
   return b2kPosition(gHero)
end prHeroAt

function prWhere
   local tOut
   put "the hero at " & b2kPosition(gHero) && b2kPlayerState() into tOut
   if gHurtLock is true then put " respawning" after tOut
   if b2kPlayerHurtIs() then put " hurt" after tOut
   return tOut
end prWhere

command prTeleport pX, pY
   b2kMoveTo gHero, pX, pY
   b2kSetVelocity gHero, 0, 0
end prTeleport

-- out of any respawn, knockback and mercy window before the next move
command prSettle
   get prUntil("gHurtLock is not true and not b2kPlayerHurtIs()", 400)
end prSettle

-- every live control of the card whose custom property pProp is true
function prFlagged pProp
   local tI, tOut, tC
   repeat with tI = 1 to the number of controls of this card
      put the long id of control tI of this card into tC
      if the pProp of tC is true then put tC & return after tOut
   end repeat
   return tOut
end prFlagged

-- the hero falls to his death from where he stands: past the kill plane, as
-- a missed jump over a pit ends. He must come back at the last checkpoint he
-- touched, stand there, be hurt by nothing for two seconds, and still hold
-- every key and coin he had.
command prDie pWhy
   local tKeys, tCoins, tFalls, tOuches, tX, tY, tAt, tPath
   if gPrDeaths is not true then exit prDie
   prSettle
   put gKeysHeld into tKeys
   put gCoins into tCoins
   put gFalls into tFalls
   put gRespawnX into tX
   put gRespawnY into tY
   put prHeroAt() into tAt
   set the itemDelimiter to comma
   prTeleport item 1 of tAt, gKillPlaneY + 40
   prCheck "L" & gLevel & ": a fall " & pWhy & " is a death", prUntil("gHurtLock is true", 30), prWhere()
   prCheck "L" & gLevel & ": the death " & pWhy & " respawns", prUntil("gHurtLock is not true", 200), prWhere()
   add 1 to sPrLevelDeaths
   get prUntil("b2kPlayerOnGround()", 90)
   put gOuches into tOuches
   put empty into tPath
   repeat 12 times
      prFrames 10
      put round(item 1 of b2kPosition(gHero)) & "/" & b2kPlayerState() & "/" & round(item 1 of b2kVelocity(gHero)) & "/" & b2kKeysHeld() & " " after tPath
   end repeat
   put prHeroAt() into tAt
   prCheck "L" & gLevel & ": after the death " & pWhy & " the hero stands near the checkpoint (" & tX & "," & tY & ")", \
         abs(item 1 of tAt - tX) < 96 and b2kPlayerOnGround() and gHurtLock is not true, prWhere()
   prCheck "L" & gLevel & ": nothing hurts the hero where he respawns " & pWhy, gOuches is tOuches and gFalls is tFalls + 1, \
         "hits " & tOuches & " -> " & gOuches & ", falls " & tFalls & " -> " & gFalls & ", " & prWhere() & prNear() & " / walked " & tPath
   prCheck "L" & gLevel & ": the death " & pWhy & " keeps the keys and the coins", gKeysHeld is tKeys and gCoins is tCoins, \
         "keys [" & tKeys & "] -> [" & gKeysHeld & "], coins " & tCoins & " -> " & gCoins
end prDie

-- stand on pickup pC until pDone, then die there (deaths mode)
command prTake pC, pWhat, pDone
   local tAt
   set the itemDelimiter to comma
   put b2kPosition(pC) into tAt
   if gPrKeys is true then
      get prKeysReach(round(item 1 of tAt), round(item 2 of tAt), pDone)
      if it is empty then
         add 1 to sPrKeysMade
      else
         put "L" & gLevel & " " & pWhat & " at " & round(item 1 of tAt) & "," & round(item 2 of tAt) & " (" & it & ")" & return after sPrKeysMissed
      end if
   end if
   prSettle
   if value(pDone) is not true then prTeleport item 1 of tAt, item 2 of tAt
   prCheck "L" & gLevel & ": the " & pWhat & " at " & tAt & " is taken", prUntil(pDone, 60), prWhere()
   prDie "after the " & pWhat & " at " & tAt
end prTake

command prRunAll
   local tN
   put empty into gPrOut
   put 0 into gPrPassed
   put 0 into gPrFailed
   set the randomSeed to 20261207
   if gPrLevels is empty then put "1,2,3,4,5,6,7,8,9,10" into gPrLevels
   prCheck "the game opens at its title", gAtTitle is true, gAtTitle
   if gPrPad is true then
      prPad
      exit prRunAll
   end if
   if item 1 of gPrLevels is 1 then
      dispatch "rawKeyDown" to this card with 32
   else
      pfJumpToLevel item 1 of gPrLevels
   end if
   repeat for each item tN in gPrLevels
      if gLevel is not tN then pfJumpToLevel tN
      if gPrKeys is true and tN >= 8 then
         prSolve tN   -- a puzzle level: the whole walkthrough, with keys alone
      else
         prLevel tN
      end if
   end repeat
   b2kInputInjectOff
end prRunAll

command prLevel pN
   local tGoal, tAt, tC, tI, tWord, tX, tTries, tT0
   put the milliseconds into tT0
   put 0 into sPrLevelDeaths
   put 0 into sPrKeysMade
   put empty into sPrKeysMissed
   prCheck "L" & pN & " builds", gLevel is pN and gHero is not empty, gLevel
   prCheck "L" & pN & ": the reveal ends", prUntil("gIntroPan is 0 and not the visible of graphic " & quote & "pfCardShade" & quote, 400), gIntroPan
   prCheck "L" & pN & " has coins", gCoinsTotal > 0, gCoinsTotal
   put prFlagged("uPfGoalFlag") into tGoal
   prCheck "L" & pN & " has one goal flag", the number of lines of tGoal is 1, the number of lines of tGoal
   put line 1 of tGoal into tGoal
   -- the flag first: short of the coins it refuses, and says so
   set the itemDelimiter to comma
   put b2kPosition(tGoal) into tAt
   prTeleport item 1 of tAt, item 2 of tAt
   prFrames 20
   prCheck "L" & pN & ": the flag refuses with " & gCoins & " of " & gCoinsTotal & " coins", gWinLock is not true and gFlagHint is true, gWinLock && gFlagHint
   prSettle
   -- a death at the very start
   prDie "at the start"
   if gPrKeys is true then prAct pN
   repeat for each line tC in prFlagged("uPfKeyFlag")
      put the uPfKeyWord of tC into tWord
      if tWord is empty then put "yellow" into tWord
      prTake tC, tWord & " key", "(" & quote & tWord & quote & " is among the items of gKeysHeld)"
   end repeat
   repeat with tI = 1 to gDoorN
      if gDoorOpen[tI] is true then next repeat
      prSettle
      prTeleport gDoorX[tI] - 60, 500
      prCheck "L" & pN & ": the " & gDoorWord[tI] & " door opens", prUntil("gDoorOpen[" & tI & "] is true", 60), prWhere()
      prDie "at the " & gDoorWord[tI] & " door"
      prCheck "L" & pN & ": the " & gDoorWord[tI] & " door stays open after a death", gDoorOpen[tI] is true, gDoorOpen[tI]
   end repeat
   repeat with tI = 1 to gSwN
      if gSwOpen[tI] is true then next repeat
      prSettle
      prTeleport gSwX[tI], 436
      prCheck "L" & pN & ": the switch at x " & gSwX[tI] & " is pressed", prUntil("gSwOpen[" & tI & "] is true", 60), prWhere()
      prDie "at the switch at x " & gSwX[tI]
      prCheck "L" & pN & ": the switch at x " & gSwX[tI] & " stays pressed after a death", gSwOpen[tI] is true, gSwOpen[tI]
   end repeat
   repeat for each line tC in prFlagged("uPfCoinFlag")
      if there is not a tC then next repeat
      prTake tC, "coin", "there is not a " & tC
   end repeat
   repeat for each line tC in prFlagged("uPfGemFlag")
      if there is not a tC then next repeat
      prTake tC, "gem", "there is not a " & tC
   end repeat
   repeat for each line tC in prFlagged("uPfStarFlag")
      if there is not a tC then next repeat
      prTake tC, "star", "there is not a " & tC
   end repeat
   repeat for each line tC in prFlagged("uPfCheckFlag")
      prTake tC, "checkpoint", "the uPfCheckDone of " & tC & " is true"
   end repeat
   repeat with tI = 1 to gBonkN
      if gBonkUsed[tI] is true or gBonkHost[tI] is empty then next repeat
      put false into tX
      repeat with tTries = 1 to 3
         prSettle
         prTeleport gBonkX[tI], 520
         get prUntil("b2kPlayerOnGround()", 90)
         prSettle
         b2kInputInject "space"
         get prUntil("gBonkUsed[" & tI & "] is true", 40)
         b2kInputInject empty
         prFrames 2
         if gBonkUsed[tI] is true then
            put true into tX
            exit repeat
         end if
      end repeat
      prCheck "L" & pN & ": the " & gBonkKind[tI] & " at x " & gBonkX[tI] & " is bonked", tX, prWhere()
   end repeat
   b2kInputInjectOff
   prCheck "L" & pN & ": every coin is taken (" & gCoins & " of " & gCoinsTotal & ")", gCoins is gCoinsTotal, gCoins && gCoinsTotal
   prDie "with every coin"
   put b2kPosition(tGoal) into tAt
   prSettle
   prTeleport item 1 of tAt, item 2 of tAt
   if pN is 10 then
      prCheck "L10: the flag wins the run", prUntil("gWon is true", 60), prWhere()
      prFrames 60
      prCheck "L10: the win screen shows", the visible of field "pfWinText", the visible of field "pfWinText"
      prInfo "win screen: " & field "pfWinText"
   else
      prCheck "L" & pN & ": the flag clears the level", prUntil("gWinLock is true", 60), prWhere()
      prCheck "L" & pN & ": the next level builds", prUntil("gLevel is " & (pN + 1) & " and gBuilding is not true and gHero is not empty", 300), gLevel
   end if
   if gPrKeys is true then
      prInfo "L" & pN & ": the keys player reached " & sPrKeysMade & " things"
      prCheck "L" & pN & ": the keys player reached every coin, gem, star, key and checkpoint", sPrKeysMissed is empty, "not reached: " & sPrKeysMissed
   end if
   prInfo "L" & pN & ": " & sPrLevelDeaths & " deaths on purpose, " & (the milliseconds - tT0) div 1000 & " s"
end prLevel

-- THE GAMEPAD (gamepadxt loaded, a virtual pad plugged in by this probe):
-- the d-pad picks the hero at the title, A starts, the stick runs, A jumps,
-- Start pauses and resumes while no frame runs, Back restarts, and a pad
-- let go of hands the keys back.
function prPadUntil pCond, pN
   -- the idle poll reads the pad every 50 ms; a frame, every frame
   return prUntil(pCond, pN)
end prPadUntil

command prPad
   local tPad, tPad2, tX0, tAt, tY0, tMinY
   set the itemDelimiter to comma
   prCheck "the pad: gamepadxt started", gPadOn is true, gPadOn
   put gpVirtualAttach("Probe Pad") into tPad
   prCheck "the pad: a virtual pad plugged in", tPad > 0, gpLastError()
   prFrames 10
   prCheck "the pad: the game takes it (the title names it)", gPadNow is tPad and "Probe Pad" is in field "pfCardText", gPadNow && tPad
   get gpVirtualSetButton(tPad, "dpright", true)
   prFrames 6
   get gpVirtualSetButton(tPad, "dpright", false)
   prCheck "the pad: the d-pad picks the next hero", prPadUntil("gHeroSkin is " & quote & "green" & quote, 30), gHeroSkin
   get gpVirtualSetButton(tPad, "south", true)
   prFrames 6
   get gpVirtualSetButton(tPad, "south", false)
   prCheck "the pad: A starts the game", prPadUntil("gAtTitle is not true and gHero is not empty", 60), gAtTitle
   prCheck "the pad: the level reveals", prUntil("gIntroPan is 0 and not the visible of graphic " & quote & "pfCardShade" & quote, 400), gIntroPan
   prFrames 20
   put 0 into tAt
   get gpVirtualSetAxis(tPad, "leftx", 1)
   repeat 40 times
      prFrames 1
      put max(tAt, item 1 of b2kVelocity(gHero)) into tAt
   end repeat
   get gpVirtualSetAxis(tPad, "leftx", 0)
   prCheck "the pad: the stick runs the hero right", tAt > 200, "fastest " & tAt & " px/s"
   prFrames 30
   prCheck "the pad: let go of, the keys are the keyboard's again", gPadFeeding is not true, gPadFeeding
   get prUntil("b2kPlayerOnGround()", 60)
   put item 2 of b2kPosition(gHero) into tY0
   put tY0 into tMinY
   get gpVirtualSetButton(tPad, "south", true)
   repeat 30 times
      prFrames 1
      put min(tMinY, item 2 of b2kPosition(gHero)) into tMinY
   end repeat
   get gpVirtualSetButton(tPad, "south", false)
   prCheck "the pad: A jumps", tMinY < tY0 - 80, tY0 && "->" && tMinY
   prFrames 60
   get gpVirtualSetButton(tPad, "start", true)
   prFrames 4
   get gpVirtualSetButton(tPad, "start", false)
   prCheck "the pad: Start pauses", prPadUntil("not b2kIsRunning()", 30), b2kIsRunning()
   prFrames 10
   get gpVirtualSetButton(tPad, "start", true)
   prFrames 6
   get gpVirtualSetButton(tPad, "start", false)
   prCheck "the pad: Start resumes, read while no frame runs", prPadUntil("b2kIsRunning()", 30), b2kIsRunning()
   put item 1 of b2kPosition(gHero) into tX0
   get gpVirtualSetButton(tPad, "back", true)
   prFrames 4
   get gpVirtualSetButton(tPad, "back", false)
   prCheck "the pad: Back restarts the level", prPadUntil("item 1 of b2kPosition(gHero) < " & (tX0 - 60), 200), tX0 && "->" && b2kPosition(gHero)
   get prUntil("gIntroPan is 0 and not the visible of graphic " & quote & "pfCardShade" & quote, 400)
   get gpVirtualSetAxis(tPad, "leftx", 1)
   prFrames 10
   -- a second pad beside the first (two controllers, or a controller and
   -- Gamepad Lab's touch pad): gpPads() names both on ONE line, with a
   -- comma between, and the game read "line 1" of it as its pad, which
   -- with two is no handle at all (the audit of 2026-12-01, finding 4)
   put gpVirtualAttach("Second Pad") into tPad2
   prFrames 10
   prCheck "the pad: a second pad plugged in, the first is still the one in use", gPadNow is tPad, gPadNow && "of" && gpPads()
   gpVirtualDetach tPad2
   prFrames 10
   prCheck "the pad: the second unplugged, the first is still the one in use", gPadNow is tPad, gPadNow && "of" && gpPads()
   gpVirtualDetach tPad
   prFrames 10
   put item 1 of b2kPosition(gHero) into tX0
   prFrames 30
   prCheck "the pad: unplugged mid-run, it lets go of the hero", gPadNow is 0 and gPadFeeding is not true and abs(item 1 of b2kPosition(gHero) - tX0) < 40, \
         gPadNow && gPadFeeding && tX0 && "->" && b2kPosition(gHero)
end prPad

-- =====================================================================
-- THE KEYS PLAYER (mode "keys"). The tour above MOVES the hero to each
-- thing; this one must reach each by KEYS alone, as a player would, from
-- the ground near it: put down on the nearest ground below or beside the
-- thing (the only placing it does), it walks, jumps, double-jumps and
-- steers there with the arrow keys and Space, through b2kInputInject. A
-- thing it cannot reach from any of its starts is reported by name, and
-- the tour still takes it so the level goes on.
--
-- What it has that a person has not: it starts close, knows where the thing
-- is and answers within a frame. So it proves a thing is within reach of
-- the ground beside it, not that a person will find it.
-- =====================================================================

-- where a hero put down at x pX, falling from above pTopY, would stand:
-- the y of the first solid thing under that point, or empty over a pit
function prGroundBelow pX, pTopY
   local tHit, tY
   get b2kRayHit(pX, pTopY, pX, gKillPlaneY - 10)
   put b2kRayHitY() into tY
   if tY is empty then return empty
   if tY > gKillPlaneY - 40 then return empty
   return tY
end prGroundBelow

-- one try: put down at pX on the ground under pTopY, then run at pTX, pTY
-- with the keys. pHow: "walk" (no jump), "jump" (one jump, held),
-- "double" (a second jump at the top of the first). True once pDone.
function prKeysTry pX, pGY, pTX, pTY, pHow, pDone
   local tF, tHX, tHY, tVY, tDir, tKeys, tJumped, tSecond, tRel, tPos
   set the itemDelimiter to comma
   prSettle
   b2kInputInject empty
   prTeleport pX, pGY - gHeroHalfH - 4
   get prUntil("b2kPlayerOnGround()", 40)
   prFrames 4
   if value(pDone) is true then return true
   put false into tJumped
   put false into tSecond
   put 0 into tRel
   repeat with tF = 1 to 110
      put b2kPosition(gHero) into tPos
      put item 1 of tPos into tHX
      put item 2 of tPos into tHY
      put item 2 of b2kVelocity(gHero) into tVY
      put empty into tKeys
      if tHX < pTX - 6 then put "right" into tKeys
      if tHX > pTX + 6 then put "left" into tKeys
         if pHow is "jump" or pHow is "double" then
         -- jump when within a jump's run of the thing (or under it)
         if tJumped is not true and abs(tHX - pTX) < 150 and b2kPlayerOnGround() then
            put true into tJumped
         end if
         if tJumped is true then
            if pHow is "double" and tSecond is not true and tVY >= -40 and not b2kPlayerOnGround() then
               -- the top of the first jump: let go a moment, then jump again
               if tRel < 2 then
                  add 1 to tRel
               else
                  put true into tSecond
               end if
            end if
            if tRel is 0 or tSecond is true then put comma & "space" after tKeys
         end if
      end if
      if pHow is "dive" then put comma & "down" after tKeys
      if char 1 of tKeys is comma then delete char 1 of tKeys
      b2kInputInject tKeys
      prFrames 1
      if value(pDone) is true then
         b2kInputInject empty
         return true
      end if
      if gHurtLock is true then exit repeat
      if tJumped is true and b2kPlayerOnGround() and tF > 20 and abs(tHX - pTX) < 8 then exit repeat
   end repeat
   b2kInputInject empty
   return value(pDone) is true
end prKeysTry

-- reach pickup pC (at pTX, pTY) by keys, from starts near it; empty when
-- reached, else why not
function prKeysReach pTX, pTY, pDone
   local tDX, tX, tGY, tHow, tTries
   put 0 into tTries
   repeat for each item tDX in "0,-96,96,-192,192,-288,288,-400,400"
      put pTX + tDX into tX
      if tX < gEdgeL + 40 or tX > gEdgeR - 40 then next repeat
      -- on the levels that scroll sideways every start is on the FLOOR (the
      -- ground under y 560), never on the deck or cloud the thing sits on,
      -- so a thing up on a cloud is only reached if the cloud is; on the
      -- tower (L7) it is the ledge below the thing
      if gCamTopY < gCamBotY then
         put prGroundBelow(tX, pTY - 10) into tGY
      else
         put prGroundBelow(tX, 560) into tGY
      end if
      if tGY is empty then next repeat
      if tGY < pTY - 40 then next repeat
      repeat for each item tHow in "walk,jump,double,dive"
         if tHow is "walk" and abs(tGY - pTY) > 90 then next repeat
         add 1 to tTries
         if prKeysTry(tX, tGY, pTX, pTY, tHow, pDone) then return empty
         if value(pDone) is true then return empty
         if tTries >= 12 then exit repeat
      end repeat
      if tTries >= 12 then exit repeat
   end repeat
   -- high up beside a chained weight: ride its head up
   repeat with tX = 1 to gBlockN
      if gBlockB[tX] is empty or gBlockX[tX] is empty then next repeat
      if abs(gBlockX[tX] - pTX) > 120 or pTY > 300 then next repeat
      add 1 to tTries
      if prKeysRide(tX, pTX, pTY, pDone) then return empty
   end repeat
   b2kInputInject empty
   return tTries & " tries"
end prKeysReach

-- ride chained weight pBlock up: step in under it and straight back out, so it
-- slams down beside the hero; jump onto its head while it rests; stand there
-- as it rises; at the top, jump at the thing
function prKeysRide pBlock, pTX, pTY, pDone
   local tBX, tSide, tF, tX, tKeys
   set the itemDelimiter to comma
   put gBlockX[pBlock] into tBX
   if pTX >= tBX then
      put -1 into tSide
   else
      put 1 into tSide
   end if
   prSettle
   prTeleport tBX + tSide * 48, 500
   get prUntil("b2kPlayerOnGround()", 40)
   -- it must hang armed first (an earlier try may have left it on its way)
   get prUntil("gBlockState[" & pBlock & "] is " & quote & "armed" & quote, 600)
   -- the bait: in, and out again before it lands
   if tSide < 0 then
      b2kInputInject "right"
   else
      b2kInputInject "left"
   end if
   get prUntil("gBlockState[" & pBlock & "] is " & quote & "falling" & quote, 40)
   if tSide < 0 then
      b2kInputInject "left"
   else
      b2kInputInject "right"
   end if
   prFrames 24
   b2kInputInject empty
   if gPrTrace is true then prInfo "ride bait: " & prWhere() & " it " & gBlockState[pBlock] && b2kPosition(gBlockB[pBlock])
   if not prUntil("gBlockState[" & pBlock & "] is " & quote & "down" & quote, 120) then
      prInfo "ride " & pBlock & ": it never came down (" & gBlockState[pBlock] & ", " & prWhere() & ")"
      return false
   end if
   prSettle
   -- onto its head: run at it, jump when close, steer over it, stop there
   repeat with tF = 1 to 150
      put item 1 of b2kPosition(gHero) into tX
      put empty into tKeys
      if abs(tX - tBX) >= 6 then
         if tX < tBX then
            put "right" into tKeys
         else
            put "left" into tKeys
         end if
      end if
      if abs(tX - tBX) < 80 and item 2 of b2kPosition(gHero) > 500 then put comma & "space" after tKeys
      if char 1 of tKeys is comma then delete char 1 of tKeys
      b2kInputInject tKeys
      prFrames 1
      if gPrTrace is true and tF mod 5 is 0 then prInfo "ride " & tF & ": " & prWhere() & " it " & gBlockState[pBlock] && b2kPosition(gBlockB[pBlock])
      if b2kPlayerOnGround() and item 2 of b2kPosition(gHero) < 500 and abs(item 1 of b2kPosition(gHero) - tBX) < 10 then exit repeat
   end repeat
   b2kInputInject empty
   if not prUntil("gBlockState[" & pBlock & "] is " & quote & "armed" & quote, 600) then
      prInfo "ride " & pBlock & ": it never rose again (" & gBlockState[pBlock] & ", " & prWhere() & ")"
      return false
   end if
   prFrames 10
   if item 2 of b2kPosition(gHero) > 240 then
      prInfo "ride " & pBlock & ": the hero is not on its head at the top (" & prWhere() & ", it at " & b2kPosition(gBlockB[pBlock]) & ")"
      return false
   end if
   return prKeysTry(item 1 of b2kPosition(gHero), item 2 of b2kPosition(gHero) + gHeroHalfH + 4, pTX, pTY, "jump", pDone)
end prKeysRide

-- =====================================================================
-- THE PUZZLE LEVELS' WALKTHROUGHS (levels 8 to 10, "keys" mode). Each is
-- the level PLAYED from its spawn to its flag with the keyboard alone:
-- no teleport, every puzzle solved the way a player solves it, every
-- coin taken on the way. A step that fails says where the hero stood.
-- =====================================================================

local sPrSolveBad, sPrRef, sPrFlagX, sPrShot

-- one step's verdict; after the first failure the rest of the walkthrough
-- is skipped (every later step would only fail for the same reason)
command prStep pName, pOk
   if sPrSolveBad is true then exit prStep
   if pOk is true then
      add 1 to gPrPassed
      if gPrTrace is true then
         put "PASS L" & gLevel & " walk: " & pName & " [hits " & gOuches & ", falls " & gFalls & "]" & return after gPrOut
      end if
      -- PF_SHOTS=<folder> in the environment: a picture of every step made
      if $PF_SHOTS is not empty then
         add 1 to sPrShot
         export snapshot from rect (0,0,1024,640) of this card to file ($PF_SHOTS & "/L" & gLevel & "_" & format("%02d", sPrShot) & ".png") as PNG
      end if
   else
      put true into sPrSolveBad
      b2kInputInject empty
      prCheck "L" & gLevel & " walk: " & pName, false, prWhere() & " coins " & gCoins & "/" & gCoinsTotal & " hearts " & gHearts & " falls " & gFalls & " signals " & prSignals() & " crates " & prCrates()
   end if
end prStep

-- the signals that are on, for a failure's detail
-- where the crates are, for a failed step's line
function prCrates
   local tI, tOut, tAt
   set the itemDelimiter to comma
   repeat with tI = 1 to gCrN
      put b2kPosition(gCr[tI]) into tAt
      put round(item 1 of tAt) & "," & round(item 2 of tAt) & " " after tOut
   end repeat
   repeat with tI = 1 to gBmN
      put b2kPosition(gBm[tI]) into tAt
      put "bomb " & round(item 1 of tAt) & "," & round(item 2 of tAt) & " " & gBmState[tI] & " " after tOut
   end repeat
   return "[" & tOut & "]"
end prCrates

function prSignals
   local tKey, tOut
   repeat for each key tKey in gSig
      if gSig[tKey] is true then put tKey & " " after tOut
   end repeat
   return "[" & tOut & "]"
end prSignals

-- run to pX (hold the arrow until within 10 px); true when there
function prRun pX, pMax
   local tF, tHX, tHY, tKeys, tI, tAt
   if sPrSolveBad is true then return false
   if pMax is empty then put 700 into pMax
   set the itemDelimiter to comma
   repeat with tF = 1 to pMax
      put item 1 of b2kPosition(gHero) into tHX
      if abs(tHX - pX) <= 14 then
         b2kInputInject empty
         return true
      end if
      if gHurtLock is true then
         b2kInputInject empty
         prSettle
      end if
      if tHX < pX then
         put "right" into tKeys
      else
         put "left" into tKeys
      end if
      -- a walker in the way is jumped (and so stomped, or cleared)
      put item 2 of b2kPosition(gHero) into tHY
      repeat with tI = 1 to gSlimeN
         if gSlimeB[tI] is empty then next repeat
         put b2kPosition(gSlimeB[tI]) into tAt
         if tAt is empty then next repeat
         if abs(item 2 of tAt - tHY) > 70 or abs(tHX - pX) < 60 then next repeat
         if (tKeys is "right" and item 1 of tAt > tHX and item 1 of tAt - tHX < 110) \
               or (tKeys is "left" and item 1 of tAt < tHX and tHX - item 1 of tAt < 110) then
            put tKeys & ",space" into tKeys
            exit repeat
         end if
      end repeat
      b2kInputInject tKeys
      prFrames 1
   end repeat
   b2kInputInject empty
   return false
end prRun

-- jump from the ground toward pX (a double jump when pDouble), steering
-- to it in the air - with pAboveY, only once the feet are above that
-- height (up past the side of a ledge first, then over it); true when the
-- hero has landed within 40 px of it
-- A jump is timed by this probe's frames, which are not the game's: on a
-- slow machine a release or a second press can fall between two steps of the
-- world and the jump comes up short (seen on a CI runner, never here). A
-- player would walk back and jump again, and so does this: up to three
-- tries, each from where the first began, while the hero is unhurt and came
-- down no lower than he started.
function prJumpTo pX, pDouble, pAboveY
   local tTry, tFromX, tFromY, tPos
   if sPrSolveBad is true then return false
   -- the run here may have ended in the air (it hops a walker in its way):
   -- a jump begun there is a second jump with no first under it
   prSettle
   get prUntil("prStands()", 120)
   set the itemDelimiter to comma
   put b2kPosition(gHero) into tPos
   put item 1 of tPos into tFromX
   put item 2 of tPos into tFromY
   repeat with tTry = 1 to 3
      if prJumpOnce(pX, pDouble, pAboveY) then
         if pAboveY is empty then return true
         if item 2 of b2kPosition(gHero) < pAboveY then return true   -- up there, as the step then asks
      end if
      if gHurtLock is true then return false
      if tTry is 3 then return false
      get prUntil("prStands()", 120)
      set the itemDelimiter to comma
      put b2kPosition(gHero) into tPos
      if abs(item 2 of tPos - tFromY) > 24 then return false   -- somewhere else: not a short jump
      prInfo "L" & gLevel & ": a jump came up short at " & prWhere() & ", again (" & tTry & ")"
      if not prRun(tFromX, 200) then return false
   end repeat
   return false
end prJumpTo

function prJumpOnce pX, pDouble, pAboveY
   local tF, tPos, tHX, tVY, tKeys, tSecond, tRel
   if sPrSolveBad is true then return false
   set the itemDelimiter to comma
   prSettle
   get prUntil("prStands()", 120)
   if pAboveY is not empty then prFrames 14   -- stand still first: a straight rise
   if gPrTrace is true then prInfo "jump from " & prWhere() && "ground " & b2kPlayerOnGround()
   put false into tSecond
   put 0 into tRel
   repeat with tF = 1 to 260
      put b2kPosition(gHero) into tPos
      put item 1 of tPos into tHX
      put item 2 of b2kVelocity(gHero) into tVY
      put empty into tKeys
      if pAboveY is empty or item 2 of tPos + gHeroHalfH < pAboveY then
         if tHX < pX - 6 then put "right" into tKeys
         if tHX > pX + 6 then put "left" into tKeys
      end if
      if pDouble is true and tSecond is not true and tF > 6 and tVY >= -40 then
         if tRel < 5 then   -- let go long enough for a slow frame to see it
            add 1 to tRel
         else
            put true into tSecond
         end if
      end if
      if tRel is 0 or tSecond is true then put comma & "space" after tKeys
      if char 1 of tKeys is comma then delete char 1 of tKeys
      b2kInputInject tKeys
      if gPrTrace is true and tF mod 4 is 0 then prInfo "jump " & tF & ": " & tPos && round(tVY) && "[" & tKeys & "]"
      prFrames 1
      if gHurtLock is true then exit repeat
      if tF > 10 and prStands() then exit repeat
   end repeat
   b2kInputInject empty
   prFrames 3
   return (abs(item 1 of b2kPosition(gHero) - pX) <= 40 and gHurtLock is not true)
end prJumpOnce

-- on the ground and not moving up or down. (b2kPlayerOnGround alone can
-- read true for a frame in mid-air, over a coin: the walkthrough saw it
-- over the coin on level 9's step.)
function prStands
   set the itemDelimiter to comma
   return (b2kPlayerOnGround() and abs(item 2 of b2kVelocity(gHero)) < 8)
end prStands

-- jump straight up under a "!" block until signal pSig reads pWant
function prBonk pSig, pWant
   local tTry
   if sPrSolveBad is true then return false
   repeat with tTry = 1 to 4
      prSettle
      get prUntil("b2kPlayerOnGround()", 60)
      b2kInputInject "space"
      get prUntil("(gSig[" & quote & pSig & quote & "] is true) is " & pWant, 30)
      b2kInputInject empty
      if (gSig[pSig] is true) is pWant then return true
      prFrames 20
   end repeat
   return false
end prBonk

function prHeroX
   set the itemDelimiter to comma
   return item 1 of b2kPosition(gHero)
end prHeroX

function prHeroY
   set the itemDelimiter to comma
   return item 2 of b2kPosition(gHero)
end prHeroY

-- THE SECOND ACTS of levels 1 to 6 (the game's pfActPlan), walked through
-- with keys alone: the hero is set down where the act begins and solves
-- every room in order, to the flag's foot. A room is laid out the same way
-- wherever it stands, so each room has one solution here, told from its
-- left edge.
command prAct pN
   local tRoom, tX, tN, tOrd, tTc, tBm, tQ
   if gActPlan is empty then exit prAct
   put false into sPrSolveBad
   put 0 into sPrShot
   put quote into tQ
   prSettle
   if pN is 7 then
      -- the tower: from the keep top, over the east wall, down onto the ramparts
      prTeleport 544, 140
      get prUntil("prStands()", 120)
      prStep "from the keep top onto the walkway over the east wall", prRun(690) and prJumpTo(850, false) and prHeroY() < 192
      prStep "off the walkway's end, down onto the ramparts", prRun(1290, 300) and prUntil("prStands() and item 2 of b2kPosition(gHero) > 500", 200)
   else
      prTeleport gActX0 + 40, 500
      get prUntil("prStands()", 120)
   end if
   put gActX0 into tX
   put 0 into tN
   put 0 into tOrd
   put 0 into tTc
   put 0 into tBm
   set the itemDelimiter to comma
   repeat for each item tRoom in gActPlan
      add 1 to tN
      if tRoom is not among the items of "lift,end" then add 1 to tOrd
      switch tRoom
         case "crate"
            prStep "room " & tN & " (crate): the gate starts shut", gSig["p" & tN] is not true
            prStep "room " & tN & ": the crate is pushed to the switch", prRun(tX + 558) and prUntil("gSig[" & tQ & "p" & tN & tQ & "] is true", 30)
            prStep "room " & tN & ": over the crate onto the rise", prJumpTo(tX + 732, true)
            prStep "room " & tN & ": along the rise", prRun(tX + 920)
            prStep "room " & tN & ": through the gate to the checkpoint", prRun(tX + 1344) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "torch"
            prStep "room " & tN & " (torches): the first torch", prRun(tX + 100) and gTcLit[tTc + 1] is true
            prStep "room " & tN & ": up to the second torch's deck", prRun(tX + 270) and (prJumpTo(tX + 416, true, 380) or prHeroY() < 384) and prRun(tX + 416) and gTcLit[tTc + 2] is true
            prStep "room " & tN & ": the coin over that deck", prJumpTo(tX + 416, false)
            prStep "room " & tN & ": up to the third torch's deck", prRun(tX + 480) and (prJumpTo(tX + 768, true, 188) or prHeroY() < 192) and prRun(tX + 768) and gTcLit[tTc + 3] is true
            prStep "room " & tN & ": the coin over that deck", prJumpTo(tX + 768, false)
            prStep "room " & tN & ": all three open the gate", gSig["t" & tN] is true
            prStep "room " & tN & ": through the gate to the checkpoint", prRun(tX + 1260) and prUntil("gRespawnOrd is " & tOrd, 30)
            add 3 to tTc
            break
         case "timer"
            prStep "room " & tN & " (timer): the ! block lends the bridge", prRun(tX + 160) and prBonk("y" & tN, true)
            prStep "room " & tN & ": across the bridge in time", prRun(tX + 1320) and prHeroY() < 560
            prStep "room " & tN & ": the checkpoint past the bridge", prRun(tX + 1472) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "timer2"
            prStep "room " & tN & " (short timer): the ! block lends the bridge", prRun(tX + 160) and prBonk("y" & tN, true)
            prStep "room " & tN & ": half way across", prRun(tX + 734) and prHeroY() < 560
            prStep "room " & tN & ": the ! block half way is hit on the run", prJumpTo(tX + 874, false) and gSigEnd["y" & tN] - the milliseconds > 2000 and prHeroY() < 560
            prStep "room " & tN & ": across the rest in time", prRun(tX + 1320) and prHeroY() < 560
            prStep "room " & tN & ": the checkpoint past the bridge", prRun(tX + 1472) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "bomb"
            add 1 to tBm
            prStep "room " & tN & " (bomb): the wall stands", gSig["w" & tN] is not true
            prStep "room " & tN & ": the bomb is pushed to the wall and its fuse lights", prRun(tX + 708) and prUntil("gBmState[" & tBm & "] is not " & tQ & "idle" & tQ, 30)
            prStep "room " & tN & ": back from the blast, and the wall is down", prRun(tX + 464) and prUntil("gSig[" & tQ & "w" & tN & tQ & "] is true", 150)
            prStep "room " & tN & ": through the gap to the checkpoint", prRun(tX + 940) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "key"
            prStep "room " & tN & " (key): the ! block turns the step solid", prRun(tX + 64) and prBonk("b" & tN, true)
            prStep "room " & tN & ": up onto the blue step", prRun(tX + 392) and prJumpTo(tX + 512, true, 380) and prHeroY() < 384
            prStep "room " & tN & ": up onto the key's ledge", prRun(tX + 560) and prJumpTo(tX + 690, true, 124) and prHeroY() < 128
            prStep "room " & tN & ": the key is taken", prRun(tX + 768) and prUntil("gKeysHeld is not empty", 30)
            prStep "room " & tN & ": the ledge's far coin", prRun(tX + 850)
            prStep "room " & tN & ": down, and the key opens the gate", prRun(tX + 1020) and prUntil("gSig[" & tQ & "k" & tN & tQ & "] is true", 90)
            prStep "room " & tN & ": through the gate to the checkpoint", prRun(tX + 1260) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "slime"
            prStep "room " & tN & " (slime hall): past the slime to the checkpoint", prRun(tX + 580) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "spikes"
            prStep "room " & tN & " (spike hall): over the spikes", prRun(tX + 190) and prJumpTo(tX + 470, true) and gHurtLock is not true
            prStep "room " & tN & ": the checkpoint", prRun(tX + 580) and prUntil("gRespawnOrd is " & tOrd, 30)
            break
         case "lift"
            prStep "room " & tN & " (lift): the lift is asleep", gSig["pw" & tN] is not true
            prStep "room " & tN & ": the green switch wakes it", prRun(tX + 200) and prUntil("gSig[" & tQ & "pw" & tN & tQ & "] is true", 30)
            prStep "room " & tN & ": onto the lift", prRun(tX + 300) and prJumpTo(tX + 416, false)
            prStep "room " & tN & ": it carries the hero up to the summit", prUntil("item 2 of b2kPosition(gHero) < 161 and b2kPlayerOnGround()", 600)
            prStep "room " & tN & ": to the flag's foot", prRun(tX + 640)
            break
         case "end"
            prStep "room " & tN & " (the end): to the flag's foot", prRun(tX + 150)
            break
      end switch
      set the itemDelimiter to comma
      add pfRoomWidth(tRoom) to tX
   end repeat
   b2kInputInject empty
   prInfo "L" & pN & ": the second act walked through, " & gFalls & " falls, " & gOuches & " hits"
   put false into sPrSolveBad
end prAct

command prSolve pN
   local tT0
   put the milliseconds into tT0
   put false into sPrSolveBad
   put 0 into sPrShot
   prCheck "L" & pN & " builds", gLevel is pN and gHero is not empty, gLevel
   prCheck "L" & pN & ": the reveal ends", prUntil("gIntroPan is 0 and not the visible of graphic " & quote & "pfCardShade" & quote, 400), gIntroPan
   prFrames 20
   switch pN
      case 8
         prSolve8
         break
      case 9
         prSolve9
         break
      case 10
         prSolve10
         break
   end switch
   b2kInputInject empty
   prStep "every coin was taken on the way (" & gCoins & " of " & gCoinsTotal & ")", gCoins is gCoinsTotal
   prStep "to the flag", (prRun(sPrFlagX) or gWinLock is true)
   if pN is 10 then
      prStep "the flag wins the run", prUntil("gWon is true", 120)
   else
      -- in a run of several levels the next one may already be building
      prStep "the flag clears the level", prUntil("gWinLock is true or gLevel > " & pN, 120)
      if sPrSolveBad is not true then prCheck "L" & pN & ": the next level builds", prUntil("gLevel is " & (pN + 1) & " and gBuilding is not true and gHero is not empty", 300), gLevel
   end if
   prInfo "L" & pN & ": walked through in " & (the milliseconds - tT0) div 1000 & " s, " & gFalls & " falls, " & gOuches & " hits"
end prSolve

command prSolve8
   set the itemDelimiter to comma
   -- 1: the crate onto the switch, through gate 1
   prStep "gate 1 starts shut", gSig["p1"] is not true
   prStep "the crate is pushed to the switch", prRun(1486) and prUntil("gSig[" & quote & "p1" & quote & "] is true", 30)
   prStep "over the crate onto the rise", prJumpTo(1660, true)
   prStep "along the rise", prRun(1800)
   prStep "through gate 1 to the checkpoint", prRun(2330) and prUntil("gRespawnOrd is 1", 30)
   -- 2: the two-colour bridge
   prStep "the blue half starts as an outline", gSbSolid[1] is false and gSbSolid[2] is true
   prStep "the first ! block turns blue on", prRun(2496) and prBonk("b", true)
   prStep "across the blue half", prRun(3100) and prHeroY() < 560
   prStep "the middle ! block is hit on the way over, landing on red", prJumpTo(3230, false) and gSig["b"] is not true and prHeroY() < 560
   prStep "across the red half to the checkpoint", prRun(3840) and prUntil("gRespawnOrd is 2", 30)
   -- 3: blue steps, the red key, the blue door
   prStep "the blue door lets the hero by while blue is off", gSbSolid[4] is false
   prStep "the third ! block turns blue on", prRun(3904) and prBonk("b", true)
   prStep "the blue door is shut now", prUntil("gSbSolid[4] is true", 30)
   prStep "up onto the blue steps", prRun(4232) and prJumpTo(4352, true, 380) and prHeroY() < 384
   prStep "up onto the key ledge", prRun(4400) and prJumpTo(4530, true, 124) and prHeroY() < 128
   prStep "the red key is taken", prRun(4608) and prUntil("gKeysHeld is " & quote & "red" & quote, 30)
   prStep "the star above the ledge", prJumpTo(4608, false) and gStars is 1
   prStep "the far coin of the ledge", prRun(4690)
   prStep "back down, and blue off again", prRun(3904) and prBonk("b", false)
   prStep "through the blue door", prRun(5180)
   prStep "the red key opens gate 2", prUntil("gSig[" & quote & "k1" & quote & "] is true", 60) and gKeysHeld is empty
   prStep "through gate 2 to the checkpoint", prRun(5420) and prUntil("gRespawnOrd is 3", 30)
   prStep "to the hole's lip", prRun(5590)
   -- 4: over the hole, and the second crate down it
   prStep "over the hole", prJumpTo(5900, true)
   prStep "over the second crate", prRun(5990) and prJumpTo(6200, true)
   put gCr[2] into sPrRef
   prStep "the second crate is pushed down the hole", prRun(5850, 400) and prUntil("item 2 of b2kPosition(sPrRef) > 1100", 200)
   -- 5: down, the gem in the dead end, then the crate along to the cave's switch
   prStep "down the hole", prRun(5750, 200) and prUntil("item 2 of b2kPosition(gHero) > 1100 and b2kPlayerOnGround()", 300)
   prStep "the gem in the dead end", prRun(6300) and gGems is 1
   prStep "the crate is pushed to the cave's switch", prRun(5206) and prUntil("gSig[" & quote & "p2" & quote & "] is true", 30)
   prStep "over the crate onto the cave's rise", prJumpTo(5020, true)
   prStep "through gate 3 to the checkpoint", prRun(4300) and prUntil("gRespawnOrd is 4", 30)
   -- 6: the torches
   prStep "the first torch", prRun(4060) and gTcLit[1] is true
   prStep "up to the second torch's ledge", prRun(3960) and prJumpTo(3808, true, 1020) and gTcLit[2] is true
   prStep "the coin over that ledge", prJumpTo(3808, false)
   prStep "up to the third torch's ledge", prRun(3730) and prJumpTo(3456, true, 828) and gTcLit[3] is true
   prStep "the coin over that ledge", prJumpTo(3456, false)
   prStep "all three torches open gate 4", gSig["t"] is true
   prStep "through gate 4", prRun(3060)
   -- 7: the eight-second bridge
   prStep "the bridge starts as an outline", gSbSolid[5] is false
   prStep "the ! block lends the bridge", prRun(2976) and prBonk("y", true)
   prStep "across the bridge in time", prRun(1800) and prHeroY() < 1200
   prStep "the checkpoint past the bridge", prRun(1580) and prUntil("gRespawnOrd is 5", 30)
   -- 8: the eight-second step, the power switch, the elevator
   prStep "the elevator is asleep", gSig["pw"] is not true
   prStep "the ! block lends the step", prRun(1664) and prBonk("z", true)
   prStep "up onto the step in time", prRun(1126) and prJumpTo(1024, true, 1020) and prHeroY() < 1024
   prStep "up onto the ledge", prRun(980) and prJumpTo(840, true, 828) and prHeroY() < 832
   prStep "the green switch powers the elevator", prRun(736) and prUntil("gSig[" & quote & "pw" & quote & "] is true", 30)
   prStep "the gem at the cave's west end", prRun(560) and prRun(160) and gGems is 2
   prStep "onto the elevator", prRun(400) and prJumpTo(512, false)
   prStep "the elevator carries the hero up into the garden", prUntil("item 2 of b2kPosition(gHero) < 545 and b2kPlayerOnGround()", 600)
   prStep "the garden's coin", prRun(330)
   put 200 into sPrFlagX
end prSolve8

-- swim to pX,pY (arrows, in water); true when within 30 px of it
function prSwim pX, pY, pMax
   local tF, tPos, tKeys
   if sPrSolveBad is true then return false
   if pMax is empty then put 500 into pMax
   set the itemDelimiter to comma
   repeat with tF = 1 to pMax
      put b2kPosition(gHero) into tPos
      if abs(item 1 of tPos - pX) <= 30 and abs(item 2 of tPos - pY) <= 30 then
         b2kInputInject empty
         return true
      end if
      if gHurtLock is true then
         b2kInputInject empty
         prSettle
      end if
      put empty into tKeys
      if item 1 of tPos < pX - 12 then put ",right" after tKeys
      if item 1 of tPos > pX + 12 then put ",left" after tKeys
      if item 2 of tPos < pY - 12 then put ",down" after tKeys
      if item 2 of tPos > pY + 12 then put ",up" after tKeys
      delete char 1 of tKeys
      b2kInputInject tKeys
      prFrames 1
   end repeat
   b2kInputInject empty
   return false
end prSwim

-- hold pKeys until pCond is true (pMax frames at most)
function prHold pKeys, pCond, pMax
   local tOk
   if sPrSolveBad is true then return false
   b2kInputInject pKeys
   put prUntil(pCond, pMax) into tOk
   b2kInputInject empty
   return tOk
end prHold

-- swim strokes (JUMP tapped, with pKeys held) until pCond is true: the
-- way out of water onto a bank or up through a deck
function prStrokes pKeys, pCond, pMax
   local tF
   if sPrSolveBad is true then return false
   repeat with tF = 1 to pMax
      if value(pCond) is true then
         b2kInputInject empty
         return true
      end if
      if tF mod 12 < 5 then
         if pKeys is empty then
            b2kInputInject "space"
         else
            b2kInputInject pKeys & ",space"
         end if
      else
         b2kInputInject pKeys
      end if
      prFrames 1
   end repeat
   b2kInputInject empty
   return false
end prStrokes

command prSolve9
   set the itemDelimiter to comma
   -- 1: the bomb and the cracked wall
   prStep "the first wall stands", gSig["w1"] is not true and gCwGone[1] is not true
   prStep "the bomb is pushed to the wall and its fuse lights", prRun(1284) and prUntil("gBmState[1] is not " & quote & "idle" & quote, 30)
   prStep "back from the blast, and the wall is down", prRun(1040) and prUntil("gSig[" & quote & "w1" & quote & "] is true", 150)
   prStep "through the gap to the checkpoint", prRun(1500) and prUntil("gRespawnOrd is 1", 30)
   -- 2: two switches, one gate
   prStep "the first crate is pushed to its switch", prRun(1936) and prUntil("gSig[" & quote & "a1" & quote & "] is true", 30)
   prStep "one switch does not open the gate", gSgWas[1] is not true
   prStep "over the crate onto the rise", prJumpTo(2080, true)
   prStep "down, and up onto the ledge behind the second crate", prRun(2200) and prJumpTo(2304, true, 380) and prHeroY() < 384
   put gCr[2] into sPrRef
   prStep "the second crate is pushed off the ledge", prRun(2438, 300) and prUntil("item 2 of b2kPosition(sPrRef) > 520", 120)
   prStep "down the ledge's other side", prRun(2230, 300) and prUntil("b2kPlayerOnGround() and item 2 of b2kPosition(gHero) > 500", 120)
   prStep "the second crate is pushed to its switch", prRun(2736) and prUntil("gSig[" & quote & "a2" & quote & "] is true", 30)
   prStep "both switches open the gate", prUntil("gSgWas[1] is true", 30)
   prStep "over the crate onto the second rise", prJumpTo(2880, true)
   prStep "through the gate to the checkpoint", prRun(3400) and prUntil("gRespawnOrd is 2", 30)
   -- 3: the lent bridge with its blue half, and the blue door
   prStep "blue is turned on", prRun(3552) and prBonk("b", true)
   prStep "the ! block lends the bridge", prRun(3648) and prBonk("y", true)
   prStep "across both halves in time", prRun(4790) and prHeroY() < 560
   prStep "the blue door is shut", gSbSolid[3] is true
   prStep "blue is turned off again", prRun(4832) and prBonk("b", false)
   prStep "through the blue door to the checkpoint", prRun(5110) and prUntil("gRespawnOrd is 3", 30)
   -- 4, 5: down the hole, the torches east of it and on the rim, then the hall
   prStep "down the hole into the temple", prRun(5280, 200) and prUntil("item 2 of b2kPosition(gHero) > 1100 and b2kPlayerOnGround()", 300)
   prStep "the torch east of the ladder", prRun(5700) and gTcLit[1] is true
   prStep "up the step", prRun(4990) and prJumpTo(4864, true, 1020) and prHeroY() < 1024
   prStep "up onto the east rim, and its torch", prJumpTo(4736, true, 828) and prHeroY() < 832 and gTcLit[2] is true
   prStep "into the water", prRun(4630, 200) and prUntil("b2kPlayerInWater()", 120)
   prStep "the first coin under the water", prSwim(4300, 1000)
   prStep "the second", prSwim(3900, 1120)
   prStep "the blue key on the hall's floor", prSwim(3488, 1160) and prUntil("gKeysHeld is " & quote & "blue" & quote, 30)
   prStep "up under the island", prSwim(3440, 890)
   prStep "up through the island's deck, and its torch", prStrokes(empty, "b2kPlayerOnGround() and item 2 of b2kPosition(gHero) < 832", 300) and prRun(3488) and gTcLit[3] is true
   prStep "all three torches power the east elevator", gSig["t"] is true
   prStep "the island's coin", prRun(3420)
   prStep "back into the water", prRun(3340, 200) and prUntil("b2kPlayerInWater()", 120)
   prStep "the third coin under the water", prSwim(3100, 1120)
   prStep "the fourth", prSwim(2700, 1000)
   prStep "to the west rim", prSwim(2540, 870)
   -- the rim is two tiles wide and a stroke may carry the hero over it and
   -- down its far side, which is where he is going: out and west is enough
   prStep "out of the water over the west rim", prStrokes("left", "item 1 of b2kPosition(gHero) < 2440 and not b2kPlayerInWater()", 400)
   -- 6: the blue lock, the second bomb
   prStep "down to the checkpoint", prRun(2250) and prUntil("gRespawnOrd is 4", 60)
   prStep "the blue key opens the lock", prRun(2100) and prUntil("gSig[" & quote & "kb" & quote & "] is true", 60) and gKeysHeld is empty
   prStep "the second bomb is pushed to the second wall", prRun(1148, 900) and prUntil("gBmState[2] is not " & quote & "idle" & quote, 30)
   prStep "back from the blast, and the wall is down", prRun(1420) and prUntil("gSig[" & quote & "w2" & quote & "] is true", 150)
   -- 7: the treasure room
   prStep "into the treasure room", prRun(900) and prUntil("gRespawnOrd is 5", 30)
   prStep "the treasure", prRun(420) and gGems is 1
   put 200 into sPrFlagX
end prSolve9

command prSolve10
   set the itemDelimiter to comma
   -- the cellar. 1: the crate over the blue bridge to its switch
   prStep "the blue bridge starts as an outline", gSbSolid[1] is false
   prStep "blue is turned on", prRun(480) and prBonk("b", true)
   -- The crate stands so near this block that a hero steered toward it while
   -- still in the air comes down at its edge, and now and then on top of it:
   -- he then walks over it, holds the switch down himself, and the gate shuts
   -- behind him (seen once on a CI runner and once in 91 walks here). So he
   -- lands first, and the crate itself is asked where it is.
   prStep "the crate is pushed over the bridge to its switch", prUntil("prStands()", 120) and prRun(1264) and prUntil("gSig[" & quote & "c1" & quote & "] is true", 30) and item 1 of b2kPosition(gCr[1]) > 1240
   prStep "over the crate onto the rise", prJumpTo(1408, true)
   prStep "through gate 1 to the checkpoint", prRun(2130) and prUntil("gRespawnOrd is 1", 30)
   -- 2: the doors that swap, and the red key
   prStep "the blue door is shut, the red one open", gSbSolid[2] is true and gSbSolid[4] is false
   prStep "blue is turned off", prRun(2336) and prBonk("b", false)
   prStep "through the blue door, and blue on again", prRun(2624) and prBonk("b", true)
   prStep "up onto the blue step", prRun(2700) and prJumpTo(2816, true, 1660) and prHeroY() < 1664
   prStep "up onto the key ledge", prRun(2850) and prJumpTo(2980, true, 1404) and prHeroY() < 1408
   prStep "the red key is taken", prRun(3040) and prUntil("gKeysHeld is " & quote & "red" & quote, 30)
   prStep "the ledge's far coin", prRun(3100)
   prStep "down, and through the red door to the checkpoint", prRun(3440) and prUntil("gRespawnOrd is 2", 30)
   -- 3: the lock and the first elevator
   prStep "the first elevator is asleep", gSig["kr"] is not true
   prStep "the red key wakes it", prRun(4300) and prUntil("gSig[" & quote & "kr" & quote & "] is true", 60)
   prStep "onto the first elevator", prRun(4570) and prJumpTo(4672, false)
   prStep "it carries the hero up into the halls", prUntil("item 2 of b2kPosition(gHero) < 1185 and b2kPlayerOnGround()", 600)
   -- the halls. 4: the bomb off its ledge and along to the wall
   prStep "the checkpoint east of the shaft", prRun(4880) and prUntil("gRespawnOrd is 3", 30)
   prStep "back over the shaft", prRun(4790) and prJumpTo(4540, true) and prHeroY() < 1216
   prStep "up onto the ledge behind the bomb", prRun(4340) and prJumpTo(4264, true, 1020) and prHeroY() < 1024
   put gBm[1] into sPrRef
   prStep "the bomb is pushed off the ledge", prRun(4118, 300) and prUntil("item 2 of b2kPosition(sPrRef) > 1150", 120)
   prStep "down the ledge's east side", prRun(4330, 300) and prUntil("prStands() and item 2 of b2kPosition(gHero) > 1100", 120)
   prStep "the bomb is pushed to the wall and its fuse lights", prRun(3580, 900) and prUntil("gBmState[1] is not " & quote & "idle" & quote, 30)
   prStep "back from the blast, and the wall is down", prRun(3740) and prUntil("gSig[" & quote & "w" & quote & "] is true", 150)
   prStep "through the gap to the checkpoint", prRun(3340) and prUntil("gRespawnOrd is 4", 30)
   -- 5: the two green switches
   prStep "up onto the blue step", prRun(2770) and prJumpTo(2624, true, 1020) and prHeroY() < 1024
   prStep "up onto its ledge, and the first green switch", prRun(2594) and prJumpTo(2400, true, 828) and prRun(2336) and prUntil("gSig[" & quote & "g1" & quote & "] is true", 30)
   prStep "one switch does not wake the second elevator", gEvLit[2] is not true
   prStep "down, and blue off", prRun(2290) and prRun(1920) and prBonk("b", false)
   prStep "up onto the red step", prRun(1800) and prJumpTo(1664, true, 1020) and prHeroY() < 1024
   prStep "up onto its ledge, and the second green switch", prRun(1634) and prJumpTo(1440, true, 828) and prRun(1376) and prUntil("gSig[" & quote & "g2" & quote & "] is true", 30)
   prStep "the checkpoint by the second elevator", prRun(1420) and prRun(860) and prUntil("gRespawnOrd is 5", 30)
   prStep "onto the second elevator", prRun(800) and prJumpTo(704, false)
   prStep "it carries the hero up onto the battlements", prUntil("item 2 of b2kPosition(gHero) < 545 and b2kPlayerOnGround()", 600)
   -- the battlements. 6: four seconds of bridge, and four more
   prStep "the checkpoint on the battlements", prRun(860) and prUntil("gRespawnOrd is 6", 30)
   prStep "the ! block lends the bridge", prRun(1056) and prBonk("y", true)
   prStep "half way across", prRun(1630) and prHeroY() < 560
   prStep "the ! block half way is hit on the run", prJumpTo(1770, false) and gSigEnd["y"] - the milliseconds > 2000 and prHeroY() < 560
   prStep "across the rest to the checkpoint", prRun(2400) and prUntil("gRespawnOrd is 7", 30)
   -- 7: the torches
   prStep "the first torch", prRun(2660) and gTcLit[1] is true
   prStep "up to the second torch's deck", prRun(2830) and prJumpTo(2976, true, 380) and gTcLit[2] is true
   prStep "the coin over that deck", prJumpTo(2976, false)
   prStep "up to the third torch's deck", prRun(3040) and prJumpTo(3328, true, 188) and gTcLit[3] is true
   prStep "the coin over that deck", prJumpTo(3328, false)
   prStep "through the last gate to the checkpoint", prRun(3820) and prUntil("gRespawnOrd is 8", 30)
   -- 8: the lent step up to the flag
   prStep "the ! block lends the step", prRun(3968) and prBonk("z", true)
   prStep "up onto the step in time", prRun(4300) and prJumpTo(4416, true, 380) and prHeroY() < 384
   prStep "up onto the flag's cloud", prJumpTo(4690, true, 188) and prHeroY() < 192
   put 4860 into sPrFlagX
end prSolve10
