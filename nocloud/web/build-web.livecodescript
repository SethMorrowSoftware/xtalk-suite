script "NoCloudWebBuild"
/**
Summary: Builds the web version of No Cloud Quick Share, the part that needs an IDE.

Description:
Needs OXT-Beyond 0.2.9 or newer (its web runtime carries SodiumXT,
DataChannelXT and BarcodeXT). With the app's saved stack open, start using this
one and say in the message box

    nocloudWebBuild "/some/empty/folder"

and then, in a terminal,

    python3 nocloud/web/make-site.py /some/empty/folder /where/the/site/goes

which puts the pages of web/, web/share.php and what was built here into one
folder that can be copied to a web site as it is.
*/

command nocloudWebBuild pFolder
   local tSettings, tName, tErr
   put "No Cloud Quick Share" into tName
   if there is not a stack tName then
      return "The app's stack is not open."
   end if
   if there is not a folder pFolder then
      return "There is no folder" && pFolder
   end if
   put revSBGetSettings(tName, true) into tSettings
   put true into tSettings["Emscripten"]
   put "quickshare" into tSettings["name"]
   put "No Cloud Quick Share" into tSettings["emscripten,title"]
   put "select" into tSettings["inclusions"]
   put "always" into tSettings["emscripten,xtalklibraries"]
   -- Arimo, which is what the page draws its text with (qsWebFonts)
   put "desktop" into tSettings["emscripten,fonts"]
   put empty into tSettings["scriptLibraries"]
   put empty into tSettings["databaseDrivers"]
   put "org.openxtalk.library.sodium" & return & "org.openxtalk.library.datachannel" \
         & return & "org.openxtalk.library.barcodext" & return & "com.livecode.library.mobileweb" into tSettings["extensions"]
   try
      dispatch "revSaveAsEmscriptenStandalone" to stack "revsaveasemscriptenstandalone" with tName, pFolder, tSettings
      put empty into tErr
   catch tErr
      put "The web version could not be built:" && tErr into tErr
   end try
   return tErr
end nocloudWebBuild
