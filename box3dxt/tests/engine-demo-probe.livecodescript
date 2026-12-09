-- engine-demo-probe.livecodescript - the checks of tests/engine-demo.lc.
--
-- This is the script of a button that engine-demo.lc puts on the card of
-- the Orb Island stack (examples/box3dxt-orb-island.livecodescript). Every
-- call below therefore resolves the way a player's click does: through
-- the button, its card and the stack, whose script is the game with the
-- Kit embedded in it. Using the stack as a library instead would put its
-- script in the message path twice, and a passed message (openStack
-- passes) would run twice: measured on the server engine, 2026-11-21.
--
-- The world is paused after the build and hand-stepped with b3kStepOnce,
-- so every number is reproducible; keys come from b3kInputInject. The
-- game's own state lives in its script locals, so the checks read what a
-- player sees (the HUD fields, the status line, the banner) and what the
-- Kit reports (things by name, positions, speeds).
--
-- What this is NOT: a pass in the IDE with a real window, keyboard and
-- mouse. The feel, the frame rate on a desktop and the look in the dark
-- appearance need an OXT pass.

global gPrOut, gPrPassed, gPrFailed

command prCheck pName, pOk, pDetail
   if pOk is true then
      add 1 to gPrPassed
      put "PASS " & pName & return after gPrOut
   else
      add 1 to gPrFailed
      put "FAIL " & pName & " - " & pDetail & return after gPrOut
      put "::error title=Orb Island engine test::" & pName & " - " & pDetail & return after gPrOut
   end if
end prCheck

command prInfo pText
   put "INFO " & pText & return after gPrOut
end prInfo

-- how many tiles the map has, counted off the window, and a count in a
-- word as the footer writes it
function prTiles
   local tN
   put 0 into tN
   repeat while there is a field ("oiMapText" & (tN + 1)) of card 1 of stack "OrbIsland"
      add 1 to tN
   end repeat
   return tN
end prTiles

function prCountWord pN
   set the itemDelimiter to comma
   return item pN of "One,Two,Three,Four,Five,Six,Seven,Eight,Nine,Ten,Eleven,Twelve,Thirteen,Fourteen,Fifteen,Sixteen,Seventeen,Eighteen,Nineteen,Twenty"
end prCountWord

function prNear pA, pB, pTolerance
   if pA is not a number or pB is not a number then return false
   return abs(pA - pB) <= pTolerance
end prNear

function prLine pText
   replace return with " | " in pText
   return pText
end prLine

command prSteps pCount
   repeat pCount times
      b3kStepOnce
   end repeat
end prSteps

-- the size of a panel's soft shadow, 0 for none
function prShadowSize pName
   local tShadow
   put the dropShadow of graphic pName of card 1 of stack "OrbIsland" into tShadow
   if tShadow is not an array then return 0
   return tShadow["size"] + 0
end prShadowSize

function prField pName
   return the text of field pName of card 1 of stack "OrbIsland"
end prField

function prStatus
   return the text of field "uiStatus" of card 1 of stack "OrbIsland"
end prStatus

-- "r,g,b" of one pixel of the view
function prPixel pX, pY
   local tData, tAt
   put the imageData of image "b3kView" of card 1 of stack "OrbIsland" into tData
   put (pY * the width of image "b3kView" of card 1 of stack "OrbIsland" + pX) * 4 into tAt
   return byteToNum(byte tAt + 2 of tData) & comma & byteToNum(byte tAt + 3 of tData) & comma & byteToNum(byte tAt + 4 of tData)
end prPixel

-- the fastest dynamic thing (not the player) within pRadius of a point
function prFastestNear pX, pY, pZ, pRadius
   local tThing, tBest
   put 0 into tBest
   repeat for each line tThing in b3kOverlapSphere(pX, pY, pZ, pRadius)
      if tThing is not b3kPlayer() and b3kType(tThing) is "dynamic" then
         put max(tBest, b3kSpeed(tThing)) into tBest
      end if
   end repeat
   return tBest
end prFastestNear

-- the whole run; pR3 says whether render3dxt is loaded, pB3 box3dxt,
-- pGp gamepadxt and pAu audioxt
command prRunAll pR3, pB3, pGp, pAu
   put empty into gPrOut
   put 0 into gPrPassed
   put 0 into gPrFailed
   -- C drops its crates at random spots: a fixed seed makes every run see
   -- the same island, as the hand-stepping promises (2026-11-21: unseeded,
   -- the picture behind one check differed from run to run)
   set the randomSeed to 20261121
   if pB3 is not true then
      prNoExtension
      exit prRunAll
   end if
   prBuild pR3
   if gPrFailed > 0 then exit prRunAll
   prSound pAu
   prMusic pAu
   prDraw
   prLook pR3
   prOrbBob
   prWalk
   prOrbLamps pR3
   prOrbs
   prFall
   prPad
   prLevels
   prLife pAu
   prToys
   prCorners
   prKick
   prBlast
   prDrop
   prSparks
   prSoundsHeard pAu
   prRenderers pR3
   prGraphics pR3
   prPictures pR3
   prSweep pR3
   prButtonsAndKeys
   prGamepad pGp
   prPlatformer
   prCarry
   prKeys
   prQuit pAu
   prSwitches
   prToysThrown
   prBossFight
   prBossReach
   prBossThrown
   prBossJump
   prIslandSouth
   prHands
   prWay
   prCamera
   prWater
   prLight
   prSeals
   prChain
   prSkies
   prRailway
   prFair
   prMapPictures
   prPortal
   prWind
   prCannon
   prPhases
   prGround
   prOnward
   oiGoWorld 1
   b3kPause
   prLand
   prMotion
   prGateNoShield
   prTiming pR3
   prCheck "no frame of the game threw", b3kFrameError() is empty, prLine(b3kFrameError())
   prClose
end prRunAll

-- ---------------------------------------------------------------------
command prBuild pR3
   local tErr, tName, tI, tBad, tCount, tOk
   -- audioxt's silent test device from the first moment: until 2026-11-30
   -- the game opened on the real one, and whoever ran the tests heard it
   oiSoundStart -1
   oiSoundStop
   -- no isle opens with its tour here: every check below plays from an
   -- isle's first frame. prSweep turns the tours on for its own checks.
   oiSetSweeps false
   try
      dispatch "openStack" to stack "OrbIsland"
   catch tErr
      prCheck "openStack builds the window and starts a game", false, prLine(tErr)
      exit prBuild
   end try
   prCheck "openStack builds the window and starts a game", true, empty
   -- the map greets the player, and the game waits behind it (version 2.0)
   prCheck "the map shows first, over a paused game", oiMapOn() and b3kIsPaused() and \
         the visible of group "oiMap" of card 1 of stack "OrbIsland", oiMapOn() && b3kIsPaused()
   repeat with tI = 1 to 11
      prCheck "the map names world " & tI, prField("oiMapText" & tI) contains oiWorldTitle(tI), prField("oiMapText" & tI)
   end repeat
   -- (3.0) the far isles have a page of their own, turned to by its button
   prCheck "the map has two pages, the near isles shown first", oiMapPages() is 2 and oiMapPage() is 1 and \
         the visible of button "oiMapGo1" of card 1 of stack "OrbIsland" and not the visible of button "oiMapGo11" of card 1 of stack "OrbIsland", oiMapPages() && oiMapPage()
   dispatch "mouseUp" to button "oiMapPage" of card 1 of stack "OrbIsland" with 1
   prCheck "and its button turns to the far isles", oiMapPage() is 2 and the visible of button "oiMapGo11" of card 1 of stack "OrbIsland" and \
         not the visible of button "oiMapGo1" of card 1 of stack "OrbIsland" and the visible of button "oiHeromonkey" of card 1 of stack "OrbIsland", oiMapPage()
   dispatch "mouseUp" to button "oiMapPage" of card 1 of stack "OrbIsland" with 1
   prCheck "and back", oiMapPage() is 1 and the visible of button "oiMapGo1" of card 1 of stack "OrbIsland", oiMapPage()
   prCheck "every level is open from the start", oiAllOpen() and prOpenWorlds() is 11 and not prMapHas("Locked"), prOpenWorlds()
   prCheck "and every hero", prOpenHeroes() is 11, prOpenHeroes()
   -- the game can also be played the other way, each level and hero earned
   oiSetAllOpen false
   oiMapShow
   prCheck "or only the explorer, when they must be earned", prOpenHeroes() is 1 and prOpenWorlds() is 1, prOpenHeroes() && prOpenWorlds()
   prCheck "all but the first are locked then", prField("oiMapText1") contains "Playing" and prField("oiMapText2") contains "Locked" and \
         prField("oiMapText10") contains "Locked", prField("oiMapText2")
   dispatch "keyDown" to stack "OrbIsland" with "5"
   prCheck "a locked world's number does nothing", oiWorld() is 1 and oiMapOn(), oiWorld()
   oiSetAllOpen true
   oiMapShow
   dispatch "mouseUp" to button "oiMapPlay" of card 1 of stack "OrbIsland" with 1
   prCheck "no card lies over the map", the visible of field "oiBanner" of card 1 of stack "OrbIsland" is false, empty
   prCheck "Play puts the map away and plays", (not oiMapOn()) and b3kIsRunning() and \
         the visible of group "oiMap" of card 1 of stack "OrbIsland" is false, oiMapOn() && b3kIsRunning()
   oiNewGame
   prCheck "the window is 1104 by 640", the width of stack "OrbIsland" is 1104 and the height of stack "OrbIsland" is 640, \
         the width of stack "OrbIsland" && the height of stack "OrbIsland"
   repeat for each item tName in "uiTitle,uiStatus,uiFooter,oiScore,oiTime,oiLife,oiStats,oiKeys,oiBanner,oiMapCode"
      prCheck "field " & tName & " is built", there is a field tName of card 1 of stack "OrbIsland", tName
   end repeat
   repeat for each item tName in "oiMapBtn,oiRestart,oiPause,oiGrab,oiBlast,oiCrates,oiRender,oiGfx,oiSound,oiLook,oiRail,oiMapPlay,oiMapUse"
      prCheck "button " & tName & " is built", there is a button tName of card 1 of stack "OrbIsland", tName
   end repeat
   prCheck "the view is the Kit's image, 768 by 456 at 16,58", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "16,58,784,514", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland"
   prCheck "a world begins with its title card", the visible of field "oiBanner" of card 1 of stack "OrbIsland" and \
         line 1 of oiCardText() is "Orb Island", \
         the visible of field "oiBanner" of card 1 of stack "OrbIsland" && oiCardText()
   -- (3.2) the card is Kenney's paper panel, its first line on the ribbon
   -- across the top and the rest on the paper
   prCheck "its name on the ribbon, the rest on the paper under it", \
         prField("oiBannerTitle") is "Orb Island" and prField("oiBanner") begins with "Find " and \
         the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland" and \
         the visible of image "oiBannerCard" of card 1 of stack "OrbIsland" and the visible of image "oiBannerRibbon" of card 1 of stack "OrbIsland", \
         prField("oiBannerTitle") && prField("oiBanner")
   prCheck "the words lie over their pictures, and all of it under the map", \
         the layer of image "oiBannerCard" of card 1 of stack "OrbIsland" < the layer of image "oiBannerRibbon" of card 1 of stack "OrbIsland" and \
         the layer of image "oiBannerRibbon" of card 1 of stack "OrbIsland" < the layer of field "oiBannerTitle" of card 1 of stack "OrbIsland" and \
         the layer of image "oiBannerCard" of card 1 of stack "OrbIsland" < the layer of field "oiBanner" of card 1 of stack "OrbIsland" and \
         the layer of image "oiHintBar" of card 1 of stack "OrbIsland" < the layer of field "oiHint" of card 1 of stack "OrbIsland" and \
         the layer of image "oiBossPlate" of card 1 of stack "OrbIsland" < the layer of field "oiBossBar" of card 1 of stack "OrbIsland" and \
         the layer of field "oiHint" of card 1 of stack "OrbIsland" < the layer of group "oiMap" of card 1 of stack "OrbIsland" and \
         the layer of image "b3kView" of card 1 of stack "OrbIsland" < the layer of image "oiBannerCard" of card 1 of stack "OrbIsland", \
         the layer of image "oiBannerCard" of card 1 of stack "OrbIsland" && the layer of field "oiBanner" of card 1 of stack "OrbIsland" && \
         the layer of group "oiMap" of card 1 of stack "OrbIsland"
   -- a title too long for the ribbon: smaller, on its one line. Until
   -- 2026-12-03 it wrapped at its largest size and its second line was
   -- cut off under the ribbon ("Clockwork Works complete!" in Kenney's
   -- Future, on Windows; no font file loads on this engine, so the title
   -- here is a wide one in the window's own font)
   put oiCardText() into tName
   oiCard "MMMMMMMM WWWWWWWW MMMMMMM complete!" & return & "Orbs 12 / 12", 2600
   prCheck "a title too long for the ribbon is made smaller, and stays on its one line", \
         the textSize of field "oiBannerTitle" of card 1 of stack "OrbIsland" < 20 and \
         the formattedWidth of field "oiBannerTitle" of card 1 of stack "OrbIsland" <= the width of field "oiBannerTitle" of card 1 of stack "OrbIsland" and \
         the formattedHeight of field "oiBannerTitle" of card 1 of stack "OrbIsland" < 34, \
         the textSize of field "oiBannerTitle" of card 1 of stack "OrbIsland" && the formattedWidth of field "oiBannerTitle" of card 1 of stack "OrbIsland" && \
         the formattedHeight of field "oiBannerTitle" of card 1 of stack "OrbIsland"
   oiCard tName, 2600
   prCheck "and a short one is back at its largest", the textSize of field "oiBannerTitle" of card 1 of stack "OrbIsland" is 20 and \
         prField("oiBannerTitle") is "Orb Island", the textSize of field "oiBannerTitle" of card 1 of stack "OrbIsland"
   put true into tOk
   put empty into tBad
   set the itemDelimiter to comma
   repeat for each item tName in oiArtNames()
      get oiArt(tName)
      if it is empty or (tName ends with ".png" and byte 2 to 4 of it is not "PNG") then
         put false into tOk
         put tName & space after tBad
      end if
   end repeat
   prCheck "every picture and font of the game's art unpacks (" & the number of items of oiArtNames() & ")", \
         tOk and the number of items of oiArtNames() > 30 and "tex/grass.png" is among the items of oiArtNames(), tBad
   prCheck "a hint's keys are the words that are keys: F, then X", \
         oiHintKeys("F puts it down. X throws it: at a foe, a crate, a lever or a dizzy boss!") is "key/f" & return & "key/x", \
         oiHintKeys("F puts it down. X throws it: at a foe, a crate, a lever or a dizzy boss!")
   prCheck "never a letter inside a word, and Jump is the space bar when there is room", \
         oiHintKeys("A fox, a foe and an exit.") is empty and oiHintKeys("Jump over the wave!") is "key/space" and \
         oiHintKeys("It is dizzy! Jump on it, or throw a crate at it (F, then X).") is "key/f" & return & "key/x", \
         oiHintKeys("Jump over the wave!") && oiHintKeys("It is dizzy! Jump on it, or throw a crate at it (F, then X).")
   -- (a new isle is a new window, so the stamp is never under the count
   -- of isles: asked of the map, not written here as a number, which was
   -- wrong the day the fourteenth isle was built)
   prCheck "the chrome carries its version stamp", the uOiUIVersion of stack "OrbIsland" is a number and \
         the uOiUIVersion of stack "OrbIsland" >= prTiles() and prTiles() >= 14, the uOiUIVersion of stack "OrbIsland" && prTiles()
   -- (the footer said "Twelve isles" over a map of thirteen: the Windows
   -- IDE, 2026-12-04. The word is asked of the game's own count now, and
   -- the count is asked of the map here)
   prCheck "the footer counts the isles the map has", prTiles() >= 13 and \
         the text of field "uiFooter" of card 1 of stack "OrbIsland" contains " " & prCountWord(prTiles()) & " isles of orbs", \
         prTiles() && oiIslesWord() && the text of field "uiFooter" of card 1 of stack "OrbIsland"
   -- (3.0) full screen: the window becomes the view, in the screen's shape,
   -- the panel hidden and the orbs over the view's corner; and back
   prCheck "button oiFull is built", there is a button "oiFull" of card 1 of stack "OrbIsland", empty
   oiFullEnter "1920,1080"
   prCheck "full screen makes the window the view, in a 16:9 screen's shape", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "0,0,811,456" and \
         the width of stack "OrbIsland" is 811 and the height of stack "OrbIsland" is 456, \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" && the width of stack "OrbIsland" && the height of stack "OrbIsland"
   prCheck "and hides the panel and the title band", the visible of field "oiScore" of card 1 of stack "OrbIsland" is false and \
         the visible of field "uiTitle" of card 1 of stack "OrbIsland" is false and the visible of button "oiFull" of card 1 of stack "OrbIsland" is false, empty
   prCheck "the orbs and hearts come over the view's corner", there is a field "oiFullHud" of card 1 of stack "OrbIsland" and \
         the visible of field "oiFullHud" of card 1 of stack "OrbIsland" and line 1 of field "oiFullHud" of card 1 of stack "OrbIsland" begins with "Orbs", \
         prField("oiFullHud")
   prCheck "the map is centred on the view, its ground over all of it", \
         the rect of button "oiMapPlay" of card 1 of stack "OrbIsland" is "646,14,774,54" and \
         the rect of graphic "oiMapBack" of card 1 of stack "OrbIsland" is "0,0,811,456", \
         the rect of button "oiMapPlay" of card 1 of stack "OrbIsland" && the rect of graphic "oiMapBack" of card 1 of stack "OrbIsland"
   prCheck "the title card is centred on it too", the rect of image "oiBannerCard" of card 1 of stack "OrbIsland" is "155,176,655,336", \
         the rect of image "oiBannerCard" of card 1 of stack "OrbIsland"
   oiFullLeave
   prCheck "leaving full screen puts the window back", the width of stack "OrbIsland" is 1104 and the height of stack "OrbIsland" is 640 and \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "16,58,784,514" and \
         the visible of field "oiScore" of card 1 of stack "OrbIsland" and the visible of button "oiFull" of card 1 of stack "OrbIsland" and \
         the visible of field "oiFullHud" of card 1 of stack "OrbIsland" is false, \
         the width of stack "OrbIsland" && the height of stack "OrbIsland" && the rect of image "b3kView" of card 1 of stack "OrbIsland"
   prCheck "and the map and the title card where they were", the rect of button "oiMapPlay" of card 1 of stack "OrbIsland" is "640,72,768,112" and \
         the rect of graphic "oiMapBack" of card 1 of stack "OrbIsland" is "16,58,784,514" and \
         the rect of image "oiBannerCard" of card 1 of stack "OrbIsland" is "150,234,650,394", \
         the rect of button "oiMapPlay" of card 1 of stack "OrbIsland" && the rect of image "oiBannerCard" of card 1 of stack "OrbIsland"
   -- a squarer screen: the view is the map's 768 wide and taller
   oiFullEnter "1024,768"
   prCheck "on a 4:3 screen the view is 768 by 576", the rect of image "b3kView" of card 1 of stack "OrbIsland" is "0,0,768,576", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland"
   oiFullLeave
   -- (3.6) laid out for a film: the view is the film's own size, a pixel
   -- of picture to a pixel of film, and the screen is not asked for (the
   -- window may be a hidden one); never smaller than the window's view
   oiFullEnter "1280,720", true
   prCheck "laid out for a film, the view is the film's size and the screen is not asked for", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "0,0,1280,720" and \
         the width of stack "OrbIsland" is 1280 and the height of stack "OrbIsland" is 720 and \
         the fullscreen of stack "OrbIsland" is false and oiViewRect() is "0,0,1280,720" and \
         the visible of field "oiFullHud" of card 1 of stack "OrbIsland", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" && the width of stack "OrbIsland" && the height of stack "OrbIsland"
   oiFullLeave
   prCheck "and leaving it puts the window back", the width of stack "OrbIsland" is 1104 and the height of stack "OrbIsland" is 640 and \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "16,58,784,514", \
         the width of stack "OrbIsland" && the height of stack "OrbIsland" && the rect of image "b3kView" of card 1 of stack "OrbIsland"
   oiFullEnter "640,360", true
   prCheck "a film smaller than the window's view has the window's view", the rect of image "b3kView" of card 1 of stack "OrbIsland" is "0,0,768,456", \
         the rect of image "b3kView" of card 1 of stack "OrbIsland"
   oiFullLeave
   -- the keys: F11 fills the screen (the server engine's own, or 16:9), Esc leaves
   dispatch "functionKey" to stack "OrbIsland" with 11
   prCheck "F11 fills the screen", oiViewRect() begins with "0,0,", oiViewRect()
   dispatch "escapeKey" to stack "OrbIsland"
   prCheck "and Esc goes back to the window", oiViewRect() is "16,58,768,456" and \
         the rect of image "b3kView" of card 1 of stack "OrbIsland" is "16,58,784,514", oiViewRect()
   -- the view's card has no soft shadow (the engine redrew it under every
   -- frame: 10 ms a frame in the web player); the side panel keeps its own,
   -- which shows this engine reads the property at all
   prCheck "no soft shadow under the view", prShadowSize("oiViewCard") is 0, prShadowSize("oiViewCard")
   prCheck "the side panel keeps its soft shadow", prShadowSize("oiSide") is 10, prShadowSize("oiSide")
   -- smooth edges are dropped only in a web page, where render3dxt draws
   -- on one thread inside the frame
   prCheck "this engine is not a web page", oiOnWeb() is false, the platform
   prCheck "in a web page the game would ask audioxt for an 80 ms sound buffer", oiWebBufferAsk() is "window.audioxtWebBuffer = 80", oiWebBufferAsk()
   prCheck "the game spends each frame's time in equal steps", b3kStepMode() is "smooth", b3kStepMode()
   prCheck "and gives the browser a turn each frame, so a web page's sound plays smoothly", b3kBrowserTurns() is true, b3kBrowserTurns()
   -- the dark-appearance rule: a control that leaves its colours to the
   -- appearance draws light words in the dark one, white on the light page
   put empty into tBad
   repeat with tI = 1 to the number of fields of card 1 of stack "OrbIsland"
      if the foregroundColor of field tI of card 1 of stack "OrbIsland" is empty then
         put the short name of field tI of card 1 of stack "OrbIsland" & " (text) " after tBad
      end if
      if the opaque of field tI of card 1 of stack "OrbIsland" and \
            the backgroundColor of field tI of card 1 of stack "OrbIsland" is empty then
         put the short name of field tI of card 1 of stack "OrbIsland" & " (fill) " after tBad
      end if
   end repeat
   repeat with tI = 1 to the number of buttons of card 1 of stack "OrbIsland"
      put the short name of button tI of card 1 of stack "OrbIsland" into tName
      if tName is not "Probe" then
         if the foregroundColor of button tI of card 1 of stack "OrbIsland" is empty then
            put tName & " (text) " after tBad
         end if
         if the style of button tI of card 1 of stack "OrbIsland" is not "checkbox" and \
               the backgroundColor of button tI of card 1 of stack "OrbIsland" is empty then
            put tName & " (fill) " after tBad
         end if
      end if
   end repeat
   prCheck "every field and button sets its own colours", tBad is empty, tBad
   prCheck "the page is the kit's ground colour", the backgroundColor of card 1 of stack "OrbIsland" is "240,242,246", \
         the backgroundColor of card 1 of stack "OrbIsland"
   prCheck "a world runs", b3kWorld() is not empty and b3kIsRunning() is true, b3kWorld() && b3kIsRunning()
   if pR3 then
      prCheck "render3dxt draws", b3kRenderer() is "render3dxt", b3kRenderer()
      -- where a real graphics card draws from the start (2.5), the words
      -- name it instead (prGpuWords checks them)
      if b3kGpuDraws() then
         prCheck "off the web it names the graphics card that draws", oiRendererWords() begins with "The graphics card draws (", oiRendererWords()
      else
         prCheck "off the web it promises smooth edges", oiRendererWords() is "render3dxt draws: textured, lit and glowing, smooth edges.", oiRendererWords()
      end if
   else
      prCheck "box3dxt's own renderer draws", b3kRenderer() is "box3dxt", b3kRenderer()
   end if
   prCheck "the renderer button names it", the label of button "oiRender" of card 1 of stack "OrbIsland" is ("Renderer: " & b3kRenderer() & " (V)"), \
         the label of button "oiRender" of card 1 of stack "OrbIsland"
   prCheck "the HUD counts 26 orbs to find", prField("oiScore") is "Orbs  0 / 26", prField("oiScore")
   prCheck "the status line invites the hunt", prStatus() begins with "Find the 26 golden orbs.", prStatus()
   prCheck "and it is green", the foregroundColor of field "uiStatus" of card 1 of stack "OrbIsland" is "23,128,63", \
         the foregroundColor of field "uiStatus" of card 1 of stack "OrbIsland"
   repeat for each item tName in "hub,arm,lift,sky lift,wrecking ball,jump pad,first domino,hill,sail 0,sail 90,beacon beam," & \
         "sea north,sea south,sea west,sea east"
      prCheck "the island has its " & tName, b3kThingNamed(tName) is not empty, tName
   end repeat
   repeat for each item tName in "A,B,C,D,E,F,G,H,I,J,K,L,M,N,O,P,Q,R,S,T,U,V,W,X,Y,Z"
      prCheck "the island has its orb " & tName, b3kThingNamed("orb " & tName) is not empty, tName
   end repeat
   put b3kThingCount() into tCount
   prCheck "the island is 263 things with the player (16 of them creatures)", tCount is 263, tCount
   prCheck "C may drop sixty more", oiMaxThings() is 321, oiMaxThings()
   prCheck "the player stands at the start", b3kPlayer() is not empty and \
         prNear(b3kX(b3kPlayer()), 0, 0.01) and prNear(b3kZ(b3kPlayer()), 22, 0.01), b3kPosition(b3kPlayer())
   prCheck "the player walks faster than the Kit's default", b3kPlayerGet("moveSpeed") is 6.5, b3kPlayerGet("moveSpeed")
   prCheck "a drag of the view turns the camera", b3kCamDragged() is false and \
         the hilite of button "oiLook" of card 1 of stack "OrbIsland" is true, \
         the hilite of button "oiLook" of card 1 of stack "OrbIsland"
   b3kPause
end prBuild

function prOpenWorlds
   local tI, tN
   put 0 into tN
   repeat with tI = 1 to 11
      if oiWorldOpen(tI) then add 1 to tN
   end repeat
   return tN
end prOpenWorlds

-- the heroes whose buttons on the map can be pressed
function prOpenHeroes
   local tHero, tN
   put 0 into tN
   repeat for each item tHero in "explorer,cat,dog,bunny,panda,penguin,fox,tiger,bee,pig,monkey"
      if the enabled of button ("oiHero" & tHero) of card 1 of stack "OrbIsland" and oiHeroOpen(tHero) then add 1 to tN
   end repeat
   return tN
end prOpenHeroes

function prMapHas pText
   local tI
   repeat with tI = 1 to 11
      if prField("oiMapText" & tI) contains pText then return true
   end repeat
   return false
end prMapHas

command prDraw
   local tSky, tGround
   prSteps 1
   prCheck "a frame paints the whole view", \
         the number of bytes of the imageData of image "b3kView" of card 1 of stack "OrbIsland" is 768 * 456 * 4, \
         the number of bytes of the imageData of image "b3kView" of card 1 of stack "OrbIsland"
   put prPixel(384, 4) into tSky
   prCheck "the top of the view is the evening sky", prNear(item 1 of tSky, 238, 6) and prNear(item 2 of tSky, 196, 6) and prNear(item 3 of tSky, 160, 6), tSky
   put prPixel(300, 440) into tGround
   prCheck "the bottom of the view is grass", item 2 of tGround > item 1 of tGround and item 2 of tGround > item 3 of tGround, tGround
end prDraw

command prWalk
   local tZ0, tZ1
   put b3kZ(b3kPlayer()) into tZ0
   b3kInputInject "w"
   prSteps 60
   b3kInputInject empty
   prSteps 30
   put b3kZ(b3kPlayer()) into tZ1
   prCheck "W walks the player north, away from the camera", tZ1 < tZ0 - 3, tZ0 && tZ1
   prCheck "walking into orb A collects it", b3kThingNamed("orb A") is empty and prField("oiScore") is "Orbs  1 / 26", \
         prField("oiScore") && b3kThingNamed("orb A")
   prCheck "the status line counts it", prStatus() is "Orb found: 1 of 26.", prStatus()
   prCheck "walking north faces north", prNear(abs(b3kPlayerFacing()), 180, 20), b3kPlayerFacing()
end prWalk

-- the player put down on an orb, which a touch collects
command prTouchOrb pLetter
   local tOrb, tP
   put b3kThingNamed("orb " & pLetter) into tOrb
   put b3kPosition(tOrb) into tP
   b3kPlayerRespawn item 1 of tP, item 2 of tP, item 3 of tP
   prSteps 4
   prCheck "touching orb " & pLetter & " collects it", tOrb is not empty and b3kThingNamed("orb " & pLetter) is empty, \
         tOrb && tP && b3kPosition(b3kPlayer())
end prTouchOrb

-- orb B is collected by prOrbLamps, the same way, just before
command prOrbs
   local tLetter, tTime
   repeat for each item tLetter in "C,D,E,F,G,H,I,J,K,L,M,N,O,P,Q,R,S,T,U,V,W,X,Y,Z"
      prTouchOrb tLetter
   end repeat
   prCheck "the HUD shows all 26", prField("oiScore") is "Orbs  26 / 26", prField("oiScore")
   prCheck "the banner shows the time", the visible of field "oiBanner" of card 1 of stack "OrbIsland" is true and \
         oiCardText() begins with "All 26 orbs in" and prField("oiBannerTitle") begins with "All 26 orbs in", oiCardText()
   prCheck "and the status line too", prStatus() begins with "Every orb found in", prStatus()
   put prField("oiTime") into tTime
   prSteps 60
   prCheck "the clock stops at the last orb", prField("oiTime") is tTime, tTime && prField("oiTime")
end prOrbs

-- Version 2.5.1: while a graphics card draws with render3dxt 0.3.0 or
-- later, the orbs nearest the player hang small warm lamps, and what
-- shines glows (bloom). Only a real card is chosen by the game, which no
-- test machine has, so the card is asked for here as "gpu" (Mesa's
-- llvmpipe stands in for one) and the game's own look for it, oiGpuLook,
-- is put on as oiQualitySet puts it on. Where render3dxt is older, or
-- absent, or the processor draws, no orb hangs a lamp. Orb B is collected
-- here in every case (prOrbs collects the rest), so a found orb's lamp is
-- seen to leave it.
command prOrbLamps pR3
   local tAny, tErr, tWorld, tWant, tSeen, tN, tWas
   -- where a real card draws from the start (2.5), the processor is asked
   -- for first, and the card again at the end, as the game had it
   put b3kGpuDraws() into tWas
   if tWas is true then
      b3kUseGpu "cpu"
      prSteps 30
   end if
   put false into tAny
   if pR3 is true and b3kRenderer() is "render3dxt" then
      try
         put r3GpuIsAvailable() into tAny
      catch tErr
         put false into tAny
      end try
   end if
   prCheck "no orb hangs a lamp while the processor draws", oiOrbLamps() is empty and not b3kGpuDraws(), oiOrbLamps()
   if tAny is not true then
      prInfo "no GPU at all here: the orbs' lamps were not shown"
      prTouchOrb "B"
      prSteps 30
      prCheck "and none once an orb is found", oiOrbLamps() is empty, oiOrbLamps()
      exit prOrbLamps
   end if
   put the number of lines of b3kLamps() into tWorld
   b3kUseGpu "gpu"
   oiGpuLook
   prCheck "the card's look asks for the halo", b3kBloom() is "2.2,0.12,1", b3kBloom()
   prSteps 30
   if b3kMaxLamps() <= 7 then
      prCheck "with a render3dxt before 0.3.0 no orb hangs a lamp, even while a GPU draws", \
            b3kGpuDraws() and oiOrbLamps() is empty, b3kGpuDraws() && oiOrbLamps()
      prTouchOrb "B"
   else
      put prOrbsNearest() into tWant
      put prOrbsLit() into tSeen
      put the number of lines of oiOrbLamps() into tN
      prInfo "orb lamps " & tN & " of " & b3kMaxLamps() & " (the world's own " & tWorld & "): " & prLine(tSeen)
      prCheck "while a GPU draws, the nearest orbs hang lamps", b3kGpuDraws() and tN > 0 and tSeen is tWant, \
            prLine(tSeen) && "not" && prLine(tWant)
      prCheck "no more than eight, and the world's own lamps are all still there", \
            tN <= 8 and the number of lines of b3kLamps() is tWorld + tN, tN && the number of lines of b3kLamps()
      prCheck "render3dxt lights them all", item 6 of r3LiveCounts() is 1 + tWorld + tN, r3LiveCounts()
      prTouchOrb "B"
      put prOrbsNearest() into tWant
      put prOrbsLit() into tSeen
      prCheck "a found orb's lamp moves to the next nearest", tSeen is tWant and the number of lines of oiOrbLamps() > 0, \
            prLine(tSeen) && "not" && prLine(tWant)
   end if
   b3kUseGpu "cpu"
   prSteps 30
   prCheck "and once the processor draws again, they go", oiOrbLamps() is empty and \
         the number of lines of b3kLamps() is tWorld, oiOrbLamps() && the number of lines of b3kLamps()
   if tWas is true then
      b3kUseGpu "auto"
      prSteps 30
   end if
end prOrbLamps

-- the orbs still to find within 30 m of the player, at most eight, the
-- nearest; one a line, sorted (what oiTickOrbLamps should choose)
function prOrbsNearest
   local tP, tLetter, tOrb, tQ, tD, tList, tOut, tLine, tN
   put b3kPosition(b3kPlayer()) into tP
   repeat for each item tLetter in "A,B,C,D,E,F,G,H,I,J,K,L,M,N,O,P,Q,R,S,T,U,V,W,X,Y,Z"
      put b3kThingNamed("orb " & tLetter) into tOrb
      if tOrb is empty then next repeat
      put b3kPosition(tOrb) into tQ
      put (item 1 of tQ - item 1 of tP) ^ 2 + (item 2 of tQ - item 2 of tP) ^ 2 + (item 3 of tQ - item 3 of tP) ^ 2 into tD
      if tD > 900 then next repeat
      put tD & comma & tOrb & return after tList
   end repeat
   sort lines of tList numeric by item 1 of each
   put 0 into tN
   repeat for each line tLine in tList
      add 1 to tN
      if tN > 8 then exit repeat
      put item 2 of tLine & return after tOut
   end repeat
   sort lines of tOut
   return tOut
end prOrbsNearest

-- the orbs the lamps light, one a line, sorted
function prOrbsLit
   local tLamp, tOut
   repeat for each line tLamp in oiOrbLamps()
      put oiOrbLampOrb(tLamp) & return after tOut
   end repeat
   sort lines of tOut
   return tOut
end prOrbsLit

command prFall
   local tCrate
   b3kPlayerRespawn 40, 1, 40
   prSteps 150
   prCheck "a fall into the sea is counted", prField("oiTime") ends with "Falls  1", prField("oiTime")
   prCheck "and puts the player back at the start", prNear(b3kX(b3kPlayer()), 0, 0.5) and prNear(b3kZ(b3kPlayer()), 22, 0.5) and \
         prNear(b3kY(b3kPlayer()), 0.8, 0.3), b3kPosition(b3kPlayer())
   prCheck "and says so", prStatus() begins with "Into the sea!", prStatus()
   put line 1 of b3kOverlapSphere(4.1, 0.425, 18, 0.2) into tCrate
   prCheck "a crate stands in the pyramid", tCrate is not empty and b3kKind(tCrate) is "box", tCrate && b3kKind(tCrate)
   b3kMoveTo tCrate, 40, 3, 40
   prSteps 150
   prCheck "a crate that falls into the sea is gone", b3kIsThing(tCrate) is false, b3kIsThing(tCrate)
end prFall

command prPad
   local tTop, tI
   b3kPlayerRespawn 0, 0.85, -16
   put -99 into tTop
   put 1 into tI
   repeat while tI <= 8
      prSteps 1
      put max(tTop, item 2 of b3kVelocity(b3kPlayer())) into tTop
      add 1 to tI
   end repeat
   prCheck "the jump pad throws the player up", tTop > 8, tTop
   prSteps 30
   prCheck "high into the air", b3kY(b3kPlayer()) > 3.5, b3kY(b3kPlayer())
   prSteps 90
end prPad

command prToys
   local tLift, tLow, tHigh, tY, tArm, tA, tB, tTurn, tBall, tFast, tFar, tP
   put b3kThingNamed("lift") into tLift
   put 99 into tLow
   put -99 into tHigh
   repeat 60 times
      prSteps 10
      put b3kY(tLift) into tY
      put min(tLow, tY) into tLow
      put max(tHigh, tY) into tHigh
   end repeat
   prCheck "the lift rides from the ground to the tower top", tLow < 0.3 and tHigh > 4.85, tLow && tHigh
   put b3kThingNamed("arm") into tArm
   put b3kYaw(tArm) into tA
   prSteps 30
   put b3kYaw(tArm) into tB
   put tB - tA into tTurn
   if tTurn > 180 then subtract 360 from tTurn
   if tTurn < -180 then add 360 to tTurn
   prCheck "the sweeper turns about 45 degrees a second", abs(tTurn) > 15 and abs(tTurn) < 30, tA && tB
   prCheck "and stays at its height", prNear(b3kY(tArm), 0.45, 0.05), b3kY(tArm)
   put b3kThingNamed("wrecking ball") into tBall
   put 0 into tFast
   put 0 into tFar
   repeat 12 times
      prSteps 10
      put max(tFast, b3kSpeed(tBall)) into tFast
      put b3kPosition(tBall) into tP
      put max(tFar, sqrt((item 1 of tP + 12) ^ 2 + (item 2 of tP - 5.2) ^ 2 + (item 3 of tP + 14) ^ 2)) into tFar
   end repeat
   prCheck "the wrecking ball swings", tFast > 2, tFast
   prCheck "and its rope holds it within 4.5 m of the hook", tFar < 4.6, tFar
end prToys

command prKick
   local tCrate, tP, tHV, tHub
   b3kPlayerRespawn 0, 1, 22
   b3kCamOrbit 0, 24, 9.5
   prSteps 45
   put line 1 of b3kOverlapSphere(5, 0.425, 18, 0.2) into tCrate
   prCheck "a crate to kick", tCrate is not empty, tCrate
   put b3kPosition(tCrate) into tP
   put b3kProject(item 1 of tP, item 2 of tP, item 3 of tP) into tHV
   prCheck "the crate is on the view", item 1 of tHV > 16 and item 1 of tHV < 784 and item 2 of tHV > 58 and item 2 of tHV < 514, tHV
   oiKick item 1 of tHV, item 2 of tHV
   prSteps 1
   prCheck "a click on a crate kicks it", b3kSpeed(tCrate) > 3, b3kSpeed(tCrate)
   put b3kThingNamed("hub") into tHub
   put b3kProject(0, 0.9, 0) into tHV
   oiKick item 1 of tHV, item 2 of tHV
   oiKick 400, 62
   prSteps 1
   prCheck "a click on scenery or sky moves nothing", b3kSpeed(tHub) is 0 and b3kFrameError() is empty, b3kSpeed(tHub)
end prKick

command prBlast
   b3kPlayerRespawn 5, 1, 21.5
   b3kInputInject "w"
   prSteps 8
   b3kInputInject empty
   prSteps 30
   prCheck "a crate pyramid stands still before the blast", prFastestNear(5, 1, 18, 2.5) < 0.5, prFastestNear(5, 1, 18, 2.5)
   b3kResume
   oiBlast
   b3kPause
   prSteps 2
   prCheck "X blasts what is in front of the player", prFastestNear(5, 1, 18, 3) > 2, prFastestNear(5, 1, 18, 3)
end prBlast

command prDrop
   local tCount
   put b3kThingCount() into tCount
   b3kResume
   oiDropCrates
   b3kPause
   prCheck "C drops five things", b3kThingCount() is tCount + 5, tCount && b3kThingCount()
   b3kResume
   repeat 20 times
      oiDropCrates
   end repeat
   b3kPause
   prCheck "C stops sixty things past the island", b3kThingCount() >= oiMaxThings() and b3kThingCount() < oiMaxThings() + 5, b3kThingCount()
   prCheck "and says why", prStatus() begins with "That is plenty", prStatus()
   prSteps 60
   prCheck "ninety things fall and settle without a frame error", b3kFrameError() is empty, prLine(b3kFrameError())
end prDrop

command prRenderers pR3
   local tGround
   if pR3 then
      -- back to the start first, so the camera frames the island as it did
      -- for the first frame (prDraw): the blast and the crates leave the
      -- player anywhere, and once left falling past the island's edge, with
      -- nothing but sky behind the bottom of the view (2026-11-21)
      b3kPlayerRespawn 0, 1, 22
      prSteps 60
      b3kCamOrbit 0, 24, 9.5
      prSteps 30
      oiNextRenderer
      prCheck "V's handler swaps to box3dxt's renderer", b3kRenderer() is "box3dxt", b3kRenderer()
      prCheck "and the button says so", the label of button "oiRender" of card 1 of stack "OrbIsland" is "Renderer: box3dxt (V)", \
            the label of button "oiRender" of card 1 of stack "OrbIsland"
      prSteps 2
      put prPixel(300, 440) into tGround
      prCheck "box3dxt's renderer draws the island", b3kFrameError() is empty and \
            not (prNear(item 1 of tGround, 238, 6) and prNear(item 2 of tGround, 196, 6) and prNear(item 3 of tGround, 160, 6)), \
            tGround && b3kPosition(b3kPlayer())
      dispatch "keyDown" to stack "OrbIsland" with "v"
      prCheck "the V key swaps back to render3dxt", b3kRenderer() is "render3dxt", b3kRenderer()
   else
      oiNextRenderer
      prCheck "V without render3dxt keeps box3dxt's renderer", b3kRenderer() is "box3dxt", b3kRenderer()
      prCheck "and says render3dxt is not loaded", prStatus() begins with "render3dxt is not loaded", prStatus()
   end if
end prRenderers

-- G cycles the picture's quality: auto, smooth, fast, then the graphics
-- card where a real one can draw (render3dxt 0.2.0 on: b3kGpuAvailable),
-- then auto again. Without a real card the cycle is the three it always
-- was, and no card draws whichever is chosen. Since 2.5 the game STARTS on
-- the card where a real one can draw (nothing before this presses G), and
-- reaching auto without one says why.
command prGraphics pR3
   local tSeen, tLabel, tWant, tI, tDraws, tStart, tWhy
   put word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" into tStart
   if b3kGpuAvailable() then
      put "gpu" into tWant
   else
      put "auto" into tWant
   end if
   prCheck "Graphics starts on the graphics card exactly where a real one can draw", tStart is tWant, tStart && "not" && tWant
   prCheck "and the card draws from the start exactly then", b3kGpuDraws() is (tWant is "gpu"), b3kGpuDraws()
   repeat 4 times
      if word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" is "auto" then exit repeat
      dispatch "keyDown" to stack "OrbIsland" with "g"
   end repeat
   prCheck "Graphics starts at auto", the label of button "oiGfx" of card 1 of stack "OrbIsland" is "Graphics: auto (G)", \
         the label of button "oiGfx" of card 1 of stack "OrbIsland"
   put empty into tSeen
   put empty into tDraws
   repeat with tI = 1 to 4
      dispatch "keyDown" to stack "OrbIsland" with "g"
      prSteps 2
      put word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" into tLabel
      put tLabel & comma after tSeen
      put ((tLabel is "gpu") is b3kGpuDraws()) & comma after tDraws
      if tLabel is "auto" then put prStatus() into tWhy
   end repeat
   if b3kGpuAvailable() then
      put "smooth,fast,gpu,auto," into tWant
   else
      put "smooth,fast,auto,smooth," into tWant
   end if
   prInfo "Graphics cycle " & tSeen & " (a real graphics card: " & b3kGpuAvailable() & ")"
   prCheck "G cycles the quality, the graphics card only where a real one draws", tSeen is tWant, tSeen && "not" && tWant
   prCheck "and the card draws exactly while gpu is chosen", tDraws is "true,true,true,true,", tDraws
   -- reaching auto: where render3dxt draws and no real card can, the line
   -- says why (an older render3dxt has no GPU renderer; a newer one names
   -- what it found or why it found nothing); everywhere else just "auto"
   if b3kRenderer() is "render3dxt" and not b3kGpuAvailable() then
      prCheck "reaching auto says why no graphics card draws", tWhy begins with "Graphics: auto. No " or \
            tWhy is "Graphics: auto. This render3dxt has no GPU renderer (0.2.0 adds one).", tWhy
   else
      prCheck "reaching auto says only that", tWhy is "Graphics: auto.", tWhy
   end if
   prInfo "Graphics at auto: " & tWhy
   prGpuWords
   repeat 4 times
      if word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" is "auto" then exit repeat
      dispatch "keyDown" to stack "OrbIsland" with "g"
   end repeat
   prCheck "and back at auto, the processor draws", b3kGpuDraws() is false, b3kGpuDraws()
end prGraphics

-- (3.2) The ground and the water wear Kenney's pictures: the first island
-- a look of its own and the other isles' sea, and "auto" gives the
-- pictures up, before the smooth edges, when a frame is too slow for them.
-- prGraphics leaves the quality at auto and the processor drawing.
command prPictures pR3
   local tNames, tSea, tWith, tPlain, tI, tDiff, tSumA, tSumB, tLabel, tShown, tN, tEarlier, tNoise, tCosts
   put b3kTextures() into tNames
   prCheck "the ground's pictures are named to the Kit", "tex/grass.png" is among the lines of tNames and "tex/water.png" is among the lines of tNames \
         and "tex/rock.png" is among the lines of tNames and the number of lines of tNames >= 12, prLine(tNames)
   prCheck "auto shows them on a desktop", b3kTexturesShown() is true, b3kTexturesShown()
   prCheck "the first island's sea is the disc the other isles have", oiState("sea") is not empty, oiState("sea")
   put b3kThingNamed("sea north") into tSea
   prCheck "and its strips are seen only in box3dxt's own picture", tSea is not empty and b3kIsVisible(tSea) is (b3kRenderer() is not "render3dxt"), tSea && b3kIsVisible(tSea)
   -- the picture with them and without: a different picture where
   -- render3dxt draws, and as bright (the Kit lightens a colour by its
   -- picture's mean); the same picture where box3dxt's renderer does
   -- (the camera is given the time to come to rest first)
   b3kPlayerRespawn 0, 0.9, 20
   b3kCamOrbit 0, 30, 14
   prSteps 90
   b3kPause
   prSteps 3
   -- what moves by itself in three frames (a crate still rocking, a spark)
   -- is counted first, from two pictures taken the same way
   put the imageData of image "b3kView" of card 1 of stack "OrbIsland" into tEarlier
   prSteps 3
   put the imageData of image "b3kView" of card 1 of stack "OrbIsland" into tWith
   b3kShowTextures false
   -- (render3dxt draws behind the game: the frame after a change may be
   -- one begun before it)
   prSteps 3
   put the imageData of image "b3kView" of card 1 of stack "OrbIsland" into tPlain
   b3kShowTextures true
   put 0 into tDiff
   put 0 into tNoise
   put 0 into tSumA
   put 0 into tSumB
   put 0 into tN
   -- every 37th pixel of the lowest quarter, where there is only grass
   -- (higher up, orbs bob and clouds drift from one frame to the next)
   put 768 * 342 * 4 + 1 into tI
   repeat while tI < 768 * 456 * 4 - 4
      add 1 to tN
      add byteToNum(byte tI + 2 of tWith) to tSumA
      add byteToNum(byte tI + 2 of tPlain) to tSumB
      if abs(byteToNum(byte tI + 2 of tWith) - byteToNum(byte tI + 2 of tPlain)) > 3 then add 1 to tDiff
      if abs(byteToNum(byte tI + 2 of tWith) - byteToNum(byte tI + 2 of tEarlier)) > 3 then add 1 to tNoise
      add 148 to tI
   end repeat
   prInfo "the island with its pictures and without, " & b3kRenderer() & ": " & tDiff & " of " & tN & " pixels differ (" & tNoise & \
         " between two pictures with them), green " & round(tSumA / tN, 1) & " and " & round(tSumB / tN, 1)
   if pR3 then
      -- (the picture is a pattern a few levels either side of the colour:
      -- about a sixth of the pixels are more than three levels off it)
      prCheck "the grass wears a picture where render3dxt draws", tDiff > tNoise + tN / 12, tDiff && tNoise && tN
      prCheck "and is as bright with it as without", abs(tSumA - tSumB) < 0.06 * tSumB, round(tSumA / tN, 1) && round(tSumB / tN, 1)
   else
      -- its picture never had them: hiding them changes no grass
      prCheck "box3dxt's own renderer draws the same grass either way", tDiff <= 2 * tNoise + tN / 50, tDiff && tNoise && tN
   end if
   b3kPause
   -- G: smooth keeps them, fast drops them, auto has them back
   put empty into tShown
   repeat 4 times
      dispatch "keyDown" to stack "OrbIsland" with "g"
      put word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" into tLabel
      put tLabel & "=" & b3kTexturesShown() & comma after tShown
      if tLabel is "auto" then exit repeat
   end repeat
   if b3kGpuAvailable() then
      prCheck "smooth and the graphics card show the pictures, fast hides them", tShown is "smooth=true,fast=false,gpu=true,auto=true,", tShown
   else
      prCheck "smooth shows the pictures, fast hides them, auto has them back", tShown is "smooth=true,fast=false,auto=true,", tShown
   end if
   -- What "auto" may give up, it measures first: three pictures drawn
   -- each way, and everything left as it was
   oiQualityMeasure
   put oiState("costs") into tCosts
   prInfo "three pictures of the island with the pictures and smooth edges, without the pictures, without the smooth edges, ms: " & tCosts
   prCheck "auto can measure what the pictures and the smooth edges cost", the number of items of tCosts is 3 and item 1 of tCosts >= 1 and \
         item 2 of tCosts >= 1 and item 3 of tCosts >= 1 and b3kTexturesShown() is true and oiState("smooth") is 2, tCosts && b3kTexturesShown() && oiState("smooth")
   -- A slow machine at auto. The game judges twice a second by its own
   -- clock, which only a frame moves, so each frame stepped here is told
   -- of three slower ones as well (prSlow); and the costs are given, where
   -- the test's machine would measure its own. First a machine whose
   -- frames are long for another reason (a big screen to fill): neither
   -- costs much, and nothing is given up however slow the frames
   oiQualityAssume "90,84,80"
   prSteps 200
   prSlow 60, 700, "pics"
   prCheck "auto gives nothing up where little would be gained", b3kTexturesShown() is true and oiState("smooth") is 2 and oiState("picsgone") is false, \
         b3kTexturesShown() && oiState("smooth") && oiState("picsgone")
   -- a choice by hand starts afresh. A machine where the smooth edges
   -- are what costs (the test's own is one): they go, the pictures stay
   prAutoAgain
   prCheck "a choice made by hand has auto measure afresh", oiState("costs") is empty, oiState("costs")
   oiQualityAssume "90,80,45"
   prSteps 200
   prSlow 60, 400, "smooth"
   prSlow 60, 400, "pics"
   prCheck "where the smooth edges are what costs, they go and the pictures stay", oiState("smooth") is 1 and b3kTexturesShown() is true and \
         oiState("picsgone") is false, oiState("smooth") && b3kTexturesShown() && oiState("picsgone")
   -- and one where both cost a good part of a picture, the pictures
   -- more: the pictures first, then the smooth edges
   prAutoAgain
   oiQualityAssume "90,60,66"
   prSteps 200
   prSlow 60, 400, "pics"
   prCheck "auto gives the pictures up when frames stay slow and they cost the most", b3kTexturesShown() is false and oiState("picsgone") is true, \
         b3kTexturesShown() && oiState("picsgone")
   prCheck "before it gives up the smooth edges", oiState("smooth") is 2, oiState("smooth")
   prSlow 60, 500, "smooth"
   prCheck "which go next, if frames are still slow", oiState("smooth") is 1 and b3kTexturesShown() is false, oiState("smooth") && b3kTexturesShown()
   -- a new world this launch keeps the pictures off
   oiGoWorld 2
   b3kPause
   prCheck "and the next isle is begun without them", b3kTexturesShown() is false, b3kTexturesShown()
   -- an isle's ground is made a piece a frame, and its frames are long for
   -- that alone: slow frames while it is made, and for three seconds
   -- after, give nothing up
   if pR3 then
      prAutoAgain
      oiQualityAssume "90,60,66"
      oiGoWorld 3
      b3kPause
      put 0 into tN
      repeat while oiGroundLeft() > 0 and tN < 3000
         prSlow 60, 1, "never"
         add 1 to tN
      end repeat
      -- (judged from the isle's first frame, they would go some 330
      -- frames in: three seconds' grace, three more of slow frames)
      prSlow 60, 300, "pics"
      prCheck "auto judges no frame while an isle's ground is being made", b3kTexturesShown() is true and tN > 30, b3kTexturesShown() && tN
      prSlow 60, 400, "pics"
      prCheck "(they do go once it is made and frames stay slow)", b3kTexturesShown() is false, b3kTexturesShown()
   end if
   oiGoWorld 1
   b3kPause
   prAutoAgain
   prCheck "a choice made by hand tries them again", b3kTexturesShown() is true and oiState("picsgone") is false and oiState("smooth") is 2, \
         b3kTexturesShown() && oiState("picsgone") && oiState("smooth")
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prPictures

-- G until the quality is auto again: a choice made by hand
command prAutoAgain
   repeat 4 times
      dispatch "keyDown" to stack "OrbIsland" with "g"
      if word 2 of the label of button "oiGfx" of card 1 of stack "OrbIsland" is "auto" then exit repeat
   end repeat
end prAutoAgain

-- up to pFrames frames, each told of three of pMs as well, until pUntil:
-- "pics" the pictures hidden, "nopics" shown again, "smooth" the smooth
-- edges gone, "nosmooth" back; anything else runs every frame
command prSlow pMs, pFrames, pUntil
   repeat pFrames times
      oiTickQuality pMs
      oiTickQuality pMs
      oiTickQuality pMs
      prSteps 1
      if pUntil is "pics" and not b3kTexturesShown() then exit repeat
      if pUntil is "nopics" and b3kTexturesShown() then exit repeat
      if pUntil is "smooth" and oiState("smooth") is 1 then exit repeat
      if pUntil is "nosmooth" and oiState("smooth") is 2 then exit repeat
   end repeat
end prSlow

-- What the game says while a graphics card draws: Under the hood's first
-- line, and the words that name the card. Only a real card is chosen by
-- the game, which no test machine has, so the card is asked for here as
-- "gpu", which takes a processor standing in for one (Mesa's llvmpipe):
-- the words are the game's either way. Skipped where no GPU at all can
-- draw (box3dxt's renderer, a render3dxt before 0.2.0, RENDER3DXT_GPU=off).
command prGpuWords
   local tAny, tErr, tLine
   put false into tAny
   if b3kRenderer() is "render3dxt" then
      try
         put r3GpuIsAvailable() into tAny
      catch tErr
         put false into tAny
      end try
   end if
   if tAny is not true then
      prCheck "Under the hood says nothing of a GPU where none draws", not (line 1 of prField("oiStats") contains "GPU"), line 1 of prField("oiStats")
      prInfo "no GPU at all here: the words while one draws were not shown"
      exit prGpuWords
   end if
   b3kUseGpu "gpu"
   oiHud
   put line 1 of prField("oiStats") into tLine
   prCheck "while a GPU draws, Under the hood says so", b3kGpuDraws() and tLine contains "render3dxt on the GPU", tLine
   prCheck "and the words name the graphics card", oiRendererWords() begins with "The graphics card draws (" and \
         not (oiRendererWords() contains "()"), oiRendererWords()
   prInfo oiRendererWords()
   b3kUseGpu "cpu"
   oiHud
   put line 1 of prField("oiStats") into tLine
   prCheck "and not once the processor draws again", not b3kGpuDraws() and not (tLine contains "GPU"), tLine
end prGpuWords

-- ---------------------------------------------------------------------
-- 3.2: an isle seen for the first time opens with its tour (the game's
-- oiSweepBegin): four shots, the keys not the hero's, a key of play ends it
-- ---------------------------------------------------------------------
-- how far apart two places are across the ground
function prFlat pA, pB
   set the itemDelimiter to comma
   if item 1 of pA is not a number or item 1 of pB is not a number then return 1e9
   return sqrt((item 1 of pA - item 1 of pB) ^ 2 + (item 3 of pA - item 3 of pB) ^ 2)
end prFlat

-- a tour stepped to its end: "shots,frames,frames behind rock", and where
-- each shot looked as it began in pSpots
function prSweepRun @pSpots
   local tShots, tWas, tF, tBad, tE, tT
   set the itemDelimiter to comma
   put oiState("sweep") into tWas
   put tWas into tShots
   put b3kCamTarget() into pSpots[tWas]
   put 0 into tF
   put 0 into tBad
   repeat while oiState("sweep") is not empty and tF < 1500
      b3kStepOnce
      add 1 to tF
      if oiState("sweep") is empty then exit repeat
      if oiState("sweep") is not tWas then
         put oiState("sweep") into tWas
         put "." & tWas after tShots
         put b3kCamTarget() into pSpots[tWas]
      end if
      put b3kCamEye() into tE
      put b3kCamTarget() into tT
      get b3kRayHit(item 1 of tT, item 2 of tT, item 3 of tT, item 1 of tE - item 1 of tT, item 2 of tE - item 2 of tT, item 3 of tE - item 3 of tT)
      if it is not empty then
         if b3kNameOf(it) begins with "ground " then add 1 to tBad
      end if
   end repeat
   return tShots & comma & tF & comma & tBad
end prSweepRun

command prSweep pR3
   local tHome, tNow, tP, tQ, tSpots, tRun, tI, tOk, tLeft, tShip, tA, tQuay, tU, tAcross, tNear, tSides, tOff
   set the itemDelimiter to comma
   -- the game's own camera at the start of Castle Heights, to compare with
   oiGoWorld 3
   b3kPause
   prCheck "with the tours off an isle begins with its title card", oiState("sweep") is empty and not oiSweeps() and \
         the visible of field "oiBanner" of card 1 of stack "OrbIsland", oiState("sweep")
   prSteps 30
   put b3kCamYaw() & comma & b3kCamPitch() & comma & b3kCamDistance() & comma & b3kCamTarget() into tHome
   oiSetSweeps true
   oiGoWorld 3
   b3kPause
   prCheck "an isle seen for the first time opens with its tour", oiState("sweep") is 1 and oiSweeps(), oiState("sweep")
   prCheck "its name is on the ribbon along the top of the view, and no paper lies over the view", \
         the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland" and prField("oiBannerTitle") is oiWorldTitle(3) and \
         the visible of image "oiBannerRibbon" of card 1 of stack "OrbIsland" and \
         not the visible of field "oiBanner" of card 1 of stack "OrbIsland" and not the visible of image "oiBannerCard" of card 1 of stack "OrbIsland" and \
         the bottom of image "oiBannerRibbon" of card 1 of stack "OrbIsland" < the top of image "b3kView" of card 1 of stack "OrbIsland" + 120, \
         the rect of image "oiBannerRibbon" of card 1 of stack "OrbIsland"
   put b3kPosition(b3kPlayer()) into tP
   b3kInputInject "w"
   prSteps 40
   b3kInputInject empty
   put b3kPosition(b3kPlayer()) into tQ
   prCheck "during it the keys do not have the hero", prFlat(tP, tQ) < 0.05, tP && tQ
   prCheck "and the foot of the view says what to do, and how to skip", oiHint() contains ("Find " & oiState("need") & " orbs") and \
         oiHint() ends with "Space skips.", oiHint()
   -- behind the map it waits, and has its ribbon back after
   oiMapShow
   prCheck "the map hides its ribbon", not the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland", empty
   oiMapHide
   b3kPause
   prCheck "and back from the map it goes on, its ribbon there again", oiState("sweep") is 1 and \
         the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland" and not the visible of field "oiBanner" of card 1 of stack "OrbIsland", oiState("sweep")
   put prSweepRun(tSpots) into tRun
   prCheck "its four shots come in order, and it is over in twelve seconds", item 1 of tRun is "1.2.3.4" and item 2 of tRun < 680, tRun
   prCheck "the second looks along the way, far from the start", prFlat(tSpots[2], oiState("start")) > 30, tSpots[2]
   prCheck "the third at the gate home", prFlat(tSpots[3], oiState("goal")) < 1, tSpots[3] && oiState("goal")
   prCheck "the last at the hero again", prFlat(tSpots[4], b3kPosition(b3kPlayer())) < 0.5, tSpots[4]
   prCheck "in no frame of it is the camera behind rock", item 3 of tRun is 0, tRun
   prCheck "its time is not time played", prField("oiTime") begins with "Time  0.0 s", prField("oiTime")
   prCheck "when it is over the isle counts as seen, and the ribbon is gone", oiState("sweep") is empty and oiState("swept") and \
         not the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland" and not the visible of image "oiBannerRibbon" of card 1 of stack "OrbIsland", oiState("sweep")
   prSteps 30
   put b3kCamYaw() & comma & b3kCamPitch() & comma & b3kCamDistance() & comma & b3kCamTarget() into tNow
   put true into tOk
   repeat with tI = 1 to 6
      if not prNear(item tI of tNow, item tI of tHome, 0.05) then put false into tOk
   end repeat
   prCheck "and the camera is the game's own, where it would have been without", tOk, tNow && "want" && tHome
   prCheck "the hint is the game's own again", not (oiHint() contains "skips"), oiHint()
   put b3kPosition(b3kPlayer()) into tP
   b3kInputInject "w"
   prSteps 40
   b3kInputInject empty
   prCheck "and the keys have the hero", prFlat(tP, b3kPosition(b3kPlayer())) > 1, tP && b3kPosition(b3kPlayer())
   prCheck "and the time runs", not (prField("oiTime") begins with "Time  0.0 s"), prField("oiTime")
   -- seen once: Restart and a second visit begin as they always did
   dispatch "keyDown" to stack "OrbIsland" with "r"
   b3kPause
   prCheck "Restart does not show it again: the title card as ever", oiState("sweep") is empty and \
         the visible of field "oiBanner" of card 1 of stack "OrbIsland" and oiCardText() contains "Find", oiState("sweep")
   oiGoWorld 3
   b3kPause
   prCheck "nor does a second visit", oiState("sweep") is empty, oiState("sweep")
   -- a key of play ends it at once; a key of the settings does not
   oiGoWorld 5
   b3kPause
   prSteps 20
   dispatch "rawKeyDown" to stack "OrbIsland" with 103
   prCheck "a key of the settings does not end a tour", oiState("sweep") is 1, oiState("sweep")
   -- Space held from the press that skips, as a finger holds it
   put b3kPosition(b3kPlayer()) into tP
   b3kInputInject "space"
   dispatch "rawKeyDown" to stack "OrbIsland" with 32
   prCheck "Space ends it at once: the game's own camera, the ribbon gone", oiState("sweep") is empty and oiState("swept") and \
         prNear(b3kCamPitch(), 22, 0.01) and prNear(b3kCamDistance(), 10.5, 0.01) and prFlat(b3kCamTarget(), tP) < 0.05 and \
         not the visible of field "oiBannerTitle" of card 1 of stack "OrbIsland", oiState("sweep") && b3kCamPitch() && b3kCamDistance() && b3kCamTarget()
   prSteps 8
   put b3kPosition(b3kPlayer()) into tQ
   b3kInputInject empty
   prCheck "and the press that skipped is not a jump", abs(item 2 of tQ - item 2 of tP) < 0.05 and abs(item 2 of b3kVelocity(b3kPlayer())) < 0.5, tP && tQ && b3kVelocity(b3kPlayer())
   b3kInputInject "w"
   prSteps 40
   b3kInputInject empty
   prCheck "the keys have the hero two frames on", prFlat(tP, b3kPosition(b3kPlayer())) > 1, tP && b3kPosition(b3kPlayer())
   -- a click on the view, and the pad's buttons of play
   oiGoWorld 4
   b3kPause
   prSteps 5
   dispatch "mouseUp" to image "b3kView" of card 1 of stack "OrbIsland" with 1
   prCheck "a click on the view ends a tour", oiState("sweep") is empty and oiState("swept"), oiState("sweep")
   oiGoWorld 6
   b3kPause
   prSteps 5
   oiPadButton "start"
   if b3kIsPaused() is false then b3kPause
   oiPadButton "start"
   b3kPause
   put (oiState("sweep") is 1) into tOk
   oiPadButton "south"
   prCheck "the pad's Start does not end one, its A does (and is not a jump)", tOk and oiState("sweep") is empty, tOk && oiState("sweep")
   -- the first island has no path: its second shot is the island from above
   oiGoWorld 1
   b3kPause
   prCheck "the first island has its tour too", oiState("sweep") is 1 and prField("oiBannerTitle") is oiWorldTitle(1), oiState("sweep")
   put empty into tSpots
   put prSweepRun(tSpots) into tRun
   prCheck "four shots, the second over the middle of the island, the third at its gate home", item 1 of tRun is "1.2.3.4" and \
         prFlat(tSpots[2], "0,0,0") < 0.5 and prFlat(tSpots[3], oiState("goal")) < 1 and item 3 of tRun is 0, tRun && tSpots[2] && tSpots[3]
   -- rock in a shot's way: no isle has any today (2026-12-04), so a wall
   -- of ground is set down beside the hero, where the first shot's camera
   -- stands. The camera is raised over it within half a second.
   oiGoWorld 8
   b3kPause
   put b3kPosition(b3kPlayer()) into tP
   put b3kCamPitch() into tNow
   b3kAddStaticBox item 1 of tP + 3.5, item 2 of tP + 1.2, item 3 of tP, 0.6, 4, 16, "120,120,130"
   b3kName the result, "ground wall of the test"
   prSteps 40
   put 0 into tI
   repeat 70 times
      b3kStepOnce
      put b3kCamEye() into tQ
      put b3kCamTarget() into tHome
      get b3kRayHit(item 1 of tHome, item 2 of tHome, item 3 of tHome, item 1 of tQ - item 1 of tHome, item 2 of tQ - item 2 of tHome, item 3 of tQ - item 3 of tHome)
      if it is not empty then
         if b3kNameOf(it) begins with "ground " then add 1 to tI
      end if
   end repeat
   prCheck "rock in a shot's way: the camera is raised over it", oiState("sweep") is 1 and tI is 0 and b3kCamPitch() > tNow + 15, tI && tNow && b3kCamPitch()
   oiSweepSkip
   if pR3 then
      -- a shot waits for its ground: render3dxt's is made a piece or two a
      -- frame, nearest the start first. Time passed with no frame made
      -- (so no ground), the first shot goes on past its 2.4 seconds, and
      -- the second begins all the same four seconds later.
      oiGoWorld 11
      b3kPause
      put oiGroundLeft() into tLeft
      repeat 30 times
         oiTickSweep 100
      end repeat
      prCheck "a shot goes on while the next one's ground is not made", tLeft > 100 and oiGroundLeft() is tLeft and oiState("sweep") is 1, tLeft && oiGroundLeft() && oiState("sweep")
      repeat 36 times
         oiTickSweep 100
      end repeat
      prCheck "for four seconds at most", oiState("sweep") is 2, oiState("sweep")
      oiSweepSkip
      -- and with its frames stepped, the ground is there before each shot
      oiSetSweeps false
      oiSetSweeps true
      oiGoWorld 12
      b3kPause
      put empty into tSpots
      put prSweepRun(tSpots) into tRun
      prCheck "stepped, an isle of ground has its four shots and all its ground", item 1 of tRun is "1.2.3.4" and oiGroundLeft() is 0 and item 3 of tRun is 0, tRun && oiGroundLeft()
   end if
   -- (3.6) Galleon Skies: the stretch its tour shows goes aboard the
   -- corsair at her quay. The camera that kept behind the way went down
   -- her keel, through her sails (they are not solid, so nothing looked
   -- for them) and into her hold: a second of black in a film of the
   -- game, 2026-12-04. She is looked at whole now, from abeam, on the
   -- side her quay is not. The measure is where the eye is in her frame.
   oiGoWorld 13
   b3kPause
   -- and in full screen the corner's readout lay over the ribbon with
   -- the isle's name (the same film): out of sight while a tour runs
   oiFullEnter "1920,1080"
   prCheck "in full screen a tour has the view to itself: the corner's readout is out of the ribbon's way", oiState("sweep") is 1 and \
         the visible of field "oiFullHud" of card 1 of stack "OrbIsland" is false and the visible of image "oiBannerRibbon" of card 1 of stack "OrbIsland", \
         oiState("sweep") && the visible of field "oiFullHud" of card 1 of stack "OrbIsland"
   oiFullLeave
   put oiState("sweepship") into tShip
   prCheck "Galleon Skies' tour finds the ship its way goes aboard", item 1 of tShip is not empty and b3kIsThing(item 1 of tShip), tShip
   if item 1 of tShip is not empty and b3kIsThing(item 1 of tShip) then
      put b3kPosition(item 1 of tShip) into tP
      put item 2 of tShip * pi / 180 into tA
      -- her quay: the way within 12 m of her middle that is not aboard her
      put 0 into tQuay
      put 0 into tU
      repeat while tU <= oiPathLength()
         put oiPathPlace(tU) into tQ
         if prFlat(tQ, tP) < 12 then
            put (item 1 of tQ - item 1 of tP) * cos(tA) - (item 3 of tQ - item 3 of tP) * sin(tA) into tAcross
            if abs(tAcross) > 3 then add tAcross to tQuay
         end if
         add 2 to tU
      end repeat
      put 0 into tI
      put 999 into tNear
      put 0 into tSides
      put 0 into tOff
      repeat 1500 times
         if oiState("sweep") is empty or oiState("sweep") > 2 then exit repeat
         b3kStepOnce
         if oiState("sweep") is not 2 then next repeat
         add 1 to tI
         put b3kCamEye() into tQ
         put (item 1 of tQ - item 1 of tP) * cos(tA) - (item 3 of tQ - item 3 of tP) * sin(tA) into tAcross
         put min(tNear, abs(tAcross)) into tNear
         if tAcross > 0 then
            add 1 to tSides
         else
            subtract 1 from tSides
         end if
         put max(tOff, prFlat(b3kCamTarget(), tP)) into tOff
      end repeat
      prCheck "its second shot looks at her, the eye never nearer her keel than 10 m", tI > 100 and tOff < 0.5 and tNear >= 10, tI && tOff && tNear
      prCheck "from the side her quay is not, in every frame of it", tQuay is not 0 and abs(tSides) is tI and tSides * tQuay < 0, tSides && tI && tQuay
   end if
   oiFullEnter "1920,1080"
   put (oiState("sweep") is not empty and the visible of field "oiFullHud" of card 1 of stack "OrbIsland" is false) into tOk
   oiSweepSkip
   prCheck "and the readout is back the moment the tour is over", tOk and oiState("sweep") is empty and \
         the visible of field "oiFullHud" of card 1 of stack "OrbIsland", tOk && oiState("sweep") && the visible of field "oiFullHud" of card 1 of stack "OrbIsland"
   oiFullLeave
   prCheck "no frame of a tour threw", b3kFrameError() is empty, prLine(b3kFrameError())
   -- off again: the checks below play from an isle's first frame
   oiSetSweeps false
   oiGoWorld 9
   b3kPause
   prCheck "turned off, an isle not seen yet begins without one", oiState("sweep") is empty and not oiSweeps() and not oiState("swept"), oiState("sweep") && oiState("swept")
   -- and the first island again, paused, as the checks below expect it
   oiGoWorld 1
   b3kPause
end prSweep

command prButtonsAndKeys
   dispatch "mouseUp" to button "oiPause" of card 1 of stack "OrbIsland" with 1
   prCheck "the Pause button resumes a paused game", b3kIsPaused() is false and \
         the label of button "oiPause" of card 1 of stack "OrbIsland" is "Pause (P)", b3kIsPaused()
   dispatch "keyDown" to stack "OrbIsland" with "p"
   prCheck "P pauses it", b3kIsPaused() is true and \
         the label of button "oiPause" of card 1 of stack "OrbIsland" is "Resume (P)", b3kIsPaused()
   dispatch "mouseUp" to button "oiLook" of card 1 of stack "OrbIsland" with 1
   prCheck "the look box unticks", the hilite of button "oiLook" of card 1 of stack "OrbIsland" is false, \
         the hilite of button "oiLook" of card 1 of stack "OrbIsland"
   dispatch "mouseUp" to button "oiLook" of card 1 of stack "OrbIsland" with 1
   prCheck "and ticks again", the hilite of button "oiLook" of card 1 of stack "OrbIsland" is true, \
         the hilite of button "oiLook" of card 1 of stack "OrbIsland"
   dispatch "keyDown" to stack "OrbIsland" with "r"
   prCheck "R starts a new run", prField("oiScore") is "Orbs  0 / 26" and b3kThingCount() is 263 and b3kIsRunning() is true, \
         prField("oiScore") && b3kThingCount() && b3kIsRunning()
   prCheck "with the clock and falls at zero", prField("oiTime") is "Time  0.0 s      Falls  0", prField("oiTime")
   b3kPause
   prSteps 30
   dispatch "mouseUp" to button "oiRestart" of card 1 of stack "OrbIsland" with 1
   prCheck "the Restart button starts a new run", prField("oiScore") is "Orbs  0 / 26" and b3kThingCount() is 263, \
         prField("oiScore") && b3kThingCount()
   b3kPause
   dispatch "keyDown" to stack "OrbIsland" with "a"
   prCheck "a walking key is passed on, not eaten", it is "passed", it
end prButtonsAndKeys

-- ---------------------------------------------------------------------
-- version 1.4's three levels: the shore, the terraces (9 m) and the
-- summit (17 m). Each upper place is stood on (a player put there comes
-- to rest on its top), the lifts carry between them, the feather gives
-- a double jump, the second pad throws higher than the first and the
-- flying enemies knock the player back.
command prLevels
   local tY, tLift, tLow, tHigh, tE, tP, tFast, tI
   prCheck "a height names its level", oiTierAt(0.8) is 1 and oiTierAt(9.8) is 2 and oiTierAt(17.5) is 3, \
         oiTierAt(0.8) && oiTierAt(9.8) && oiTierAt(17.5)
   prCheck "and the levels have names", oiTierName(1) is "the shore" and oiTierName(2) is "the terraces" and \
         oiTierName(3) is "the summit", oiTierName(1) & "/" & oiTierName(2) & "/" & oiTierName(3)
   -- an orb's level is its height: T, on the west stair at 6.8 m, is the
   -- shore's; X, on the climb at 12 m, the terraces'
   prCheck "17 orbs on the shore, 6 on the terraces, 3 on the summit", \
         item 2 of oiTierOrbs(1) is 17 and item 2 of oiTierOrbs(2) is 6 and item 2 of oiTierOrbs(3) is 3, \
         oiTierOrbs(1) & "/" & oiTierOrbs(2) & "/" & oiTierOrbs(3)
   prCheck "and every one was found", item 1 of oiTierOrbs(1) is 17 and item 1 of oiTierOrbs(2) is 6 and \
         item 1 of oiTierOrbs(3) is 3, oiTierOrbs(1) & "/" & oiTierOrbs(2) & "/" & oiTierOrbs(3)
   -- stand on each upper place: "x,top,z,name,level"
   repeat for each line tP in "-21.8,4,-7.4,the first stair slab,1" & return & \
         "-25.5,8,-23,the last stair slab,2" & return & \
         "-18,9,-20,the west terrace,2" & return & \
         "14,9,-24,the east terrace,2" & return & \
         "-10.4,9,-21,the bridge's first slab,2" & return & \
         "6.2,9,-23.6,the bridge's last slab,2" & return & \
         "0.2,11.9,-31,the climb's last slab,2" & return & \
         "0.5,16.7,-38,the summit,3" & return & \
         "-3.4,18.3,-37,the fountain,3"
      b3kPlayerRespawn item 1 of tP, item 2 of tP + 1.2, item 3 of tP
      prSteps 45
      put b3kY(b3kPlayer()) into tY
      prCheck "the player stands on " & item 4 of tP, prNear(tY, item 2 of tP + 0.8, 0.25) and b3kPlayerOnGround(), \
            b3kPosition(b3kPlayer()) && b3kPlayerOnGround()
      prCheck "which is level " & item 5 of tP, oiTier() is item 5 of tP, oiTier()
   end repeat
   b3kFrame
   oiHud
   prCheck "the HUD names the level", line 1 of prField("oiLevel") is "On level 3, the summit", prLine(prField("oiLevel"))
   prCheck "and each level's orbs", line 2 of prField("oiLevel") is "shore  17 / 17     terraces  6 / 6     summit  3 / 3", \
         prLine(prField("oiLevel"))
   -- the two lifts
   repeat for each line tP in "upper lift,5,8.8" & return & "summit lift,12,16.5"
      put b3kThingNamed(item 1 of tP) into tLift
      put 99 into tLow
      put -99 into tHigh
      repeat 80 times
         prSteps 10
         put b3kY(tLift) into tY
         put min(tLow, tY) into tLow
         put max(tHigh, tY) into tHigh
      end repeat
      prCheck "the " & item 1 of tP & " rides from " & item 2 of tP & " m to " & item 3 of tP & " m", \
            tLift is not empty and tLow < item 2 of tP + 0.1 and tHigh > item 3 of tP - 0.1, tLift && tLow && tHigh
   end repeat
   -- the feather: one jump more in the air
   prCheck "the player starts without a jump in the air", b3kPlayerGet("airJumps") is 0, b3kPlayerGet("airJumps")
   b3kPlayerRespawn -21, 9.9, -23.5
   prSteps 4
   prCheck "the feather gives a double jump", b3kPlayerGet("airJumps") is 1 and b3kThingNamed("feather") is empty, \
         b3kPlayerGet("airJumps") && b3kThingNamed("feather")
   prCheck "and says so", "feather" is among the lines of oiSoundsPlayed(), prLine(oiSoundsPlayed())
   -- the second pad throws higher than the first (8 m/s)
   b3kPlayerRespawn 0.8, 4.6, -19.5
   put -99 into tFast
   repeat 10 times
      prSteps 1
      put max(tFast, item 2 of b3kVelocity(b3kPlayer())) into tFast
   end repeat
   prCheck "the high jump pad throws the player up fast", tFast > 11, tFast
   prSteps 30
   prCheck "level with the terraces", b3kY(b3kPlayer()) > 9, b3kY(b3kPlayer())
   prSteps 90
   -- a flying enemy: put the player in its way, and it is knocked back
   repeat for each item tE in "enemy bridge,enemy summit"
      put b3kThingNamed(tE) into tP
      prCheck "the " & tE & " flies", tP is not empty, tE
      if tP is empty then next repeat
      b3kPlayerRespawn b3kX(tP) + 0.6, b3kY(tP), b3kZ(tP)
      put 0 into tFast
      repeat 6 times
         prSteps 1
         put max(tFast, abs(item 1 of b3kVelocity(b3kPlayer())) + abs(item 3 of b3kVelocity(b3kPlayer()))) into tFast
      end repeat
      prCheck "the " & tE & " knocks the player back", tFast > 4, tFast
      prSteps 60
   end repeat
   prCheck "with an ouch", "ouch" is among the lines of oiSoundsPlayed(), prLine(oiSoundsPlayed())
   prCheck "reaching a level is announced", "tier" is among the lines of oiSoundsPlayed(), prLine(oiSoundsPlayed())
   -- the enemies glide to and fro
   put b3kThingNamed("enemy summit") into tE
   put b3kX(tE) into tLow
   put tLow into tHigh
   repeat 80 times
      prSteps 10
      put min(tLow, b3kX(tE)) into tLow
      put max(tHigh, b3kX(tE)) into tHigh
   end repeat
   prCheck "the summit's enemy patrols from one end to the other", tLow < -6.4 and tHigh > -0.4, tLow && tHigh
   -- the later checks jump as a player without the feather does
   b3kPlayerSet "airJumps", 0
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prLevels

-- ---------------------------------------------------------------------
-- The living island (version 1.5): gulls, songbirds, butterflies, fish
-- and the clouds. The creatures are not physics: each is a still sensor
-- far above the island, drawn where it is by its pose.
command prLife pAu
   local tThing, tOk, tAt, tNext, tYaw, tBad, tSong, tHome, tBest, tD, tI
   local tShown, tHidden, tLeaps, tDrift, tMax, tCam, tFlights
   prCheck "4 gulls, 5 songbirds, 5 butterflies and 2 fish", oiLifeCount("gull") is 4 and oiLifeCount("song") is 5 and \
         oiLifeCount("fly") is 5 and oiLifeCount("fish") is 2 and oiLifeCount() is 16, \
         oiLifeCount("gull") && oiLifeCount("song") && oiLifeCount("fly") && oiLifeCount("fish")
   put true into tOk
   repeat for each line tThing in oiLifeThings()
      if b3kKind(tThing) is not "sensor" or b3kType(tThing) is not "static" or not prNear(b3kY(tThing), 80, 0.001) then
         put false into tOk
         put tThing && b3kKind(tThing) && b3kType(tThing) && b3kY(tThing) into tBad
      end if
   end repeat
   prCheck "every creature is a still sensor 80 m up, out of everyone's reach", tOk, tBad
   -- a gull keeps to the sky over the island and flies the way it faces
   put true into tOk
   repeat for each line tThing in oiLifeThings("gull")
      repeat with tI = 0 to 40
         put oiGullAt(tThing, tI * 1.7) into tAt
         put oiGullAt(tThing, tI * 1.7 + 0.05) into tNext
         put item 4 of tAt into tYaw
         put atan2(item 1 of tNext - item 1 of tAt, item 3 of tNext - item 3 of tAt) * 180 / pi into tD
         put abs(tD - tYaw) mod 360 into tD
         if tD > 180 then put 360 - tD into tD
         if item 2 of tAt < 19 or item 2 of tAt > 31 or abs(item 1 of tAt) > 50 or abs(item 3 of tAt) > 50 or tD > 3 then
            put false into tOk
            put tAt && tD into tBad
         end if
      end repeat
   end repeat
   prCheck "the gulls wheel 19 to 31 m up over the island, facing the way they fly", tOk, tBad
   put true into tOk
   repeat for each line tThing in oiLifeThings("fly")
      repeat with tI = 0 to 60
         put oiFlyAt(tThing, tI * 0.83) into tAt
         -- above the grass (or the level it flutters over), wings beating
         -- within their swing
         if item 2 of tAt < 0.2 or (item 2 of tAt > 7 and item 2 of tAt < 9.2) or item 6 of tAt < -31 or item 6 of tAt > 81 then
            put false into tOk
            put tAt into tBad
         end if
      end repeat
   end repeat
   prCheck "the butterflies flutter above the ground, wings beating", tOk, tBad
   -- the camera at the start looks north: some life is in sight and posed,
   -- the rest hidden and left alone
   b3kPlayerRespawn 0, 1, 22
   b3kCamOrbit 0, 17, 10, 0, 1.8, 22
   prSteps 3
   put 0 into tShown
   put 0 into tHidden
   repeat for each line tThing in oiLifeThings()
      if oiLifeShown(tThing) and b3kIsVisible(tThing) then add 1 to tShown
      if not oiLifeShown(tThing) and not b3kIsVisible(tThing) then add 1 to tHidden
   end repeat
   prInfo "creatures in sight at the start: " & tShown & "; posed in the last frame: " & oiLifePosed()
   -- far life is posed every other picture and an unchanged pose not at
   -- all, so two pictures together pose some and never more than is seen
   prCheck "life in sight is drawn and posed", tShown > 0 and item 1 of oiLifePosed() + item 2 of oiLifePosed() > 0 and \
         item 1 of oiLifePosed() <= tShown and item 2 of oiLifePosed() <= tShown, tShown && oiLifePosed()
   prCheck "and life out of sight is hidden", tHidden > 0 and tShown + tHidden is 16, tShown && tHidden
   -- a songbird: the robin by the first stand of trees
   put 999 into tBest
   repeat for each line tThing in oiLifeThings("song")
      put oiLifeAt(tThing) into tAt
      put sqrt((item 1 of tAt + 7) ^ 2 + (item 3 of tAt - 22.5) ^ 2) into tD
      if tD < tBest then
         put tD into tBest
         put tThing into tSong
      end if
   end repeat
   prCheck "a songbird hops on the grass near its home", tBest < 1.5 and oiSongMode(tSong) is "ground" and \
         prNear(item 2 of oiLifeAt(tSong), 0.05, 0.16), tBest && oiSongMode(tSong) && oiLifeAt(tSong)
   put oiLifeAt(tSong) into tHome
   put item 1 of tHome & comma & item 3 of tHome into tHome
   put oiSongFlights() into tI
   b3kPlayerRespawn item 1 of tHome + 1.2, 1, item 2 of tHome
   prSteps 4
   prCheck "the player comes near and it flies off", oiSongMode(tSong) is "fly" and oiSongFlights() is tI + 1, \
         oiSongMode(tSong) && oiSongFlights()
   put oiSongFlights() into tFlights
   prCheck "calling", "chirp" is among the lines of oiSoundsPlayed(), prLine(oiSoundsPlayed())
   put 0 into tI
   repeat while oiSongMode(tSong) is "fly" and tI < 400
      prSteps 5
      add 5 to tI
   end repeat
   prCheck "up to the tip of a tree", oiSongMode(tSong) is "perch" and prNear(item 2 of oiLifeAt(tSong), item 2 of oiTreeTop(1), 0.01), \
         oiSongMode(tSong) && oiLifeAt(tSong) && oiTreeTop(1)
   -- while the player stays, it stays up there
   prSteps 400
   prCheck "where it stays while the player is near", oiSongMode(tSong) is "perch", oiSongMode(tSong)
   b3kPlayerRespawn 0, 1, 0
   put 0 into tI
   repeat while oiSongMode(tSong) is not "ground" and tI < 2400
      prSteps 10
      add 10 to tI
   end repeat
   prSteps 2
   put oiLifeAt(tSong) into tAt
   -- near its home (-7, 22.5), where it lands within 0.4 m and never hops
   -- more than 1.4 m from: not near where it was found, which can itself be
   -- 1.4 m off on the far side (a CI run found it 1.7 m away, 2026-11-28)
   prCheck "once the player has gone it comes back down", oiSongMode(tSong) is "ground" and \
         sqrt((item 1 of tAt + 7) ^ 2 + (item 3 of tAt - 22.5) ^ 2) < 1.5 and prNear(item 2 of tAt, 0.05, 0.16), \
         oiSongMode(tSong) && tAt && tI
   -- counted, not looked for: the summit's bird, sent up when the enemy
   -- test before this stood beside it, comes down at a time of its own
   -- choosing and was once caught in the air here (2026-12-03)
   prCheck "and the birds the player never went near stayed on the ground", oiSongFlights() is tFlights, \
         oiSongFlights() && tFlights
   -- the fish: two more leaps, with splashes
   put oiFishLeaps() into tLeaps
   put 0 into tI
   repeat while oiFishLeaps() < tLeaps + 2 and tI < 1500
      prSteps 10
      add 10 to tI
   end repeat
   prCheck "fish leap from the sea", oiFishLeaps() >= tLeaps + 2, oiFishLeaps() && tI
   prCheck "with a splash", "splash" is among the lines of oiSoundsPlayed(), prLine(oiSoundsPlayed())
   put true into tOk
   repeat for each line tThing in oiLifeThings("fish")
      put oiLifeAt(tThing) into tAt
      if tAt is not empty then
         -- off the shore, and never higher than 2.5 m over the sea
         if max(abs(item 1 of tAt), abs(item 3 of tAt)) < 32 or item 2 of tAt > -1.6 then
            put false into tOk
            put tAt into tBad
         end if
      end if
   end repeat
   prCheck "off the shore, a leap never higher than 2.5 m over the sea", tOk, tBad
   -- the clouds drift, a little
   put 0 into tMax
   put true into tOk
   repeat with tI = 1 to 4
      put 0 into tD
      repeat while tD <= 300
         put oiCloudDrift(tI, tD) into tDrift
         if abs(item 1 of tDrift) > 9 or abs(item 2 of tDrift) > 4 then put false into tOk
         put max(tMax, abs(item 1 of tDrift)) into tMax
         add 7 to tD
      end repeat
   end repeat
   prCheck "the clouds drift to and fro, never more than 9 m", tOk and tMax > 6, tMax
   if pAu is true then
      prCheck "the birds' calls are made once, as samples", oiCallOf("chirp") > 0 and oiCallOf("gull") > 0, \
            oiCallOf("chirp") && oiCallOf("gull")
      prCheck "a chirp is three short whistles", prNear(auSoundLength(oiCallOf("chirp")), 0.315, 0.01), auSoundLength(oiCallOf("chirp"))
      prCheck "a gull's cry, under half a second", prNear(auSoundLength(oiCallOf("gull")), 0.42, 0.01), auSoundLength(oiCallOf("gull"))
      prCheck "calls were heard", oiCallsHeard() > 0, oiCallsHeard()
      -- after a minute of birdsong and splashes, only the last few still
      -- play: each is freed once it is done, apart from the game's sounds
      prCheck "and freed once played, never piling up", oiCallVoices() <= 6, oiCallVoices()
   else
      prCheck "without audioxt the birds are silent, and nothing throws", oiCallOf("chirp") is 0, oiCallOf("chirp")
   end if
   -- a picture drawn now, with still things skipped, is the one placing
   -- every thing's nodes again gives
   b3kDraw
   put the imageData of image "b3kView" of card 1 of stack "OrbIsland" into tCam
   b3kSync
   prCheck "skipping still things leaves the picture as placing them all again gives it", \
         the imageData of image "b3kView" of card 1 of stack "OrbIsland" is tCam, "the pictures differ"
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prLife

-- ---------------------------------------------------------------------
-- the music: a tune audioxt composes each session in an offline engine
command prMusic pAu
   local tEngine, tData, tPeak, tI, tV, tOther
   if pAu is not true then
      prCheck "without audioxt there is no tune", oiMusicSound() is 0 and oiMusicSecs() is 0, oiMusicSound() && oiMusicSecs()
      dispatch "keyDown" to stack "OrbIsland" with "n"
      prCheck "and N says why", prStatus() begins with "No music", prStatus()
      exit prMusic
   end if
   prInfo "composing the tune took " & oiMusicMs() & " ms"
   prCheck "the tune is made", oiMusicSound() > 0, oiMusicSound()
   prCheck "eight bars of eight 0.3 s steps", prNear(oiMusicSecs(), 19.2, 0.01), oiMusicSecs()
   prCheck "it loops", auSoundIsLooping(oiMusicSound()) is true, auSoundIsLooping(oiMusicSound())
   prCheck "and plays", auSoundIsPlaying(oiMusicSound()) is true, auSoundIsPlaying(oiMusicSound())
   prCheck "softly, under the game's sounds", prNear(auSoundVolume(oiMusicSound()), 0.32, 0.001), auSoundVolume(oiMusicSound())
   prCheck "the music button says it is on", the label of button "oiMusic" of card 1 of stack "OrbIsland" is "Music: on (N)", \
         the label of button "oiMusic" of card 1 of stack "OrbIsland"
   -- the samples themselves: as long as the steps, loud enough, not clipped
   put auEngineCreateOffline(22050, 1) into tEngine
   put oiMusicCompose(tEngine) into tData
   put 0 into tPeak
   put 1 into tI
   repeat while tI < the number of bytes of tData
      put byteToNum(byte tI of tData) + 256 * byteToNum(byte tI + 1 of tData) into tV
      if tV >= 32768 then subtract 65536 from tV
      put max(tPeak, abs(tV)) into tPeak
      add 98 to tI
   end repeat
   prCheck "the tune is 64 steps of 6615 samples", the number of bytes of tData is 64 * 6615 * 2, the number of bytes of tData
   prCheck "it is heard and not clipped", tPeak > 6000 and tPeak < 32000, tPeak
   prCheck "the offline engine has given back every voice", auEngineSoundCount(tEngine) is 0, auEngineSoundCount(tEngine)
   put oiMusicCompose(tEngine) into tOther
   auEngineFree tEngine
   prCheck "each composing is a new tune", tOther is not tData and the number of bytes of tOther is the number of bytes of tData, \
         the number of bytes of tOther
   dispatch "keyDown" to stack "OrbIsland" with "n"
   prCheck "N stops the music", auSoundIsPlaying(oiMusicSound()) is false and \
         the label of button "oiMusic" of card 1 of stack "OrbIsland" is "Music: off (N)", \
         auSoundIsPlaying(oiMusicSound()) && the label of button "oiMusic" of card 1 of stack "OrbIsland"
   dispatch "mouseUp" to button "oiMusic" of card 1 of stack "OrbIsland" with 1
   prCheck "and the Music button plays it again", auSoundIsPlaying(oiMusicSound()) is true and \
         the label of button "oiMusic" of card 1 of stack "OrbIsland" is "Music: on (N)", \
         auSoundIsPlaying(oiMusicSound()) && the label of button "oiMusic" of card 1 of stack "OrbIsland"
end prMusic

-- ---------------------------------------------------------------------
-- the sound: audioxt's silent test device when audioxt is loaded (a test
-- machine may have no sound card), and a harmless "none" when it is not
command prSound pAu
   if pAu is true then
      oiSoundStart -1
      prCheck "with audioxt the game makes an audio engine", oiSoundOn() is true, oiSoundOn()
      prCheck "and the sound button says it is on", the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: on (M)", \
            the label of button "oiSound" of card 1 of stack "OrbIsland"
   else
      prCheck "without audioxt the game is silent", oiSoundOn() is false, oiSoundOn()
      prCheck "and the sound button says so", the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: none (M)", \
            the label of button "oiSound" of card 1 of stack "OrbIsland"
   end if
end prSound

-- the orbs bob only in view (version 1.6), before any is found: from the
-- start view (looking north over the island) and turned round (out to
-- sea), each time after eight frames, every orb in sight and near has
-- bobbed in the last two, one in sight and far in the last four, and none
-- out of sight in the eight
command prOrbBob
   local tNorth, tSouth
   b3kPlayerRespawn 0, 1, 22
   b3kCamOrbit 0, 17, 10, 0, 1.8, 22
   prSteps 11
   put prOrbBobSeen() into tNorth
   b3kCamOrbit 180, 17, 10, 0, 1.8, 22
   prSteps 11
   put prOrbBobSeen() into tSouth
   b3kCamOrbit 0, 17, 10, 0, 1.8, 22
   prSteps 2
   prInfo "orbs near, far and out of sight, looking north: " & item 1 to 3 of tNorth & "; looking out to sea: " & item 1 to 3 of tSouth
   prCheck "an orb bobs in view, a far one less often, and none out of sight", item 4 of tNorth is empty and item 4 of tSouth is empty and \
         item 1 of tNorth + item 2 of tNorth > 0 and item 3 of tSouth > 0, tNorth && tSouth
end prOrbBob

-- "near,far,out,the orbs that broke the rule" for the view now
function prOrbBobSeen
   local tE, tFwd, tL, tOrb, tAt, tD, tNear, tFar, tOut, tBad, tB
   put b3kCamEye() into tE
   put oiViewFwd() into tFwd
   set the itemDelimiter to comma
   put 0 into tNear
   put 0 into tFar
   put 0 into tOut
   repeat for each item tL in "A,B,C,D,E,F,G,H,I,J,K,L,M,N,O,P,Q,R,S,T,U,V,W,X,Y,Z"
      put b3kThingNamed("orb " & tL) into tOrb
      if tOrb is empty then next repeat
      put oiOrbAt(tOrb) into tAt
      put oiLifeSight(item 1 of tAt, item 2 of tAt, item 3 of tAt, tE, tFwd, 84) into tD
      put oiOrbBobbed(tOrb) into tB
      if tD < 0 then
         add 1 to tOut
         if item 1 of tB > item 2 of tB - 8 then
            put tL & ":out/" & item 1 of tB & "/" & item 2 of tB & " " after tBad
         end if
      else if tD <= 24 then
         add 1 to tNear
         if item 1 of tB < item 2 of tB - 1 then
            put tL & ":near/" & item 1 of tB & "/" & item 2 of tB & " " after tBad
         end if
      else
         add 1 to tFar
         if item 1 of tB < item 2 of tB - 3 then
            put tL & ":far/" & item 1 of tB & "/" & item 2 of tB & " " after tBad
         end if
      end if
   end repeat
   return tNear & comma & tFar & comma & tOut & comma & tBad
end prOrbBobSeen

-- the late-afternoon look: lamps, glowing orbs that pulse, the sea
command prLook pR3
   local tOrb, tGlow, tSea
   -- (the orbs' own lamps, which only a real graphics card draws from the
   -- start, version 2.5.1, are counted apart)
   prCheck "the island hangs six lamps", the number of lines of b3kLamps() - the number of lines of oiOrbLamps() is 6, b3kLamps()
   if pR3 then
      prCheck "render3dxt lights it with the sun and the six lamps", \
            item 6 of r3LiveCounts() - the number of lines of oiOrbLamps() is 7, r3LiveCounts()
   end if
   -- 3.6: one of Kenney's painted skies, its sun where the light comes from
   -- and its horizon the island's own evening colour
   prCheck "the island wears the morning sky", b3kSky() is "sky/morning.jpg,82,244,223,209" \
         and "sky/morning.jpg" is among the lines of b3kTextures(), b3kSky()
   put b3kThingNamed("orb B") into tOrb
   put b3kGlow(tOrb) into tGlow
   prCheck "an orb glows", tGlow is not empty, tGlow
   prSteps 16
   prCheck "and its glow pulses", b3kGlow(tOrb) is not empty and b3kGlow(tOrb) is not tGlow, tGlow && b3kGlow(tOrb)
   put b3kThingNamed("sea north") into tSea
   -- (3.2) seen only in box3dxt's own picture: render3dxt draws the disc
   prCheck "the sea is a sensor, so a fall passes through it", b3kKind(tSea) is "sensor" and b3kIsVisible(tSea) is (b3kRenderer() is not "render3dxt"), b3kKind(tSea) && b3kIsVisible(tSea)
   prCheck "the kill floor is below the sea", b3kY(tSea) > -6, b3kY(tSea)
end prLook

-- the corners and the floating isle
command prCorners
   local tSky, tLowZ, tHighZ, tHighY, tSail, tA, tB, tBeam, tFirst, tLast
   -- the sky lift: out over the sea to the isle and back
   put b3kThingNamed("sky lift") into tSky
   put 99 into tLowZ
   put -99 into tHighZ
   put -99 into tHighY
   repeat 100 times
      prSteps 8
      put min(tLowZ, b3kZ(tSky)) into tLowZ
      put max(tHighZ, b3kZ(tSky)) into tHighZ
      put max(tHighY, b3kY(tSky)) into tHighY
   end repeat
   prCheck "the sky lift rides from the island's edge out to the isle", tHighZ > -28 and tLowZ < -35.5 and tHighY > 4.2, tLowZ && tHighZ && tHighY
   -- the windmill's sails and the beacon's beam turn
   put b3kThingNamed("sail 0") into tSail
   put b3kRotation(tSail) into tA
   prSteps 20
   prCheck "the windmill turns", b3kRotation(tSail) is not tA, tA
   put b3kThingNamed("beacon beam") into tBeam
   put b3kYaw(tBeam) into tA
   prSteps 30
   put b3kYaw(tBeam) into tB
   prCheck "the beacon's beam sweeps round", abs(tB - tA) > 10, tA && tB
   -- the player stands on the hill and on the floating isle
   b3kPlayerRespawn -16, 3.4, 13
   prSteps 60
   prCheck "the hill holds the player up", b3kY(b3kPlayer()) > 2.3, b3kPosition(b3kPlayer())
   b3kPlayerRespawn 0, 5.6, -43
   prSteps 60
   prCheck "the floating isle holds the player up", prNear(b3kY(b3kPlayer()), 5.3, 0.3), b3kPosition(b3kPlayer())
   -- the dominoes: a push on the first fells the last
   put b3kThingNamed("first domino") into tFirst
   put line 1 of b3kOverlapSphere(11 + 0.85 * 15, 0.7, 26, 0.05) into tLast
   prCheck "sixteen dominoes stand in a row", tFirst is not empty and tLast is not empty and tLast is not tFirst, tFirst && tLast
   b3kPush tFirst, 2.5, 0, 0
   prSteps 300
   prCheck "a push on the first domino fells the last", b3kY(tLast) < 0.45, b3kPosition(tLast)
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prCorners

-- the platformer pieces: the plate and the vault's gate, the crumbling
-- and turning platforms out east, and the checkpoint flags
-- F (version 2.0): pick up the heavy crate, carry it, put it on the plate;
-- and pushed there instead, it stops on it
-- quitting with the game open: whichever stack the message goes to, the
-- sound engine is freed (left running, it crashed the program, 2026-11-29)
command prQuit pAu
   local tWas
   if not pAu then exit prQuit
   put the defaultStack into tWas
   prCheck "the sound plays before the quit", oiSoundOn(), oiSoundOn()
   prCheck "what hears a quit is behind every stack", the backScripts contains the long id of button "oiQuit" of card 1 of stack "OrbIsland", the backScripts
   create invisible stack "PrOther"
   set the defaultStack to "PrOther"
   dispatch "shutdown" to card 1 of stack "PrOther"
   set the defaultStack to tWas
   prCheck "a quit sent to another stack frees the sound", not oiSoundOn(), oiSoundOn()
   delete stack "PrOther"
   set the defaultStack to tWas
   oiSoundStart
end prQuit

command prCarry
   local tCrate, tGate, tX, tOrb
   put b3kThingNamed("heavy crate") into tCrate
   put b3kThingNamed("gate") into tGate
   b3kResume
   b3kMoveTo tCrate, 10, 0.62, -5
   b3kPlayerRespawn 10, 0.9, -8
   oiGrab
   prCheck "with nothing in reach F picks nothing up", oiHeld() is empty and prStatus() begins with "Nothing to pick up", prStatus()
   b3kPause
   b3kCamOrbit 180, 17, 10
   b3kInputInject "w"
   prSteps 14
   b3kInputInject empty
   prSteps 10
   b3kResume
   oiGrab
   b3kPause
   prCheck "F picks up the crate in front of the player", oiHeld() is tCrate, oiHeld() && b3kPosition(b3kPlayer()) && b3kPosition(tCrate)
   prSteps 5
   prCheck "carried, it is over the player's head", prNear(b3kY(tCrate), b3kY(b3kPlayer()) + 1.5, 0.2) and \
         prNear(b3kX(tCrate), b3kX(b3kPlayer()), 0.2), b3kPosition(tCrate) && b3kPosition(b3kPlayer())
   b3kInputInject "space"
   put 0 into tX
   repeat 40 times
      prSteps 1
      put max(tX, b3kY(b3kPlayer())) into tX
   end repeat
   b3kInputInject empty
   prCheck "and the player jumps with it", tX > 2.4, tX
   prSteps 60
   b3kPlayerRespawn 22, 0.9, -12.6
   prSteps 10
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   repeat until b3kZ(b3kPlayer()) < -15.5
      prSteps 1
   end repeat
   b3kInputInject empty
   prSteps 20
   b3kResume
   oiGrab
   b3kPause
   prSteps 60
   prCheck "F puts it down in front: on the plate", oiHeld() is empty and oiPlateIsDown() and b3kY(tCrate) < 0.8, \
         b3kPosition(tCrate) && oiPlateIsDown()
   prSteps 60
   prCheck "which opens the vault", b3kY(tGate) < -1.5, b3kPosition(tGate)
   b3kPlayerRespawn 26, 0.9, -21.5
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 70
   b3kInputInject empty
   prCheck "and the player walks in for orb P", b3kThingNamed("orb P") is empty, b3kPosition(b3kPlayer())
   -- pushed: the plate is flush with the grass and the crate stops on it
   b3kMoveTo tCrate, 17, 0.62, -17
   b3kSetRotation tCrate, 0, 0, 0
   b3kPlayerRespawn 15.6, 0.9, -17
   prSteps 30
   b3kCamOrbit -90, 17, 10
   b3kInputInject "w"
   repeat 160 times
      prSteps 1
      if b3kX(tCrate) > 21.6 then exit repeat
   end repeat
   b3kInputInject empty
   prSteps 60
   prCheck "the crate pushed along the grass goes onto the plate and stays", oiPlateIsDown() and b3kX(tCrate) > 21 and b3kX(tCrate) < 23, \
         b3kPosition(tCrate) && oiPlateIsDown()
   -- off the island it comes back, so the vault can always be opened
   b3kMoveTo tCrate, 60, -8, 60
   prSteps 40
   put b3kThingNamed("heavy crate") into tCrate
   prCheck "a crate lost in the sea is back where it began", tCrate is not empty and prNear(b3kX(tCrate), 19.5, 0.1) and prNear(b3kZ(tCrate), -19.5, 0.1), \
         b3kPosition(tCrate)
   -- dropped by a fall
   b3kPlayerRespawn 19.5, 0.9, -21.3
   b3kCamOrbit 180, 17, 10
   b3kInputInject "w"
   prSteps 14
   b3kInputInject empty
   prSteps 8
   b3kResume
   oiGrab
   b3kPause
   prCheck "it can be picked up again", oiHeld() is tCrate, oiHeld()
   b3kPlayerRespawn 0, -5.5, 60
   prSteps 60
   prCheck "a fall lets go of what is carried", oiHeld() is empty and b3kType(b3kThingNamed("heavy crate")) is "dynamic", oiHeld()
   b3kPlayerRespawn 0, 1, 22
   prSteps 60
end prCarry

-- play with the keys alone is easier since 2.0: a jump goes higher, can be
-- steered, forgives a late press, and an edge just missed is climbed
-- a floor of its own at y 60 in world 2, with one of each switch on it
command prFloor
   oiGoWorld 2
   b3kPause
   oiSourceMake "plate,91,-6,60,0"
   b3kAddStaticBox 0, 59.5, 0, 60, 1, 60, "90,120,90"
   b3kPlayerRespawn 0, 61, 0
   prSteps 30
end prFloor

command prAt pX, pZ
   b3kPlayerRespawn pX, 60.9, pZ
   prSteps 30
end prAt

command prPress pKey
   b3kResume
   dispatch "keyDown" to stack "OrbIsland" with pKey
   b3kPause
end prPress

command prSwitches
   local tDoor, tBreaks, tCoins, tWas, tN, tCrate
   prFloor
   put oiState("sources") into tN
   -- two plates to one gate
   oiSourceMake "plate,92,-6,60,10"
   oiSourceMake "plate,92,6,60,10"
   oiDoorMake "door,92,gate,5,3.2,0.6,0,0,61.6,20,0,58,20,0.5"
   put b3kThingNamed("door 92") into tDoor
   oiWorldBuild "mouth,92,0,60.8,18"
   prAt 0, 16
   prSteps 20
   prCheck "by a shut gate a hint says what opens it", oiHint() contains "crate on each yellow plate" and oiHint() contains "0 of 2", oiHint()
   prAt -6, 10
   prSteps 12
   prCheck "one plate of two pressed does not open the gate", oiSourceOn(tN + 1) and not oiChannel(92), oiSourceOn(tN + 1) && oiChannel(92)
   oiCarryCrate 6, 60, 10
   put the result into tCrate
   prSteps 40
   prCheck "both pressed open it", oiChannel(92), oiChannel(92)
   prSteps 60
   prCheck "and it sinks", b3kY(tDoor) < 58.2, b3kPosition(tDoor)
   prAt 0, 0
   prSteps 60
   prCheck "stepped off, it shuts again", not oiChannel(92) and b3kY(tDoor) > 61.4, b3kPosition(tDoor)
   -- a button holds for its seconds
   oiSourceMake "button,93,-12,60,0,2"
   prAt -12, 0
   prSteps 12
   prCheck "a button is on when stepped on", oiChannel(93), oiChannel(93)
   prAt 0, 0
   prSteps 30
   prCheck "and stays on a while", oiChannel(93), oiChannel(93)
   prSteps 130
   prCheck "and goes off after its time", not oiChannel(93), oiChannel(93)
   -- a lever, by F, once
   oiSourceMake "lever,94,0,60,-12,0"
   prAt 0, -6
   prPress "f"
   prCheck "F out of reach of a lever does nothing", not oiChannel(94), empty
   prAt 0, -10.8
   prSteps 20
   prCheck "by a lever a hint says F", oiHint() contains "Press F", oiHint()
   prCheck "on its panel, with the key drawn beside the words", the visible of image "oiHintBar" of card 1 of stack "OrbIsland" and \
         the visible of image "oiHintKey1" of card 1 of stack "OrbIsland" and the visible of image "oiHintKey2" of card 1 of stack "OrbIsland" is false and \
         prField("oiHint") is oiHint() and the right of image "oiHintKey1" of card 1 of stack "OrbIsland" <= the left of field "oiHint" of card 1 of stack "OrbIsland", \
         the rect of image "oiHintKey1" of card 1 of stack "OrbIsland" && the rect of field "oiHint" of card 1 of stack "OrbIsland"
   prPress "f"
   prCheck "F by a lever pulls it", oiChannel(94), empty
   prPress "f"
   prCheck "for good", oiChannel(94), empty
   -- an arena
   put the number of lines of oiFoes() into tWas
   oiFoeMake "e,walk,g-skeleton,0,1.6,12,60,0,13,60,0,1"
   oiSourceMake "arena,95,12,60,0," & prLastFoe() & comma & prLastFoe()
   prSteps 12
   prCheck "an arena is shut while its foe lives", not oiChannel(95), empty
   b3kPlayerRespawn 12, 63, 0
   prSteps 60
   prCheck "and opens once it is beaten", oiChannel(95) and the number of lines of oiFoes() is tWas, oiFoes()
   -- a cracked crate
   put oiState("breaks") into tBreaks
   oiBreakMake 0, 60, 9, 1.2, 3, 0
   prSteps 20
   prCheck "a cracked crate stands", oiState("breaks") is tBreaks + 1, oiState("breaks")
   prAt 0, 7.2
   b3kCamOrbit 180, 17, 10
   b3kInputInject "w"
   prSteps 4
   b3kInputInject empty
   put oiState("coins") into tCoins
   prPress "x"
   prCheck "X breaks it, for its coins", oiState("breaks") is tBreaks and oiState("coins") is tCoins + 3, oiState("breaks") && oiState("coins") - tCoins
   prSteps 200
end prSwitches

-- loose things: lifted, thrown at a foe, a cracked crate and a lever, and
-- set on a plate
command prToysThrown
   local tToy, tN, tFoe, tBreaks, tLever
   prFloor
   oiToyMake "g-pumpkin", 0, 60, 4, 0, 1, 1
   put the result into tToy
   prSteps 30
   prAt 0, 2.8
   prFace 180
   prPress "f"
   prCheck "F lifts a pumpkin", oiHeld() is tToy, oiHeld() && b3kPosition(tToy)
   prSteps 20
   prCheck "with a hint that X throws", oiHint() contains "X throws", oiHint()
   oiFoeMake "e,walk,g-skeleton,0,1.6,0,60,7,0.1,60,7,1"
   put prLastFoe() into tFoe
   prPress "x"
   prCheck "X throws it", oiHeld() is empty and b3kSpeed(tToy) > 8, b3kSpeed(tToy)
   prSteps 60
   prCheck "and it beats the foe it hits", oiFoeAt(tFoe) is empty, oiFoeAt(tFoe)
   prCheck "nothing was blasted by that", b3kFrameError() is empty, b3kFrameError()
   b3kMoveTo tToy, 12, 60.6, 4
   prSteps 20
   prAt 12, 2.8
   prFace 180
   prPress "f"
   oiBreakMake 12, 60, 8, 1.2, 2, 0
   put oiState("breaks") into tBreaks
   prPress "x"
   prSteps 60
   prCheck "it breaks a cracked crate", oiState("breaks") is tBreaks - 1, oiState("breaks")
   b3kMoveTo tToy, -12, 60.6, 4
   prSteps 20
   oiSourceMake "lever,97,-12,60,8,0"
   prAt -12, 2.8
   prFace 180
   prPress "f"
   prCheck "lifted again", oiHeld() is tToy, oiHeld()
   prPress "x"
   prSteps 60
   prCheck "it pulls a lever", oiChannel(97), b3kPosition(tToy)
   oiSourceMake "plate,98,10,60,-10"
   b3kMoveTo tToy, 10, 60.6, -10
   prSteps 30
   prCheck "it holds a plate", oiChannel(98), b3kPosition(tToy)
   b3kMoveTo tToy, 80, 0, 80
   prSteps 120
   prCheck "lost over the edge it is forgotten", tToy is not among the lines of oiToys() and b3kFrameError() is empty, oiToys()
end prToysThrown

-- walk a step the way the camera looks, so the player faces it
command prFace pYaw
   b3kCamOrbit pYaw, 17, 10
   b3kInputInject "w"
   prSteps 6
   b3kInputInject empty
   prSteps 10
end prFace

function prLastFoe
   local tI, tMax
   put 0 into tMax
   repeat for each line tI in oiFoes()
      put max(tMax, tI) into tMax
   end repeat
   return tMax
end prLastFoe

-- what is thrown at a boss hurts it while it is dizzy, and only then
command prBossThrown
   local tN, tHP, tToy, tAwake
   prFloor
   oiBossMake "boss,charge,g-skeleton,0,60,0,12,3,2.9,1.8,The target"
   prAt 8, 0
   put false into tAwake
   put 0 into tN
   repeat until oiState("bossstate") is "dizzy" or tN > 1500
      add 1 to tN
      if oiState("bossstate") is "stalk" and tAwake is false then
         put true into tAwake
         put oiState("bosshp") into tHP
         get oiBossStruck(item 1 of oiState("bossat"), item 2 of oiState("bossat") + 1, item 3 of oiState("bossat"))
         prCheck "a thing thrown at a boss that is not dizzy is spent on it", it is true, it
         prCheck "and does not hurt it", oiState("bosshp") is tHP, oiState("bosshp")
      end if
      b3kPlayerRespawn 9, 66, 0
      prSteps 1
   end repeat
   prCheck "the boss tires", oiState("bossstate") is "dizzy", oiState("bossstate")
   put oiState("bosshp") into tHP
   -- thrown for real: lifted, and let fly from two metres and a half
   oiToyMake "g-pumpkin", item 1 of oiState("bossat") + 1.4, 60, item 3 of oiState("bossat") + 2.4, 0, 1, 1
   put the result into tToy
   b3kPlayerRespawn item 1 of oiState("bossat"), 60.9, item 3 of oiState("bossat") + 6.6
   prSteps 4
   -- long enough to have turned round: the player turns as it walks
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 26
   b3kInputInject empty
   prSteps 10
   prCheck "the player faces the boss", abs(abs(b3kPlayerFacing()) - 180) < 8, b3kPlayerFacing()
   b3kMoveTo tToy, b3kX(b3kPlayer()), 60.6, b3kZ(b3kPlayer()) - 0.9
   prSteps 1
   prPress "f"
   prCheck "the pumpkin is lifted before the boss", oiHeld() is tToy, oiHeld() && b3kPlayerFacing()
   prSteps 1
   prPress "x"
   put 0 into tN
   repeat until oiState("bosshp") < tHP or tN > 60
      add 1 to tN
      prSteps 1
   end repeat
   prCheck "a pumpkin thrown at it while it is dizzy hurts it", oiState("bosshp") is tHP - 1, oiState("bosshp") && oiState("bossstate") && oiHeld() && b3kPosition(tToy)
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prBossThrown

-- a boss that is dizzy can be beaten from the ground, by a jump a person
-- makes: from two and a half metres off, forward and Space. Walked into, it
-- neither hurts nor is hurt. (seth, 2026-11-29: they stand taller than a
-- jump reaches.)
command prBossJump
   local tTall, tN, tHP, tHearts
   repeat for each item tTall in "2.6,3.0,3.4"
      prFloor
      oiBossMake "boss,charge,g-skeleton,0,60,0,12,3," & tTall & ",1.8,The tall"
      prAt 8, 0
      put 0 into tN
      repeat until oiState("bossstate") is "dizzy" or tN > 1500
         add 1 to tN
         b3kPlayerRespawn 9, 66, 0
         prSteps 1
      end repeat
      put oiState("bosshp") into tHP
      put oiState("hearts") into tHearts
      b3kPlayerRespawn item 1 of oiState("bossat"), 60.9, item 3 of oiState("bossat") + 4.6
      prSteps 4
      b3kCamOrbit 0, 17, 10
      -- into its side, on foot
      b3kInputInject "w"
      put 0 into tN
      repeat until b3kZ(b3kPlayer()) < item 3 of oiState("bossat") + 1.2 or tN > 60
         add 1 to tN
         prSteps 1
      end repeat
      b3kInputInject empty
      prCheck "walked into while dizzy, a boss " & tTall & " m tall neither hurts nor is hurt", oiState("bosshp") is tHP and oiState("hearts") is tHearts, \
            oiState("bosshp") && oiState("hearts") && tHearts
      b3kPlayerRespawn item 1 of oiState("bossat"), 60.9, item 3 of oiState("bossat") + 2.6
      prSteps 6
      b3kInputInject "w,space"
      put 0 into tN
      repeat until oiState("bosshp") < tHP or tN > 70
         add 1 to tN
         prSteps 1
      end repeat
      b3kInputInject empty
      prCheck "a jump from the ground lands on it", oiState("bosshp") is tHP - 1, oiState("bosshp") && oiState("bossstate") && b3kPosition(b3kPlayer())
   end repeat
end prBossJump

-- among cliffs the camera comes in when rock is in its way, and goes out
-- again; in a world with no ground it is left alone
-- the player runs only where it is told: no button keeps the keyboard, a
-- key let go of elsewhere is let go of, and so is a stick
command prHands
   local tI, tName, tBad, tN
   prFloor
   put 0 into tN
   repeat with tI = 1 to the number of buttons of card 1 of stack "OrbIsland"
      put the short name of button tI of card 1 of stack "OrbIsland" into tName
      -- (the tests' own)
      if tName is "Probe" then next repeat
      add 1 to tN
      if the traversalOn of button tI of card 1 of stack "OrbIsland" then put tName & space after tBad
   end repeat
   prCheck "no button of the game's takes the keyboard", tN > 25 and tBad is empty, tN && tBad
   -- w pressed, then Shift, then let go of: "W" goes up, "w" reads as down
   prCheck "held keys are the Kit's own business", oiKeysKept("119,32") is "119,32", oiKeysKept("119,32")
   oiKeyHeard 119, true, empty
   oiKeyHeard 87, false, "119,65505"
   prCheck "a letter let go of with Shift down is let go of", oiKeysKept("119,32") is "32", oiKeysKept("119,32")
   oiKeyHeard 119, true, empty
   prCheck "and pressed again it is held again", oiKeysKept("119,32") is "119,32" and oiState("stale") is empty, oiState("stale")
   oiKeyHeard 100, false, "119,32"
   oiKeyHeard 32, false, "119"
   prCheck "another key's going up lets go of nothing", oiState("stale") is empty, oiState("stale")
   oiKeyHeard 83, false, "115"
   oiKeyHeard 65, false, "115,97"
   prCheck "two at a time", oiKeysKept("115,97,32") is "32", oiState("stale")
   prSteps 3
   prCheck "and both are forgotten once the list has lost them", oiState("stale") is empty, oiState("stale")
   -- the window is left with a key down
   prAt 0, 8
   dispatch "suspendStack" to stack "OrbIsland"
   prCheck "a window that is left lets go of every key", oiKeysKept("119") is empty, oiKeysKept("119")
   prSteps 20
   prCheck "and the player stands", b3kSpeed(b3kPlayer()) < 0.3, b3kSpeed(b3kPlayer())
   dispatch "resumeStack" to stack "OrbIsland"
   prCheck "come back to, it hears them again", oiKeysKept("119") is "119", oiKeysKept("119")
   dispatch "suspendStack" to stack "OrbIsland"
   dispatch "rawKeyDown" to stack "OrbIsland" with 119
   prCheck "and so does a key pressed in it", oiKeysKept("119") is "119", oiKeysKept("119")
   -- w was down when the window was left, and its going up was never heard
   oiKeysAway true, "119,32"
   oiKeysAway false, "119"
   prCheck "a key left down is nobody's when the window is come back to", oiKeysKept("119,100") is "100", oiKeysKept("119,100")
   oiKeyHeard 119, true, empty
   prCheck "until it is pressed again", oiKeysKept("119,100") is "119,100", oiKeysKept("119,100")
   oiKeysAway true, "119"
   oiKeysAway false, empty
   prCheck "one let go of meanwhile is just a key", oiKeysKept("119") is "119" and oiState("stale") is empty, oiState("stale")
   -- and the keys the tests hold walk the player again
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 30
   b3kInputInject empty
   prCheck "and the keys walk the player as before", b3kSpeed(b3kPlayer()) > 3, b3kSpeed(b3kPlayer())
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
   prSteps 30
end prHands

-- the path camera: it leads whoever walks along the path, and turns nobody
-- round (seth, 2026-11-29: "some kind of stick drift")
command prWay
   local tYaw, tWas, tP, tOff
   oiGoWorld 3
   b3kPause
   prSteps 200
   put b3kPosition(b3kPlayer()) into tP
   prCheck "a ground world has a path", oiState("pathplaces") > 5 and oiState("rail") is not empty, oiState("pathplaces") && oiState("rail")
   put oiState("rail") into tYaw
   -- along it, with the camera forty degrees off: it eases round
   b3kPlayerRespawn item 1 of tP, item 2 of tP, item 3 of tP
   b3kCamOrbit tYaw + 40, 17, 10
   prSteps 150
   put prTurned(b3kCamYaw(), oiState("rail")) into tWas
   b3kInputInject "w"
   prSteps 60
   b3kInputInject empty
   put prTurned(b3kCamYaw(), oiState("rail")) into tOff
   prCheck "walking along the path, the camera eases round to it", tWas > 25 and tOff < tWas - 8, tWas && tOff
   -- back along it: the camera stays, and so does the way the player runs
   b3kPlayerRespawn item 1 of tP, item 2 of tP, (item 3 of tP) - 8
   b3kCamOrbit tYaw + 180, 17, 10
   prSteps 150
   put b3kCamYaw() into tWas
   b3kInputInject "w"
   prSteps 75
   b3kInputInject empty
   prCheck "walking back, the camera does not turn the player round", prTurned(b3kCamYaw(), tWas) < 1, b3kCamYaw() && tWas
   prSteps 30
   -- and off to one side, looking for something
   b3kPlayerRespawn item 1 of tP, item 2 of tP, (item 3 of tP) - 8
   b3kCamOrbit tYaw + 90, 17, 10
   prSteps 150
   put b3kCamYaw() into tWas
   b3kInputInject "w"
   prSteps 50
   b3kInputInject empty
   prCheck "nor does it when the player walks off to the side", prTurned(b3kCamYaw(), tWas) < 1, b3kCamYaw() && tWas
   prSteps 30
   -- and beside the path, going its way
   b3kPlayerRespawn (item 1 of tP) + 8, item 2 of tP, (item 3 of tP) - 2
   b3kCamOrbit tYaw - 30, 17, 10
   prSteps 150
   put oiPathOff() into tOff
   put b3kCamYaw() into tWas
   put b3kPosition(b3kPlayer()) into tP
   b3kInputInject "w"
   prSteps 30
   b3kInputInject empty
   prCheck "nor beside the path, well off it", tOff > 7.5 and prTurned(b3kCamYaw(), tWas) < 1          and abs(b3kX(b3kPlayer()) - item 1 of tP) + abs(b3kZ(b3kPlayer()) - item 3 of tP) > 1.5,          tOff && tWas && b3kCamYaw() && tP && b3kPosition(b3kPlayer())
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
   oiGoWorld 1
   b3kPause
end prWay

-- how far apart two ways to look are, in degrees
function prTurned pA, pB
   return abs(((pA - pB + 900) mod 360) - 180)
end prTurned

command prCamera
   local tE, tN, tBad, tBack
   oiGoWorld 3
   b3kPause
   prSteps 10
   prCheck "in the open the camera keeps its distance", abs(b3kCamDistance() - 10.5) < 0.2, b3kCamDistance()
   -- back against the cliff behind the start: rock lies between
   b3kPlayerRespawn 0, 0.9, 18.6
   b3kCamOrbit 0, 12, 10.5, 0, 1.7, 18.6
   prSteps 30
   prCheck "with its back to a cliff it comes in", b3kCamDistance() < 8, b3kCamDistance()
   b3kPlayerRespawn 0, 0.9, 0
   b3kCamOrbit 0, 22, b3kCamDistance(), 0, 1.7, 0
   prSteps 120
   prCheck "and goes out again in the open", b3kCamDistance() > 10.2, b3kCamDistance()
   -- all the way round, with its back to the cliff: never inside the rock
   put 0 into tBad
   repeat with tN = 0 to 23
      b3kPlayerRespawn 0, 0.9, 17
      b3kCamOrbit 15 * tN, 14, 10.5, 0, 1.7, 17
      prSteps 4
      put b3kCamEye() into tE
      set the itemDelimiter to comma
      put b3kCamTarget() into tBack
      get b3kRayHit(item 1 of tBack, item 2 of tBack, item 3 of tBack, item 1 of tE - item 1 of tBack, item 2 of tE - item 2 of tBack, item 3 of tE - item 3 of tBack)
      if it is not empty and b3kNameOf(it) begins with "ground " then add 1 to tBad
   end repeat
   prCheck "from no side is it behind rock", tBad is 0, tBad && "of 24"
   oiGoWorld 6
   b3kPause
   b3kCamZoom 7
   prSteps 30
   prCheck "in a world in the sky its distance is left alone", abs(b3kCamDistance() - 7) < 0.1, b3kCamDistance()
end prCamera

-- water is fallen into, at whatever height; a crate in it goes home
command prWater
   local tFalls, tCrate
   prFloor
   put oiState("falls") into tFalls
   oiWorldBuild "water,0,60.3,10,8,6,0"
   prAt 0, 0
   prCheck "beside water nothing happens", oiState("falls") is tFalls, oiState("falls")
   b3kPlayerRespawn 0, 60.6, 10
   prSteps 3
   prCheck "in it the player is back at the flag", oiState("falls") is tFalls + 1, oiState("falls")
   oiCarryCrate 10, 60, -10
   put the result into tCrate
   prAt 0, 0
   b3kMoveTo tCrate, 0, 60.4, 10
   prSteps 60
   prCheck "a crate that matters, fallen in, is gone from it", b3kIsThing(tCrate) is false, b3kPosition(tCrate)
   prCheck "and stands where it began", b3kThingNamed("heavy crate") is not empty, empty
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prWater

-- light: it goes straight, a mirror turns it, a thing in the way stops it,
-- and the crystal it falls on is a source
command prLight
   local tN, tBlock
   prFloor
   put oiState("mirrors") into tN
   oiWorldBuild "beam,-10,60,0,270" & return & "src,eye,81,0,60,-8,0,0"
   oiWorldBuild "mirror,0,60,0,0"
   oiDoorMake "door,81,gate,5,3.2,0.6,0,20,61.6,-20,20,58,-20,0.5"
   prAt -4, 6
   prSteps 30
   prCheck "light that meets a mirror the wrong way does not reach the crystal", not oiChannel(81), empty
   -- the mirror at 45 degrees sends light going east to the north
   put 0 into tBlock
   repeat until oiChannel(81) or tBlock > 4
      prAt -1.2, 1.2
      prPress "f"
      prAt -4, 6
      prSteps 30
      add 1 to tBlock
   end repeat
   prCheck "turned with F, it does, and the door opens", oiChannel(81) and tBlock <= 3, tBlock && oiMirrorAt(tN + 1)
   -- a crate in the light
   b3kSpawnBox -5, 60.9, 0, 1.8, 1.8, 1.8, "150,104,60"
   put the result into tBlock
   prSteps 60
   prCheck "a crate in the light: the door holds a moment", oiChannel(81), empty
   prSteps 240
   prCheck "a crate in the light stops it, after a moment's grace", not oiChannel(81), oiChannel(81)
   b3kRemove tBlock
   prSteps 30
   prCheck "taken away, the light is back", oiChannel(81), oiChannel(81)
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prLight

-- 3.2's pieces: masonry, a key on a ledge of it, a switch wall and a tall
-- crate in a lamp's light, and a gate that wants seals of three kinds at
-- once (a gate of one kind keeps its old words: prSwitches asks them)
command prSeals
   local tFloorY, tStone, tKeys, tCrate, tBig, tGate
   prFloor
   if oiTogState() is "blue" then oiTogFlip
   put b3kY(b3kPlayer()) into tFloorY
   put oiState("keys") into tKeys
   oiWorldBuild "st,brick,.66 .64 .56,-14,61.2,-14,6,2.4,4,0" & return & "i,key,-14,63.3,-14,"
   put b3kThingNamed("stone") into tStone
   prAt -14, -9
   prSteps 30
   prCheck "by a ledge with a key on it, a hint says what a crate is for", oiHint() contains "up out of reach" and oiHint() contains "crate", oiHint()
   prCheck "and the key is not had from the ground", oiState("keys") is tKeys, oiState("keys")
   -- the crate, three metres off, walked up to and lifted
   oiCarryCrate -14, 60, -6
   put the result into tCrate
   b3kCamOrbit 180, 17, 10
   b3kInputInject "w"
   prSteps 14
   b3kInputInject empty
   prSteps 10
   b3kResume
   oiGrab
   b3kPause
   prSteps 30
   prCheck "with the crate in hand it says where to put it", oiHeld() is tCrate and oiHint() contains "by the wall", oiHeld() && oiHint()
   b3kResume
   oiGrab
   b3kPause
   b3kRemove tCrate
   b3kPlayerRespawn -16.6, 64, -14
   prSteps 40
   prCheck "masonry is solid: its top is stood on", tStone is not empty and abs(b3kY(b3kPlayer()) - tFloorY - 2.4) < 0.15, b3kY(b3kPlayer()) - tFloorY
   prCheck "and the key waits two metres off", oiState("keys") is tKeys, oiState("keys")
   b3kPlayerRespawn -14, 63.4, -14
   prSteps 20
   prCheck "up there the key is had", oiState("keys") is tKeys + 1, oiState("keys")
   prCheck "and nothing is said of it after", not (oiHint() contains "out of reach"), oiHint()
   -- a lamp shining east to its crystal, and a BLUE wall between them
   oiWorldBuild "beam,-10,60,14,270" & return & "src,eye,82,8,60,14,0,0" & return & "tb,1,0,61.3,14,1.4,2.6,2.6,0"
   oiDoorMake "door,82,gate,5,3.2,0.6,0,24,61.6,14,24,58,14,0.5"
   oiWorldBuild "mouth,82,24,60.8,12"
   prAt 0, 6
   prSteps 40
   prCheck "light passes a switch wall whose colour is down", oiTogState() is "red" and oiChannel(82), oiTogState() && oiChannel(82)
   oiTogFlip
   prSteps 300
   prCheck "and is stopped by it while its colour stands", oiTogState() is "blue" and not oiChannel(82), oiTogState() && oiChannel(82)
   oiTogFlip
   prSteps 40
   prCheck "and passes again once it is down", oiChannel(82), oiChannel(82)
   -- the game's crate is a metre: the light goes over it. The gate of
   -- three seals' crate is 1.4 m: it stands in the light until it is taken
   oiWorldBuild "k,-5,60,14"
   prSteps 300
   prCheck "a crate of one metre stands under the light", oiChannel(82), oiChannel(82)
   oiWorldBuild "k,4,60,14,big crate,,1.4"
   put b3kThingNamed("big crate") into tBig
   prSteps 300
   prCheck "a crate of 1.4 m stops it", tBig is not empty and not oiChannel(82), tBig && oiChannel(82)
   -- the same gate now wants a plate and a torch as well
   oiSourceMake "plate,82,20,60,4"
   oiSourceMake "torch,82,14,60,4,3"
   put b3kThingNamed("door 82") into tGate
   prAt 24, 10
   prSteps 30
   prCheck "a gate of three kinds of seal says so, and names each one wanted", oiHint() contains "A gate of 3 seals" and oiHint() contains "light on its crystal" and \
         oiHint() contains "crate on its plate" and oiHint() contains "torches lit together", oiHint()
   b3kMoveTo tBig, 20, 60.75, 4
   prSteps 90
   prAt 24, 10
   prSteps 30
   prCheck "the crate carried from the light to the plate sets two of them", not oiChannel(82) and oiHint() contains "Still wanted: its torches lit together." and \
         not (oiHint() contains "crystal") and not (oiHint() contains "plate"), oiHint()
   prAt 14, 5.4
   prSteps 20
   prCheck "and the torch lit last opens it", oiChannel(82), oiChannel(82)
   prSteps 300
   prCheck "for good: the torch does not go out on an open gate", oiChannel(82) and b3kY(tGate) < 58.2, oiChannel(82) && b3kPosition(tGate)
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prSeals

-- the player set a step behind a domino that falls toward +x, and walked
-- into its back
command prPush pX, pZ
   b3kPlayerRespawn pX - 1.5, 60.9, pZ
   prSteps 20
   b3kCamOrbit -90, 17, 10
   b3kInputInject "w"
   prSteps 40
   b3kInputInject empty
   prSteps 20
end prPush

-- 3.2's dominoes (Windmill Vale's second half): one that only the one
-- before it can fell ("held"), a chain of growing ones made fast where it
-- has come down, a switch wall across a line, and a loose domino in a cage
-- of switch blocks
command prChain
   local tHeld, tFree, tThings, tT, tAll, tWas, tI, tBars, tLoose, tP
   prFloor
   if oiTogState() is "blue" then oiTogFlip
   -- two dominoes alike, each to fall toward +x: the second is "held"
   oiWorldBuild "dom,71,-10,60,-20,90,1.4,2.4,0.45,4" & return & "dom,72,-10,60,-14,90,1.4,2.4,0.45,4,held"
   prSteps 30
   put line 1 of oiDominoThings(71) into tFree
   put line 1 of oiDominoThings(72) into tHeld
   prPush -10, -14
   prCheck "a held domino walked into from behind stands", tHeld is not empty and oiUpright(tHeld) > 0.97, oiUpright(tHeld)
   prCheck "and a hint says why", oiHint() contains "Too big to push", oiHint()
   prPush -10, -20
   prSteps 120
   prCheck "one that is not held falls to the same walk", tFree is not empty and oiUpright(tFree) < 0.5, oiUpright(tFree)
   -- a chain of three, each half as tall again as the last and 0.7 of
   -- its height before the next (the builder's amplifier()): only the
   -- first is pushed, and the last comes down where the line is for
   oiWorldBuild "dom,73,-10,60,-6,90,0.7,1,0.16,4" & return & "dom,73,-9.14,60,-6,90,0.875,1.5,0.195,4,held" & return & \
         "dom,73,-7.9,60,-6,90,1.09,2.25,0.238,4,held" & return & "dl,73,-5.8,60,-6"
   prSteps 30
   put oiDominoThings(73) into tThings
   prPush -10, -6
   repeat with tI = 1 to 40
      if item 3 of oiDominoState(73) is true then exit repeat
      prSteps 20
   end repeat
   prCheck "a growing chain pushed at its smallest comes down to its last", oiDominoState(73) is "0,3,true", oiDominoState(73)
   put true into tAll
   repeat for each line tT in tThings
      if b3kType(tT) is not "kinematic" then put false into tAll
   end repeat
   prCheck "and every domino of a line that is down is made fast", tAll and the number of lines of tThings is 3, b3kType(line 1 of tThings) && b3kType(line 3 of tThings)
   -- a heavy crate dropped on the last of them
   put b3kPosition(line 3 of tThings) into tWas
   b3kSpawnBox item 1 of tWas, 63, -6, 1.2, 1.2, 1.2, "150,104,60"
   put the result into tT
   b3kSetDensity tT, 30
   prSteps 90
   prCheck "so that nothing dropped on one shifts it", b3kPosition(line 3 of tThings) is tWas and b3kY(tT) < 62.2, tWas && b3kPosition(line 3 of tThings) && b3kY(tT)
   b3kRemove tT
   -- a line of four with a RED wall across it after the second: red
   -- stands from the start, so the line stops there and stands up again
   oiWorldBuild "dom,74,-10,60,6,90,1.4,2.4,0.45,4" & return & "dom,74,-8.55,60,6,90,1.4,2.4,0.45,4" & return & \
         "dom,74,-7.1,60,6,90,1.4,2.4,0.45,4" & return & "dom,74,-5.65,60,6,90,1.4,2.4,0.45,4" & return & \
         "dl,74,-4.45,60,6" & return & "tb,0,-7.825,61.3,6,0.34,3.4,2.4,0"
   prSteps 30
   prCheck "a switch wall that stands in a line is known to be in its way", oiDominoWalled(74) and not oiDominoWalled(73), oiDominoWalled(74) && oiDominoWalled(73)
   prPush -10, 6
   prSteps 120
   prCheck "pushed, the line stops at the wall", item 3 of oiDominoState(74) is not true and item 1 of oiDominoState(74) >= 2, oiDominoState(74)
   prAt 10, 20
   repeat with tI = 1 to 40
      if item 2 of oiDominoState(74) is 0 then exit repeat
      prSteps 20
   end repeat
   prCheck "and stands up again, with a word about the wall", oiDominoState(74) is "4,0,false" and prStatus() contains "switch wall", oiDominoState(74) && prStatus()
   oiTogFlip
   prSteps 10
   prCheck "with its colour down the wall is not in the way", not oiDominoWalled(74), oiDominoWalled(74)
   prPush -10, 6
   repeat with tI = 1 to 40
      if item 3 of oiDominoState(74) is true then exit repeat
      prSteps 20
   end repeat
   prCheck "and the line runs through to its end", item 3 of oiDominoState(74) is true, oiDominoState(74)
   oiTogFlip
   prSteps 30
   prCheck "the wall come back where a domino lies throws nothing: the line is fast", item 3 of oiDominoState(74) is true and b3kFrameError() is empty, oiDominoState(74) && b3kFrameError()
   -- a loose domino in a cage of red bars (the red stand again now)
   put empty into tBars
   repeat with tI = 0 to 7
      put "tb,0," & (14 - 2.6) & ",61.9," & (-16 - 2.6 + 5.2 * tI / 7) & ",0.3,4.6,0.3,0" & return after tBars
      put "tb,0," & (14 + 2.6) & ",61.9," & (-16 - 2.6 + 5.2 * tI / 7) & ",0.3,4.6,0.3,0" & return after tBars
      if tI > 0 and tI < 7 then
         put "tb,0," & (14 - 2.6 + 5.2 * tI / 7) & ",61.9," & (-16 - 2.6) & ",0.3,4.6,0.3,0" & return after tBars
         put "tb,0," & (14 - 2.6 + 5.2 * tI / 7) & ",61.9," & (-16 + 2.6) & ",0.3,4.6,0.3,0" & return after tBars
      end if
   end repeat
   oiWorldBuild tBars & "dgap,75,20,60,-6,90,1.4,2.4,0.45,4,14,60,-16,180"
   prSteps 30
   put line 1 of oiDominoThings("loose") into tLoose
   prAt 14, -12.6
   prCheck "beside a domino shut in a cage of switch blocks, the hint says so", tLoose is not empty and oiHint() contains "behind bars" and oiHint() contains "switch", oiHint()
   -- walked at, the bars hold: the player is no nearer than they stand
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 60
   b3kInputInject empty
   prSteps 10
   put b3kPosition(b3kPlayer()) into tP
   prCheck "and the bars are too close together to walk between", item 3 of tP > -13.6, tP
   oiTogFlip
   prSteps 10
   prAt 14, -12.6
   prCheck "with the bars down it says to take it", oiHint() contains "Pick it up", oiHint()
   oiTogFlip
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prChain

-- 3.3's Galleon Skies: a swing carries whoever stands on its seat from one
-- end to the other; a gun's shot flies one way, is gone while the gun is
-- loaded, and passes over the head of whoever stands a ship's waist below
-- it; a great ship waits to be boarded, sails, has every deck where the
-- model shows one, waits to be left, and goes home empty
-- 3.4's railway (Copper Canyon). A track's places are where its straights
-- and turns put them. A train waits where it is boarded, whistles for who
-- comes aboard, takes up its speed no faster than it should, carries who
-- stands on a deck round a turn, waits where it is left for as long as
-- somebody is aboard, and comes round again. Whoever stands on the line
-- before one is hurt and thrown clear; whoever stands beside it is not. A
-- signal stops it, points send it another way with its tail behind it, a
-- line's end holds it, a treadle knows it is there, a bell rings for it
-- only once it has set out, and a tunnel puts each car at the other end.
-- A loose crate on a deck rides it, at the express's speed; cargo that is
-- lost comes back at the player's last flag, and any other crate where
-- it stood. Then the isle itself: its trains, its first ride, and a
-- freight too far off to see that is still where its line says.
-- where the player is in a car's own frame: "along,across,up" from its
-- middle
function prInCar pCar
   local tP, tQ, tA, tDx, tDz
   set the itemDelimiter to comma
   put b3kPosition(pCar) into tP
   put b3kPosition(b3kPlayer()) into tQ
   put b3kYaw(pCar) * pi / 180 into tA
   put item 1 of tQ - item 1 of tP into tDx
   put item 3 of tQ - item 3 of tP into tDz
   return (tDx * sin(tA) + tDz * cos(tA)) & comma & (tDx * cos(tA) - tDz * sin(tA)) & comma & (item 2 of tQ - item 2 of tP)
end prInCar

function prTrainUntil pTrain, pKind, pMost
   local tN
   set the itemDelimiter to comma
   repeat with tN = 1 to pMost
      if item 4 of oiTrainState(pTrain) is pKind then return tN
      prSteps 1
   end repeat
   return pMost + 1
end prTrainUntil

command prRailway
   local tCar, tLoco, tN, tP, tQ, tDx, tDz, tStray, tWas, tHearts, tJump, tYawWas, tTurn, tV, tPush, tTop, tS, tAt, tOk, tHome, tWrap, tFast, tSeen, tQuiet, tSp, tPast, tTread, tOver, tGone, tCrate
   prFloor
   set the itemDelimiter to comma
   -- an oval: 36 m east, half round to the north side, 36 m west, half round
   oiWorldBuild "track,-18,60.3,12,90,loop,s36,c12:180,s36,c12:180" & return & "track,0,60.3,0,0,stop,c12:-90"
   put oiTrackAt(1, 0) && oiTrackAt(1, 36) && oiTrackAt(1, 36 + 6 * pi) && oiTrackAt(1, 36 + 12 * pi) && oiTrackAt(1, -5) && oiTrackAt(2, 6 * pi) && oiTrackAt(2, 6 * pi + 4) into tAt
   put true into tOk
   put 0 into tN
   repeat for each word tP in "-18,60.3,12,90 18,60.3,12,90 30,60.3,0,180 18,60.3,-12,270 -23,60.3,12,90 -12,60.3,12,-90 -16,60.3,12,-90"
      add 1 to tN
      put word tN of tAt into tQ
      repeat with tS = 1 to 4
         if abs(item tS of tQ - item tS of tP) > 0.001 then put false into tOk
      end repeat
   end repeat
   prCheck "a track's places: along its straights, round its turns either way, and straight on past its ends", tOk, tAt
   -- a train of three on the oval, at the 9 m/s of the canyon's express:
   -- faster than any train that is ridden there
   oiWorldBuild "halt,1,34,b," & return & "halt,1,110,a,2" & return & "train,1,30,9" & return & \
         "car,r-loco,3,0.5,7.5,3.75,1.13" & return & "car,r-deck,3,0.5,7.5,11.85,1.13" & return & \
         "car,r-cont,3,0.5,7.5,19.95,1.13" & return & "shippart,3,2.7,7.5,0,1.6,0"
   put b3kThingNamed("mover " & (oiMoverCount() - 2)) into tLoco
   put b3kThingNamed("mover " & (oiMoverCount() - 1)) into tCar
   prCheck "a train is its cars, each a mover", oiTrainCount() is 1 and item 5 of oiTrainState(1) is 3 and tLoco is not empty and tCar is not empty, oiTrainState(1)
   prSteps 540
   put oiTrainState(1) into tS
   prCheck "it comes to where it is boarded, and waits there with nobody aboard", item 4 of tS is "b" and abs(item 2 of tS - 34) < 0.06 and item 3 of tS is 0 and oiMoverWaits(tCar), tS
   put b3kPosition(tCar) into tP
   prCheck "its cars stand behind its head, where the track is", abs(item 1 of tP - (-18 + 34 - 11.85)) < 0.1 and abs(item 3 of tP - 12) < 0.1 and abs(item 2 of tP - 61.43) < 0.05, tP
   -- (a loose crate on the deck with them, 2.2 m further forward)
   oiWorldBuild "k," & (item 1 of tP + 2.2) & comma & (item 2 of tP + 0.25) & comma & item 3 of tP & ",rail crate"
   put b3kThingNamed("rail crate") into tCrate
   b3kPlayerRespawn item 1 of tP, item 2 of tP + 1.3, item 3 of tP
   prSteps 30
   prCheck "its whistle blows for who comes aboard", prStatus() begins with "All aboard" and "whistle" is among the lines of oiSoundsPlayed(), prStatus() && prLine(oiSoundsPlayed())
   prCheck "and it has not gone yet", item 4 of oiTrainState(1) is "b", oiTrainState(1)
   -- the run to the far halt: how hard it pushes, how far who rides it
   -- strays from the middle of the deck, how a car moves and turns
   put 0 into tStray
   put 0 into tJump
   put 0 into tTurn
   put 0 into tPush
   put 0 into tTop
   put 0 into tV
   put b3kYaw(tCar) into tYawWas
   repeat with tN = 1 to 2400
      put b3kPosition(tCar) into tWas
      prSteps 1
      put b3kPosition(b3kPlayer()) into tQ
      put b3kPosition(tCar) into tP
      put sqrt((item 1 of tP - item 1 of tWas) ^ 2 + (item 3 of tP - item 3 of tWas) ^ 2) into tSp
      put max(tJump, tSp) into tJump
      -- the push is the car's own, as who rides it feels it: how much
      -- its speed changes in a frame, as m/s2
      put max(tPush, abs(tSp * 60 - tV) * 60) into tPush
      put tSp * 60 into tV
      put max(tTurn, abs(((b3kYaw(tCar) - tYawWas + 540) mod 360) - 180)) into tTurn
      put b3kYaw(tCar) into tYawWas
      put max(tStray, sqrt((item 1 of tQ - item 1 of tP) ^ 2 + (item 3 of tQ - item 3 of tP) ^ 2)) into tStray
      put max(tTop, item 3 of oiTrainState(1)) into tTop
      if item 4 of oiTrainState(1) is "a" then exit repeat
   end repeat
   put oiTrainState(1) into tS
   prCheck "a moment after the whistle it goes, and stops where it is left", tN > 60 and tN < 2400 and item 4 of tS is "a" and abs(item 2 of tS - 110) < 0.06, tN && tS
   prCheck "it takes up its speed and loses it gently, and runs at the speed it was given", tPush > 2 and tPush < 5.2 and abs(tTop - 9) < 0.01, tPush && tTop
   prCheck "who stands on a deck is carried round a turn", tStray < 0.3 and item 2 of tQ > item 2 of tP + 0.5, tStray && tQ && tP
   -- (what the Kit's guide says of these trains: 9 m/s round 12 m)
   put b3kPosition(tCrate) into tWas
   prCheck "and so is a loose crate that stands on it", tCrate is not empty and sqrt((item 1 of tWas - item 1 of tP) ^ 2 + (item 3 of tWas - item 3 of tP) ^ 2) < 3.2 and \
         item 2 of tWas > item 2 of tP + 0.5, tWas && tP
   -- (its head is at the fourth leg's beginning; the car behind it is on
   -- the third, which runs west)
   prCheck "and the car has turned with its track: it heads west along the oval's far side", abs(((b3kYaw(tCar) - 270 + 540) mod 360) - 180) < 2, b3kYaw(tCar)
   prCheck "a car never moves more than its speed's worth in a frame, and never spins", tJump < 0.17 and tJump > 0.14 and tTurn < 1, tJump && tTurn
   prSteps 300
   prCheck "it does not leave while someone is aboard", item 4 of oiTrainState(1) is "a", oiTrainState(1)
   b3kPlayerRespawn 0, 61, 0
   prSteps 100
   put item 4 of oiTrainState(1) into tS
   prSteps 60
   prCheck "left, it waits two seconds more and goes on", tS is "a" and item 4 of oiTrainState(1) is empty, tS && oiTrainState(1)
   put prTrainUntil(1, "b", 3600) into tN
   prCheck "and comes round to where it is boarded again", tN <= 3600 and abs(item 2 of oiTrainState(1) - 34) < 0.06, tN && oiTrainState(1)
   -- 3.4.1: who stands at a deck's END is carried round the turn too (the
   -- Kit's carry 2: the car turns under them; with carry 1 they were sent
   -- the way its middle went, and slid off its side). And a jump there,
   -- at the train's full speed on the turn, comes down on the deck where
   -- it left it (the Kit's airCarry: until then the air steered the
   -- deck's speed away and the train ran on from under whoever jumped)
   put b3kPosition(tCar) into tP
   b3kPlayerRespawn item 1 of tP - 3, item 2 of tP + 1.3, item 3 of tP
   prSteps 30
   put prInCar(tCar) into tWas
   put 0 into tStray
   put 0 into tFast
   repeat with tN = 1 to 900
      prSteps 1
      put prInCar(tCar) into tQ
      put max(tStray, sqrt((item 1 of tQ - item 1 of tWas) ^ 2 + (item 2 of tQ - item 2 of tWas) ^ 2)) into tStray
      -- (a second more at its full speed: a third of the turn)
      if tFast is 0 and item 3 of oiTrainState(1) > 8.9 then put tN into tFast
      if tFast > 0 and tN >= tFast + 60 then exit repeat
   end repeat
   prCheck "who stands at a deck's end is carried round the turn as well", tN < 900 and tStray < 0.3 and abs(item 1 of tWas + 3) < 0.3 and item 3 of tQ > 0.5 and \
         abs(((b3kYaw(tCar) - 90 + 540) mod 360) - 180) > 40, tN && tStray && tWas && tQ && b3kYaw(tCar)
   put prInCar(tCar) into tWas
   b3kPlayerJump
   put 0 into tTop
   repeat with tS = 1 to 110
      prSteps 1
      put max(tTop, item 3 of prInCar(tCar)) into tTop
      if tS > 20 and b3kPlayerOnGround() then exit repeat
   end repeat
   put prInCar(tCar) into tQ
   prCheck "a jump on a deck at speed, on the turn, comes down on the deck where it left it", tTop > item 3 of tWas + 1.7 and b3kPlayerOnGround() and \
         abs(item 1 of tQ - item 1 of tWas) < 0.5 and abs(item 2 of tQ - item 2 of tWas) < 0.5 and abs(item 3 of tQ - item 3 of tWas) < 0.1 and \
         item 3 of oiTrainState(1) > 8.9, tTop && tWas && tQ && oiTrainState(1)
   -- 4.1: a crate that FOLLOWS (a world's cargo, "k,...,follow") holds the
   -- train at its far halt for as long as it stands on a deck, as who
   -- rides does: set down there, it is not carried off round the oval
   -- while who brought it steps across to the next train. The loose
   -- crate above is not one, and the train left with it ("left, it
   -- waits two seconds more and goes on": the first 4.1 held for any
   -- crate, and this railway's train never came round again)
   put prTrainUntil(1, "a", 2400) into tN
   put b3kPosition(tCar) into tP
   oiWorldBuild "k," & item 1 of tP & comma & (item 2 of tP + 0.25) & comma & item 3 of tP & ",cargo crate,,,follow"
   put b3kThingNamed("cargo crate") into tCrate
   b3kPlayerRespawn 0, 61, 0
   prSteps 300
   put b3kPosition(tCrate) into tQ
   prCheck "a crate that follows, stood on a deck, holds its train at the far halt", tN <= 2400 and tCrate is not empty and item 4 of oiTrainState(1) is "a" and \
         item 2 of tQ > item 2 of tP + 0.5 and sqrt((item 1 of tQ - item 1 of tP) ^ 2 + (item 3 of tQ - item 3 of tP) ^ 2) < 1, tN && oiTrainState(1) && tQ && tP
   b3kMoveTo tCrate, 4, 60.6, 0
   b3kSetVelocity tCrate, 0, 0, 0
   prSteps 200
   prCheck "and taken off, the train waits its two seconds and goes on", item 4 of oiTrainState(1) is empty, oiTrainState(1)
   -- beside a line, and on it. A train of two runs 50 m along the floor
   -- to the end of its line
   prFloor
   prCheck "a world left takes its railway with it", oiTrainCount() is 0, oiTrainCount()
   oiWorldBuild "track,-25,60.12,-10,90,stop,s50" & return & "train,1,8,6" & return & \
         "car,r-loco,3,0.5,7.5,3.75,1.13" & return & "car,r-deck,3,0.5,7.5,11.85,1.13"
   put b3kThingNamed("mover " & oiMoverCount()) into tCar
   b3kPlayerRespawn 0, 60.9, -7.3
   put oiState("hearts") into tHearts
   put prTrainUntil(1, "x", 1200) into tN
   put b3kPosition(b3kPlayer()) into tQ
   prCheck "who stands clear beside the line is passed by", oiState("hearts") is tHearts and abs(item 1 of tQ) < 0.5 and abs(item 3 of tQ + 7.3) < 0.5, tHearts && oiState("hearts") && tQ
   prCheck "at the end of its line a train rests, for good", tN <= 1200 and abs(item 2 of oiTrainState(1) - 50) < 0.06 and oiMoverWaits(tCar), tN && oiTrainState(1)
   -- on the engine's own front, over where it hits: who rides there is
   -- not who stands before it
   prFloor
   oiWorldBuild "track,-25,60.12,-10,90,stop,s50" & return & "train,1,8,6" & return & \
         "car,r-loco,3,0.5,7.5,3.75,1.13" & return & "car,r-deck,3,0.5,7.5,11.85,1.13"
   put b3kThingNamed("mover " & (oiMoverCount() - 1)) into tLoco
   b3kPlayerRespawn -17.4, 62.6, -10
   put oiState("hearts") into tHearts
   put prTrainUntil(1, "x", 1200) into tN
   put b3kPosition(b3kPlayer()) into tQ
   put b3kPosition(tLoco) into tP
   prCheck "who rides on the front of the engine is not hit by it", tN <= 1200 and oiState("hearts") is tHearts and item 2 of tQ > item 2 of tP + 0.5 and \
         abs(item 1 of tQ - item 1 of tP - 3.35) < 0.5 and abs(item 3 of tQ + 10) < 0.5, tN && tHearts && oiState("hearts") && tQ && tP
   prFloor
   oiWorldBuild "track,-25,60.12,-10,90,stop,s50" & return & "train,1,8,6" & return & \
         "car,r-loco,3,0.5,7.5,3.75,1.13" & return & "car,r-deck,3,0.5,7.5,11.85,1.13"
   b3kPlayerRespawn 4, 60.9, -10.4
   put oiState("hearts") into tHearts
   repeat with tN = 1 to 600
      prSteps 1
      if oiState("hearts") < tHearts then exit repeat
   end repeat
   prSteps 40
   put b3kPosition(b3kPlayer()) into tQ
   prCheck "who stands on the line before a train is hurt, and thrown clear to the side", oiState("hearts") is tHearts - 1 and item 3 of tQ < -11.9, tHearts && oiState("hearts") && tQ
   -- a signal, a bell, a tunnel, points, a line's end and a treadle. The
   -- main line runs 56 m east along z 6 and its end leads to its
   -- beginning: a tunnel's jump. A spur leaves it half way and turns
   -- south (track 2), and its turn leads on to 10 m of straight that end
   -- (track 3): two tracks, so that a train on them has its head on one
   -- and its tail on another, twice. Plate 91 (prFloor's) throws the
   -- points; plate 92 is the signal's; the treadle is on the turn
   prFloor
   oiWorldBuild "track,-28,60.12,6,90,loop,s56" & return & "track,0,60.12,6,90,3:0,c12:-90" & return & "track,12,60.12,18,0,stop,s10" & return & \
         "points,1,28,2,0,91" & return & "src,plate,92,-12,60,0,0,0" & return & "halt,1,14,s,92" & return & \
         "signal,-16,60,9,0,92" & return & "src,treadle,93,11.4,60,14.2,2,15" & return & "bell,6,60,3,0,1,40" & return & "bell,2,60,3,0,1,30" & return & \
         "train,1,6,5" & return & "car,r-loco,3,0.5,7.5,3.75,1.13" & return & "car,r-deck,3,0.5,7.5,11.85,1.13"
   put b3kThingNamed("mover " & (oiMoverCount() - 1)) into tLoco
   put b3kThingNamed("mover " & oiMoverCount()) into tCar
   put oiState("sources") into tTread
   put prTrainUntil(1, "s", 600) into tN
   prSteps 60
   put oiTrainState(1) into tS
   prCheck "a train stops at a signal that is red", item 4 of tS is "s" and abs(item 2 of tS - 14) < 0.06 and oiSignalsGreen() is 0, tS && oiSignalsGreen()
   prCheck "a bell is quiet for a train that stands at a halt, near as it is", not oiBellOn(1), oiBellOn(1)
   prAt -12, 0
   prSteps 40
   prCheck "the signal turns green and the train goes", oiSignalsGreen() is 1 and item 4 of oiTrainState(1) is empty and item 3 of oiTrainState(1) > 0, oiSignalsGreen() && oiTrainState(1)
   prCheck "and the bell rings for it now that it is coming", oiBellOn(1), oiBellOn(1)
   -- off the plate: the signal is red again by the time it has been round
   prAt 0, -20
   put 0 into tWrap
   put 0 into tFast
   put false into tQuiet
   put false into tSeen
   put false into tPast
   put false into tOver
   put false into tGone
   repeat with tN = 1 to 1500
      put b3kPosition(tLoco) into tWas
      prSteps 1
      put b3kPosition(tLoco) into tP
      if abs(item 1 of tP - item 1 of tWas) > tWrap then
         put abs(item 1 of tP - item 1 of tWas) into tWrap
         put b3kVelocity(tLoco) into tV
         put sqrt(item 1 of tV ^ 2 + item 3 of tV ^ 2) into tFast
      end if
      put oiTrainState(1) into tS
      if item 1 of tS is not 1 then put true into tSeen
      -- the bell is 40 m along a ring of 56 m: the tail is past it as
      -- the head comes to the ring's end, and round again the train is
      -- "coming" from 35 m short of it, 5 m along
      if item 2 of tS > 50 then put true into tPast
      -- the second bell is 30 m along: the train's tail is over it
      -- until its head is 45.6 m along, and it rings 3 m more
      if item 2 of tS > 35 and item 2 of tS < 44 and oiBellOn(2) then put true into tOver
      if item 2 of tS > 50 and item 2 of tS < 55.5 and not oiBellOn(2) then put true into tGone
      if tPast and item 2 of tS < 4.5 and item 4 of tS is empty and not oiBellOn(1) then put true into tQuiet
      if tWrap > 40 and item 4 of tS is "s" then exit repeat
   end repeat
   prCheck "a bell rings on while the train's cars are over it, and is quiet once the last is past", tOver and tGone, tOver && tGone
   prCheck "and a bell it will not come to for a while yet, round its ring, is quiet", tQuiet, tQuiet
   prCheck "with the points not thrown it keeps to its line", not tSeen, tSeen
   prCheck "into one tunnel and out of the other: a car is PUT there, in a frame, not flung there", tWrap > 40 and tFast < 20, tWrap && tFast
   prCheck "and it stops at the signal again, red by then", item 4 of tS is "s" and abs(item 2 of tS - 14) < 0.06, tS
   prCheck "a treadle is off while no train is over it", tTread > 2 and not oiSourceOn(tTread), tTread && oiSourceOn(tTread)
   -- a crate on the signal's plate, and the player on the points'
   oiWorldBuild "k,-12,60,0"
   prAt -6, 0
   prSteps 30
   put 0 into tStray
   put 0 into tSeen
   repeat with tN = 1 to 1500
      prSteps 1
      put oiTrainState(1) into tS
      if item 1 of tS is 3 and item 2 of tS > 1 and item 2 of tS < 3 then
         -- its head is on the straight: the car behind is still on the
         -- turn that led to it, not out along the main line, and not on
         -- the straight's own line drawn back
         put oiTrackAt(2, 6 * pi + item 2 of tS - 11.85) into tAt
         put b3kPosition(tCar) into tP
         put max(tStray, sqrt((item 1 of tP - item 1 of tAt) ^ 2 + (item 3 of tP - item 3 of tAt) ^ 2)) into tStray
         add 1 to tSeen
      end if
      if item 4 of tS is "x" then exit repeat
   end repeat
   prCheck "points that are thrown send a train the other way, and its tail follows it round the turn it took", tSeen > 5 and tStray < 0.3, tSeen && tStray
   prCheck "it rests at the end of the spur", item 1 of tS is 3 and abs(item 2 of tS - 10) < 0.06 and item 4 of tS is "x", tS
   prSteps 20
   prCheck "a treadle is on while a train's tail stands over it, its head on the next track", oiSourceOn(tTread), oiSourceOn(tTread)
   prCheck "and the bell of the line it turned off is quiet: it never came that way", not oiBellOn(1), oiBellOn(1)
   -- cargo that is taken along by train: lost, it comes back at the
   -- player's last flag (no train goes back to where it stood); any other
   -- crate, and this one before a flag was reached, where it stood
   prFloor
   oiWorldBuild "i,flag,6,60,6,0" & return & "i,flag,-9,60,9,0" & return & "k,-4,60,-4,,,,follow" & return & "k,-4,60,4,plain crate"
   prSteps 10
   b3kMoveTo b3kThingNamed("heavy crate"), -4, -500, -4
   prSteps 30
   put b3kPosition(b3kThingNamed("heavy crate")) into tP
   prCheck "cargo lost before any flag is back where it stood", abs(item 1 of tP + 4) < 0.3 and abs(item 3 of tP + 4) < 0.3 and abs(item 2 of tP - 60.5) < 0.2, tP
   prAt 6, 6
   put oiState("check") into tHome
   b3kMoveTo b3kThingNamed("heavy crate"), -4, -500, -4
   b3kMoveTo b3kThingNamed("plain crate"), -4, -500, 4
   prSteps 30
   put b3kPosition(b3kThingNamed("heavy crate")) into tP
   put b3kPosition(b3kThingNamed("plain crate")) into tQ
   prCheck "lost with a flag reached, it waits beside that flag", item 1 to 3 of tHome is "6,61,6" and abs(item 1 of tP - 7.5) < 0.3 and abs(item 3 of tP - 6) < 0.3 and abs(item 2 of tP - 60.5) < 0.2, tHome && tP
   prCheck "and a crate that is not cargo is back where it stood, as ever", abs(item 1 of tQ + 4) < 0.3 and abs(item 3 of tQ - 4) < 0.3, tQ
   -- (on to a second flag, and lost again: it stays cargo)
   prAt -9, 9
   b3kMoveTo b3kThingNamed("heavy crate"), -4, -500, -4
   prSteps 30
   put b3kPosition(b3kThingNamed("heavy crate")) into tP
   prCheck "lost again further on, it is at the flag reached since: it stays cargo", abs(item 1 of tP + 7.5) < 0.3 and abs(item 3 of tP - 9) < 0.3, tP
   -- the isle itself: its trains, its buttes, and its first ride
   oiGoWorld 14
   b3kPause
   prSteps 30
   prCheck "Copper Canyon has its trains, its bells and its buttes", oiTrainCount() >= 7 and oiBellOn(1) is false and b3kThingNamed("isle") is not empty and oiState("bossname") is "Big Iron", oiTrainCount() && oiState("bossname")
   put b3kThingNamed("mover 5") into tCar
   put b3kPosition(tCar) into tHome
   prCheck "its first train waits at its platform", oiMoverWaits(tCar) and item 4 of oiTrainState(2) is "b", oiTrainState(2)
   b3kPlayerRespawn item 1 of tHome, item 2 of tHome + 1.3, item 3 of tHome
   put prTrainUntil(2, "a", 2400) into tN
   put b3kPosition(tCar) into tP
   put b3kPosition(b3kPlayer()) into tQ
   prCheck "and carries who boards it to the next, far down the canyon", tN <= 2400 and sqrt((item 1 of tP - item 1 of tHome) ^ 2 + (item 3 of tP - item 3 of tHome) ^ 2) > 50 and \
         abs(item 1 of tQ - item 1 of tP) < 0.5 and abs(item 3 of tQ - item 3 of tP) < 0.5 and item 2 of tQ > item 2 of tP, tN && tHome && tP && tQ
   -- the freight, out of sight from here, is where its line says it is
   -- (looked at nine times in fifteen seconds, in which it runs most of
   -- its ring: never far from its place, and not standing still)
   put b3kThingNamed("mover 11") into tLoco
   put b3kPosition(tLoco) into tWas
   put 0 into tStray
   put 0 into tJump
   repeat 9 times
      prSteps 100
      put oiTrainState(4) into tS
      put oiTrackAt(item 1 of tS, item 2 of tS - 3.75) into tAt
      put b3kPosition(tLoco) into tP
      put max(tStray, sqrt((item 1 of tP - item 1 of tAt) ^ 2 + (item 3 of tP - item 3 of tAt) ^ 2)) into tStray
      put max(tJump, sqrt((item 1 of tP - item 1 of tWas) ^ 2 + (item 3 of tP - item 3 of tWas) ^ 2)) into tJump
   end repeat
   prCheck "a train too far off to see is still where its line says, near enough", tStray < 2.5 and tJump > 20, tStray && tJump && tS && tWas
end prRailway

-- a vector "x,y,z" turned by a quaternion "x,y,z,w"
function prQuatTurn pQ, pV
   local tX, tY, tZ, tW, tVx, tVy, tVz, tCx, tCy, tCz, tDx, tDy, tDz
   set the itemDelimiter to comma
   put item 1 of pQ into tX
   put item 2 of pQ into tY
   put item 3 of pQ into tZ
   put item 4 of pQ into tW
   put item 1 of pV into tVx
   put item 2 of pV into tVy
   put item 3 of pV into tVz
   put tY * tVz - tZ * tVy into tCx
   put tZ * tVx - tX * tVz into tCy
   put tX * tVy - tY * tVx into tCz
   put tY * tCz - tZ * tCy into tDx
   put tZ * tCx - tX * tCz into tDy
   put tX * tCy - tY * tCx into tDz
   return (tVx + 2 * tW * tCx + 2 * tDx) & comma & (tVy + 2 * tW * tCy + 2 * tDy) & comma & (tVz + 2 * tW * tCz + 2 * tDz)
end prQuatTurn

-- 3.5, Starlight Pier: a track's hills, the speeds a coaster is given, its
-- cart's height and lean, who rides it, the bars across its track, a
-- bumper car and the quiet bell where the way crosses its ring, a pier,
-- the big wheel's pins over its gondolas, and a rail tipped to its slope
command prFair
   local tAt, tOk, tN, tP, tQ, tS, tD, tCar, tKart, tHearts, tSlow, tFast, tLate, tOff, tUp, tDown, tRoll, tOut, tAir, tHit, tJumped, tBells, tThings, tDecor
   local tOn, tV, tFirst, tK, tI, tA, tLine, tWorld, tPose, tNose, tWorst, tNear, tG, tPin, tTurned, tWas, tWant
   prFloor
   set the itemDelimiter to comma
   -- a line north along the floor: level, up 6 m in 20, level, down 6 m in
   -- 24, level, and a quarter turn to the left
   oiWorldBuild "track,0,60.3,-40,0,stop,s10,h20:6,s10,h24:-6,s46,c12:90,s10"
   put oiTrackAt(1, 5) && oiTrackAt(1, 15) && oiTrackAt(1, 20) && oiTrackAt(1, 30) && oiTrackAt(1, 35) && oiTrackAt(1, 52) && oiTrackAt(1, 64) && oiTrackAt(1, 200) into tAt
   put "0,60.3,-35,0,0 0,61.178680,-25,0,0.333216 0,63.3,-20,0,0.471239 0,66.3,-10,0,0 0,66.3,-5,0,0 0,63.3,12,0,-0.392699 0,60.3,24,0,0" into tWant
   put (the number of words of tAt is 8) into tOk
   repeat with tN = 1 to 7
      put word tN of tAt into tP
      put word tN of tWant into tQ
      repeat with tI = 1 to 5
         if abs(item tI of tP - item tI of tQ) > 0.001 then put false into tOk
      end repeat
   end repeat
   put word 8 of tAt into tP
   if abs(item 2 of tP - 60.3) > 0.001 or abs(item 5 of tP) > 0.001 then put false into tOk
   prCheck "a track's hills: half a wave each, level where they begin and end, steepest half way, and level past its end", tOk, tAt
   -- a coaster's train of one cart: 3 m/s from 8 m on (the lift), 9 from
   -- 32 (the drop), 6 from 66; boarded at 4, left at 104; two bars across
   -- the track where it runs at 6, at the height of the cart's top
   oiWorldBuild "speed,1,8,3" & return & "speed,1,32,9" & return & "speed,1,66,6" & return & "halt,1,4,b,bars" & return & "halt,1,104,a,2" & return & \
         "train,1,4,7,coaster" & return & "car,a-cart,2.4,0.5,3.9,1.95,1.55" & return & "z,0,62.1,38,3,1" & return & "z,0,62.1,52,3,1"
   put b3kThingNamed("mover " & oiMoverCount()) into tCar
   prSteps 30
   put b3kPosition(tCar) into tP
   prCheck "a coaster's train waits where it is boarded, its cart on the track", item 4 of oiTrainState(1) is "b" and abs(item 1 of tP) < 0.05 and \
         abs(item 3 of tP + 37.95) < 0.05 and abs(item 2 of tP - 61.85) < 0.03, oiTrainState(1) && tP
   put the number of lines of oiSoundsPlayed() into tBells
   b3kPlayerRespawn 0, 63.5, item 3 of tP
   prSteps 40
   prCheck "it rings its bell for who comes aboard, and says what its ride asks", prStatus() begins with "Hold on tight, and jump the bars" and \
         "bell" is among the lines of line tBells + 1 to -1 of oiSoundsPlayed(), prStatus() && prLine(line tBells + 1 to -1 of oiSoundsPlayed())
   put oiState("hearts") into tHearts
   put 0 into tSlow
   put 0 into tFast
   put 0 into tLate
   put 0 into tOff
   put 0 into tUp
   put 0 into tDown
   put 0 into tAir
   put empty into tHit
   put false into tJumped
   repeat with tN = 1 to 3000
      prSteps 1
      put oiTrainState(1) into tS
      put item 2 of tS into tD
      put b3kPosition(tCar) into tP
      put oiTrackAt(1, tD - 1.95) into tAt
      put max(tOff, abs(item 2 of tP - item 2 of tAt - 1.55)) into tOff
      if tD >= 8 and tD < 32 then put max(tSlow, item 3 of tS) into tSlow
      if tD >= 66 then put max(tLate, item 3 of tS) into tLate
      put max(tFast, item 3 of tS) into tFast
      put min(tUp, item 1 of oiCarLean(tCar)) into tUp
      put max(tDown, item 1 of oiCarLean(tCar)) into tDown
      -- (over the hills, before the bars: is the cart under their feet?)
      if tD < 70 and not b3kPlayerOnGround() then add 1 to tAir
      -- the first bar is ridden into; the second is jumped, 2.5 m before it
      if tHit is empty and tD - 1.95 > 80.5 then put oiState("hearts") & comma & prInCar(tCar) into tHit
      if not tJumped and tD - 1.95 >= 89.5 then
         b3kPlayerJump
         put true into tJumped
      end if
      if item 4 of tS is "a" then exit repeat
   end repeat
   -- (down to a speed by its place, to within what one frame's braking
   -- takes off: 0.04 m/s)
   prCheck "it runs slowly up its lift and fast down the drop, and is down to each speed by the place that asks for it", tN < 3000 and abs(tSlow - 3) < 0.05 and \
         abs(tFast - 9) < 0.01 and abs(tLate - 6) < 0.05, tN && tSlow && tFast && tLate
   prCheck "its cart keeps to the height of its track over the hills", tOff < 0.03, tOff
   prCheck "and its look tips with the slope: nose up on the rise, nose down on the fall", tUp < -23 and tUp > -25.5 and tDown > 19.5 and tDown < 21.6, tUp && tDown
   put prInCar(tCar) into tQ
   prCheck "who stands on a cart is carried over the hills, the cart under their feet", tAir < 12 and abs(item 1 of tQ) < 1.9 and abs(item 2 of tQ) < 1.2 and \
         item 3 of tQ > 0.5, tAir && tQ
   prCheck "a bar across the track costs who rides into it a heart, and the knock leaves them on the cart", item 1 of tHit is tHearts - 1 and \
         abs(item 2 of tHit) < 1.9 and abs(item 3 of tHit) < 1.2 and item 4 of tHit > 0.5, tHearts && tHit
   prCheck "a jump clears the next", tJumped and oiState("hearts") is tHearts - 1, oiState("hearts")
   -- left, it goes on round the turn at 6 m/s: 0.33 of atan(36 / 120)
   b3kPlayerRespawn 0, 61, 0
   put 0 into tRoll
   put 0 into tOut
   repeat with tN = 1 to 1200
      prSteps 1
      put min(tRoll, item 2 of oiCarLean(tCar)) into tRoll
      put max(tOut, item 2 of oiCarLean(tCar)) into tOut
      if item 4 of oiTrainState(1) is "x" then exit repeat
   end repeat
   prCheck "round a turn to the left its cart leans to the left, into the turn", tN < 1200 and tRoll < -5.2 and tRoll > -5.6 and tOut < 0.01, tN && tRoll && tOut
   -- a bumper car: a train of the kind "kart" on a ring of 5 m, and a
   -- quiet bell where the way crosses the ring
   put b3kThingCount() into tThings
   put b3kDecorCount() into tDecor
   oiWorldBuild "track,-15,60.02,-10,90,loop,c5:90,c5:90,c5:90,c5:90" & return & "bell,-15,60,-10,0,2,0,quiet,1.3"
   prCheck "a quiet bell is no post and no lamps", b3kThingCount() is tThings and b3kDecorCount() is tDecor, (b3kThingCount() - tThings) && (b3kDecorCount() - tDecor)
   oiWorldBuild "train,2,7.85,4,kart" & return & "car,a-kart,2,1.2,2.9,1.45,0.7"
   put b3kThingNamed("mover " & oiMoverCount()) into tKart
   prSteps 150
   put the number of lines of oiSoundsPlayed() into tBells
   put 0 into tOn
   put 0 into tSlow
   put 9 into tFast
   put true into tOk
   -- (two laps: 31.4 m at 4 m/s is 471 frames)
   repeat with tN = 1 to 942
      prSteps 1
      if oiBellOn(1) then add 1 to tOn
      put item 3 of oiTrainState(2) into tV
      put max(tSlow, tV) into tSlow
      put min(tFast, tV) into tFast
      if item 4 of oiTrainState(2) is not empty then put false into tOk
      put b3kPosition(tKart) into tP
      if abs(sqrt((item 1 of tP + 15) ^ 2 + (item 3 of tP + 15) ^ 2) - 5) > 0.2 then put false into tOk
   end repeat
   prCheck "a kart drives its ring round and round at its speed, and stops for nothing", tOk and abs(tSlow - 4) < 0.01 and abs(tFast - 4) < 0.01, tOk && tSlow && tFast
   -- (coming: within 1.3 s, 5.2 m; over it: until its 2.9 m and 3 m more
   -- are past. 11.1 m of 31.4)
   prCheck "a quiet bell says when one is coming, 1.3 seconds before, and makes no sound", abs(tOn / 942 - 0.353) < 0.03 and \
         "bell" is not among the lines of line tBells + 1 to -1 of oiSoundsPlayed(), tOn && prLine(line tBells + 1 to -1 of oiSoundsPlayed())
   put oiState("hearts") into tHearts
   b3kPlayerRespawn -15, 60.9, -20
   repeat with tN = 1 to 600
      prSteps 1
      if oiState("hearts") < tHearts then exit repeat
   end repeat
   prCheck "a kart knocks who stands in its way", tN <= 600 and oiState("hearts") is tHearts - 1, tN && oiState("hearts")
   b3kPlayerRespawn 0, 61, 0
   prSteps 30
   -- a pier: a deck on piles
   put b3kThingCount() into tThings
   put b3kDecorCount() into tDecor
   oiWorldBuild "isle,pier,20,64,10,6,1,8,0,6,5,0"
   put b3kRayHit(20, 70, 10, 0, -12, 0) into tHit
   prCheck "a pier is a deck to stand on, with its planks and its piles", b3kThingCount() is tThings + 1 and b3kDecorCount() is tDecor + 2 and tHit is not empty and \
         b3kNameOf(tHit) is "isle" and abs(item 2 of b3kHitPoint() - 64.5) < 0.01, (b3kThingCount() - tThings) && (b3kDecorCount() - tDecor) && b3kNameOf(tHit) && b3kHitPoint()
   oiWorldBuild "isle,pier,20,64,24,6,1,8,0,6,5,1"
   prCheck "one nobody reaches is only its look", b3kThingCount() is tThings + 1 and b3kDecorCount() is tDecor + 4 and b3kRayHit(20, 70, 24, 0, -4, 0) is empty, \
         (b3kThingCount() - tThings) && (b3kDecorCount() - tDecor)
   -- the big wheel: four gondolas on a ring of 5 m round a hub, turning in
   -- a plane along x (its turn is 90), each hanging 2.49 m under its pin
   put oiMoverCount() + 1 into tFirst
   put b3kDecorCount() into tDecor
   put empty into tWorld
   repeat with tK = 0 to 3
      put "ship,a-gondola,2.8,0.5,2.8,90,0.5,0" into tLine
      repeat with tI = 0 to 7
         put (tI + 2 * tK) * pi / 4 into tA
         put comma & (15 - 5 * sin(tA)) & comma & (75 - 5 * cos(tA) - 2.49) & comma & -20 after tLine
      end repeat
      put tLine & return after tWorld
   end repeat
   oiWorldBuild tWorld & "wheel,15,75,-20,90,5,4," & tFirst & ",-1,0,2.49,12"
   prCheck "a big wheel is its gondolas, its wheel and the frame that carries it", oiMoverCount() is tFirst + 3 and b3kDecorCount() is tDecor + 2 and \
         oiSailDecor(-1) is not empty, oiMoverCount() - tFirst && (b3kDecorCount() - tDecor)
   put 0 into tWorst
   put empty into tWas
   put true into tTurned
   repeat for each item tN in "45,55,70"
      prSteps tN
      put b3kDecorPose(oiSailDecor(-1)) into tPose
      if item 4 to 7 of tPose is tWas then put false into tTurned
      put item 4 to 7 of tPose into tWas
      repeat with tK = 0 to 3
         put b3kPosition(b3kThingNamed("mover " & (tFirst + tK))) into tG
         -- the pin nearest over this gondola: in the wheel's own frame
         -- pin i is at (0, -5 cos, 5 sin) of i quarter turns
         put 1e9 into tNear
         repeat with tI = 0 to 3
            put prQuatTurn(item 4 to 7 of tPose, "0," & (0 - 5 * cos(tI * pi / 2)) & comma & (5 * sin(tI * pi / 2))) into tPin
            put min(tNear, sqrt((15 + item 1 of tPin - item 1 of tG) ^ 2 + (75 + item 2 of tPin - item 2 of tG - 2.49) ^ 2 + (-20 + item 3 of tPin - item 3 of tG) ^ 2)) into tNear
         end repeat
         put max(tWorst, tNear) into tWorst
      end repeat
   end repeat
   -- (a gondola goes from stop to stop along a chord: half way it is
   -- 0.38 m inside the ring its pin goes round)
   prCheck "the wheel turns with its gondolas: over every one there is a pin, wherever they are", tTurned and tWorst < 0.45, tTurned && tWorst
   -- a rail going up a hill: tipped 20 degrees nose up, then turned east
   oiWorldBuild "u,a-hill,5,61,5,1,1,1.05,90,-20"
   put b3kDecorPose(oiDecorLast()) into tPose
   put prQuatTurn(item 4 to 7 of tPose, "0,0,1") into tNose
   prCheck "a rail on a hill is tipped to its slope and then turned: its nose points up the hill", item 1 to 3 of tPose is "5,61,5" and \
         abs(item 1 of tNose - cos(pi / 9)) < 0.001 and abs(item 2 of tNose - sin(pi / 9)) < 0.001 and abs(item 3 of tNose) < 0.001 and \
         item 8 to 10 of tPose is "1,1,1.05", tPose && tNose
end prFair

command prShipSpot pShip, pX, pZ, pTop, pWhat
   local tAt, tGot
   set the itemDelimiter to comma
   -- the model's own metres: its waist's deck is at 2.10, its middle
   -- 1.25 aft, and it is drawn 1.6 times its size
   put oiShipAt(pShip, ((pZ + 1.25) * 1.6) & comma & 0 & comma & (pX * 1.6)) into tAt
   b3kPlayerRespawn item 1 of tAt, item 2 of tAt + 0.25 + (pTop - 2.1) * 1.6 + 0.8 + 0.5, item 3 of tAt
   prSteps 45
   put (b3kY(b3kPlayer()) - 0.8 - b3kY(pShip) - 0.25) / 1.6 + 2.1 into tGot
   prCheck "the ship is solid at " & pWhat, abs(tGot - pTop) < 0.04, pWhat && "wanted" && pTop && "stood at" && format("%.3f", tGot)
end prShipSpot

command prSkies
   local tShip, tSeat, tN, tT, tHome, tNear, tFar, tP, tLow, tStill, tWas, tQ, tHearts, tD, tAway, tOff
   prFloor
   -- a gun's shot along x, at the height of a player's middle
   put oiState("hearts") into tHearts
   oiWorldBuild "e,shot,p-ball,9,1.1,-12,61.5,10,12,61.5,10,1,0"
   prAt 0, 10
   prSteps 70
   prCheck "a gun's shot hurts who stands in its way", oiState("hearts") is tHearts - 1, tHearts && oiState("hearts")
   -- had it turned back as a saw does, it would pass again 2.7 s later
   prAt 0, 10
   prSteps 200
   prCheck "and does not come back the way it went", oiState("hearts") is tHearts - 1, oiState("hearts")
   prSteps 130
   prCheck "but is fired again once the gun is loaded", oiState("hearts") is tHearts - 2, oiState("hearts")
   -- one that flies 2.9 m over a deck: nothing to who stands under it
   oiWorldBuild "e,shot,p-ball,9,1.1,-12,62.9,-10,12,62.9,-10,1,0"
   put oiState("hearts") into tHearts
   prAt 0, -10
   prSteps 340
   prCheck "a shot over the head of who keeps to the deck does no harm", oiState("hearts") is tHearts, tHearts && oiState("hearts")
   prSkiesLand
   prSkiesBoss
   -- the isle itself: its first swing, and its first ship
   oiGoWorld 13
   b3kPause
   prSteps 30
   set the itemDelimiter to comma
   repeat with tN = 1 to 12
      put b3kThingNamed("mover " & tN) into tT
      if tT is empty then next repeat
      if oiShipParts(tT) > 10 and tShip is empty then put tT into tShip
      if oiShipParts(tT) is 0 and tSeat is empty then put tT into tSeat
   end repeat
   prCheck "Galleon Skies has a swing and a ship of many parts", tSeat is not empty and tShip is not empty, tSeat && tShip && oiShipParts(tShip)
   if tSeat is empty or tShip is empty then exit prSkies
   put b3kPosition(tShip) into tHome
   -- the swing over one whole to and fro: its two ends, and how low between
   put b3kPosition(tSeat) into tNear
   put tNear into tFar
   put item 2 of tNear into tLow
   repeat 560 times
      prSteps 1
      put b3kPosition(tSeat) into tP
      if item 3 of tP > item 3 of tNear then put tP into tNear
      if item 3 of tP < item 3 of tFar then put tP into tFar
      if item 2 of tP < tLow then put item 2 of tP into tLow
   end repeat
   prCheck "a swing's seat goes to and fro on an arc, level at its ends", abs(item 2 of tNear - item 2 of tFar) < 0.02 and item 3 of tNear - item 3 of tFar > 7.9 and item 2 of tNear - tLow > 1, tNear && tFar && tLow
   -- stood on at one end as it rests there, and carried to the other
   put 0 into tStill
   repeat 700 times
      put b3kPosition(tSeat) into tWas
      prSteps 1
      if b3kPosition(tSeat) is tWas and abs(item 3 of tWas - item 3 of tNear) < 0.02 then
         add 1 to tStill
      else
         put 0 into tStill
      end if
      if tStill >= 3 then exit repeat
   end repeat
   b3kPlayerRespawn item 1 of tNear, item 2 of tNear + 1.1, item 3 of tNear
   repeat 420 times
      prSteps 1
      if abs(item 3 of b3kPosition(tSeat) - item 3 of tFar) < 0.02 then exit repeat
   end repeat
   put b3kPosition(b3kPlayer()) into tP
   put b3kPosition(tSeat) into tQ
   prCheck "and carries who stands on it from one end to the other", abs(item 3 of tQ - item 3 of tFar) < 0.02 and abs(item 3 of tP - item 3 of tQ) < 0.6 and item 2 of tP > item 2 of tQ + 0.5, tP && tQ
   -- the ship has not left her pier in all that time
   prCheck "a ship that waits is still at her pier with nobody aboard", b3kPosition(tShip) is tHome, tHome && b3kPosition(tShip)
   prShipSpot tShip, 1.2, -2.0, 2.1, "her waist"
   prCheck "her bell rings for who comes aboard", prStatus() begins with "All aboard", prStatus()
   prSteps 20
   prCheck "and she is still there a second later", b3kPosition(tShip) is tHome, b3kPosition(tShip)
   -- she sails, and who stands her waist sails with her
   repeat 2400 times
      put b3kPosition(tShip) into tWas
      prSteps 1
      put b3kPosition(tShip) into tP
      if tP is tWas and (item 1 of tP - item 1 of tHome) ^ 2 + (item 3 of tP - item 3 of tHome) ^ 2 > 400 then exit repeat
   end repeat
   put sqrt((item 1 of tP - item 1 of tHome) ^ 2 + (item 3 of tP - item 3 of tHome) ^ 2) into tAway
   put b3kPosition(b3kPlayer()) into tQ
   prCheck "then she sails to her far pier, and who stands her waist sails with her", tAway > 50 and abs(item 1 of tQ - item 1 of tP) < 3 and abs(item 3 of tQ - item 3 of tP) < 3 and item 2 of tQ > item 2 of tP, tAway && tP && tQ
   -- every deck, stair and rail of the model, where the model shows it
   prShipSpot tShip, 0, -1.9, 2.37, "her hatch's cover"
   prShipSpot tShip, 2.0, -1.9, 2.1, "a gangway's sill"
   prShipSpot tShip, 2.0, 0, 2.6, "a rail"
   prShipSpot tShip, -1.35, -0.95, 2.65, "the barrel on deck"
   prShipSpot tShip, 1.3, -0.9, 2.56, "the crate on deck"
   prShipSpot tShip, 1.35, -3.25, 2.45, "the first stair aft"
   prShipSpot tShip, 1.35, -3.62, 2.8, "the second"
   prShipSpot tShip, 1.35, -4.0, 3.15, "the third"
   prShipSpot tShip, 1.0, -5.2, 3.5, "her castle"
   prShipSpot tShip, 0, -3.55, 4.0, "the cabin's front"
   prShipSpot tShip, 0, 1.2, 2.1, "the way between the bow's stairs"
   prShipSpot tShip, 1.2, 1.5, 2.8, "the bow's deck by its stair"
   prShipSpot tShip, 0, 2.4, 2.8, "the bow's deck"
   prShipSpot tShip, 0, 4.3, 2.8, "her stem"
   prShipSpot tShip, 0, 1.7, 3.3, "the bulkhead"
   prShipSpot tShip, -0.02, 5.6, 3.4, "her bowsprit"
   -- all that took longer than she rests: she has waited for who is aboard
   prSteps 200
   prCheck "she does not leave her far pier while someone is aboard", b3kPosition(tShip) is tP, tP && b3kPosition(tShip)
   -- left, she goes home, and waits there again
   b3kPlayerRespawn item 1 of tHome, item 2 of tHome + 30, item 3 of tHome + 40
   b3kSetType b3kPlayer(), "static"
   repeat 2400 times
      prSteps 1
      if b3kPosition(tShip) is tHome then exit repeat
   end repeat
   prSteps 500
   prCheck "left, she goes home empty and waits there", b3kPosition(tShip) is tHome, tHome && b3kPosition(tShip)
   b3kSetType b3kPlayer(), "dynamic"
   prCheck "the isle's land floats", b3kThingNamed("isle") is not empty, empty
   put oiState("bossat") into tQ
   prCheck "the isle's boss is a ship, long and narrow", oiBossNear(item 1 of tQ, item 3 of tQ + 3, 0) and not oiBossNear(item 1 of tQ + 3, item 3 of tQ, 0), tQ
end prSkies

-- 3.3's land that floats: a rock made for its size, the same every time,
-- with a top as wide as the box that is stood on; one nobody reaches adds
-- nothing solid
command prSkiesLand
   local tObj, tLine, tLow, tWide, tBad, tV, tThings, tDecor, tWord
   put oiIsleObj(8, 3, 6, 3.4, 5) into tObj
   put 0 into tV
   put 0 into tLow
   put 0 into tWide
   put 0 into tBad
   repeat for each line tLine in tObj
      if word 1 of tLine is "v" then
         add 1 to tV
         put min(tLow, word 3 of tLine) into tLow
         put max(tWide, abs(word 2 of tLine)) into tWide
      end if
   end repeat
   set the itemDelimiter to "/"
   repeat for each line tLine in tObj
      if word 1 of tLine is not "f" then next repeat
      repeat for each word tWord in word 2 to 4 of tLine
         if item 1 of tWord < 1 or item 1 of tWord > tV then add 1 to tBad
      end repeat
   end repeat
   set the itemDelimiter to comma
   prCheck "a floating isle's rock goes as deep under its box as it is told", abs(tLow - (-1.5 - 3.4)) < 0.01, tLow
   prCheck "and is nowhere wider than the box that is stood on", abs(tWide - 4) < 0.01, tWide
   prCheck "every face of it names corners it has", tBad is 0 and tV > 40, tBad && tV
   prCheck "the same isle is the same rock every time", oiIsleObj(8, 3, 6, 3.4, 5) is tObj, empty
   prCheck "and another seed's is another", oiIsleObj(8, 3, 6, 3.4, 6) is not tObj, empty
   put b3kThingCount() into tThings
   put b3kDecorCount() into tDecor
   oiWorldBuild "isle,sky,20,70,20,8,3,6,0,3.4,5,1"
   prCheck "an isle nobody reaches is only its look", b3kThingCount() is tThings and b3kDecorCount() is tDecor + 1, b3kThingCount() - tThings && b3kDecorCount() - tDecor
   oiWorldBuild "isle,sky,-20,70,20,8,3,6,0,3.4,5,0"
   prCheck "one that is reached is a thing to stand on", b3kThingCount() is tThings + 1 and b3kDecorCount() is tDecor + 2, b3kThingCount() - tThings && b3kDecorCount() - tDecor
   b3kPlayerRespawn -17, 73, 22
   prSteps 60
   prCheck "the player stands on its grass", b3kPlayerOnGround() and abs(b3kY(b3kPlayer()) - 72.3) < 0.05, b3kPosition(b3kPlayer())
end prSkiesLand

-- 3.3: a boss may be longer than it is wide, touched within an oval that
-- turns as it turns, and may float; a round one is touched within the
-- circle it always was
command prSkiesBoss
   local tAt, tN, tUp
   prFloor
   oiBossMake "boss,charge,g-skeleton,0,60,0,12,3,2.9,1.8,The round"
   -- 0.4 + 2.9 * 0.38 is 1.502
   prCheck "a round boss is touched within the circle it was", oiBossNear(1.45, 0, 0) and oiBossNear(0, -1.45, 0) and oiBossNear(1.05, 1.05, 0) and \
         not oiBossNear(1.55, 0, 0) and not oiBossNear(0, 1.55, 0) and not oiBossNear(1.1, -1.1, 0), empty
   prCheck "and a dizzy one a little further out, as it was", oiBossNear(1.8, 0, 0.35) and not oiBossNear(1.9, 0, 0.35), empty
   prFloor
   oiBossMake "boss,charge,g-blackship,0,60,0,12,3,5,1,The long,1.7,3.1,0.35"
   prCheck "a long boss asleep is touched off its bow and its stern", oiBossNear(0, 3, 0) and oiBossNear(0, -3, 0) and not oiBossNear(0, 3.2, 0), empty
   prCheck "and not as far off its beam", oiBossNear(1.6, 0, 0) and not oiBossNear(1.8, 0, 0) and not oiBossNear(3, 0, 0), empty
   prCheck "asleep, it lies on the ground", oiState("bosslift") is 0, oiState("bosslift")
   -- woken by a player to its east, it turns its bow that way (the player
   -- is then kept ten metres up: its masts reach five)
   prAt 9, 0
   put 0 into tN
   repeat until oiState("bossstate") is "stalk" or tN > 400
      add 1 to tN
      b3kPlayerRespawn 9, 70, 0
      prSteps 1
   end repeat
   repeat 30 times
      b3kPlayerRespawn 9, 70, 0
      prSteps 1
   end repeat
   put oiState("bossat") into tAt
   prCheck "turned to the east, its length is east and west", oiBossNear(item 1 of tAt + 3, item 3 of tAt, 0) and not oiBossNear(item 1 of tAt, item 3 of tAt + 3, 0) and \
         oiBossNear(item 1 of tAt, item 3 of tAt + 1.6, 0), tAt
   put oiState("bosslift") into tUp
   prCheck "awake, it floats over the ground", tUp > 0.15 and tUp < 0.5, tUp
   put 0 into tN
   repeat until oiState("bossstate") is "dizzy" or tN > 1500
      add 1 to tN
      b3kPlayerRespawn 9, 70, 0
      prSteps 1
   end repeat
   repeat 60 times
      b3kPlayerRespawn 9, 70, 0
      prSteps 1
   end repeat
   prCheck "dizzy, it has come down", oiState("bossstate") is "dizzy" and oiState("bosslift") < 0.02, oiState("bossstate") && oiState("bosslift")
end prSkiesBoss

-- a stack saved with an older file's window keeps that window, and must
-- still show the map's pictures of the file it now carries (the rebuilt
-- Emerald Ruins showed its old one in the Windows IDE, 2026-12-04)
command prMapPictures
   local tOwn, tOther, tRect, tLast, tStamp
   put the text of image "oiMapPic11" of card 1 of stack "OrbIsland" into tOwn
   put the text of image "oiMapPic12" of card 1 of stack "OrbIsland" into tOther
   put the rect of image "oiMapPic11" of card 1 of stack "OrbIsland" into tRect
   prCheck "the map has a picture for each far isle, and they differ", tOwn is not empty and tOther is not empty and tOwn is not tOther, the number of chars of tOwn && the number of chars of tOther
   -- as a stack saved before the isle was rebuilt has it
   set the text of image "oiMapPic11" of card 1 of stack "OrbIsland" to tOther
   set the uOiThumbs of stack "OrbIsland" to "an older file's"
   oiBuildUI
   prCheck "a window kept from an older file takes the file's pictures", the text of image "oiMapPic11" of card 1 of stack "OrbIsland" is tOwn, \
         the number of chars of the text of image "oiMapPic11" of card 1 of stack "OrbIsland"
   prCheck "where the old ones were", the rect of image "oiMapPic11" of card 1 of stack "OrbIsland" is tRect, the rect of image "oiMapPic11" of card 1 of stack "OrbIsland" && tRect
   -- and a window that has them is not touched: nothing is set at every opening
   set the text of image "oiMapPic11" of card 1 of stack "OrbIsland" to tOther
   oiBuildUI
   prCheck "a window that has the file's pictures is left alone", the text of image "oiMapPic11" of card 1 of stack "OrbIsland" is tOther, empty
   set the text of image "oiMapPic11" of card 1 of stack "OrbIsland" to tOwn
   set the rect of image "oiMapPic11" of card 1 of stack "OrbIsland" to tRect
   -- a window kept from a file with fewer isles has no tile for the newest
   -- one, whatever its stamp says: it is not this file's, and is built
   -- again (the map of thirteen isles threw in a window of twelve, in the
   -- Windows IDE on 2026-12-04; the tile is only renamed here, and put back)
   -- (which isle is the last is asked of the map: written here as 13, these
   -- checks failed the day the fourteenth was built, 2026-12-04)
   put prTiles() into tLast
   put the uOiUIVersion of stack "OrbIsland" into tStamp
   prCheck "the window the file built is its own", oiWindowBuilt() is true and tLast >= 14, oiWindowBuilt() && tLast
   set the name of field ("oiMapText" & tLast) of card 1 of stack "OrbIsland" to "oiMapTextAway"
   prCheck "a window with no tile for the last isle is not this file's", oiWindowBuilt() is false, oiWindowBuilt()
   set the name of field "oiMapTextAway" of card 1 of stack "OrbIsland" to ("oiMapText" & tLast)
   set the uOiUIVersion of stack "OrbIsland" to (tStamp - 1)
   prCheck "nor is one with an older stamp", oiWindowBuilt() is false, oiWindowBuilt()
   set the uOiUIVersion of stack "OrbIsland" to tStamp
   prCheck "put back, it is", oiWindowBuilt() is true, oiWindowBuilt()
   prCheck "the map has a picture for the newest isle too", the text of image ("oiMapPic" & tLast) of card 1 of stack "OrbIsland" is not empty and \
         the text of image ("oiMapPic" & tLast) of card 1 of stack "OrbIsland" is not tOwn and \
         the text of image ("oiMapPic" & tLast) of card 1 of stack "OrbIsland" is not the text of image ("oiMapPic" & (tLast - 1)) of card 1 of stack "OrbIsland", \
         the number of chars of the text of image ("oiMapPic" & tLast) of card 1 of stack "OrbIsland"
end prMapPictures

command prPortal
   local tToy
   prFloor
   oiWorldBuild "portal,0,60,-6,180,18,60,6,270"
   prAt 0, 0
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 70
   b3kInputInject empty
   prCheck "walked into, a portal leads out of the other", b3kX(b3kPlayer()) > 12, b3kPosition(b3kPlayer())
   prCheck "along its turn", b3kX(b3kPlayer()) > 18.5 and abs(b3kZ(b3kPlayer()) - 6) < 2, b3kPosition(b3kPlayer())
   prCheck "and the camera looks that way", abs(((b3kCamYaw() - 270 + 540) mod 360) - 180) < 20, b3kCamYaw()
   prSteps 70
   oiToyMake "g-pumpkin", 0, 60, 0, 0, 1, 1
   put the result into tToy
   prAt 0, 1
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 20
   b3kInputInject empty
   prSteps 10
   b3kMoveTo tToy, b3kX(b3kPlayer()), 60.6, b3kZ(b3kPlayer()) - 0.9
   prSteps 1
   prPress "f"
   prSteps 2
   prPress "x"
   prSteps 45
   prCheck "what is thrown flies through", b3kX(tToy) > 12, b3kPosition(tToy)
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prPortal

command prWind
   prFloor
   oiWorldBuild "wind,0,60,0,3,6,7"
   prAt 6, 0
   prSteps 20
   prCheck "beside the wind the player stands", b3kY(b3kPlayer()) < 61, b3kY(b3kPlayer())
   prAt 0, 0
   prSteps 70
   prCheck "in it the player is lifted", b3kY(b3kPlayer()) > 64, b3kY(b3kPlayer())
   prSteps 120
   prCheck "to its top and no further", b3kY(b3kPlayer()) > 64 and b3kY(b3kPlayer()) < 70, b3kY(b3kPlayer())
   -- beside one, a hint says what it does, the first times one is met, and
   -- not for ever: about six seconds in a game (the audit of 2026-12-03)
   prFloor
   oiWorldBuild "wind,0,60,0,3,6,7"
   prAt 3.4, 0
   prSteps 30
   prCheck "beside a column of wind a hint says what it does", oiHint() contains "column of wind", oiHint()
   prSteps 420
   prCheck "and goes once it has been up long enough to read", oiHint() is empty, oiHint()
end prWind

command prCannon
   local tN, tHigh, tT0
   prFloor
   oiWorldBuild "cannon,0,60,0,0,0,60,-20"
   b3kPlayerRespawn 0, 61, 0
   prSteps 10
   prCheck "a cannon stood on takes the player in", oiFlying(), oiFlying()
   b3kInputInject "s"
   put 0 into tHigh
   repeat with tN = 1 to 200
      prSteps 1
      put max(tHigh, b3kY(b3kPlayer())) into tHigh
      if not oiFlying() then exit repeat
   end repeat
   b3kInputInject empty
   prCheck "and shoots it in an arc", tHigh > 62, tHigh
   prCheck "to its place, whatever keys are held", abs(b3kX(b3kPlayer())) < 1.5 and abs(b3kZ(b3kPlayer()) + 20) < 2.5, b3kPosition(b3kPlayer())
   prSteps 10
   b3kCamOrbit 0, 17, 10
   b3kInputInject "a"
   prSteps 20
   b3kInputInject empty
   prCheck "and lets the player go", b3kX(b3kPlayer()) < -0.5, b3kPosition(b3kPlayer())
   -- the same at ten frames a second, by the game's own loop, to a spot a
   -- river's width away (seen by the review of #235: it fell 3 m short)
   prFloor
   oiWorldBuild "cannon,0,60,8,0,0,60,-20"
   b3kPlayerRespawn 0, 61, 8
   prSteps 10
   prCheck "taken in again", oiFlying(), oiFlying()
   b3kResume
   put the milliseconds into tT0
   repeat until not oiFlying() or the milliseconds - tT0 > 9000
      wait 95 milliseconds
      wait 4 milliseconds with messages
   end repeat
   b3kPause
   prCheck "a slow computer's shot lands there as well", abs(b3kX(b3kPlayer())) < 1.5 and abs(b3kZ(b3kPlayer()) + 20) < 2 and b3kY(b3kPlayer()) > 60,          b3kPosition(b3kPlayer()) && (the milliseconds - tT0)
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
end prCannon

command prPhases
   local tN, tBoth, tOne, tThing
   prFloor
   oiWorldBuild "phase,x,8,62,0,3,0.6,3,0,0" & return & "phase,x,12,62,0,3,0.6,3,0,1"
   put 0 into tBoth
   put 0 into tOne
   repeat with tN = 1 to 250
      prSteps 1
      if oiPhaseAt(1) >= 0 and oiPhaseAt(2) >= 0 then add 1 to tBoth
      if (oiPhaseAt(1) >= 0) is not (oiPhaseAt(2) >= 0) then add 1 to tOne
   end repeat
   prCheck "two beat blocks take turns", tOne > 100, tOne
   prCheck "and for a moment both are there", tBoth > 30, tBoth
   -- one that is gone holds nothing up
   repeat until oiPhaseAt(1) < 0
      prSteps 1
   end repeat
   prSteps 2
   get b3kRayHit(8, 64, 0, 0, -3, 0)
   prCheck "one that is gone holds nothing up", it is empty or not (b3kNameOf(it) begins with "phase"), it
   repeat until oiPhaseAt(1) >= 0 and oiPhaseAt(1) < 300
      prSteps 1
   end repeat
   prSteps 2
   get b3kRayHit(8, 64, 0, 0, -3, 0)
   prCheck "and one that is back does", it is not empty and b3kNameOf(it) begins with "phase", it
end prPhases

-- ground: what it collides as is what it looks like, all of it is there in
-- the end, and the player walks on it
command prGround
   local tN, tLeft, tHit
   oiGoWorld 3
   b3kPause
   prCheck "a ground world is made of ground", oiState("grounds") > 10, oiState("grounds")
   put oiGroundLeft() into tLeft
   prSteps 120
   prCheck "what is far off is made a piece at a time", oiGroundLeft() < tLeft or tLeft is 0 or b3kRenderer() is not "render3dxt", tLeft && oiGroundLeft()
   prSteps 200
   prCheck "what is made in a square out of sight is out of sight too", oiState("stray") is 0, oiState("stray") && oiState("cells")
   -- and a trail that changes far behind the player stays out of sight
   b3kPlayerRespawn 0, 0.9, -110
   b3kCamOrbit 0, 17, 10
   prSteps 30
   oiTrailShow 1
   prCheck "a trail that changes in a square out of sight waits for it", oiState("stray") is 0, oiState("stray")
   b3kPlayerRespawn 0, 0.9, 5
   prSteps 30
   prCheck "until all of it is there, where render3dxt draws", (b3kRenderer() is "render3dxt") is (oiGroundLeft() is 0), oiGroundLeft()
   put b3kRayHit(0, 5, 0, 0, -9, 0) into tHit
   prCheck "there is ground under the way", tHit is not empty and abs(item 2 of b3kHitPoint()) < 0.1, tHit && b3kHitPoint()
   put b3kRayHit(24, 14, 0, 0, -20, 0) into tHit
   prCheck "and a cliff beside it", tHit is not empty and item 2 of b3kHitPoint() > 4, tHit && b3kHitPoint()
   b3kPlayerRespawn 0, 0.9, 5
   b3kCamOrbit 0, 17, 10
   b3kInputInject "w"
   prSteps 60
   b3kInputInject empty
   prCheck "the player walks on it", b3kZ(b3kPlayer()) < 1 and abs(b3kY(b3kPlayer()) - 0.8) < 0.2, b3kPosition(b3kPlayer())
   -- a world begun while box3dxt's own renderer draws, and then V
   if b3kRenderer() is "render3dxt" then
      put b3kDecorCount() into tHit
      dispatch "mouseUp" to button "oiRender" of card 1 of stack "OrbIsland" with 1
      prCheck "box3dxt's own renderer draws", b3kRenderer() is "box3dxt", b3kRenderer()
      oiGoWorld 3
      b3kPause
      prSteps 60
      prCheck "its ground waits for render3dxt", oiGroundLeft() > 50 and b3kDecorCount() < tHit - 50, oiGroundLeft() && b3kDecorCount() && tHit
      dispatch "mouseUp" to button "oiRender" of card 1 of stack "OrbIsland" with 1
      prCheck "and all of it is there when that draws", b3kRenderer() is "render3dxt" and oiGroundLeft() is 0 and prNear(b3kDecorCount(), tHit, 5),             b3kRenderer() && oiGroundLeft() && b3kDecorCount() && tHit
   end if
   prCheck "and no frame threw", b3kFrameError() is empty, b3kFrameError()
   oiGoWorld 1
   b3kPause
end prGround

-- (3.2) an isle won leads on to the next one by itself, its card saying
-- which; only the last isle's win brings up the map
command prOnward
   local tN, tLast, tSeen
   oiGoWorld 2
   b3kPause
   prSteps 20
   oiBeatWorld
   prCheck "an isle won says so, and names the next one", oiState("won") is true and \
         line 1 of oiCardText() is oiWorldTitle(2) & " complete!" and oiCardText() contains ("Next: " & oiWorldTitle(3)) and \
         prField("oiBannerTitle") is line 1 of oiCardText(), oiCardText()
   put 0 into tN
   repeat while oiWorld() is 2 and tN < 60
      prSteps 10
      -- the next isle is begun from a message of its own, not from inside
      -- the frame that saw the time pass
      wait 30 milliseconds with messages
      add 1 to tN
   end repeat
   b3kPause
   prCheck "and then the next isle begins by itself", oiWorld() is 3 and not oiMapOn() and oiState("won") is not true and \
         line 1 of oiCardText() is oiWorldTitle(3), oiWorld() && oiMapOn() && tN && oiCardText()
   -- a player who opened the map in those seconds is left there
   oiGoWorld 2
   b3kPause
   prSteps 20
   oiBeatWorld
   oiMapShow
   put 0 into tN
   repeat while tN < 30
      prSteps 10
      wait 20 milliseconds with messages
      add 1 to tN
   end repeat
   prCheck "but not from under the map", oiWorld() is 2 and oiMapOn(), oiWorld() && oiMapOn()
   oiMapHide
   -- the last isle: nothing follows it
   put 1 into tLast
   repeat while oiWorldTitle(tLast + 1) is not empty
      add 1 to tLast
   end repeat
   oiGoWorld tLast
   b3kPause
   prSteps 20
   oiBeatWorld
   prCheck "the last isle's card says every isle is lit", line 1 of oiCardText() is "Every isle is lit!", oiCardText()
   -- 3.7: the ending's cards follow, one after the other, the last of
   -- them thanking the player; the map comes up after it
   put empty into tSeen
   put 0 into tN
   repeat while not oiMapOn() and tN < 240
      prSteps 10
      wait 20 milliseconds with messages
      if line 1 of oiCardText() is not line -1 of tSeen then put line 1 of oiCardText() & return after tSeen
      add 1 to tN
   end repeat
   prCheck "the ending's cards come in turn, the last thanking the player", \
         "Orb Island" is among the lines of tSeen and "Made with" is among the lines of tSeen and "Thank you for playing" is among the lines of tSeen, tSeen
   prCheck "and the map comes up after them", oiMapOn() and oiWorld() is tLast, oiMapOn() && oiWorld() && tN
   oiMapHide
end prOnward

-- the island's own: a crate on the plate raises the bridge, and its boss
-- keeps the gate home shut
command prIslandSouth
   local tDoor, tCrate, tThing
   oiGoWorld 1
   b3kPause
   prSteps 30
   prCheck "a level begun from the map has its card", the visible of field "oiBanner" of card 1 of stack "OrbIsland", empty
   prSteps 170
   prCheck "and the card goes by itself", the visible of field "oiBanner" of card 1 of stack "OrbIsland" is false, empty
   prCheck "the island's bridge is down and its boss stands", not oiChannel(1) and oiState("boss") is false and oiState("bossstate") is "sleep", \
         oiChannel(1) && oiState("boss") && oiState("bossstate")
   put b3kThingNamed("door 1") into tDoor
   prCheck "the bridge waits over the floor things fall to", b3kY(tDoor) < -3 and b3kY(tDoor) > -6, b3kPosition(tDoor)
   put b3kThingNamed("bridge crate") into tCrate
   prCheck "its crate is there, under its own name", tCrate is not empty and b3kThingNamed("heavy crate") is not empty, tCrate
   b3kMoveTo tCrate, 3.4, 0.52, 28
   prSteps 130
   prCheck "a crate on the plate raises the bridge", oiChannel(1) and b3kY(tDoor) > -0.4, oiChannel(1) && b3kPosition(tDoor)
   prCheck "and its trail is lit", oiChannel(1), empty
   b3kMoveTo tCrate, 3.4, -8, 80
   prSteps 60
   put b3kThingNamed("bridge crate") into tCrate
   prCheck "lost, the crate comes back by its name", tCrate is not empty and prNear(b3kX(tCrate), 6, 0.2) and prNear(b3kZ(tCrate), 25, 0.2), b3kPosition(tCrate)
   prCheck "the gate home waits for the boss", not oiGoalOpen(), empty
   oiNewGame
   b3kPause
end prIslandSouth

-- a boss: asleep, awake, warned, dizzy, hurt only while dizzy, beaten
command prBossFight
   local tStyle, tSeen, tS, tHP, tN, tTook
   repeat for each item tStyle in "charge,slam,storm"
      prFloor
      oiWorldLook "w,Test,#a8dcf0,#2f8fc4,#cfc3a4,#66788e,34,92,0.4,-0.7,-0.5,-9,-10,0,none"
      oiBossMake "boss," & tStyle & ",g-skeleton,0,60,0,12,2,2.9,1.8,The " & tStyle
      prCheck "the gate home is shut while a boss stands (" & tStyle & ")", not oiGoalOpen(), oiState("boss")
      prAt 20, 0
      prCheck "a boss sleeps until the player comes (" & tStyle & ")", oiState("bossstate") is "sleep", oiState("bossstate")
      prAt 8, 0
      prCheck "and wakes (" & tStyle & ")", oiState("bossstate") is "wake", oiState("bossstate")
      prCheck "with its strength over the view (" & tStyle & ")", the visible of field "oiBossBar" of card 1 of stack "OrbIsland", empty
      prCheck "its name on the plate and a pip for each blow it can take (" & tStyle & ")", prField("oiBossBar") is "The " & tStyle and \
            the visible of image "oiBossPlate" of card 1 of stack "OrbIsland" and the visible of image "oiBossPip2" of card 1 of stack "OrbIsland" and \
            the visible of image "oiBossPip3" of card 1 of stack "OrbIsland" is false and \
            the uOiArt of image "oiBossPip1" of card 1 of stack "OrbIsland" is "ui/pip-on.png", \
            prField("oiBossBar") && the uOiArt of image "oiBossPip1" of card 1 of stack "OrbIsland"
      put empty into tSeen
      put false into tTook
      put 0 into tN
      repeat until oiState("boss") is true or tN > 2400
         add 1 to tN
         put oiState("bossstate") into tS
         if tS is not the last line of tSeen then put return & tS after tSeen
         put oiState("bosshp") into tHP
         -- knocked out, the player comes back and it wakes again
         if tS is "sleep" then prAt 8, 0
         if tS is "dizzy" then
            b3kPlayerRespawn item 1 of oiState("bossat"), 64.4, item 3 of oiState("bossat")
            prSteps 2
            repeat 40 times
               prSteps 1
               if oiState("bosshp") < tHP then exit repeat
            end repeat
         else
            -- kept off it, out of the fight but in the arena
            b3kPlayerRespawn 9, 66, 0
            prSteps 1
            if oiState("bosshp") < tHP then put true into tTook
         end if
      end repeat
      prCheck "it stalks, warns, attacks and tires (" & tStyle & ")", tSeen contains "stalk" and tSeen contains "tell" and tSeen contains tStyle and tSeen contains "dizzy", tSeen
      prCheck "it is hurt only while dizzy (" & tStyle & ")", not tTook, empty
      prCheck "and is beaten by jumps on it (" & tStyle & ")", oiState("boss") is true, oiState("bossstate") && oiState("bosshp")
      prCheck "which frees the gate home (" & tStyle & ")", oiGoalOpen(), empty
      prCheck "and no frame threw (" & tStyle & ")", b3kFrameError() is empty, b3kFrameError()
   end repeat
end prBossFight

-- (3.3) a boss that tires stays dizzy long enough to be run to: its own
-- time when the player is near, the run at 6 m/s and a second when that
-- is longer, and never more than two seconds over its own time. Asked
-- first, then watched: a charge that ends beside the player, and one that
-- ends a yard's width away. (Old Tusker's yard is 38 m across; his three
-- and a half seconds were over before the run to him was.)
command prBossReach
   local tN, tS, tPx, tRound, tCount, tAsked
   prFloor
   oiWorldLook "w,Test,#a8dcf0,#2f8fc4,#cfc3a4,#66788e,34,92,0.4,-0.7,-0.5,-9,-10,0,none"
   oiBossMake "boss,charge,g-skeleton,0,60,0,40,5,2.9,1.8,The far one"
   prAt 8, 0
   prCheck "a boss of five blows, the player 8 m off, would be dizzy 3.55 s, as it was", oiState("bossstate") is "wake" and oiBossDizzyMs() is 3550, \
         oiState("bossstate") && oiBossDizzyMs()
   b3kPlayerRespawn 24, 66, 0
   prSteps 2
   prCheck "24 m off, the 4 s of the run and a second to jump", prNear(oiBossDizzyMs(), 5000, 20), oiBossDizzyMs()
   b3kPlayerRespawn 36, 66, 0
   prSteps 2
   prCheck "and 36 m off, two seconds over its own time and no more", oiBossDizzyMs() is 5550, oiBossDizzyMs()
   -- the fight: the player is kept over its head, where it cannot be hurt.
   -- The first charge ends past the player; as the second begins the
   -- player is gone to the far side
   put 24 into tPx
   put 1 into tRound
   put 0 into tCount[1]
   put 0 into tCount[2]
   put 0 into tN
   repeat until tRound > 2 or tN > 3000
      add 1 to tN
      put oiState("bossstate") into tS
      if tS is "charge" and tRound is 2 then put -36 into tPx
      b3kPlayerRespawn tPx, 66, 0
      prSteps 1
      if oiState("bossstate") is "dizzy" then
         add 1 to tCount[tRound]
         put oiState("bossdizzy") into tAsked[tRound]
      else if tCount[tRound] > 0 then
         add 1 to tRound
      end if
   end repeat
   prCheck "a charge that ends by the player leaves it dizzy for its own time", tAsked[1] is 3550 and abs(tCount[1] - 3550 / (1000 / 60)) <= 3, \
         tAsked[1] && tCount[1]
   prCheck "one that ends a yard's width away, for two seconds more", tAsked[2] is 5550 and abs(tCount[2] - 5550 / (1000 / 60)) <= 3, \
         tAsked[2] && tCount[2]
   prCheck "and nobody was hurt or struck the while", oiState("bosshp") is 5 and b3kFrameError() is empty, oiState("bosshp") && b3kFrameError()
end prBossReach

command prKeys
   local tTop, tX, tKey, tBox
   b3kPlayerRespawn 10, 0.9, 5
   b3kCamOrbit 0, 17, 10
   prSteps 20
   repeat for each item tKey in "space,z,j,k"
      b3kInputInject tKey
      put 0 into tTop
      repeat 80 times
         prSteps 1
         put max(tTop, b3kY(b3kPlayer())) into tTop
      end repeat
      b3kInputInject empty
      prSteps 10
      prCheck tKey & " jumps, two metres high", tTop > 2.7 and tTop < 3.1, tTop
   end repeat
   -- a tap still clears a step
   b3kInputInject "space"
   prSteps 3
   b3kInputInject empty
   put 0 into tTop
   repeat 80 times
      prSteps 1
      put max(tTop, b3kY(b3kPlayer())) into tTop
   end repeat
   prCheck "a short tap jumps lower, but over a step", tTop > 1.5 and tTop < 2.6, tTop
   -- a box a little too high for the jump is climbed all the same
   b3kAddStaticBox 10, 1.2, 0, 4, 2.4, 3, "gray"
   put the result into tBox
   b3kPlayerRespawn 10, 0.9, 4
   prSteps 20
   b3kInputInject "w,space"
   prSteps 45
   b3kInputInject "w"
   prSteps 10
   b3kInputInject empty
   prSteps 30
   prCheck "an edge just out of reach is climbed", b3kY(b3kPlayer()) > 3, b3kPosition(b3kPlayer())
   b3kRemove tBox
   b3kAddStaticBox 10, 1.6, 0, 4, 3.2, 3, "gray"
   put the result into tBox
   b3kPlayerRespawn 10, 0.9, 4
   prSteps 20
   b3kInputInject "w,space"
   prSteps 45
   b3kInputInject "w"
   prSteps 90
   b3kInputInject empty
   prCheck "a wall well out of reach is not", b3kY(b3kPlayer()) < 2, b3kPosition(b3kPlayer())
   b3kRemove tBox
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prKeys

command prPlatformer
   local tCrate, tGate, tPlate, tTurn, tA, tCrumble, tFlag, tSpot
   put b3kThingNamed("heavy crate") into tCrate
   put b3kThingNamed("gate") into tGate
   put b3kThingNamed("plate") into tPlate
   prCheck "the vault has a gate, a plate and a heavy crate", tCrate is not empty and tGate is not empty and tPlate is not empty, \
         tCrate && tGate && tPlate
   prCheck "the gate starts shut", prNear(b3kY(tGate), 1.6, 0.05) and not oiPlateIsDown(), b3kPosition(tGate)
   -- the crate set on the plate holds it down, and the gate sinks
   b3kMoveTo tCrate, 22, 0.9, -17
   prSteps 90
   prCheck "a crate on the plate presses it", oiPlateIsDown(), b3kPosition(tCrate) && b3kPosition(tPlate)
   prCheck "and the gate sinks into the ground", b3kY(tGate) < -1.5, b3kPosition(tGate)
   -- taken off, the gate rises again a little later
   b3kMoveTo tCrate, 19.5, 0.9, -19.5
   prSteps 30
   prCheck "the gate waits a moment once nothing presses", b3kY(tGate) < -1.5, b3kPosition(tGate)
   prSteps 120
   prCheck "then shuts again", prNear(b3kY(tGate), 1.6, 0.05) and not oiPlateIsDown(), b3kPosition(tGate)
   -- the player alone presses it too
   b3kPlayerRespawn 22, 1.2, -17
   prSteps 40
   prCheck "the player on the plate presses it", oiPlateIsDown(), b3kPosition(b3kPlayer())
   b3kPlayerRespawn 0, 1, 22
   prSteps 200
   prCheck "and it rises when the player leaves", not oiPlateIsDown(), b3kPosition(tGate)
   -- the turning platform turns
   put b3kThingNamed("turning platform") into tTurn
   put b3kYaw(tTurn) into tA
   prSteps 30
   prCheck "the turning platform turns", tTurn is not empty and abs(b3kYaw(tTurn) - tA) > 5, tA && b3kYaw(tTurn)
   -- a crumbling platform: stood on, it shakes, falls, and comes back
   put b3kThingNamed("crumble 1") into tCrumble
   prCheck "three crumbling platforms out east", tCrumble is not empty and b3kThingNamed("crumble 3") is not empty, tCrumble
   b3kPlayerRespawn 32, 1.2, 0
   prSteps 20
   prCheck "a crumbling platform holds the player at first", b3kY(b3kPlayer()) > 0.5 and b3kType(tCrumble) is "static", \
         b3kPosition(b3kPlayer()) && b3kType(tCrumble)
   prSteps 60
   prCheck "then lets go and falls", b3kIsThing(tCrumble) is false or b3kType(tCrumble) is "dynamic", b3kType(tCrumble)
   prCheck "and the player falls with it", b3kY(b3kPlayer()) < 0, b3kPosition(b3kPlayer())
   b3kPlayerRespawn 0, 1, 22
   prSteps 330
   put b3kThingNamed("crumble 1") into tSpot
   prCheck "a fallen platform comes back", tSpot is not empty and b3kType(tSpot) is "static" and prNear(b3kY(tSpot), -0.25, 0.01), \
         tSpot && b3kPosition(tSpot)
   -- a flag is a checkpoint: a fall then puts the player back by it
   put b3kThingNamed("flag east islet") into tFlag
   prCheck "three checkpoint flags", tFlag is not empty and b3kThingNamed("flag sky isle") is not empty and b3kThingNamed("flag west rock") is not empty, tFlag
   prCheck "the run starts with the start as its checkpoint", oiCheckpoint() is "0,1,22", oiCheckpoint()
   b3kPlayerRespawn 51.5, 1, -2.2
   prSteps 20
   prCheck "touching a flag makes it the checkpoint", oiCheckpoint() is "51.5,1,-2.2", oiCheckpoint()
   b3kPlayerRespawn 60, 1, 0
   prSteps 120
   prCheck "a fall puts the player back at the checkpoint", prNear(b3kX(b3kPlayer()), 51.5, 0.3) and prNear(b3kZ(b3kPlayer()), -2.2, 0.3), \
         b3kPosition(b3kPlayer())
   prCheck "orb I waits on the east islet", b3kThingNamed("orb I") is not empty and prNear(b3kX(b3kThingNamed("orb I")), 50.5, 0.01), \
         b3kPosition(b3kThingNamed("orb I"))
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prPlatformer

-- Kenney's land pieces: stands of trees the player bumps into, grass
-- tufts walked through, and round isles that are round underfoot too
command prLand
   local tHit, tTuft, tIsle
   put b3kRayHit(-14, 1.5, 25, 10, 0, 0) into tHit
   prCheck "a stand of trees stops what meets it", tHit is not empty and item 1 of b3kHitPoint() > -11 \
         and item 1 of b3kHitPoint() < -9, b3kHitPoint()
   put b3kThingNamed("tuft") into tTuft
   prCheck "twenty-four grass tufts, which only show", the number of lines of oiTufts() is 24 and b3kKind(tTuft) is "sensor" \
         and b3kIsVisible(tTuft), b3kKind(tTuft)
   put b3kThingNamed("sky isle") into tIsle
   prCheck "the sky isle is there", tIsle is not empty, tIsle
   b3kPlayerRespawn 0, 5.6, -37.4
   prSteps 60
   prCheck "its rim holds the player up", prNear(b3kY(b3kPlayer()), 5.3, 0.3), b3kPosition(b3kPlayer())
   b3kPlayerRespawn 5.3, 5.6, -48.3
   prSteps 60
   prCheck "it is round: where a square isle's corner was, the player falls", b3kY(b3kPlayer()) < 3, b3kPosition(b3kPlayer())
   b3kPlayerRespawn 49.5, 1, 3.2
   prSteps 60
   prCheck "the east islet is round and holds the player near its rim", b3kY(b3kPlayer()) > 0.5, b3kPosition(b3kPlayer())
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prLand

-- the character's animations, its shadow and its dust
command prMotion
   local tShadow, tPlayer, tDust
   put b3kPlayer() into tPlayer
   prCheck "standing still, the character idles", oiHeroAct() is "idle", oiHeroAct()
   b3kInputInject "w"
   prSteps 30
   prCheck "walking, it walks", oiHeroAct() is "walk", oiHeroAct()
   b3kInputInject empty
   prSteps 40
   prCheck "and idles again when stopped", oiHeroAct() is "idle", oiHeroAct()
   put b3kThingNamed("shadow") into tShadow
   prCheck "a shadow lies under the character", tShadow is not empty and prNear(b3kX(tShadow), b3kX(tPlayer), 0.2) \
         and prNear(b3kZ(tShadow), b3kZ(tPlayer), 0.2) and b3kY(tShadow) < 0.2, b3kPosition(tShadow) && b3kPosition(tPlayer)
   b3kPlayerRespawn 0, 4, 18
   prSteps 6
   prCheck "in the air, it jumps", oiHeroAct() is "jump", oiHeroAct()
   put 0 into tDust
   repeat 60 times
      prSteps 1
      put max(tDust, oiDustCount()) into tDust
   end repeat
   prCheck "and lands in a puff of dust", tDust > 0, tDust
   prSteps 40
   prCheck "the dust settles", oiDustCount() is 0, oiDustCount()
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prMotion

-- a found orb bursts into eight sparks that are gone in a second and a half
command prSparks
   local tCount
   -- a fish's splash may come or go meanwhile: its puffs are not counted
   put b3kThingCount() - oiSplashCount() into tCount
   oiSparks 0, 2, 10
   prCheck "a burst is eight sparks", b3kThingCount() - oiSplashCount() is tCount + 8, tCount && b3kThingCount() && oiSplashCount()
   prSteps 100
   prCheck "and they are gone a second and a half later", b3kThingCount() - oiSplashCount() is tCount, tCount && b3kThingCount() && oiSplashCount()
end prSparks

-- every sound the game plays is asked for (whether or not audioxt is
-- there to play it), and with audioxt each voice is freed when it ends
command prSoundsHeard pAu
   local tName, tMissing
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
   b3kInputInject "space"
   prSteps 3
   b3kInputInject empty
   prSteps 60
   put empty into tMissing
   repeat for each item tName in "orb,jump,pad,splash,blast,kick,drop,win"
      if tName is not among the lines of oiSoundsPlayed() then put tName & " " after tMissing
   end repeat
   prCheck "each sound is asked for: orb, jump, pad, splash, blast, kick, drop, win", tMissing is empty, tMissing
   if pAu is not true then exit prSoundsHeard
   oiSound "blast"
   prCheck "Kenney's recorded sounds are all made", oiSampleCount() is the number of items of oiSoundNames() and oiSampleCount() > 20, oiSampleCount()
   prCheck "one of them plays", oiSample("coin"), empty
   prCheck "a name that is none of them does not", not oiSample("nosuch"), empty
   prCheck "a sound is a voice waiting to be freed", oiSoundVoices() > 0, oiSoundVoices()
   prSteps 150
   prCheck "and every voice is freed once it is done", oiSoundVoices() is 0, oiSoundVoices()
   -- a new run sets the clock back to 0, so the last run's voices are
   -- freed then: their deadlines are on the old clock
   oiSound "blast"
   oiSoundRebase
   prCheck "a new run's clock frees the last run's voices", oiSoundVoices() is 0, oiSoundVoices()
   dispatch "keyDown" to stack "OrbIsland" with "m"
   prCheck "M turns the sound off", the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: off (M)", \
         the label of button "oiSound" of card 1 of stack "OrbIsland"
   dispatch "mouseUp" to button "oiSound" of card 1 of stack "OrbIsland" with 1
   prCheck "and the Sound button on again", the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: on (M)", \
         the label of button "oiSound" of card 1 of stack "OrbIsland"
   prSoundKept
end prSoundsHeard

-- (3.3) M's and N's choices are kept with the stack: a new script has
-- empty locals (the Windows IDE, 2026-12-04: a muted game played again
-- when a newer file was set as its script), so the sound's start reads
-- them from the stack, here as a stack saved quiet would hold them
command prSoundKept
   local tStack
   put the long id of stack "OrbIsland" into tStack
   prCheck "a stack that never chose keeps no choice, or one of sound on", the uOiSoundOff of tStack is not true and \
         the uOiMusicOff of tStack is not true, the uOiSoundOff of tStack && the uOiMusicOff of tStack
   dispatch "keyDown" to stack "OrbIsland" with "m"
   dispatch "keyDown" to stack "OrbIsland" with "n"
   prCheck "M and N write their choices on the stack", the uOiSoundOff of tStack is true and the uOiMusicOff of tStack is true, \
         the uOiSoundOff of tStack && the uOiMusicOff of tStack
   oiSoundStart -1
   prCheck "sound started in a quiet stack is silent", auEngineVolume(auSoundEngine(oiMusicSound())) is 0 and \
         the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: off (M)", \
         auEngineVolume(auSoundEngine(oiMusicSound())) && the label of button "oiSound" of card 1 of stack "OrbIsland"
   prCheck "and its tune is made and not played", oiMusicSound() > 0 and auSoundIsPlaying(oiMusicSound()) is false and \
         the label of button "oiMusic" of card 1 of stack "OrbIsland" is "Music: off (N)", \
         oiMusicSound() && the label of button "oiMusic" of card 1 of stack "OrbIsland"
   -- the choices as a saved stack hands them to a script that has none of
   -- its own: only the stack says quiet here
   set the uOiSoundOff of tStack to false
   set the uOiMusicOff of tStack to false
   oiSoundStart -1
   prCheck "a stack that says sound on plays", auEngineVolume(auSoundEngine(oiMusicSound())) is 1 and auSoundIsPlaying(oiMusicSound()) is true and \
         the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: on (M)", \
         auEngineVolume(auSoundEngine(oiMusicSound())) && the label of button "oiSound" of card 1 of stack "OrbIsland"
   set the uOiSoundOff of tStack to true
   oiSoundStart -1
   prCheck "one that says sound off does not, though nobody pressed M", auEngineVolume(auSoundEngine(oiMusicSound())) is 0 and \
         the label of button "oiSound" of card 1 of stack "OrbIsland" is "Sound: off (M)", \
         auEngineVolume(auSoundEngine(oiMusicSound())) && the label of button "oiSound" of card 1 of stack "OrbIsland"
   dispatch "keyDown" to stack "OrbIsland" with "m"
   prCheck "M turns it on, and says so on the stack", auEngineVolume(auSoundEngine(oiMusicSound())) is 1 and the uOiSoundOff of tStack is false, \
         auEngineVolume(auSoundEngine(oiMusicSound())) && the uOiSoundOff of tStack
end prSoundKept

-- the gamepad: a virtual pad of gamepadxt's, when it is loaded
command prGamepad pGp
   local tPad, tPad2, tZ, tY, tYaw
   if pGp is not true then
      prCheck "without gamepadxt there is no pad", oiPadOn() is false and oiPadWords() is "not loaded", oiPadWords()
      exit prGamepad
   end if
   prCheck "with gamepadxt the game starts it", oiPadOn() is true, oiPadOn()
   if oiPadOn() is not true then exit prGamepad
   b3kPause
   b3kPlayerRespawn 0, 1, 22
   b3kCamOrbit 0, 22, 10
   prSteps 30
   put gpVirtualAttach("Orb test pad") into tPad
   prSteps 2
   prCheck "a pad that arrives is taken up", oiPadWords() is "Orb test pad", oiPadWords()
   put b3kZ(b3kPlayer()) into tZ
   get gpVirtualSetAxis(tPad, "lefty", -1)
   prSteps 40
   prCheck "the left stick pushed up walks the player north", b3kZ(b3kPlayer()) < tZ - 2, tZ && b3kZ(b3kPlayer())
   get gpVirtualSetAxis(tPad, "lefty", 0)
   prSteps 40
   prCheck "and let go, the player stops", b3kSpeed(b3kPlayer()) < 0.5, b3kSpeed(b3kPlayer())
   put b3kY(b3kPlayer()) into tY
   get gpVirtualSetButton(tPad, "south", true)
   prSteps 1
   get gpVirtualSetButton(tPad, "south", false)
   prSteps 6
   prCheck "A (south) jumps", b3kY(b3kPlayer()) > tY + 0.2, tY && b3kY(b3kPlayer())
   prSteps 60
   put b3kCamYaw() into tYaw
   get gpVirtualSetAxis(tPad, "rightx", 1)
   prSteps 10
   get gpVirtualSetAxis(tPad, "rightx", 0)
   prSteps 1
   prCheck "the right stick turns the camera", abs(b3kCamYaw() - tYaw) > 20, tYaw && b3kCamYaw()
   b3kResume
   get gpVirtualSetButton(tPad, "west", true)
   prSteps 1
   get gpVirtualSetButton(tPad, "west", false)
   prSteps 1
   prCheck "X (west) blasts", "blast" is among the lines of oiSoundsPlayed(), oiSoundsPlayed()
   get gpVirtualSetButton(tPad, "start", true)
   prSteps 1
   get gpVirtualSetButton(tPad, "start", false)
   prSteps 1
   prCheck "Start pauses", b3kIsPaused() is true, b3kIsPaused()
   get gpVirtualSetButton(tPad, "start", true)
   prSteps 1
   get gpVirtualSetButton(tPad, "start", false)
   prSteps 1
   prCheck "and Start again plays on", b3kIsPaused() is false, b3kIsPaused()
   -- the same with the game's own loop, which sends no frame while
   -- paused (prSteps' b3kStepOnce does): before 2026-11-26 a pad that
   -- paused could not resume
   oiTogglePause
   prCheck "paused from the game", b3kIsPaused() is true, b3kIsPaused()
   get gpVirtualSetButton(tPad, "start", true)
   wait 200 milliseconds with messages
   get gpVirtualSetButton(tPad, "start", false)
   wait 200 milliseconds with messages
   prCheck "Start resumes a paused game with no frame sent", b3kIsPaused() is false, b3kIsPaused()
   prCheck "the game widens the stick's dead zone", prNear(gpDeadZone(), 0.24, 0.001), gpDeadZone()
   b3kPause
   -- a page that is not in front is told nothing new: the stick as it was
   -- when the window was left counts once it says something else
   b3kPlayerRespawn 0, 1, 22
   prSteps 20
   get gpVirtualSetAxis(tPad, "lefty", -1)
   prSteps 4
   dispatch "suspendStack" to stack "OrbIsland"
   prSteps 40
   prCheck "a window that is left lets go of the stick", b3kSpeed(b3kPlayer()) < 0.5, b3kSpeed(b3kPlayer())
   -- come back to, with the stick still saying what it said
   dispatch "resumeStack" to stack "OrbIsland"
   prSteps 30
   prCheck "and still has when it is come back to", b3kSpeed(b3kPlayer()) < 0.5, b3kSpeed(b3kPlayer())
   get gpVirtualSetAxis(tPad, "lefty", -0.9)
   prSteps 12
   prCheck "until the stick moves", b3kSpeed(b3kPlayer()) > 2, b3kSpeed(b3kPlayer())
   get gpVirtualSetAxis(tPad, "lefty", 0)
   prSteps 30
   -- a second pad beside the first (two controllers, or a controller and
   -- Gamepad Lab's touch pad): gpPads() names both on ONE line, with a
   -- comma between, and oiPadPick read "line 1" of it as its pad, which
   -- with two is no handle at all: no pad moved the player and the HUD
   -- said "none connected" (the audit of 2026-12-01, finding 4)
   put gpVirtualAttach("Second pad") into tPad2
   prSteps 2
   prCheck "a second pad beside it: the first is still the one in use", oiPadWords() is "Orb test pad", oiPadWords() && "of" && gpPads()
   gpVirtualDetach tPad2
   prSteps 2
   prCheck "and still is when the second leaves", oiPadWords() is "Orb test pad", oiPadWords() && "of" && gpPads()
   -- a pad that leaves while its stick is pushed lets go of the player:
   -- before 2026-11-26 the last push stayed and the player ran on
   b3kPlayerRespawn 0, 1, 22
   prSteps 20
   get gpVirtualSetAxis(tPad, "lefty", -1)
   prSteps 20
   gpVirtualDetach tPad
   prSteps 2
   prCheck "a pad that leaves is let go", oiPadWords() is "none connected", oiPadWords()
   prSteps 60
   prCheck "and so is the player, mid-run", b3kSpeed(b3kPlayer()) < 0.5, b3kSpeed(b3kPlayer())
   b3kPlayerRespawn 0, 1, 22
   prSteps 30
end prGamepad

-- a closed gate home is no shield. oiGoalTouch kept its "The gate home
-- needs N orbs" line to one in 1.5 seconds by writing the clock oiHurt
-- reads, so standing at a closed gate no hit ever landed (the audit of
-- 2026-12-01, finding 2: a boss's gate is inside its arena). The same hit
-- is tried away from the gate first, so that a hit which lands nowhere
-- cannot read as a pass.
command prGateNoShield
   local tHearts
   prCheck "the gate home is closed for this check", oiGoalOpen() is false, oiState("found")
   if oiGoalOpen() is not false then exit prGateNoShield
   prSteps 120
   put oiState("hearts") into tHearts
   oiHurt 0, 0
   prCheck "away from the gate home, a hit costs a heart", oiState("hearts") is not tHearts, tHearts && oiState("hearts")
   prSteps 120
   put oiState("hearts") into tHearts
   oiGoalTouch
   oiHurt 0, 0
   prCheck "at a closed gate home, a hit costs a heart too", oiState("hearts") is not tHearts, tHearts && oiState("hearts")
   prSteps 120
end prGateNoShield

command prTiming pR3
   local tStart, tMs
   put the milliseconds into tStart
   prSteps 60
   put (the milliseconds - tStart) / 60 into tMs
   prInfo "one frame of the island (physics, the Kit, the picture at 768 x 456), " & b3kRenderer() & ": " & round(tMs, 1) & " ms"
   if pR3 then
      b3kUseRenderer "box3dxt"
      put the milliseconds into tStart
      prSteps 60
      put (the milliseconds - tStart) / 60 into tMs
      prInfo "the same frame, box3dxt's renderer: " & round(tMs, 1) & " ms"
      b3kUseRenderer "render3dxt"
   end if
end prTiming

command prClose
   dispatch "closeStack" to stack "OrbIsland"
   prCheck "closing the stack tears the world down", b3kWorld() is empty, b3kWorld()
end prClose

-- without box3dxt: the window still builds and says why nothing runs, and
-- no button or key throws
command prNoExtension
   local tErr, tWhere
   try
      dispatch "openStack" to stack "OrbIsland"
   catch tErr
      prCheck "without box3dxt, openStack still builds the window", false, prLine(tErr)
      exit prNoExtension
   end try
   prCheck "without box3dxt, openStack still builds the window", there is a field "oiScore" of card 1 of stack "OrbIsland", empty
   prCheck "the status line says why nothing runs", prStatus() begins with "Nothing can run: the box3dxt extension is not loaded", prStatus()
   prCheck "in red", the foregroundColor of field "uiStatus" of card 1 of stack "OrbIsland" is "176,58,46", \
         the foregroundColor of field "uiStatus" of card 1 of stack "OrbIsland"
   put "start" into tWhere
   try
      put "Blast" into tWhere
      oiBlast
      put "Drop crates" into tWhere
      oiDropCrates
      put "Pause" into tWhere
      oiTogglePause
      put "Renderer" into tWhere
      oiNextRenderer
      put "a click on the view" into tWhere
      oiKick 300, 200
      put "R" into tWhere
      dispatch "keyDown" to stack "OrbIsland" with "r"
      put "M" into tWhere
      dispatch "keyDown" to stack "OrbIsland" with "m"
      put "the Pause button" into tWhere
      dispatch "mouseUp" to button "oiPause" of card 1 of stack "OrbIsland" with 1
      put "closeStack" into tWhere
      dispatch "closeStack" to stack "OrbIsland"
      put empty into tWhere
   catch tErr
   end try
   prCheck "every button and key is harmless without box3dxt", tWhere is empty, tWhere && prLine(tErr)
end prNoExtension
