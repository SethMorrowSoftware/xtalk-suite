script "HoldemWebBuild"
/**
Summary: Builds the web version of holde-em's stack, the part that needs an IDE.

Description:
Needs OXT-Beyond 0.2.9 or newer (its web runtime carries SodiumXT and
DataChannelXT). With the game's saved stack open, start using this one and say
in the message box

    holdemWebBuild "/some/empty/folder"

and then, in a terminal,

    python3 holde-em/web/make-site.py /some/empty/folder /where/the/site/goes

which puts the page of web/index.html, web/table.php and what was built here
into one folder that can be copied to a web site as it is.
*/

command holdemWebBuild pFolder
   local tSettings, tName, tErr, tSeed
   put "Holdem" into tName
   if there is not a stack tName then
      return "The game's stack is not open."
   end if
   if there is not a folder pFolder then
      return "There is no folder" && pFolder
   end if
   -- a web page has no folder of sounds beside it: they go inside the stack
   send "heSndTryInit" to stack tName
   if the uHeSoundsIn of stack tName is not "true" then
      return "The game has no sounds in it: keep its assets folder beside the saved stack."
   end if
   put revSBGetSettings(tName, true) into tSettings
   put true into tSettings["Emscripten"]
   put "holdem" into tSettings["name"]
   put "Texas Hold'em" into tSettings["emscripten,title"]
   put "select" into tSettings["inclusions"]
   put "always" into tSettings["emscripten,xtalklibraries"]
   -- Arimo, which is what the page draws Arial with
   put "desktop" into tSettings["emscripten,fonts"]
   put empty into tSettings["scriptLibraries"]
   put empty into tSettings["databaseDrivers"]
   put "org.openxtalk.library.sodium" & return & "org.openxtalk.library.datachannel" \
         & return & "com.livecode.library.mobileweb" into tSettings["extensions"]
   -- who the builder is at an online table stays here
   put the uHeIdentitySeed of stack tName into tSeed
   set the uHeIdentitySeed of stack tName to empty
   try
      dispatch "revSaveAsEmscriptenStandalone" to stack "revsaveasemscriptenstandalone" with tName, pFolder, tSettings
      put empty into tErr
   catch tErr
      put "The web version could not be built:" && tErr into tErr
   end try
   set the uHeIdentitySeed of stack tName to tSeed
   return tErr
end holdemWebBuild
