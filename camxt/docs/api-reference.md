# camxt API reference

The 40 public handlers, from the doc blocks in `src/camxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions, the limits and
worked examples: loading a library, passing data, timers and events.

## The library

### `camABIVersion`

`camABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `camLibraryVersion`

`camLibraryVersion() returns String`

Returns the versions of the native library and of the camera code inside it.

Returns: Text such as "camxt ABI 1; openpnp-capture 0.0.30".

A good first call. It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put camLibraryVersion() into field "status"
```

### `camLastError`

`camLastError() returns String`

Returns why the last call was refused.

Returns: A sentence, or empty if the last call was not refused.

Every call that can be refused clears this first, so it always describes the most recent call.

### `camHasCameras`

`camHasCameras() returns Boolean`

Returns whether this copy of the library can reach real cameras.

Returns: True for the library as it is released. False for a copy built with the simulated camera alone.

### `camPermission`

`camPermission() returns String`

Returns whether the person has allowed this application to use the camera.

Returns: One of "granted", "ask", "denied", "restricted" or "no usage text".

Only macOS answers anything but "granted": on Windows and Linux there is no question this library can ask, and a camera the system forbids simply fails to open.

```
if camPermission() is "denied" then
answer "Allow the camera in System Settings, Privacy & Security, Camera."
end if
```

### `camSetLogLevel`

`camSetLogLevel(in pLevel as Integer) returns Boolean`

Sets how much the camera code writes to the standard error stream.

- pLevel: 0 for nothing (as it starts), 3 for errors, 6 for an account of each step, 8 for everything.

Returns: True if the level was taken, false if it is not 0 to 8.

For finding out why a camera will not open, when the application was started from a terminal that shows the stream.

## The cameras of this computer

### `camCount`

`camCount() returns Integer`

Returns how many cameras this computer has.

Returns: A count, 0 if there is none.

The cameras are found the first time anything asks about them. One plugged in later is not seen until <camRefresh>.

### `camRefresh`

`camRefresh() returns Integer`

Looks for cameras again and returns how many there are.

Returns: A count, or -1 if a camera is open (<camLastError> says so).

Finds a camera plugged in, and forgets one unplugged, since the library first looked. It cannot be done while a real camera is open, because looking again would close it. The numbers of the cameras may change: find yours again by its <camID>.

### `camName`

`camName(in pCamera as Integer) returns String`

Returns the name of a camera.

- pCamera: The camera's number, from 1 to <camCount>.

Returns: A name for a person to read, such as "HD Webcam C270"; empty if there is no such camera.

### `camID`

`camID(in pCamera as Integer) returns String`

Returns a text that tells one camera from another, to find the same camera on a later run.

- pCamera: The camera's number, from 1 to <camCount>.

Returns: A text that stays the same from run to run; empty if there is no such camera.

Two cameras of the same model have the same name but, where the system can tell them apart, different IDs. A camera with no serial number is told apart by the socket it is plugged into, so its ID changes if it is moved to another socket.

### `camCameras`

`camCameras() returns String`

Returns the names of this computer's cameras, one on each line.

Returns: The names in order, so that line 2 is camera 2; empty if there is no camera.

```
put camCameras() into button "Camera"   -- an option menu
```

### `camFormatCount`

`camFormatCount(in pCamera as Integer) returns Integer`

Returns how many formats a camera offers.

- pCamera: The camera's number.

Returns: A count; 0 if there is no such camera.

A format is a picture size at a frame rate, in one of the ways the camera can pack it. A webcam commonly offers dozens.

### `camFormat`

`camFormat(in pCamera as Integer, in pFormat as Integer) returns Array`

Returns one format of a camera.

- pCamera: The camera's number.
- pFormat: The format's number, from 1 to <camFormatCount>.

Returns: An array with the keys "width", "height", "fps", "code" and "usable"; an empty array if there is no such camera or format.

"code" is the four letters by which the camera names how it packs the picture, such as "YUYV" or "MJPG". The frames you read are plain pixels either way.

```
put camFormat(1, 3) into tFormat
put tFormat["width"] & "x" & tFormat["height"] && "at" && tFormat["fps"]
```

### `camFormats`

`camFormats(in pCamera as Integer) returns String`

Returns every format of a camera as lines of text.

- pCamera: The camera's number.

Returns: One line for each format, in order: width, height, frames a second and code, separated by commas. Empty if there is no such camera.

```
put camFormats(1) into field "formats"   -- 640,480,30,YUYV and so on
```

### `camFindFormat`

`camFindFormat(in pCamera as Integer, in pWidth as Integer, in pHeight as Integer, in pFps as Integer) returns Integer`

Returns the format of a camera that is nearest a picture you want.

- pCamera: The camera's number.
- pWidth: The width you want, in pixels.
- pHeight: The height you want, in pixels.
- pFps: The frames a second you want, or 0 for the fastest the camera has at that size.

Returns: A format's number, or 0 if there is no such camera or it offers nothing usable.

The nearest size wins (the differences in width and height added together), and among formats of that size the nearest frame rate. The camera may not have exactly what you asked for: read <camWidth> and <camHeight> after opening.

```
put camFindFormat(1, 640, 480, 30) into tFormat
put camOpen(1, tFormat) into sCamera
```

## Opening and closing

### `camOpen`

`camOpen(in pCamera as Integer, in pFormat as Integer) returns Integer`

Opens a camera.

- pCamera: The camera's number, from 1 to <camCount>.
- pFormat: One of its formats, from <camFindFormat> or 1 to <camFormatCount>.

Returns: A handle, or 0 if the camera could not be opened (<camLastError> says why).

The camera's light comes on and its frames start to arrive a moment later: <camGrab> returns false until the first one is there.

```
put camOpen(1, camFindFormat(1, 640, 480, 30)) into sCamera
if sCamera is 0 then answer camLastError()
```

### `camOpenSimulator`

`camOpenSimulator(in pWidth as Integer, in pHeight as Integer, in pFps as Integer, in pLive as Boolean) returns Integer`

Opens a simulated camera, which needs no camera at all.

- pWidth: The width of its picture, 2 to 8192 pixels.
- pHeight: The height of its picture, 2 to 8192 pixels.
- pFps: Its frames a second, 1 to 240.
- pLive: True for frames that come with the real clock. False for frames that come only when you move its clock with <camSimAdvance>.

Returns: A handle, or 0 if a number is out of range (<camLastError> says which).

Works on every platform, and every other call works on it as on a real camera. It shows a test picture: eight colour bars (white, yellow, cyan, green, magenta, red, blue, black) over the top three quarters, a ramp from black to white under them, and an orange block that moves four pixels to the right each frame. <camSimFeed> gives it a picture of your own to show instead.

```
if camCount() is 0 then
put camOpenSimulator(640, 480, 30, true) into sCamera
else
put camOpen(1, camFindFormat(1, 640, 480, 30)) into sCamera
end if
```

### `camClose`

`camClose(in pCamera as Integer) returns Boolean`

Closes a camera.

- pCamera: An open camera.

Returns: True if it was open, false if the handle was not an open camera.

The camera's light goes out and other programs can use it. The handle is dead afterwards, and using it is harmless.

### `camCloseAll`

`camCloseAll() returns Integer`

Closes every open camera.

Returns: How many were open.

```
on closeStack
get camCloseAll()
pass closeStack
end closeStack
```

### `camOpenCount`

`camOpenCount() returns Integer`

Returns how many cameras are open.

Returns: A count, real and simulated together.

### `camIsOpen`

`camIsOpen(in pCamera as Integer) returns Boolean`

Returns whether a handle is an open camera.

- pCamera: A handle.

Returns: True if it is open.

### `camIsSimulator`

`camIsSimulator(in pCamera as Integer) returns Boolean`

Returns whether an open camera is a simulated one.

- pCamera: An open camera.

Returns: True for a camera opened with <camOpenSimulator>.

### `camWidth`

`camWidth(in pCamera as Integer) returns Integer`

Returns the width of the frames a camera hands out.

- pCamera: An open camera.

Returns: The width in pixels, after any shrinking; 0 if the handle is not an open camera.

```
set the width of image "view" to camWidth(sCamera)
set the height of image "view" to camHeight(sCamera)
```

### `camHeight`

`camHeight(in pCamera as Integer) returns Integer`

Returns the height of the frames a camera hands out.

- pCamera: An open camera.

Returns: The height in pixels, after any shrinking; 0 if the handle is not an open camera.

### `camInfo`

`camInfo(in pCamera as Integer) returns Array`

Returns what is known about an open camera.

- pCamera: An open camera.

Returns: An array with the keys "width", "height", "fps", "cameraWidth", "cameraHeight", "camera", "shrink", "mirror", "flip" and "simulated"; an empty array if the handle is not an open camera.

"width" and "height" are of the frames handed out; "cameraWidth" and "cameraHeight" are of the camera's own picture, which differ when the picture is shrunk. "camera" is the number the camera had when it was opened (0 for a simulated one). "fps" is the frame rate of the format it was opened at: what the camera promised, not a measurement.

## Frames

### `camHasFrame`

`camHasFrame(in pCamera as Integer) returns Boolean`

Returns whether a camera has a frame that has not been grabbed yet.

- pCamera: An open camera.

Returns: True if a new frame is waiting.

Asking does not take the frame. Most stacks do not need this: <camGrab> answers the same question and takes the frame at once.

### `camGrab`

`camGrab(in pCamera as Integer) returns Boolean`

Takes a camera's newest frame, if there is a new one.

- pCamera: An open camera.

Returns: True if a new frame was taken, false if nothing new has arrived since the last one.

Call it from a timer. The frame taken is held until the next one is taken, and <camFrame> hands it out as often as you like. When it returns false the frame held before is still there.

```
on showCamera
if camGrab(sCamera) then
set the imageData of image "view" to camFrame(sCamera)
end if
send "showCamera" to me in 50 milliseconds
end showCamera
```

### `camFrame`

`camFrame(in pCamera as Integer) returns Data`

Returns the frame last grabbed, ready to put into an image.

- pCamera: An open camera.

Returns: The frame as an imageData: 4 bytes for each pixel, row by row from the top left. Empty if no frame has been grabbed yet.

The image must have exactly the camera's <camWidth> and <camHeight>, or the engine will not take the pixels as they are. Set the image's size once after opening the camera. To show the picture at another size, lock the image's size (its lockLoc) and resize it: the engine scales what it draws.

```
set the imageData of image "view" to camFrame(sCamera)
```

### `camFrameAs`

`camFrameAs(in pCamera as Integer, in pLayout as String) returns Data`

Returns the frame last grabbed in a layout of your choice.

- pCamera: An open camera.
- pLayout: "imageData" (4 bytes a pixel, as <camFrame>), "rgb" (3 bytes a pixel), "rgba" (4 bytes a pixel, the last always 255) or "grey" (1 byte a pixel).

Returns: The pixels, row by row from the top left; empty if no frame has been grabbed or the layout is not one of the four.

For handing a frame to something that wants its pixels another way. "grey" is each pixel's brightness, which is what a reader of barcodes or text mostly wants and a quarter of the size.

### `camFramesGrabbed`

`camFramesGrabbed(in pCamera as Integer) returns Number`

Returns how many frames have been grabbed from a camera.

- pCamera: An open camera.

Returns: A count of the times <camGrab> returned true.

### `camFramesDelivered`

`camFramesDelivered(in pCamera as Integer) returns Number`

Returns how many frames a camera has delivered since it was opened.

- pCamera: An open camera.

Returns: A count, whether or not the frames were grabbed.

Read it twice a second apart to measure the frame rate the camera is really running at, which in poor light is often less than its format promised.

### `camSetMirror`

`camSetMirror(in pCamera as Integer, in pMirror as Boolean) returns Boolean`

Sets whether a camera's picture is mirrored, left to right.

- pCamera: An open camera.
- pMirror: True to swap left and right.

Returns: True if it was set, false if the handle is not an open camera.

A person looking at themselves expects a mirror: turn this on for a camera that faces the person using the stack. It changes the frames handed out from now on, the one already grabbed included.

### `camSetFlip`

`camSetFlip(in pCamera as Integer, in pFlip as Boolean) returns Boolean`

Sets whether a camera's picture is flipped, top to bottom.

- pCamera: An open camera.
- pFlip: True to swap top and bottom.

Returns: True if it was set, false if the handle is not an open camera.

For a camera mounted upside down. Mirrored and flipped together, the picture is turned half way round.

### `camSetShrink`

`camSetShrink(in pCamera as Integer, in pShrink as Integer) returns Boolean`

Makes the frames a camera hands out smaller.

- pCamera: An open camera.
- pShrink: 1 for the camera's own size, or 2 to 8 to make the picture that many times smaller each way.

Returns: True if it was set; false if the number is not 1 to 8 or the picture is too small for it.

Each pixel handed out is the average of a block of the camera's pixels, so the smaller picture is smooth. A small picture is much quicker to put into an image. <camWidth> and <camHeight> change at once: resize the image before the next <camFrame>.

```
get camSetShrink(sCamera, 2)   -- a 1280 by 720 camera now hands out 640 by 360
set the width of image "view" to camWidth(sCamera)
set the height of image "view" to camHeight(sCamera)
```

## Settings

### `camSettingNames`

`camSettingNames() returns String`

Returns the names of the settings a camera may have.

Returns: "exposure,focus,zoom,whitebalance,gain,brightness,contrast,saturation,gamma,hue,sharpness,backlight,powerline".

Few cameras have them all: ask <camSetting> about each. "backlight" is backlight compensation (for a face in front of a window) and "powerline" is the mains frequency the camera avoids flickering at.

### `camSetting`

`camSetting(in pCamera as Integer, in pSetting as String) returns Array`

Returns one setting of a camera: its range, its value and whether it is automatic.

- pCamera: An open camera.
- pSetting: One of the names <camSettingNames> lists.

Returns: An array with the keys "minimum", "maximum", "value", "default" and "automatic"; an empty array if the camera does not have the setting.

The numbers are the camera's own and mean what its maker decided: one camera's brightness runs from 0 to 255, another's from -64 to 64. "default" is the value the camera's maker chose, for a Reset button. "automatic" is "on" or "off" for a setting the camera can look after by itself (exposure, focus and white balance, commonly) and "none" for one it cannot.

```
put camSetting(sCamera, "brightness") into tSetting
if tSetting is not empty then
set the startValue of scrollbar "brightness" to tSetting["minimum"]
set the endValue of scrollbar "brightness" to tSetting["maximum"]
set the thumbPosition of scrollbar "brightness" to tSetting["value"]
end if
```

### `camSetSetting`

`camSetSetting(in pCamera as Integer, in pSetting as String, in pValue as Integer) returns Boolean`

Changes one setting of a camera.

- pCamera: An open camera.
- pSetting: One of the names <camSettingNames> lists.
- pValue: The new value, within the setting's "minimum" and "maximum".

Returns: True if the camera took it; false if it has no such setting, the value is out of range or the camera refused (<camLastError> says which).

Many cameras ignore a value while the setting is on automatic: turn that off first with <camSetAutomatic>. The frames that follow show the change, not the one already grabbed.

```
get camSetSetting(sCamera, "brightness", the thumbPosition of scrollbar "brightness")
```

### `camSetAutomatic`

`camSetAutomatic(in pCamera as Integer, in pSetting as String, in pAutomatic as Boolean) returns Boolean`

Lets a camera look after a setting by itself, or stops it.

- pCamera: An open camera.
- pSetting: One of the names <camSettingNames> lists.
- pAutomatic: True for automatic, false to set the value yourself.

Returns: True if it was set; false if the camera has no automatic for that setting.

```
get camSetAutomatic(sCamera, "focus", false)
get camSetSetting(sCamera, "focus", 120)   -- hold the focus on a page at that distance
```

## The simulated camera's other side

### `camSimAdvance`

`camSimAdvance(in pCamera as Integer, in pMilliseconds as Number) returns Integer`

Moves a simulated camera's clock forward.

- pCamera: A simulated camera that was not opened live.
- pMilliseconds: How far to move its clock, 0 to 86400000 (a day).

Returns: How many frames the camera made in that time; -1 if the camera is real, is live, or the time is out of range.

A simulated camera that is not live makes a frame only when its clock says one is due, and its clock moves only here. That makes a test exact: after one second at 30 frames a second there have been 30 frames, on any computer, however busy.

```
put camOpenSimulator(320, 240, 30, false) into tCamera
get camSimAdvance(tCamera, 1000)     -- a second passes: 30 frames
put camGrab(tCamera)                 -- true: the 30th is there to take
```

### `camSimFeed`

`camSimFeed(in pCamera as Integer, in pPixels as Data, in pLayout as String) returns Boolean`

Gives a simulated camera a picture to show.

- pCamera: A simulated camera.
- pPixels: The picture's pixels, exactly the camera's own width by height. Empty to go back to the test picture.
- pLayout: How the pixels are laid out: "imageData" (an image's imageData), "rgb" or "rgba".

Returns: True if the picture was taken; false if the camera is real or the pixels are not the right length for its size.

The camera's next frame, and every one after it, shows the picture, as the settings and <camSetMirror>, <camSetFlip> and <camSetShrink> would show any other.

```
-- a stack that reads barcodes, tried with a photograph and no camera
put camOpenSimulator(the width of image "photo", the height of image "photo", 10, true) into sCamera
get camSimFeed(sCamera, the imageData of image "photo", "imageData")
```
