# Getting started with camxt

camxt shows and reads a webcam from xTalk script. This page goes from a first live
picture to settings and barcodes, and shows how to do all of it with no camera at all.

## Before you start

- **Nothing arrives by itself.** The camera keeps its newest frame; your stack asks for
  it from a timer. No message is sent when a frame comes.
- **An image must have the camera's size.** A frame goes into an image's `imageData`,
  and the engine takes it as it is only when the image is exactly `camWidth` by
  `camHeight` pixels.
- **On a Mac** the person is asked once whether the application may use the camera. See
  "Permission on a Mac" below.
- **No camera?** Use the simulated one: everything below works with
  `camOpenSimulator(640, 480, 30, true)` in place of `camOpen`.

Nothing here throws. A call that cannot do what you asked returns false, 0, -1 or empty,
and `camLastError()` says why in a sentence.

## A live picture

Make an image named "view" on the card, then:

```livecodescript
local sCamera

on openCard
   local tFormat
   if camCount() is 0 then
      answer "This computer has no camera."
      exit openCard
   end if
   put camFindFormat(1, 640, 480, 30) into tFormat
   put camOpen(1, tFormat) into sCamera
   if sCamera is 0 then
      answer camLastError()
      exit openCard
   end if
   set the width of image "view" to camWidth(sCamera)
   set the height of image "view" to camHeight(sCamera)
   send "showCamera" to me in 50 milliseconds
end openCard

on showCamera
   if not camIsOpen(sCamera) then exit showCamera
   if camGrab(sCamera) then
      set the imageData of image "view" to camFrame(sCamera)
   end if
   send "showCamera" to me in 50 milliseconds
end showCamera

on closeCard
   get camClose(sCamera)
end closeCard
```

`camGrab` returns true when a frame has arrived since the last one you took, and takes
it. `camFrame` hands that frame out as often as you like. A timer of 50 milliseconds
shows up to twenty frames a second, which is plenty for a preview; the camera's other
frames are simply replaced, never queued.

Close the camera when you are done with it. Its light goes out, and other programs can
use it again.

### In the IDE: keep the picture quick

In the IDE `the paintCompression` is "png", and an image then compresses every frame it
is given: about 100 milliseconds for a 640 by 360 frame on the PC this was measured on
(2026-12-06), against 3 as "rle", which is what a standalone uses. A preview that crawls
at five frames a second in the IDE is this. Set it to "rle" while the frame goes in, and
put the person's own setting back:

```livecodescript
on showCamera
   local tWas
   if not camIsOpen(sCamera) then exit showCamera
   if camGrab(sCamera) then
      put the paintCompression into tWas
      set the paintCompression to "rle"
      set the imageData of image "view" to camFrame(sCamera)
      set the paintCompression to tWas
   end if
   send "showCamera" to me in 50 milliseconds
end showCamera
```

### A mirror

A person looking at themselves expects a mirror:

```livecodescript
get camSetMirror(sCamera, true)
```

`camSetFlip` turns the picture upside down, for a camera mounted that way.

### A smaller, quicker picture

A 1280 by 720 frame is 3.7 million bytes, and setting an image's pixels twenty times a
second at that size is work. If the picture on screen is small anyway, let the library
shrink it first:

```livecodescript
get camSetShrink(sCamera, 2)   -- now 640 by 360
set the width of image "view" to camWidth(sCamera)
set the height of image "view" to camHeight(sCamera)
```

Each pixel handed out is the average of a block of the camera's, so the small picture
is smooth. `camWidth` and `camHeight` always describe the frames you get.

To show the picture at another size without changing the frames, lock the image's size
(set its `lockLoc` to true) and resize it: the engine scales what it draws.

## A snapshot

The frame is in the image, so a snapshot is the engine's own work:

```livecodescript
on mouseUp
   export image "view" to file (specialFolderPath("desktop") & "/snapshot.png") as PNG
end mouseUp
```

To keep a frame for later instead, put `camFrame(sCamera)` into a variable: it is a copy,
and the camera's next frame does not change it.

## Choosing a camera and a size

```livecodescript
put camCameras() into button "Camera"        -- an option menu: one name on each line
put camFormats(1) into field "formats"       -- 640,480,30,YUYV and so on, one on each line
```

A camera is known by its number, from 1 to `camCount()`. `camName` is its name for a
person to read. `camID` is a text that stays the same from run to run and tells two
cameras of the same model apart where the system can; save it in your preferences and
look for it again next time, because the numbers change when cameras are plugged in.

A format is a picture size at a frame rate. `camFindFormat(camera, width, height, fps)`
picks the nearest one the camera has (pass 0 for the frames a second to get the fastest
at that size). The camera may not have exactly what you asked for, so read `camWidth`
and `camHeight` after opening.

A camera plugged in after your stack first asked is not seen until `camRefresh()`, which
cannot be done while a real camera is open.

## Settings

Cameras differ. Ask what yours has:

```livecodescript
on showSettings
   local tName, tSetting
   repeat for each item tName in camSettingNames()
      put camSetting(sCamera, tName) into tSetting
      if tSetting is empty then next repeat           -- this camera has no such setting
      put tName & ":" && tSetting["minimum"] && "to" && tSetting["maximum"] & \
            ", now" && tSetting["value"] & ", automatic" && tSetting["automatic"] & return after field "settings"
   end repeat
end showSettings
```

The names are exposure, focus, zoom, whitebalance, gain, brightness, contrast,
saturation, gamma, hue, sharpness, backlight and powerline. The numbers are the camera's own: one camera's brightness runs
from 0 to 255, another's from -64 to 64. So set a slider's range from "minimum" and
"maximum" before you use it. "default" is the value the camera's maker chose, for a
Reset button.

```livecodescript
get camSetAutomatic(sCamera, "focus", false)   -- stop the autofocus hunting
get camSetSetting(sCamera, "focus", 120)       -- and hold it on the page
```

Many cameras ignore a value while that setting is on automatic. Turn the automatic off
first. A camera that reads documents or barcodes at a fixed distance works much better
with its focus held.

## Reading barcodes

A frame is the same picture buffer the suite's other libraries read, so a webcam and
barcodext make a scanner:

```livecodescript
on showCamera
   local tText
   if camGrab(sCamera) then
      set the imageData of image "view" to camFrame(sCamera)
      put bcReadText(camFrame(sCamera), camWidth(sCamera), camHeight(sCamera)) into tText
      if tText is not empty then put tText into field "found"
   end if
   send "showCamera" to me in 100 milliseconds
end showCamera
```

Do not mirror a camera that reads barcodes or text: a mirrored code is a different code.

## The simulated camera

```livecodescript
put camOpenSimulator(640, 480, 30, true) into sCamera
```

It needs no camera and works on Windows, macOS and Linux. Every call above works on it.
It shows a test picture:

- eight colour bars across the top three quarters: white, yellow, cyan, green, magenta,
  red, blue, black;
- under them a ramp from black at the left to white at the right;
- an orange block (red 255, green 128, blue 0), one eighth of the picture's height each
  way (2 pixels at least), across the middle line. In frame 1 its left edge is 4 pixels
  from the left; it moves 4 pixels to the right each frame and comes back in at the left.

Give it a picture of your own to show instead:

```livecodescript
put camOpenSimulator(the width of image "photo", the height of image "photo", 10, true) into sCamera
get camSimFeed(sCamera, the imageData of image "photo", "imageData")
```

That is how to try a barcode stack with a photograph of a barcode and no camera.

It has two settings: "brightness" (-255 to 255, added to every pixel) and "exposure"
(1 to 10000, with an automatic; it changes nothing), enough to try a settings panel.

### Exact tests

Open it with the last parameter false and it makes no frame until you move its clock:

```livecodescript
put camOpenSimulator(320, 240, 30, false) into tCamera
put camGrab(tCamera)                  -- false: no time has passed
get camSimAdvance(tCamera, 1000)      -- a second passes: 30 frames
put camGrab(tCamera)                  -- true, and it is frame 30
```

The same answer on any computer, however busy, which is what a test needs.

## Permission on a Mac

macOS asks the person before an application may use a camera, and it closes an
application that tries without having said why it wants one. So camxt looks first, and
`camLastError()` gives the reason whenever it finds no camera on a Mac:

| `camPermission()` | What it means | What `camCount`, `camCameras` and `camOpen` do |
|---|---|---|
| granted | The person said yes. | List and open the cameras. |
| ask | The person has not been asked. | The first call puts the system's question on screen; all find no camera. Ask again after they answer. |
| denied | The person said no. | Find no camera. They can change it in System Settings, Privacy & Security, Camera. |
| restricted | A policy on the Mac forbids it. | Find no camera. |
| no usage text | The application's Info.plist has no `NSCameraUsageDescription`. | Find no camera, because macOS would close the application. |

A standalone that uses a camera needs an `NSCameraUsageDescription` line in its
Info.plist: a sentence the person reads in the system's question. On Windows and Linux
`camPermission()` is always "granted", and a camera the system's privacy settings forbid
simply fails to open.

## What goes wrong

- **`camOpen` returns 0.** Another program is using the camera (a video call, usually),
  the system forbids it, or on a Mac the person has not said yes. `camLastError()` says
  which it could tell.
- **`camGrab` never returns true.** Give the camera a second after opening: the first
  frame takes a moment. If none ever comes, the cable or a hub is often the cause; try a
  smaller format.
- **The picture is torn or the wrong colours.** The image is not the camera's size. Set
  its width and height from `camWidth` and `camHeight`, again after `camSetShrink`.
- **Fewer frames a second than promised.** In poor light a camera on automatic exposure
  slows down. Read `camFramesDelivered` twice, a second apart, to see what it really does.
- **A camera is missing from the list.** It was plugged in after your stack first asked.
  Close the open cameras and call `camRefresh()`.
- **A format is listed and will not open (Linux).** A few cameras offer ways of packing
  the picture that this library cannot unpack. `camFormat` marks them ("usable" is
  false) and `camFindFormat` never picks one.
