script "spellxtDemo"

-- spellxt-demo.livecodescript - spelling checked as you type, one
-- paste-and-run file.
--
-- WHAT THIS IS. A window with a box to type in. Words the dictionary does
-- not know are underlined as you type; put the caret in one and the stack
-- lists what it might have been; click a suggestion and it is put in. On the
-- right is the list of dictionaries spellxt knows by name, about ninety
-- languages: choose one and the stack downloads it (English is half a
-- megabyte), checks that what arrived is the file the catalog names, keeps
-- it with its license, and uses it.
--
-- WHAT TO LOOK AT AS A TEMPLATE. Checking a field is two lines (spCheckNow):
--
--    put spellCheckText(sSpSpeller, the text of field "spText") into tRanges
--    set the flaggedRanges of field "spText" to tRanges
--
-- spellCheckText answers with the places of the misspelled words the way
-- the engine's own flaggedRanges property takes them, as chars of the
-- field, whatever the text holds: emoji, accents typed as their own
-- characters, lines of any script. The field draws the underline itself.
-- A key press asks for a check a quarter of a second later (spCheckSoon),
-- and one more key press puts it off again, so nobody waits while typing.
-- The word the caret is in is found from the same ranges (spShowWord), and
-- spellSuggest gives its list.
--
-- A dictionary is downloaded in three calls (spDownload, spKeep):
-- spellDictionaryURL names the file, `url` fetches it, and
-- spellDictionaryVerify says whether what arrived is that file, before a
-- byte of it is written.
--
-- HOW TO USE. Install the spellxt extension (org.openxtalk.library.spellxt).
-- Paste this into a new stack's script, then close and reopen the stack:
-- the window builds itself. Opening this file directly does not build it
-- (the suite's engine note 5.5). Without the extension the window still
-- opens, and its status line says what is missing.
--
-- WHERE THINGS ARE KEPT. Dictionaries, their license files and the words
-- you add go into a folder "spellxt dictionaries" in your Documents folder
-- (spFolder), one folder a language. Each dictionary has a license of its
-- own, named in the window before you download it; its license file is
-- downloaded first and kept beside it, and Read its license shows it.
-- Nothing you type leaves the computer: the checking is done inside the
-- stack. The only thing this stack ever asks the internet for is a
-- dictionary, and only when you press the button.
--
-- HONESTY (the suite convention): this script has run on OXT-Beyond's
-- headless Linux server engine (tests/engine-demo.lc, 2026-12-26, release
-- 0.2.7-rc.6): the window's controls were built, the boot self-check came
-- back green, the sample's misspelled words were flagged, key presses were
-- checked once after the pause, the caret's word got its suggestions, a
-- suggestion replaced it, an added word was kept, and a dictionary was
-- downloaded, verified and used, each step sent as the message the engine
-- would send. That release's desktop engine has opened it on a virtual
-- screen (Linux, the same day): the underlines were seen in a picture of
-- the window, and real key presses and a real pointer typed a line, got one
-- check after the pause, clicked a misspelled word, put a suggestion in and
-- pressed Add this word to my words. Release 0.2.10's Linux IDE has run it
-- the same way (that day, on a virtual screen): pasted into a stack, saved
-- and opened again. No person has sat at it yet, and on Windows and macOS
-- its look, the keys and the mouse are verified statically; needs an OXT
-- pass.
--
-- THE LOOK. This stack adopts the suite UI kit v2 verbatim (the marked
-- block below); the kit block is never edited here - a look change edits
-- tools/ui-kit.livecodescript and re-carries. The buttons are painted by
-- this stack (spButton) and the small print says its own colour, because
-- what is left to the system comes out white on white under a dark theme
-- (the lesson of render3dxt's demo on Windows, 2026-11-20). The underline
-- under a misspelled word is the engine's own drawing of flagged text.


-- ==========================================================================
-- Demo constants and state.
-- ==========================================================================

-- Bumped whenever the generated UI changes so a saved stack rebuilds.
constant kSpUiVersion = "spellxt-kit2-1"
constant kSpWinW = 1000
constant kSpWinH = 620
-- How long the keys must rest before the text is checked, milliseconds.
constant kSpCheckMs = 250
-- How many times a download is tried before the stack says it failed.
constant kSpTries = 3
-- The painted buttons' colours: the kit's accent, lighter under the
-- pointer and darker when pressed; white with an edge for the quiet ones.
constant kSpFill = "44,90,160"
constant kSpFillOver = "58,108,186"
constant kSpFillDown = "30,68,126"
constant kSpLine = "255,255,255"
constant kSpLineOver = "234,240,250"
constant kSpLineDown = "214,225,244"
constant kSpEdge = "164,184,218"
constant kSpQuiet = "90,98,110"   -- small print: darker than the kit's muted grey
constant kSpButtons = "spUse,spLicenseBtn,spAdd,spAgain"
-- Every control this script names, DERIVED by the suite's
-- tools/check-demo-control-lists.py (--write); the boot self-check asserts
-- they all exist.
constant kSpScControls = "spCount,spDictCap,spDictInfo,spDicts,spLicense,spLicenseBtn,spLog,spLogCap,spSidePanel,spSuggest,spText,spTextCap,spTextPanel,spUse,spWord,spWordCap,spWordsCap,uiFooter,uiStatus,uiTitle"

local sSpHave                  -- true when the spellxt extension answers at this stack's ABI
local sSpWhyNot                -- why it does not, when it does not
local sSpSpeller               -- the open speller's handle, or 0
local sSpTag                   -- the tag of the dictionary that is open, or empty
local sSpPending               -- the id of the spCheckNow message on its way, or empty
local sSpWord                  -- the misspelled word the suggestions are for, or empty
local sSpWordFrom, sSpWordTo   -- its first and its last char in the field, or 0
local sSpCaret                 -- where the caret last was in the text, as the engine says it ("9,8"), or empty
local sSpTags                  -- the catalog's tags, one a line, in the order of the list's lines
local sSpLicenseShown          -- true while a license is shown in the list's place
local sSpBusy                  -- true while a dictionary is being downloaded
local sSpPressed               -- the painted button the mouse went down on, or empty
local sSpChecks                -- how many times the text has been checked since the stack opened

-- ==== SUITE UI KIT v2 BEGIN (verbatim copy; master: tools/ui-kit.livecodescript; gate: tools/check-ui-kit-drift.py) ====
-- The family look as one carried block: the kit owns colors, chrome, and
-- control construction; the adopting demo owns layout (explicit rects) and
-- logic. Builders are idempotent (create-if-missing), so a rebuild on
-- reopen is safe. Do not edit this block in place: change the master and
-- re-carry it.
constant kUiBg = "240,242,246"
constant kUiCard = "255,255,255"
constant kUiCardLine = "225,229,236"
constant kUiAccent = "44,90,160"
constant kUiAccentText = "255,255,255"
constant kUiAccentSub = "199,216,241"
constant kUiInk = "28,34,46"
constant kUiInkSoft = "95,104,118"
constant kUiMuted = "138,146,158"
constant kUiOk = "23,128,63"
constant kUiWarn = "150,110,40"
constant kUiBad = "176,58,46"
constant kUiFieldLine = "203,210,222"
constant kUiCodeBg = "244,246,250"
constant kUiCodeLine = "210,217,229"

-- The platform's own terminal face for codes, keys, tables and logs, so
-- the monospace surfaces look native instead of typewriter-Courier. A
-- missing face substitutes the engine default - a soft, safe failure.
function uiMonoFont
   if the platform is "MacOS" then
      return "Menlo"
   else if the platform is "Win32" then
      return "Consolas"
   end if
   return "DejaVu Sans Mono"
end uiMonoFont

-- The window chrome every adopter shares: stack size, page ground, the
-- title band, and the one status line under it (write it with uiStatus).
-- pBandH is optional (default 30); a taller band leaves room for an
-- adopter's tagline or status pill, placed by the adopter.
command uiChrome pTitle, pWidth, pHeight, pBandH
   local tFH
   if pBandH is empty then
      put 30 into pBandH
   end if
   set the width of this stack to pWidth
   set the height of this stack to pHeight
   -- The page ground has NO text colour, on purpose: every control on the
   -- card inherits one, and a native push button's face is the theme's -
   -- dark in the dark appearance - so kUiInk here would put dark words on
   -- it. Each builder below that puts words on a colour of the kit's sets
   -- their colour itself (tools/check-ui-kit-text-colour.py holds that).
   set the backgroundColor of this card to kUiBg
   set the title of this stack to pTitle
   uiGfx "uiBand", "0,0," & pWidth & "," & pBandH
   set the style of graphic "uiBand" to "rectangle"
   set the filled of graphic "uiBand" to true
   set the backgroundColor of graphic "uiBand" to kUiAccent
   set the lineSize of graphic "uiBand" to 0
   uiLabel "uiTitle", "  " & pTitle, "0,0," & pWidth & "," & pBandH, 15
   set the foregroundColor of field "uiTitle" to kUiAccentText
   set the textStyle of field "uiTitle" to "bold"
   -- center the title on the band midline by MEASURED height (never guess
   -- font metrics - the family's OXT passes clipped hand-sized labels)
   put the formattedHeight of field "uiTitle" into tFH
   if tFH > 0 and tFH < pBandH then
      set the height of field "uiTitle" to tFH
      set the top of field "uiTitle" to ((pBandH - tFH) div 2)
   end if
   uiLabel "uiStatus", empty, "16," & (pBandH + 4) & "," & (pWidth - 16) & "," & (pBandH + 22), 11
end uiChrome

-- The status line, colored by what it reports: "ok", "warn", "bad", or
-- anything else for neutral/muted. Demos route probe results through this
-- so a stack that cannot run says so in red, at the top, immediately.
command uiStatus pText, pKind
   -- PIN THE STACK, THEN CHECK THE FIELD EXISTS. Both halves were missing and
   -- both are load-bearing on a TIMER-driven call.
   --
   -- An unqualified `field "uiStatus"` resolves against the DEFAULTSTACK, not
   -- against the stack whose script is running. Inside openStack those are the
   -- same thing, which is why every demo's startup status line always worked.
   -- A handler arriving from `send ... in` has no such guarantee: with a second
   -- stack in front, the write lands in the wrong stack or resolves to nothing.
   --
   -- THE PIN RESTS ON THE DOCUMENTED RESOLUTION RULE, NOT ON A THROW WE SAW.
   -- This comment used to cite enet-lan-chat's once-a-second dashboard throwing
   -- "Chunk: error in object expression" REPEATEDLY on 2026-08-18, and dht-chat
   -- hiding the same fault behind a guard. Neither half held up: that throw was
   -- the ARGUMENT at the call site (`the number of keys of sPeers`, which does
   -- not parse - OXT-ENGINE-NOTES 1.7) and never reached uiStatus at all, and
   -- the guard credited to the kit was dht-chat's own wxSetStatus wrapper - the
   -- master had no existence check until the same commit that added this pin.
   -- What a guarded call site WOULD do if the defaultStack diverged is fail
   -- silently, which is the argument for a gate rather than for more guards.
   -- See OXT-ENGINE-NOTES 5.3, now classed DOCUMENTED.
   --
   -- The pin is holde-em's idiom, engine-proven there, and its comment names
   -- this exact hazard. The existence check stays as well: a demo may call the
   -- status line before its chrome is built, and a cosmetic line must never
   -- take down a poll chain.
   set the defaultStack to the short name of this stack
   if there is no field "uiStatus" then
      exit uiStatus
   end if
   put pText into field "uiStatus"
   if pKind is "ok" then
      set the foregroundColor of field "uiStatus" to kUiOk
   else if pKind is "warn" then
      set the foregroundColor of field "uiStatus" to kUiWarn
   else if pKind is "bad" then
      set the foregroundColor of field "uiStatus" to kUiBad
   else
      set the foregroundColor of field "uiStatus" to kUiInkSoft
   end if
end uiStatus

-- A static caption at a FIXED rect (idempotent, borderless, transparent).
-- Use uiWrap instead when the text may wrap or the exact height matters.
command uiLabel pName, pText, pRect, pSize
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to true
   set the borderWidth of field pName to 0
   set the opaque of field pName to false
   set the threeD of field pName to false
   set the textSize of field pName to pSize
   set the foregroundColor of field pName to kUiInk
   put pText into field pName
end uiLabel

-- A caption FIT to its measured text height (top pinned). The fit does
-- double duty: it prevents clipping (hand-sized rects clipped text on a
-- real Windows pass), and it makes `the height of field` equal the TEXT
-- height, which midline centering relies on. GUARD: only resize on a sane
-- measurement - a 0/blank formattedHeight (possible before the window is
-- fully realized) would collapse the label. Empty labels are skipped
-- (they receive their text later).
command uiWrap pName, pText, pRect, pSize
   local tOldDelim, tTop, tFH
   uiLabel pName, pText, pRect, pSize
   if pText is not empty then
      put the itemDelimiter into tOldDelim
      set the itemDelimiter to comma
      put item 2 of pRect into tTop
      set the itemDelimiter to tOldDelim
      put the formattedHeight of field pName into tFH
      if tFH > 0 then
         set the height of field pName to tFH
         set the top of field pName to tTop
      end if
   end if
end uiWrap

-- A small, muted caption (hints, toggle descriptions, empty states).
command uiCap pName, pText, pRect
   uiWrap pName, pText, pRect, 10
   set the foregroundColor of field pName to kUiMuted
end uiCap

-- A numbered bold section header with a hairline divider placed below the
-- label's ACTUAL (fit-to-text) bottom, so it tracks the real header
-- height on any platform's line metrics.
command uiSection pName, pText, pRect
   local tOldDelim, tL, tR, tB
   uiWrap pName, pText, pRect, 13
   set the textStyle of field pName to "bold"
   put the itemDelimiter into tOldDelim
   set the itemDelimiter to comma
   put item 1 of pRect into tL
   put item 3 of pRect into tR
   set the itemDelimiter to tOldDelim
   put the bottom of field pName into tB
   uiGfx (pName & "Line"), (tL & comma & (tB + 1) & comma & tR & comma & (tB + 2))
   set the style of graphic (pName & "Line") to "rectangle"
   set the filled of graphic (pName & "Line") to true
   set the backgroundColor of graphic (pName & "Line") to kUiCardLine
   set the lineSize of graphic (pName & "Line") to 0
end uiSection

-- A one-line entry field, mono and flat ("modern input" chrome instead of
-- the engine's sunken-3D default), because hex, addresses and paths are
-- what this suite's demos edit.
command uiInput pName, pRect
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to false
   set the traversalOn of field pName to true
   set the threeD of field pName to false
   set the borderWidth of field pName to 1
   set the borderColor of field pName to kUiFieldLine
   set the opaque of field pName to true
   -- SAY THE TEXT COLOUR. Left unset it is the system theme's, and a dark
   -- theme's is white: white words on the white this builder paints (seen on
   -- Windows, 2026-11-20, in a log and under two checkboxes).
   set the foregroundColor of field pName to kUiInk
   set the backgroundColor of field pName to kUiCard
   -- 4-item margins form ONLY: OXT ignored the single-number form on a
   -- real engine pass
   set the margins of field pName to "6,6,6,6"
   set the textSize of field pName to 11
   set the textFont of field pName to uiMonoFont()
end uiInput

-- A read-only output/log area: mono, flat, scrolling, hairline-bordered.
command uiArea pName, pRect
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to true
   set the traversalOn of field pName to false
   set the threeD of field pName to false
   set the borderWidth of field pName to 1
   set the borderColor of field pName to kUiCardLine
   set the opaque of field pName to true
   set the backgroundColor of field pName to kUiCard
   -- and its words, for uiInput's reason: never the theme's
   set the foregroundColor of field pName to kUiInk
   set the margins of field pName to "6,6,6,6"
   set the vScrollbar of field pName to true
   set the textSize of field pName to 10
   set the textFont of field pName to uiMonoFont()
end uiArea

-- A row-selectable table: uiArea plus list behavior and tab stops
-- ("230,340"-style comma lists). Pair it with a uiLabel header carrying
-- the same tabStops, set by the adopter.
command uiTable pName, pRect, pTabStops
   uiArea pName, pRect
   set the listBehavior of field pName to true
   if pTabStops is not empty then
      set the tabStops of field pName to pTabStops
   end if
end uiTable

command uiButton pName, pLabel, pRect
   if there is no button pName then
      create button
      set the name of the last button to pName
   end if
   set the rect of button pName to pRect
   set the label of button pName to pLabel
end uiButton

-- A script-managed checkbox: autoHilite OFF because the family drives
-- toggle state from script locals (a mode the environment cannot honour
-- must never stay silently armed - the quickshare pill lesson), so the
-- hilite is set explicitly by the adopter's state machine.
command uiCheckbox pName, pLabel, pRect
   uiButton pName, pLabel, pRect
   set the style of button pName to "checkbox"
   set the autoHilite of button pName to false
   -- its label sits on the adopter's card, which the kit paints white: the
   -- theme's text colour (white, under a dark theme) must not reach it
   set the foregroundColor of button pName to kUiInk
end uiCheckbox

-- Create-or-reuse a named graphic: the chrome layer (cards, pills,
-- dividers, drop targets). Created BEFORE the controls that sit on it, so
-- it stays behind them in z-order. roundRect + antialiased by default;
-- callers restyle.
command uiGfx pName, pRect
   if there is no graphic pName then
      create graphic
      set the name of the last graphic to pName
   end if
   set the rect of graphic pName to pRect
   set the style of graphic pName to "roundRect"
   set the antialiased of graphic pName to true
end uiGfx

-- A dashboard card: a rounded, hairline-bordered, softly shadowed panel
-- placed BEHIND a group of controls. It only groups visually; clicks on
-- it fall through to the adopter's `default: pass mouseUp`.
command uiPanel pName, pRect
   local tShadow, tErr
   uiGfx pName, pRect
   set the roundRadius of graphic pName to 14
   set the filled of graphic pName to true
   set the backgroundColor of graphic pName to kUiCard
   set the lineSize of graphic pName to 1
   -- a graphic strokes its outline in the foregroundColor; borderColor is
   -- set too so whichever the engine honours, the hairline lands
   set the foregroundColor of graphic pName to kUiCardLine
   set the borderColor of graphic pName to kUiCardLine
   -- soft drop shadow is an LC-9-era feature, so it is a PURE
   -- enhancement: an engine without it just skips it (the try) and the
   -- hairline still separates the card from the page
   try
      put "90,98,114" into tShadow["color"]
      put 30 into tShadow["opacity"]
      put 10 into tShadow["size"]
      put 0 into tShadow["spread"]
      put 2 into tShadow["distance"]
      put 90 into tShadow["angle"]
      set the dropShadow of graphic pName to tShadow
   catch tErr
   end try
end uiPanel

-- A status pill: rounded chip + centered label, colored by state kind -
-- "ok" green, "wait" amber, "bad" red, anything else the muted on-band
-- blue. The adopter repaints it from ONE place so its handlers cannot
-- disagree about the colors (the nocloud Tor-pill discipline).
command uiPill pName, pText, pRect, pKind
   local tOldDelim, tTop, tBot, tFH
   put the itemDelimiter into tOldDelim
   set the itemDelimiter to comma
   put item 2 of pRect into tTop
   put item 4 of pRect into tBot
   set the itemDelimiter to tOldDelim
   uiGfx (pName & "Bg"), pRect
   set the roundRadius of graphic (pName & "Bg") to (tBot - tTop)
   set the filled of graphic (pName & "Bg") to true
   set the lineSize of graphic (pName & "Bg") to 0
   if pKind is "ok" then
      set the backgroundColor of graphic (pName & "Bg") to "205,240,214"
   else if pKind is "wait" then
      set the backgroundColor of graphic (pName & "Bg") to "250,240,199"
   else if pKind is "bad" then
      set the backgroundColor of graphic (pName & "Bg") to "243,215,213"
   else
      set the backgroundColor of graphic (pName & "Bg") to "31,64,116"
   end if
   uiLabel pName, pText, pRect, 10
   set the textAlign of field pName to "center"
   if pKind is "ok" then
      set the foregroundColor of field pName to "22,101,52"
   else if pKind is "wait" then
      set the foregroundColor of field pName to "133,98,14"
   else if pKind is "bad" then
      set the foregroundColor of field pName to "135,44,38"
   else
      set the foregroundColor of field pName to kUiAccentSub
   end if
   -- center the label on the chip midline by measured height
   put the formattedHeight of field pName into tFH
   if tFH > 0 and tFH < (tBot - tTop) then
      set the height of field pName to tFH
      set the top of field pName to (tTop + ((tBot - tTop - tFH) div 2))
   end if
end uiPill

-- Click-to-copy feedback: flash the button's label to "Copied!" for
-- 1200 ms, then restore the real label (stashed in uRealLabel).
command uiCopyFlash pBtn
   if there is no button pBtn then
      exit uiCopyFlash
   end if
   if the uRealLabel of button pBtn is empty then
      set the uRealLabel of button pBtn to the label of button pBtn
   end if
   set the label of button pBtn to "Copied!"
   send ("uiCopyFlashReset" && quote & pBtn & quote) to me in 1200 milliseconds
end uiCopyFlash

command uiCopyFlashReset pBtn
   -- Pinned for the same reason uiStatus is: this one arrives 1200ms later by
   -- `send`, so the defaultStack is whatever is current THEN, not the stack
   -- that flashed the button. Its existence guard means the failure is silent
   -- rather than loud - the label just never comes back, or comes back on
   -- another stack's button - which is why it needed finding rather than
   -- reporting itself.
   set the defaultStack to the short name of this stack
   if there is no button pBtn then
      exit uiCopyFlashReset
   end if
   if the uRealLabel of button pBtn is not empty then
      set the label of button pBtn to the uRealLabel of button pBtn
   end if
end uiCopyFlashReset

-- The honesty/custody footer every demo carries: what the stack is, what
-- it is not, and its engine-evidence state.
command uiFooter pText, pRect
   uiWrap "uiFooter", pText, pRect, 11
   set the textStyle of field "uiFooter" to "italic"
   set the foregroundColor of field "uiFooter" to kUiMuted
end uiFooter
-- ---- contextual menus -------------------------------------------------------
--
-- A RIGHT-CLICK MENU, as one hidden popup button per menu.
--
-- The engine's contextual menu is a BUTTON whose style is "menu" and whose
-- menuMode is "popup": its text is the item list, one per line, `popup`
-- shows it at a point, and choosing an item sends `menuPick` with the item's
-- LABEL. The button needs no script - with no handler of its own the message
-- walks the hierarchy and arrives at the card and then the stack, which is
-- where an adopter's router already lives.
--
-- OPT-IN, AND THAT IS DELIBERATE. This block is carried byte-identical by
-- every demo in the suite, so a kit that BUILT a menu would change eighteen
-- stacks to serve one. Nothing here runs unless an adopter calls
-- uiContextMenu, and a demo that never does is unchanged in behaviour.
--
-- NONE OF THIS HAS RUN ON AN ENGINE. `popup`, `menuMode` and `menuPick` are
-- documented LiveCode and OpenXTalk is a fork of it, but this suite has never
-- exercised a menu and the headless runners model no mouse button at all - so
-- an adopter's right-click handler belongs in a `try`, and losing the menu
-- must never cost the ordinary click. uiPopupMenu answers whether it worked
-- rather than throwing, so the caller can decide.

command uiContextMenu pName, pItems
   -- One hidden popup button, created once and refilled on every call so a
   -- menu can change with the screen it belongs to. The rect is small and
   -- inside the window because a stack's controls are measured by
   -- tools/check-stack-size.py whether they are visible or not.
   if there is no button pName then
      -- THE KIT'S OWN IDIOM, and not `create button pName`. Every other
      -- builder in this block creates the control unnamed and then names the
      -- last one, which is the spelling the family's headless runners model
      -- and the one every adopter has already been through an engine with.
      create button
      set the name of the last button to pName
   end if
   set the style of button pName to "menu"
   set the menuMode of button pName to "popup"
   set the text of button pName to pItems
   set the rect of button pName to "2,2,18,18"
   set the visible of button pName to false
end uiContextMenu

function uiPopupMenu pName
   -- WHICH menu, recorded before it opens. menuPick carries the item's label
   -- and nothing else, so an adopter with two menus would otherwise have to
   -- keep every label in the stack globally unique - a constraint that is
   -- invisible until the day two screens both want "Copy".
   --
   -- Answers true or false rather than throwing: on an engine without popup
   -- menus the right thing is for the click to do nothing, not for the
   -- adopter's mouseDown to die.
   local tError
   if there is no button pName then
      return false
   end if
   set the uUiMenu of this stack to pName
   try
      popup button pName at the clickLoc
   catch tError
      set the uUiMenu of this stack to empty
      return false
   end try
   return true
end uiPopupMenu

function uiMenuSource
   -- The name of the menu the last menuPick came from.
   return the uUiMenu of this stack
end uiMenuSource

-- ==== SUITE UI KIT v2 END ====

-- ==== DEMO SELF-CHECK v1 BEGIN (verbatim copy; master: tools/demo-selfcheck.livecodescript; gate: tools/check-demo-selfcheck-drift.py) ====
-- The sentinel is a CONSTANT so the probe compares against one spelling; a
-- literal repeated at the write and the read is a check that can pass while
-- disagreeing with itself.
constant kScProbe = "self-check: delayed write reached the status line"
local sScLines          -- the whole block, kept so a Copy button has something
local sScPassed, sScFailed, sScSkipped
local sScLogField       -- the adopting demo's own log field, set by scBegin

command scBegin pLogField
   put pLogField into sScLogField
   put empty into sScLines
   put 0 into sScPassed
   put 0 into sScFailed
   put 0 into sScSkipped
   scLine "== boot self-check (nothing is hosted, connected, or bound) =="
end scBegin

-- Each line is LOGGED as it is made, not accumulated and flushed at the end.
-- The first draft did both - a flush after the synchronous half and another
-- after the probe - which printed every synchronous line twice.
command scLine pText
   put pText & return after sScLines
   -- pin the stack: scFinish reaches here from a `send ... in` tick, and the
   -- field is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sScLogField is empty or there is no field sScLogField then
      exit scLine
   end if
   put pText & return after field sScLogField
   set the vscroll of field sScLogField to the formattedHeight of field sScLogField
end scLine

command scAssert pName, pOk
   if pOk then
      add 1 to sScPassed
      scLine "PASS  " & pName
   else
      add 1 to sScFailed
      scLine "FAIL  " & pName
   end if
end scAssert

-- SKIP, never FAIL, for an absent extension: a missing member is an
-- environment, and only a present-and-broken member is a defect.
command scSkip pName, pReason
   add 1 to sScSkipped
   scLine "SKIP  " & pName & " (" & pReason & ")"
end scSkip

-- An empty value prints as nothing, which reads as a missing check rather than
-- an answer of empty; every observed value in a self-check goes through here.
-- This is the playLoudness lesson (OXT-ENGINE-NOTES 5.4) as a helper: a check
-- that reports only its own name costs a whole engine pass to diagnose.
function scShow pValue
   if pValue is empty then
      return "empty"
   end if
   return pValue
end scShow

-- Returns the comma-list of control names in pList that do not exist, or empty.
-- The adopter passes EVERY control name its own script references, derived from
-- the source rather than hand-picked: a missing control is not cosmetic, it is
-- the "Chunk: error in object expression" class, and finding it at boot beats
-- finding it when somebody clicks.
function scMissing pList
   local tName, tMissing, tC, tFound
   set the defaultStack to the short name of this stack
   repeat for each item tName in pList
      -- ALL FOUR CONTROL TYPES. The kit builds fields (uiLabel/uiWrap/uiCap/
      -- uiSection/uiInput/uiArea/uiTable), buttons (uiButton/uiCheckbox) AND
      -- GRAPHICS (uiGfx/uiPanel/uiPill). The first version of this asked only
      -- about fields and buttons, so every uiPill a demo builds - the Tor
      -- pills in both Quick Shares, for one - reported as a missing control on
      -- a stack where it exists.
      --
      -- AND IMAGES (2026-08-31), for the same reason one step further out. A
      -- demo may build a control the KIT does not: coinxt's wallet paints a
      -- QR into an image, which is the only way a BMP this family builds
      -- becomes something a phone can read. Registered and built, it reported
      -- as missing - found by coinxt/tools/check-wallet-boot.py, which boots
      -- the stack headlessly, so this one cost no engine time. The lesson is
      -- the one this block already carries twice: the list of types a demo
      -- can build is not the list of types the KIT builds.
      --
      -- AND EVERY CARD (2026-08-29). Unqualified `there is a field X` answers
      -- for the CURRENT card only (engine notes 5.6) - OBSERVED when
      -- riptide's five-card boot reported all 63 off-card controls missing
      -- from a stack where every one existed. A single-card demo walks its
      -- one card here, exactly the old behaviour.
      put false into tFound
      repeat with tC = 1 to the number of cards of this stack
         if there is a field tName of card tC \
               or there is a button tName of card tC \
               or there is a graphic tName of card tC \
               or there is an image tName of card tC then
            put true into tFound
            exit repeat
         end if
      end repeat
      if not tFound then
         put tName & comma after tMissing
      end if
   end repeat
   if tMissing is empty then
      return empty
   end if
   return char 1 to -2 of tMissing
end scMissing

-- Call LAST in <pfx>ScRun. It arms the probe below; 400ms lands it before the
-- usual 800ms dashboard tick, so nothing races for the status line.
--
-- SAY THAT THE REPORT IS UNFINISHED, for the reason the suite harness carries a
-- RUN NOT FINISHED trailer: a report that simply stops reads exactly like a
-- report that ended, and the difference cost that harness a round trip on
-- 2026-08-19. One line is cheaper than the ambiguity.
command scArmProbe
   scLine "      ...one delayed-write check still to come; the count line " \
         & "below it is the end of the block"
   send "scTickProbe" to me in 400 milliseconds
end scArmProbe

-- THE ONE CHECK THAT NEEDS A TIMER.
--
-- OXT-ENGINE-NOTES 5.3 says an unqualified control reference inside a delayed
-- handler resolves against THE DEFAULTSTACK, not the stack whose script is
-- running - and that entry is classed DOCUMENTED, not OBSERVED, because this
-- tree has never actually watched the unpinned form fail. It also names the run
-- that would settle it: open a second stack in front and let a `send ... in`
-- handler write an unqualified field.
--
-- So this probe READS the defaultStack before pinning and PRINTS what it found.
-- On an ordinary run that line is context. On a run with another window in front
-- it is the measurement 5.3 is missing, taken for free and at no risk, because
-- the pin lands immediately afterwards and the write is verified.
command scTickProbe
   local tWas, tPrev, tPrevColor, tGot, tErr
   put the defaultStack into tWas
   set the defaultStack to the short name of this stack
   if there is no field "uiStatus" then
      scSkip "a delayed handler writes the status line", "the chrome is not built"
      scFinish
      exit scTickProbe
   end if
   -- RESTORE THE COLOUR TOO, not just the text. uiStatus takes a KIND, and
   -- handing it back "ok" would repaint a "bad" line green - so a stack whose
   -- extension is missing would end this probe claiming to be fine.
   put field "uiStatus" into tPrev
   put the foregroundColor of field "uiStatus" into tPrevColor
   try
      uiStatus kScProbe, empty
      put field "uiStatus" into tGot
   catch tErr
      put "THREW:" && tErr into tGot
   end try
   uiStatus tPrev, empty
   set the foregroundColor of field "uiStatus" to tPrevColor
   scAssert "a delayed handler writes the status line " \
         & "(defaultStack on entry: " & scShow(tWas) & ")", (tGot is kScProbe)
   scFinish
end scTickProbe

command scFinish
   scLine "      " & sScPassed & " passed, " & sScFailed & " failed, " \
         & sScSkipped & " skipped - select this block and copy it into the " \
         & "OXT pass record"
   if sScFailed is 0 then
      scLine "      boot self-check GREEN (this is the single-machine claim; " \
            & "the live legs are the runbook's)"
      exit scFinish
   end if
   scLine "      boot self-check has FAILURES above - report them before " \
         & "running any live leg"
   -- ONLY ON FAILURE does this touch the status line, and the asymmetry is
   -- deliberate. Green, the demo's own "Ready ..." line is the more useful
   -- thing to be reading and the detail is in the log a few lines up. Red, the
   -- log may be on a tab nobody has clicked - so the one surface a person is
   -- certainly looking at has to say so. Fail loud, pass quiet.
   uiStatus "Boot self-check: " & sScFailed & " FAILED (see the log)", "bad"
end scFinish
-- ==== DEMO SELF-CHECK v1 END ====

-- ==========================================================================
-- Lifecycle. The self-check runs LAST in openStack: it reads state spStart
-- establishes.
-- ==========================================================================

on openStack
   spBuild
   spStart
   spScRun
end openStack

on closeStack
   spStop
end closeStack

-- ==========================================================================
-- What a person does. The engine sends textChanged to a field whose text
-- was changed at the keyboard, and selectionChanged when its caret or
-- selection moved; neither is sent for a change a script makes.
-- ==========================================================================

on textChanged
   if the short name of the target is "spText" then
      spNoteCaret
      spCheckSoon
   else
      pass textChanged
   end if
end textChanged

on selectionChanged
   if the short name of the target is "spText" then
      spNoteCaret
      spShowWord
   else
      pass selectionChanged
   end if
end selectionChanged

on mouseUp
   local tName
   put the short name of the target into tName
   spPressEnd
   switch tName
      case "spUse"
         spUse
         break
      case "spLicenseBtn"
         spShowLicense (sSpLicenseShown is not true)
         break
      case "spAdd"
         spAddWord
         break
      case "spAgain"
         spCheckNow
         break
      case "spSuggest"
         spPickSuggestion
         spBackToText
         break
      case "spDicts"
         spShowDictionary
         spBackToText
         break
      default
         pass mouseUp
   end switch
end mouseUp

-- The pointer over one of this stack's buttons lightens it, and a press
-- darkens it: the feedback a system button gives, which these paint
-- themselves.
on mouseEnter
   if the short name of the target is among the items of kSpButtons then
      spPaintButton the short name of the target, "over"
   end if
   pass mouseEnter
end mouseEnter

on mouseLeave
   if the short name of the target is among the items of kSpButtons then
      spPaintButton the short name of the target, "rest"
   end if
   pass mouseLeave
end mouseLeave

on mouseDown
   if the short name of the target is among the items of kSpButtons then
      put the short name of the target into sSpPressed
      spPaintButton sSpPressed, "down"
   end if
   pass mouseDown
end mouseDown

on mouseRelease
   spPressEnd
   -- a press in a list let go outside it, or in a list with nothing in it
   if the short name of the target is among the items of "spSuggest,spDicts" then
      spBackToText
   end if
   pass mouseRelease
end mouseRelease

command spPressEnd
   local tWas
   put sSpPressed into tWas
   put empty into sSpPressed
   if tWas is empty then
      exit spPressEnd
   end if
   set the defaultStack to the short name of this stack
   if there is a button tWas and the mouseLoc is within the rect of button tWas then
      spPaintButton tWas, "over"
   else
      spPaintButton tWas, "rest"
   end if
end spPressEnd

-- ==========================================================================
-- Build: the whole window, in script, kit look, inside the 720p budget.
-- ==========================================================================

command spBuild
   if the uSpUiVersion of this stack is kSpUiVersion and there is a field "spLog" then
      exit spBuild
   end if
   lock screen
   spClearGeneratedUI
   uiChrome "spellxt: spelling, checked as you type", kSpWinW, kSpWinH
   -- Panels first, for z-order (the kit rule). They start below the status
   -- line, which the kit ends at y 52.
   uiPanel "spTextPanel", "10,58,640,558"
   uiPanel "spSidePanel", "650,58,990,558"
   -- The left card: the text, and the word the caret is in.
   uiSection "spTextCap", "1. Type here", "22,68,628,86"
   uiInput "spText", "22,98,628,326"
   -- prose, not codes: the platform's own face, larger, and a scrollbar
   set the textFont of field "spText" to empty
   set the textSize of field "spText" to 14
   set the vScrollbar of field "spText" to true
   uiCap "spCount", empty, "22,332,628,350"
   spQuiet "spCount"
   uiSection "spWordCap", "2. The word the caret is in", "22,356,628,374"
   uiLabel "spWord", empty, "22,388,628,408", 12
   uiTable "spSuggest", "22,414,330,546", empty
   set the textFont of field "spSuggest" to empty
   set the textSize of field "spSuggest" to 13
   spButton "spAdd", "Add this word to my words", "342,414,628,442", "line"
   spButton "spAgain", "Check the text again", "342,448,628,476", "line"
   uiCap "spWordsCap", empty, "342,484,628,546"
   spQuiet "spWordsCap"
   -- The right card: the dictionaries, and the boot self-check's log.
   uiSection "spDictCap", "3. Dictionary", "662,68,978,86"
   uiTable "spDicts", "662,98,978,290", "92,262"
   -- a license is read in the list's place
   uiArea "spLicense", "662,98,978,290"
   set the visible of field "spLicense" to false
   uiCap "spDictInfo", empty, "662,296,978,340"
   spQuiet "spDictInfo"
   spButton "spUse", "Download and use", "662,346,816,374", "fill"
   spButton "spLicenseBtn", "Read its license", "824,346,978,374", "line"
   uiSection "spLogCap", "Boot self-check", "662,384,978,402"
   uiArea "spLog", "662,416,978,546"
   uiFooter "spellxt checks spelling with Hunspell inside this stack: nothing you type leaves this computer. A dictionary is downloaded only when you ask for it, and each one has a license of its own.", "16,566,984,612"
   set the foregroundColor of field "uiFooter" to kSpQuiet
   set the uSpUiVersion of this stack to kSpUiVersion
   unlock screen
end spBuild

command spClearGeneratedUI
   -- Rebuild-proof: drop every control on the card, then let spBuild remake
   -- them.
   repeat while the number of controls of this card > 0
      delete control 1 of this card
   end repeat
end spClearGeneratedUI

-- Small print a person can read: the kit's captions are 10 point in a
-- pale grey, which on a real screen was too faint (render3dxt's demo on
-- Windows, 2026-11-20).
command spQuiet pName
   set the textSize of field pName to 11
   set the foregroundColor of field pName to kSpQuiet
end spQuiet

-- A button this stack paints itself: a rounded graphic (pName & "Bg") and,
-- over it, a transparent button that carries the label and takes the
-- clicks. A system button takes its colours from the system's theme, and
-- under a dark one it is a black slab on the kit's white panel. These say
-- every colour they use, so they look the same anywhere. pKind is "fill"
-- (the one that does the main thing: the accent, white words) or "line"
-- (a quieter one: white with an edge).
command spButton pName, pLabel, pRect, pKind
   uiGfx (pName & "Bg"), pRect
   set the roundRadius of graphic (pName & "Bg") to 10
   set the filled of graphic (pName & "Bg") to true
   uiButton pName, pLabel, pRect
   set the style of button pName to "transparent"
   set the opaque of button pName to false
   set the showBorder of button pName to false
   set the threeD of button pName to false
   set the shadow of button pName to false
   set the autoHilite of button pName to false
   set the traversalOn of button pName to false
   set the textSize of button pName to 12
   set the textStyle of button pName to "bold"
   set the uSpKind of button pName to pKind
   spPaintButton pName, "rest"
end spButton

-- Paints one of them for a state: "rest", "over" (the pointer is on it) or
-- "down" (pressed).
command spPaintButton pName, pState
   local tBack, tInk, tEdge
   set the defaultStack to the short name of this stack
   if there is no button pName or there is no graphic (pName & "Bg") then
      exit spPaintButton
   end if
   if the uSpKind of button pName is "fill" then
      put kUiAccentText into tInk
      put empty into tEdge
      switch pState
         case "over"
            put kSpFillOver into tBack
            break
         case "down"
            put kSpFillDown into tBack
            break
         default
            put kSpFill into tBack
      end switch
   else
      put kUiInk into tInk
      put kSpEdge into tEdge
      switch pState
         case "over"
            put kSpLineOver into tBack
            break
         case "down"
            put kSpLineDown into tBack
            break
         default
            put kSpLine into tBack
      end switch
   end if
   set the backgroundColor of graphic (pName & "Bg") to tBack
   if tEdge is empty then
      set the lineSize of graphic (pName & "Bg") to 0
   else
      set the lineSize of graphic (pName & "Bg") to 1
      set the foregroundColor of graphic (pName & "Bg") to tEdge
   end if
   set the foregroundColor of button pName to tInk
end spPaintButton

-- ==========================================================================
-- Start and stop.
-- ==========================================================================

command spStart
   local tError, tFirst
   set the defaultStack to the short name of this stack
   put false into sSpHave
   put empty into sSpWhyNot
   put 0 into sSpSpeller
   put empty into sSpTag
   put empty into sSpPending
   put empty into sSpWord
   put 0 into sSpWordFrom
   put 0 into sSpWordTo
   put empty into sSpTags
   put false into sSpBusy
   put empty into sSpPressed
   put 0 into sSpChecks
   -- An extension that is not installed has no such handler, and the call
   -- throws: that is the probe.
   try
      if spellABIVersion() is 1 then
         put true into sSpHave
      else
         put "The spellxt library answers at ABI " & spellABIVersion() & " and this stack needs 1: update the extension" into sSpWhyNot
      end if
   catch tError
      put "The spellxt extension is not installed (org.openxtalk.library.spellxt): nothing can be checked" into sSpWhyNot
   end try
   if field "spText" is empty then
      put spSample() into field "spText"
   end if
   -- what a check before this left in the window: the text may be checked
   -- by another dictionary now, or by none
   set the flaggedRanges of field "spText" to empty
   put empty into field "spWord"
   put empty into field "spSuggest"
   put empty into field "spCount"
   put empty into field "spLicense"
   spShowLicense false
   put "The words you add are kept in" && spWordsFile() into field "spWordsCap"
   if sSpHave is not true then
      put empty into field "spDicts"
      put "Choose a language in the list." into field "spDictInfo"
      put "Install the spellxt extension to check this text." into field "spWord"
      uiStatus sSpWhyNot, "bad"
      exit spStart
   end if
   spFillDictionaries
   put spFirstChoice() into tFirst
   if tFirst is empty then
      spSelect "en"
      put "Choose a language on the right to begin." into field "spWord"
      uiStatus "No dictionary on this computer yet: choose a language on the right and press Download and use (English is half a megabyte)", "warn"
      exit spStart
   end if
   spSelect tFirst
   spOpen tFirst
end spStart

-- Everything this stack made is given back: the check on its way first, so
-- none runs against a speller that is gone. Only this stack's own speller
-- is closed (spellCloseAll would close every stack's).
command spStop
   spCancelProbe
   if sSpPending is not empty then
      cancel sSpPending
      put empty into sSpPending
   end if
   if sSpHave is true and sSpSpeller is not 0 then
      spellClose sSpSpeller
   end if
   put 0 into sSpSpeller
   put empty into sSpTag
end spStop

-- ==========================================================================
-- Where things are kept.
-- ==========================================================================

-- The folder that holds the dictionaries and the words a person added.
-- (A stack that wants another one sets its uSpFolder; the suite's test of
-- this stack does, so it never touches a person's Documents.)
function spFolder
   local tBase
   if the uSpFolder of this stack is not empty then
      return the uSpFolder of this stack
   end if
   put specialFolderPath("documents") into tBase
   if tBase is empty then
      put specialFolderPath("home") into tBase
   end if
   return tBase & "/spellxt dictionaries"
end spFolder

function spWordsFile
   return spFolder() & "/my-words.txt"
end spWordsFile

-- The name a part of a dictionary is kept under: the names its files have
-- where they come from.
function spFileName pPart
   if pPart is "aff" then
      return "index.aff"
   else if pPart is "dic" then
      return "index.dic"
   end if
   return "license"
end spFileName

function spInstalled pTag
   if pTag is empty then
      return false
   end if
   return there is a file (spFolder() & "/" & pTag & "/index.aff") \
         and there is a file (spFolder() & "/" & pTag & "/index.dic")
end spInstalled

-- Makes a folder and every folder above it that is not there yet.
command spEnsureFolder pPath
   local tSoFar, tIndex
   if there is a folder pPath then
      exit spEnsureFolder
   end if
   set the itemDelimiter to "/"
   -- item 1 is empty for a path from the root, and a drive on Windows
   put item 1 of pPath into tSoFar
   repeat with tIndex = 2 to the number of items of pPath
      put tSoFar & "/" & item tIndex of pPath into tSoFar
      if there is no folder tSoFar then
         create folder tSoFar
      end if
   end repeat
end spEnsureFolder

function spSize pBytes
   if pBytes >= 1048576 then
      return (round(pBytes / 104857.6) / 10) && "MB"
   end if
   return max(1, round(pBytes / 1024)) && "KB"
end spSize

-- A few lines to begin with, some words of them misspelled on purpose, and
-- an emoji: a character that long must not move the underlines after it. The
-- right word is the first suggestion for each of them. ("Teh" is not one of
-- them: Hunspell takes a word with a capital for a name first, and lists
-- "Te" and "Th" before "The".)
function spSample
   return "The quick borwn fox jumps over the lazy dog. This sentense has a few mistaks in it, so you can see how spelling is checked as you type." \
         & return & return \
         & "Emoji" && numToCodepoint(128512) && "and other long characters do not move the underlines: this mispelled word is still marked in the right place." \
         & return & return \
         & "Put the caret in an underlined word to see what it might have been, then click a suggestion to put it in."
end spSample

-- ==========================================================================
-- The dictionaries.
-- ==========================================================================

-- The list: one line a dictionary of the catalog, its tag, its language
-- and whether it is on this computer.
command spFillDictionaries
   local tTag, tLines, tWas
   set the defaultStack to the short name of this stack
   put the hilitedLine of field "spDicts" into tWas
   put spellDictionaryList() into sSpTags
   repeat for each line tTag in sSpTags
      put tTag & tab & spellDictionaryName(tTag) & tab into tLines[tTag]
      if spInstalled(tTag) then
         put "here" after tLines[tTag]
      end if
   end repeat
   put empty into field "spDicts"
   repeat for each line tTag in sSpTags
      put tLines[tTag] & return after field "spDicts"
   end repeat
   delete the last char of field "spDicts"
   if tWas is a number and tWas > 0 then
      set the hilitedLine of field "spDicts" to tWas
   end if
end spFillDictionaries

-- Puts the list's selection on a dictionary, and the line in view.
command spSelect pTag
   local tLine
   set the wholeMatches to true
   put lineOffset(pTag, sSpTags) into tLine
   if tLine is 0 then
      exit spSelect
   end if
   set the hilitedLine of field "spDicts" to tLine
   set the vScroll of field "spDicts" to max(0, (tLine - 4) * the effective textHeight of field "spDicts")
   spShowDictionary
end spSelect

-- The tag of the dictionary the list's selection is on, or empty.
function spChosenTag
   local tLine
   put the hilitedLine of field "spDicts" into tLine
   if tLine is not a number or tLine < 1 then
      return empty
   end if
   return line tLine of sSpTags
end spChosenTag

-- Says what the chosen dictionary is: its language, the license its
-- authors gave it, and how much there is to download.
command spShowDictionary
   local tTag, tInfo
   put spChosenTag() into tTag
   if sSpHave is not true or tTag is empty then
      put "Choose a language in the list." into field "spDictInfo"
      exit spShowDictionary
   end if
   put spellDictionaryName(tTag) && "(" & tTag & "). Its license:" && spellDictionaryLicense(tTag) & "." into tInfo
   if spInstalled(tTag) then
      put " It is on this computer." after tInfo
      set the label of button "spUse" to "Use this one"
   else
      put " A download of" && spSize(spellDictionaryBytes(tTag, "aff") + spellDictionaryBytes(tTag, "dic")) & "." after tInfo
      set the label of button "spUse" to "Download and use"
   end if
   put tInfo into field "spDictInfo"
   if sSpLicenseShown is true then
      spShowLicense true
   end if
end spShowDictionary

-- The button under the list: open the chosen dictionary, after downloading
-- it if it is not here yet.
command spUse
   local tTag
   if sSpBusy is true then
      exit spUse
   end if
   if sSpHave is not true then
      uiStatus sSpWhyNot, "bad"
      exit spUse
   end if
   put spChosenTag() into tTag
   if tTag is empty then
      uiStatus "Choose a language in the list first", "warn"
      exit spUse
   end if
   if not spInstalled(tTag) then
      spDownload tTag
      if the result is not empty then
         exit spUse
      end if
   end if
   spOpen tTag
end spUse

-- Downloads a dictionary of the catalog into its folder: its license file
-- first, so that the words are never here without it, then its two files.
-- The result is empty when all of it was kept, and why not otherwise.
command spDownload pTag
   local tPart, tData, tWhy
   put true into sSpBusy
   repeat for each item tPart in "license,aff,dic"
      if tPart is "license" and spellDictionaryBytes(pTag, "license") is 0 then
         -- two dictionaries carry no license file where they come from;
         -- spellDictionaryLicense still names their license
         next repeat
      end if
      uiStatus "Downloading the" && spellDictionaryName(pTag) && "dictionary:" && spFileName(tPart) && "...", empty
      put spFetch(spellDictionaryURL(pTag, tPart)) into tData
      spKeep pTag, tPart, tData
      put the result into tWhy
      if tWhy is not empty then
         exit repeat
      end if
   end repeat
   put false into sSpBusy
   spFillDictionaries
   if tWhy is not empty then
      uiStatus "The" && spellDictionaryName(pTag) && "dictionary was not downloaded:" && tWhy, "bad"
   end if
   return tWhy
end spDownload

-- One file from the internet, as bytes; empty when it could not be had.
-- A download that fails once often works the next time, so it is tried
-- kSpTries times.
function spFetch pAddress
   local tData, tTry
   repeat with tTry = 1 to kSpTries
      put url pAddress into tData
      if the result is empty and tData is not empty then
         return tData
      end if
      wait 300 milliseconds
   end repeat
   return empty
end spFetch

-- Keeps one downloaded file, if it is the file the catalog names: the
-- extension compares its size and its SHA-256 before a byte is written.
-- The result is empty when it was kept, and why not otherwise.
command spKeep pTag, pPart, pData
   local tFolder
   if pData is empty then
      return "nothing arrived (is this computer online?)"
   end if
   if not spellDictionaryVerify(pTag, pPart, pData) then
      return "what arrived is not the file (" & spellLastError() & ")"
   end if
   put spFolder() & "/" & pTag into tFolder
   spEnsureFolder tFolder
   put pData into url ("binfile:" & tFolder & "/" & spFileName(pPart))
   if the result is not empty then
      return "the file could not be written (" & the result & ")"
   end if
   return empty
end spKeep

-- Opens a dictionary that is on this computer, in place of the one that
-- was open, takes the words the person added, and checks the text.
command spOpen pTag
   local tBase, tSpeller, tWords
   set the defaultStack to the short name of this stack
   put spFolder() & "/" & pTag into tBase
   put spellOpen(tBase & "/index.aff", tBase & "/index.dic") into tSpeller
   if tSpeller is 0 then
      uiStatus "The" && pTag && "dictionary did not open:" && spellLastError(), "bad"
      exit spOpen
   end if
   if sSpSpeller is not 0 then
      spellClose sSpSpeller
   end if
   put tSpeller into sSpSpeller
   put pTag into sSpTag
   if there is a file spWordsFile() then
      put textDecode(url ("binfile:" & spWordsFile()), "UTF-8") into tWords
      get spellAddWords(sSpSpeller, tWords)
   end if
   put pTag into url ("file:" & spFolder() & "/last-used.txt")
   spFillDictionaries
   spSelect pTag
   uiStatus "Checking with the" && spellDictionaryName(pTag) && "dictionary (" & pTag & "): type in the box, and words it does not know are underlined", "ok"
   spCheckNow
end spOpen

-- The dictionary to open when the stack opens: the one used last, else
-- English, else the first that is here; empty when none is.
function spFirstChoice
   local tLast, tTag
   if there is a file (spFolder() & "/last-used.txt") then
      put word 1 of url ("file:" & spFolder() & "/last-used.txt") into tLast
      -- a tag of the catalog, letter for letter, and nothing else: the
      -- file's word goes into a path
      set the caseSensitive to true
      if tLast is among the lines of sSpTags and spInstalled(tLast) then
         return tLast
      end if
   end if
   if spInstalled("en") then
      return "en"
   end if
   repeat for each line tTag in sSpTags
      if spInstalled(tTag) then
         return tTag
      end if
   end repeat
   return empty
end spFirstChoice

-- Shows the chosen dictionary's license in the list's place, or the list
-- again.
command spShowLicense pShow
   local tTag, tFile
   set the defaultStack to the short name of this stack
   put (pShow is true) into sSpLicenseShown
   if sSpLicenseShown then
      put spChosenTag() into tTag
      put spFolder() & "/" & tTag & "/license" into tFile
      if sSpHave is not true or tTag is empty then
         put "Choose a language in the list first." into field "spLicense"
      else if there is a file tFile then
         put textDecode(url ("binfile:" & tFile), "UTF-8") into field "spLicense"
      else if spellDictionaryBytes(tTag, "license") is 0 then
         put "The" && spellDictionaryName(tTag) && "dictionary has no license file where it comes from. Its authors name its license as" && spellDictionaryLicense(tTag) & "." into field "spLicense"
      else
         put "The" && spellDictionaryName(tTag) && "dictionary is under" && spellDictionaryLicense(tTag) & "." & return & return \
               & "Its license file is downloaded with it, and shown here once it is on this computer. Before that, it can be read at" & return & return \
               & spellDictionaryURL(tTag, "license") into field "spLicense"
      end if
      set the label of button "spLicenseBtn" to "Back to the list"
   else
      set the label of button "spLicenseBtn" to "Read its license"
   end if
   set the visible of field "spLicense" to sSpLicenseShown
   set the visible of field "spDicts" to not sSpLicenseShown
end spShowLicense

-- ==========================================================================
-- Checking.
-- ==========================================================================

-- A key was pressed: check the text once the keys have rested. A check
-- already on its way is taken back, so a fast typist starts none.
command spCheckSoon
   if sSpPending is not empty then
      cancel sSpPending
   end if
   send "spCheckNow" to me in kSpCheckMs milliseconds
   put the result into sSpPending
end spCheckSoon

-- The whole of it: ask for the places of the misspelled words, and hand
-- them to the field.
command spCheckNow
   local tText, tRanges, tStart, tCount, tSays
   -- this arrives by `send ... in`: pin the stack before naming a control
   -- (the suite's engine note 5.3)
   set the defaultStack to the short name of this stack
   -- a button or a suggestion comes here at once, and a key pressed just
   -- before it has a check on its way: this is that check
   if sSpPending is not empty then
      cancel sSpPending
      put empty into sSpPending
   end if
   if sSpHave is not true or sSpSpeller is 0 or there is no field "spText" then
      exit spCheckNow
   end if
   put the text of field "spText" into tText
   put the milliseconds into tStart
   put spellCheckText(sSpSpeller, tText) into tRanges
   if tRanges is empty and spellLastError() is not empty then
      uiStatus "The text was not checked:" && spellLastError(), "bad"
      exit spCheckNow
   end if
   set the flaggedRanges of field "spText" to tRanges
   add 1 to sSpChecks
   put the number of lines of tRanges into tCount
   if tCount is 0 then
      put "Every word is in the dictionary." into tSays
   else if tCount is 1 then
      put "1 word is not in the dictionary." into tSays
   else
      put tCount && "words are not in the dictionary." into tSays
   end if
   put tSays && "Checked in" && (the milliseconds - tStart) && "ms." into field "spCount"
   spShowWord
end spCheckNow

-- The word the caret is in, if it is one of the underlined ones, and what
-- it might have been.
command spShowWord
   local tChunk, tAt, tLine, tList
   set the defaultStack to the short name of this stack
   put empty into sSpWord
   put 0 into sSpWordFrom
   put 0 into sSpWordTo
   if sSpHave is not true or sSpSpeller is 0 then
      exit spShowWord
   end if
   -- "char 9 to 8 of field 1" is a caret before char 9, and "char 3 to 7
   -- of field 1" a selection: either way word 2 is where it begins. It is
   -- empty when the caret is in another field.
   put the selectedChunk of field "spText" into tChunk
   if tChunk is not empty then
      put word 2 of tChunk into tAt
      repeat for each line tLine in the flaggedRanges of field "spText"
         -- a caret just after a word's last letter is still in the word
         if tAt >= item 1 of tLine and tAt <= item 2 of tLine + 1 then
            put item 1 of tLine into sSpWordFrom
            put item 2 of tLine into sSpWordTo
            exit repeat
         end if
      end repeat
   end if
   if sSpWordFrom is 0 then
      put empty into field "spSuggest"
      put "Put the caret in an underlined word to see what it might have been." into field "spWord"
      exit spShowWord
   end if
   put char sSpWordFrom to sSpWordTo of field "spText" into sSpWord
   put spellSuggest(sSpSpeller, sSpWord) into tList
   put tList into field "spSuggest"
   if tList is empty then
      put quote & sSpWord & quote && "is not in the dictionary, and nothing close to it is." into field "spWord"
   else
      put quote & sSpWord & quote && "is not in the dictionary. Click a suggestion to put it in." into field "spWord"
   end if
end spShowWord

-- Where the caret is in the text, kept each time it moves.
command spNoteCaret
   local tChunk
   set the defaultStack to the short name of this stack
   put the selectedChunk of field "spText" into tChunk
   if tChunk is not empty then
      put (word 2 of tChunk) & comma & (word 4 of tChunk) into sSpCaret
   end if
end spNoteCaret

-- A click in a list takes the keys away from the text, though the list
-- wants none (its traversalOn is false), and while the text is EMPTY no
-- click in it brings them back: the engine gives a field the keys again
-- when a click puts the caret between its chars, and there are none (found
-- with a real mouse, 2026-12-26). So a click in a list ends by putting the
-- caret back where it was.
command spBackToText
   local tFrom, tTo, tMany
   set the defaultStack to the short name of this stack
   put the number of chars in field "spText" into tMany
   put item 1 of sSpCaret into tFrom
   put item 2 of sSpCaret into tTo
   if tFrom is not a number or tTo is not a number or tTo > tMany then
      select after text of field "spText"
   else if tTo >= tFrom then
      select char tFrom to tTo of field "spText"
   else if tTo > 0 then
      select after char tTo of field "spText"
   else
      select before text of field "spText"
   end if
end spBackToText

-- A click on a suggestion puts it in the word's place, and the caret after
-- it.
command spPickSuggestion
   local tLine, tWith
   if sSpWordFrom is 0 then
      exit spPickSuggestion
   end if
   put the hilitedLine of field "spSuggest" into tLine
   if tLine is not a number or tLine < 1 then
      exit spPickSuggestion
   end if
   put line tLine of field "spSuggest" into tWith
   if tWith is empty then
      exit spPickSuggestion
   end if
   put tWith into char sSpWordFrom to sSpWordTo of field "spText"
   add the number of chars in tWith to sSpWordFrom
   put sSpWordFrom & comma & (sSpWordFrom - 1) into sSpCaret
   spBackToText
   spCheckNow
end spPickSuggestion

-- The word the caret is in is right after all: the speller takes it, and
-- it is kept, one word a line in UTF-8, for the next time.
command spAddWord
   local tHave
   if sSpHave is not true or sSpSpeller is 0 then
      exit spAddWord
   end if
   if sSpWord is empty then
      uiStatus "Put the caret in an underlined word first", "warn"
      exit spAddWord
   end if
   if not spellAddWord(sSpSpeller, sSpWord) then
      uiStatus "That word was not added:" && spellLastError(), "bad"
      exit spAddWord
   end if
   if there is a file spWordsFile() then
      put textDecode(url ("binfile:" & spWordsFile()), "UTF-8") into tHave
   end if
   if tHave is not empty and the last char of tHave is not return then
      put return after tHave
   end if
   put sSpWord & return after tHave
   spEnsureFolder spFolder()
   put textEncode(tHave, "UTF-8") into url ("binfile:" & spWordsFile())
   uiStatus quote & sSpWord & quote && "is one of your words now", "ok"
   spCheckNow
end spAddWord

-- What this stack holds, for a test that drives it without eyes (the
-- suite's tests/engine-demo.lc): whether the extension answers, the open
-- speller, its dictionary's tag, how many times the text has been checked,
-- and the first and last char of the word the suggestions are for.
function spState
   return sSpHave & comma & sSpSpeller & comma & sSpTag & comma & sSpChecks & comma & sSpWordFrom & comma & sSpWordTo
end spState

-- ==========================================================================
-- The boot self-check: what this stack asserts about itself when it opens.
-- Nothing here downloads, and nothing is written.
-- ==========================================================================

-- Takes back the self-check's delayed probe, if one is still on its way
-- to this stack.
command spCancelProbe
   local tLine
   repeat for each line tLine in the pendingMessages
      if item 3 of tLine is "scTickProbe" and item 4 to -1 of tLine is the long id of me then
         cancel item 1 of tLine
      end if
   end repeat
end spCancelProbe

-- The controls whose colours are the system's to choose, which under a
-- dark theme means white words on a white panel: there should be none.
function spThemed
   local tName, tList
   repeat for each item tName in kSpButtons
      if there is no button tName or there is no graphic (tName & "Bg") then
         put tName & "(missing)" & space after tList
      else if the foregroundColor of button tName is empty or the style of button tName is not "transparent" \
            or the backgroundColor of graphic (tName & "Bg") is empty then
         put tName & space after tList
      end if
   end repeat
   repeat for each item tName in "spText,spSuggest,spDicts,spLicense,spLog,spWord,spCount,spWordsCap,spDictInfo,uiFooter,uiStatus,uiTitle"
      if there is no field tName then
         put tName & "(missing)" & space after tList
         next repeat
      end if
      if the foregroundColor of field tName is empty then
         put tName & space after tList
      end if
      if tName is among the items of "spText,spSuggest,spDicts,spLicense,spLog" and the backgroundColor of field tName is empty then
         put tName & "(ground)" & space after tList
      end if
   end repeat
   return word 1 to -1 of tList
end spThemed

-- True when every range is a run of the field's chars that the speller
-- calls wrong as a word of its own.
function spRangesAreWords pRanges
   local tLine, tWord
   repeat for each line tLine in pRanges
      put char (item 1 of tLine) to (item 2 of tLine) of field "spText" into tWord
      if tWord is empty or tWord contains space or tWord contains return then
         return false
      end if
   end repeat
   return true
end spRangesAreWords

command spScRun
   local tMissing, tRanges
   -- a stack that is opened again has last time's log in it, and, if it
   -- was closed within the probe's 400 ms, last time's probe still on its
   -- way, which would close the block a second time: this run's lines are
   -- the only ones that belong
   spCancelProbe
   put empty into field "spLog"
   scBegin "spLog"
   put scMissing(kSpScControls) into tMissing
   scAssert "all 20 controls this script names exist (missing: " & scShow(tMissing) & ")", tMissing is empty
   scAssert "the window fits a 720p screen (" & the width of this stack & " x " & the height of this stack & ")", \
         the width of this stack <= 1200 and the height of this stack <= 640
   -- no control leaves its words or its ground to the system's theme
   scAssert "every button, box and caption says its own colours (" & scShow(spThemed()) & ")", spThemed() is empty
   if sSpHave is true then
      scAssert "spellxt answers at ABI 1 (" & scShow(spellLibraryVersion()) & ")", spellABIVersion() is 1
      scAssert "the catalog names its dictionaries (" & the number of lines of sSpTags & ")", \
            the number of lines of sSpTags >= 80 and "en" is among the lines of sSpTags
      scAssert "the list shows a line for each", the number of lines of field "spDicts" is the number of lines of sSpTags
      if sSpSpeller is not 0 then
         scAssert "a dictionary is open (" & scShow(sSpTag) & ", " & scShow(spellEncoding(sSpSpeller)) & ")", spellIsOpen(sSpSpeller)
         put spellCheckText(sSpSpeller, the text of field "spText") into tRanges
         scAssert "the field's underlines are the extension's answer (" & the number of lines of tRanges & " words)", \
               the flaggedRanges of field "spText" is tRanges
         scAssert "each underline is one whole word of the field", spRangesAreWords(tRanges)
      else
         scSkip "an open dictionary and the field's underlines", "no dictionary is on this computer yet"
      end if
   else
      scSkip "the extension, its catalog and the field's underlines", "the spellxt extension is not installed"
   end if
   scArmProbe
end spScRun
