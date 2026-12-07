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
   if gPrLevels is empty then put "1,2,3,4,5,6,7" into gPrLevels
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
      prLevel tN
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
   if pN is 7 then
      prCheck "L7: the flag wins the run", prUntil("gWon is true", 60), prWhere()
      prFrames 60
      prCheck "L7: the win screen shows", the visible of field "pfWinText", the visible of field "pfWinText"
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
   local tPad, tX0, tAt, tY0, tMinY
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
