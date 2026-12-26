# serialxt API reference

The 41 public handlers, from the doc blocks in `src/serialxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions (nothing throws,
reading and events on a timer), the limits, and worked examples from a first port to an Arduino.

## The library

### `serialABIVersion`

`serialABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `serialLibraryVersion`

`serialLibraryVersion() returns String`

Returns the version of the native library and the system it was built for.

Returns: Text such as "serialxt ABI 1; Windows".

A good first call. It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put serialLibraryVersion() into field "status"
```

### `serialLastError`

`serialLastError() returns String`

Returns why the last call was refused.

Returns: A sentence, or empty if the last call was not refused.

Every call clears this first, so it always describes the most recent call. A typical sentence is "COM3 is in use by another program (or this user may not open it)".

```
put serialOpen("COM3", 9600) into sPort
if sPort is 0 then answer serialLastError()
```

## The ports the machine has

### `serialPorts`

`serialPorts() returns String`

Returns the names of the serial ports this machine has now.

Returns: The names, one to a line; empty if there are none.

On Windows the names are COM3, COM4 and so on. On macOS they look like /dev/cu.usbmodem14101, and on Linux like /dev/ttyUSB0 or /dev/ttyACM0. Give a name as it is listed to `serialOpen`.

The list is read from the system each time, so a board plugged in a moment ago is on it. `serialPortInfo` says what each port is, and `serialPortsChanged` says cheaply whether the list is worth reading again.

The simulated ports are not on this list; `serialSimulatedPorts` names them.

```
put serialPorts() into button "Port"
```

### `serialPortInfo`

`serialPortInfo(in pName as String) returns Array`

Returns what is known about one serial port.

- pName: The port's name, as `serialPorts` lists it.

Returns: An array with the keys "name", "description", "manufacturer", "product", "serialNumber", "vendorID", "productID", "transport" and "location"; an empty array if there is no such port.

What the system does not know is empty. "vendorID" and "productID" are the four hex digits of a USB device, such as 2341 and 0043 for an Arduino Uno. "transport" is "usb", "bluetooth", "native" for a port built into the machine, "virtual" for one made by software, or "simulated". "location" says where on the machine it is plugged in.

The serial number is the one to remember a particular board by, since the name of its port can change when it is plugged in somewhere else.

The answer is how things are now: once a board is pulled out, its port is an empty array.

The "location" of a Bluetooth port is the address of the device at the other end, such as 98:D3:31:F5:1A:2B. Windows gives such a device two ports, and only one of them reaches it: that one has the address, and the device's name in "product" and "description". The other is described as "Bluetooth (incoming)" and has no address. On Linux a Bluetooth port is listed once it has been set up with rfcomm, connected or not. On macOS the name of the port is made from the device's name.

```
repeat for each line tName in serialPorts()
   put serialPortInfo(tName) into tInfo
   put tName && tInfo["description"] & return after field "ports"
end repeat
```

### `serialPortsChanged`

`serialPortsChanged() returns Boolean`

Returns whether the machine's serial ports have changed since they were last listed.

Returns: True if a port has come or gone since the last `serialPorts` or `serialFindPorts`.

This is cheap, and meant to be asked from a timer, so that a menu of ports follows a board being plugged in or pulled out. It is true before the first listing. Asking about one port with `serialPortInfo` does not count as a listing, and hides no change from it.

```
on watchPorts
   if serialPortsChanged() then put serialPorts() into button "Port"
   send "watchPorts" to me in 1 second
end watchPorts
```

### `serialFindPorts`

`serialFindPorts(in pText as String) returns String`

Returns the names of the serial ports that have some text in what is known about them.

- pText: What to look for, in any case. Empty finds every port.

Returns: The names of the ports that match, one to a line.

The text is looked for in a port's name, description, manufacturer, product, serial number, transport and location. A USB device is also found by its two numbers with a colon between them, such as "2341:0043", or by the first alone, "2341:".

```
put line 1 of serialFindPorts("Arduino") into tName
if tName is empty then put line 1 of serialFindPorts("2341:0043") into tName
```

### `serialSimulatedPorts`

`serialSimulatedPorts() returns String`

Returns the names of the simulated ports.

Returns: The names, one to a line.

A simulated port needs no device and behaves the same on every system, so a stack can be written, tried and shown with nothing plugged in.

"sim:loopback" sends back everything written to it. "sim:board" is a small board at 9600 baud. A second after it is opened it says "READY serialxt simulated board", and then once a second it sends a reading such as "n=1 temp=18.5 light=341 led=0". It answers the commands PING, ID, LED ON, LED OFF, LED?, RATE followed by milliseconds, ECHO followed by text, and HELP, each ended by a line feed. Asked for readings faster than 9600 baud carries them, it sends them one behind the other and leaves none out, as a real board does. "sim:link-a" and "sim:link-b" are the two ends of one cable, so a stack can talk to itself or to another stack in the same program.

Bytes arrive at the speed the port is set to, and a port set to the wrong speed or shape reads rubbish and reports errors, as a real one does. What such a port sends, the board does not hear: it answers nothing, and the next line sent at its own speed is heard whole. Add a colon and a name of your own, as in "sim:board:two", to have more than one of a kind.

```
put serialPorts() & return & serialSimulatedPorts() into button "Port"
```

## Opening and closing

### `serialOpen`

`serialOpen(in pName as String, in pBaud as Integer) returns Integer`

Opens a serial port.

- pName: The port's name, as `serialPorts` or `serialSimulatedPorts` lists it.
- pBaud: The speed in bits per second, such as 9600 or 115200.

Returns: A port to give to the other handlers, or 0 if it could not be opened (`serialLastError` says why).

The port opens with 8 data bits, no parity, 1 stop bit and no flow control, which is what nearly every device wants; `serialSetFormat` and `serialSetFlowControl` change that. The speed must be the one the device uses.

Both DTR and RTS are turned on, as a terminal program does. On most Arduino boards that restarts the sketch, so wait a second or two for the board before you write to it.

The port belongs to this program until it is closed with `serialClose`, and another program cannot open it meanwhile. Up to 64 ports may be open at once. On Windows a name may be given as COM3, com3 or COM3 with a colon.

Opening does not wait for the device to say something. Read from a timer with `serialReadLine` or `serialRead`.

On Linux a port that was plugged in a moment ago still belongs to root: the system gives it to the group that may use it shortly after. This waits for that, up to a second, so a stack can open a board as soon as `serialPortsChanged` says that something came.

A Bluetooth port is a connection. Windows and macOS make it before this returns, which takes seconds. Linux makes it behind the open port, so what is written meanwhile is sent once it is made, and a device that does not answer gives a "lost" event (`serialNextEvent`) some seconds later. A Bluetooth port needs a second between closing and opening it again: on Linux this waits for what is left of it.

```
put serialOpen("COM3", 115200) into sPort
if sPort is 0 then
   answer serialLastError()
   exit to top
end if
```

### `serialClose`

`serialClose(in pPort as Integer)`

Closes a serial port.

- pPort: A port from `serialOpen`.

What was written and has not gone out yet is still sent, for up to a second. (On Linux a USB adapter also sends what its driver has by then, which takes half a second at most, or longer below 4800 baud.) What had arrived and was not read is thrown away. Closing a port twice, or one that was never opened, does nothing.

```
on closeStack
   serialClose sPort
end closeStack
```

### `serialCloseAll`

`serialCloseAll() returns Integer`

Closes every serial port this program has open.

Returns: How many ports were closed.

Useful in a stack's shutdown handler, and while writing a stack, to free ports that an earlier run left open.

### `serialIsOpen`

`serialIsOpen(in pPort as Integer) returns Boolean`

Returns whether a port is open.

- pPort: A port from `serialOpen`.

Returns: True if it is open. It stays true when the device is pulled out, until the port is closed; `serialStatus` says whether the device is still there.

### `serialOpenCount`

`serialOpenCount() returns Integer`

Returns how many serial ports this program has open.

Returns: The number of open ports.

### `serialOpenPorts`

`serialOpenPorts() returns String`

Returns the serial ports this program has open.

Returns: One line for each open port, holding the port, a comma and its name.

```
repeat for each line tLine in serialOpenPorts()
   put item 1 of tLine into tPort
   put item 2 to -1 of tLine into tName
end repeat
```

## Settings

### `serialSetBaud`

`serialSetBaud(in pPort as Integer, in pBaud as Integer) returns Boolean`

Changes the speed of an open port.

- pPort: A port from `serialOpen`.
- pBaud: The speed in bits per second, 50 to 20000000.

Returns: True if the port took the speed. If it is refused the port keeps the speed it had.

Any speed the device's driver takes may be asked for, not only the usual 9600, 19200, 115200 and so on. DTR and RTS stay as they are, so changing the speed does not restart a board.

### `serialSetFormat`

`serialSetFormat(in pPort as Integer, in pDataBits as Integer, in pParity as String, in pStopBits as Integer) returns Boolean`

Changes the shape of each byte on the wire.

- pPort: A port from `serialOpen`.
- pDataBits: The data bits in a byte, 5 to 8.
- pParity: "none", "odd", "even", "mark" or "space".
- pStopBits: 1 or 2.

Returns: True if the port took them. If they are refused the port keeps what it had.

A port opens as 8, "none", 1, often written 8N1. Older instruments and some scales want 7 data bits with even parity, 7E1. With 5 data bits, 2 stop bits means one and a half, which is all the hardware does. Not every device takes every shape, and macOS takes neither "mark" nor "space".

```
get serialSetFormat(sPort, 7, "even", 1)
```

### `serialSetFlowControl`

`serialSetFlowControl(in pPort as Integer, in pKind as String) returns Boolean`

Turns flow control on or off.

- pPort: A port from `serialOpen`.
- pKind: "none", "hardware" or "software".

Returns: True if the port took it.

Flow control lets the end that is receiving ask the other to stop for a moment, so that nothing is lost when it cannot keep up. "hardware" uses the RTS and CTS lines and needs a cable that has them. "software" uses the bytes XON and XOFF (17 and 19), so it suits text and not binary data. Both ends must agree. A port opens with "none", which is right for an Arduino.

With "hardware" on, RTS belongs to the port and `serialSetRTS` is refused. Turning it off hands RTS back, turned on.

### `serialSettings`

`serialSettings(in pPort as Integer) returns Array`

Returns how an open port is set.

- pPort: A port from `serialOpen`.

Returns: An array with the keys "name", "baud", "dataBits", "parity", "stopBits", "flowControl", "simulated", "receiveBuffer" and "sendBuffer"; an empty array if the port is not open.

"parity" and "flowControl" are the same words that `serialSetFormat` and `serialSetFlowControl` take. "simulated" is true for a simulated port. The two buffer sizes are in bytes, as set by `serialSetBufferSize`.

```
put serialSettings(sPort) into tSet
put tSet["name"] && "at" && tSet["baud"] into field "status"
```

### `serialSetBufferSize`

`serialSetBufferSize(in pPort as Integer, in pReceiveBytes as Integer, in pSendBytes as Integer) returns Boolean`

Changes how many bytes a port keeps waiting.

- pPort: A port from `serialOpen`.
- pReceiveBytes: How many bytes that have arrived it keeps until they are read, 64 to 67108864.
- pSendBytes: How many bytes that were written it keeps until they are sent, 64 to 67108864.

Returns: True if the sizes were taken. A size smaller than what is waiting now is refused.

Both start at 1048576, one megabyte, which is more than most uses ever fill. When the receive buffer is full the port stops taking bytes from the system and says so with a "full" event; nothing is lost until the system's own buffer overflows too, which is reported as an "overrun". A write that does not fit in the send buffer is refused whole.

## Reading

### `serialAvailable`

`serialAvailable(in pPort as Integer) returns Integer`

Returns how many bytes have arrived and wait to be read.

- pPort: A port from `serialOpen`.

Returns: The number of bytes waiting; 0 if the port is not open.

### `serialRead`

`serialRead(in pPort as Integer, in pMaxBytes as Integer) returns Data`

Reads bytes that have arrived, as binary data.

- pPort: A port from `serialOpen`.
- pMaxBytes: The most bytes to take. 0 takes everything that has arrived.

Returns: The bytes, as binary data; empty if nothing has arrived.

This never waits. It gives what has arrived so far, which may be part of a message, and takes it off the port. To read a fixed number of bytes, wait until `serialAvailable` says they are all there. For text that comes in lines, `serialReadLine` is easier.

```
put serialRead(sPort, 0) into tBytes
repeat with i = 1 to the number of bytes in tBytes
   put byteToNum(byte i of tBytes) & space after field "hex"
end repeat
```

### `serialReadText`

`serialReadText(in pPort as Integer) returns String`

Reads everything that has arrived, as text.

- pPort: A port from `serialOpen`.

Returns: The text; empty if nothing has arrived.

The bytes are read as UTF-8, which is also right for plain ASCII. Bytes that are not UTF-8 are read as ISO 8859-1 (Latin 1), so nothing is ever dropped. A character whose last bytes have not arrived yet is left for a later call, however often you ask; if a quarter of a second passes with nothing after it, it is read as it is. This never waits. Line endings are left as the device sent them; `serialReadLine` takes them off.

```
put serialReadText(sPort) after field "terminal"
```

### `serialSetLineEnding`

`serialSetLineEnding(in pPort as Integer, in pEnding as Data) returns Boolean`

Sets what ends a line on a port.

- pPort: A port from `serialOpen`.
- pEnding: The bytes that end a line, 1 to 16 of them.

Returns: True if it was set.

A port starts with a line feed, which script calls return. While the ending is a line feed alone, a carriage return just before it is taken off the line as well, so the lines of a device that sends CR and LF and of one that sends LF alone both read clean. Set another ending for a device that ends its lines with a carriage return alone, a semicolon, or a prompt such as an angle bracket.

```
get serialSetLineEnding(sPort, numToByte(13))  -- lines that end with a carriage return alone
```

### `serialLineCount`

`serialLineCount(in pPort as Integer) returns Integer`

Returns how many whole lines have arrived and wait to be read.

- pPort: A port from `serialOpen`.

Returns: The number of whole lines waiting; 0 if the port is not open.

A line counts once the bytes that end it have arrived (see `serialSetLineEnding`). The start of a line that is still arriving is not counted, and `serialReadLine` leaves it alone.

```
on readPort
   repeat while serialLineCount(sPort) > 0
      handleLine serialReadLine(sPort)
   end repeat
   send "readPort" to me in 100 milliseconds
end readPort
```

### `serialReadLine`

`serialReadLine(in pPort as Integer) returns String`

Reads the next whole line that has arrived, as text.

- pPort: A port from `serialOpen`.

Returns: The line, without what ends it; empty if no whole line has arrived yet.

A device may send an empty line, so ask `serialLineCount` to tell an empty line from no line. The text is read as `serialReadText` reads it. This never waits; the start of a line that is still arriving stays on the port until the rest of it comes.

```
if serialLineCount(sPort) > 0 then put serialReadLine(sPort) into field "reading"
```

### `serialReadLineData`

`serialReadLineData(in pPort as Integer) returns Data`

Reads the next whole line that has arrived, as binary data.

- pPort: A port from `serialOpen`.

Returns: The bytes of the line, without what ends it; empty if no whole line has arrived yet.

The same as `serialReadLine`, for lines that are not text or are in an encoding of their own, which you can then decode with textDecode.

### `serialDiscard`

`serialDiscard(in pPort as Integer, in pWhich as String) returns Boolean`

Throws away bytes that are waiting on a port.

- pPort: A port from `serialOpen`.
- pWhich: "input" for what has arrived and was not read, "output" for what was written and has not been sent, or "both".

Returns: True if it was done.

What the system itself still holds is thrown away too, and so are breaks that have not begun (`serialSendBreak`). One part goes out all the same: what an adapter's chip has already, and on Linux what the driver of a USB adapter has, which cannot be taken back. That is half a second's worth at most, or 256 bytes at a speed below 4800 baud.

```
get serialDiscard(sPort, "input")  -- forget the board's start-up chatter
```

## Writing

### `serialWrite`

`serialWrite(in pPort as Integer, in pBytes as Data) returns Boolean`

Sends bytes to a port.

- pPort: A port from `serialOpen`.
- pBytes: The bytes to send, as binary data.

Returns: True if all of them were queued to be sent; false if none were (`serialLastError` says why).

The bytes go out in the background, in the order they were written, and this returns at once. `serialWritePending` says how many have not gone yet, and a "sent" event arrives when the last one has. A write is taken whole or not at all.

Text given here is sent as the system's own one-byte characters. Use `serialWriteText` for text, which sends it as UTF-8.

```
get serialWrite(sPort, numToByte(2) & numToByte(255) & numToByte(3))
```

### `serialWriteText`

`serialWriteText(in pPort as Integer, in pText as String) returns Boolean`

Sends text to a port.

- pPort: A port from `serialOpen`.
- pText: The text to send.

Returns: True if all of it was queued to be sent; false if none was (`serialLastError` says why).

The text is sent as UTF-8, which for plain ASCII is one byte for each character. Nothing is added, so end a command with what the device expects, which is usually return (a line feed) and sometimes a carriage return before it, numToChar(13). The text goes out in the background, as with `serialWrite`.

```
get serialWriteText(sPort, "LED ON" & return)
```

### `serialWritePending`

`serialWritePending(in pPort as Integer) returns Integer`

Returns how many written bytes have not been sent yet.

- pPort: A port from `serialOpen`.

Returns: The number of bytes still to go; 0 when everything has been sent.

At 9600 baud a port sends about 960 bytes a second, so a long write takes a while. A "sent" event (see `serialNextEvent`) says when this reaches 0.

## The signal lines

### `serialSetDTR`

`serialSetDTR(in pPort as Integer, in pOn as Boolean) returns Boolean`

Turns the DTR line on or off.

- pPort: A port from `serialOpen`.
- pOn: True for on, false for off.

Returns: True if the line was set.

DTR is on from the moment a port is opened. Many boards use it as a reset: turning it off and on again restarts the sketch.

```
get serialSetDTR(sPort, false)
wait 100 milliseconds
get serialSetDTR(sPort, true)   -- restarts most Arduino boards
```

### `serialSetRTS`

`serialSetRTS(in pPort as Integer, in pOn as Boolean) returns Boolean`

Turns the RTS line on or off.

- pPort: A port from `serialOpen`.
- pOn: True for on, false for off.

Returns: True if the line was set. It is refused while hardware flow control is on, because the port runs RTS itself then.

RTS is on from the moment a port is opened. Some adapters for RS-485 use it to switch between sending and listening, and some boards use it together with DTR to enter their boot loader.

### `serialSetBreak`

`serialSetBreak(in pPort as Integer, in pOn as Boolean) returns Boolean`

Starts or ends a break on a port.

- pPort: A port from `serialOpen`.
- pOn: True to start a break, false to end it.

Returns: True if it was done, or will be when its turn comes; false if the device sends no breaks.

A break holds the sending wire in its zero state for longer than any byte takes, which some devices read as "attention" or "start again". It takes its turn: it begins when what was written before it has been sent, and what is written after it waits until it has ended. Ending one takes back those that have not begun. `serialSendBreak` sends one that ends by itself.

### `serialSendBreak`

`serialSendBreak(in pPort as Integer, in pMilliseconds as Integer) returns Boolean`

Sends a break of a given length.

- pPort: A port from `serialOpen`.
- pMilliseconds: How long the break lasts, 1 to 10000.

Returns: True if the break will be sent; false if the device sends no breaks.

This returns at once, and the break takes its turn: it begins when what was written before it has been sent, and what is written after it waits until it has ended and the wire has rested for the time of one byte. So a frame, a break and the next frame can be given in one go. The "break" key of `serialSignals` is true until it is over. For a break that does not wait for what was written, throw that away first (`serialDiscard`). At most 64 can wait for their turn on one port.

```
get serialWrite(sPort, tFrame)
get serialSendBreak(sPort, 5)
get serialWrite(sPort, tNextFrame)   -- goes out after the break
```

### `serialSignals`

`serialSignals(in pPort as Integer) returns Array`

Returns the state of a port's signal lines.

- pPort: A port from `serialOpen`.

Returns: An array with the keys "cts", "dsr", "dcd", "ring", "dtr", "rts" and "break", each true or false; an empty array if the port is not open.

CTS, DSR, DCD and RING are set by the device at the other end. DTR, RTS and the break are what this end has set with `serialSetDTR`, `serialSetRTS` and `serialSetBreak`; the break is true from then until it is over, also while it waits for its turn. Many USB devices have no real lines and leave the four that come in off. A change of one of those four is also reported as an event by `serialNextEvent`.

```
put serialSignals(sPort) into tLines
set the hilite of button "CTS" to tLines["cts"]
```

## Events and counts

### `serialEventCount`

`serialEventCount(in pPort as Integer) returns Integer`

Returns how many events are waiting on a port.

- pPort: A port from `serialOpen`.

Returns: The number of events not yet read with `serialNextEvent`.

### `serialNextEvent`

`serialNextEvent(in pPort as Integer) returns Array`

Returns the oldest event that is waiting on a port, and removes it.

- pPort: A port from `serialOpen`.

Returns: An array with the keys "kind", "on", "count" and "time"; an empty array when no event is waiting.

"kind" says what happened.

"cts", "dsr", "dcd" and "ring" mean that line changed; "on" is true if it is now on.

"break", "framing" and "parity" mean the port heard a break, or bytes that were damaged on the wire; "count" says how many. Framing and parity errors nearly always mean the speed or the shape set here is not the device's. "overrun" means bytes were lost because they came faster than they were taken; "count" says how many.

These four are the system's to notice. macOS does not count them, so there none of them is reported. Windows says that one happened and not how often, so there "count" is 1 for each report, however many bytes were hit.

"full" means the port's receive buffer filled and it has stopped taking bytes until some are read. "sent" means everything written has gone out. "lost" means the device is gone, for instance pulled out of its USB socket; the port then refuses everything until it is closed.

"time" is when it happened, in seconds since the start of 1970 with fractions, so the time between two events is one subtracted from the other. (Once `serialSimStep` has been called on a simulated port, its events are timed by its own clock, which started at 0 when it was opened.)

Events wait until they are read, up to 4096 of them (`serialEventsDropped` counts any beyond that). A port that has just been opened reports the lines that are already on.

```
on checkPort
   repeat while serialEventCount(sPort) > 0
      put serialNextEvent(sPort) into tEvent
      if tEvent["kind"] is "lost" then
         answer "The board was unplugged."
         serialClose sPort
         exit checkPort
      end if
   end repeat
   send "checkPort" to me in 200 milliseconds
end checkPort
```

### `serialEventsDropped`

`serialEventsDropped(in pPort as Integer) returns Number`

Returns how many events were lost because too many waited unread.

- pPort: A port from `serialOpen`.

Returns: The number of events dropped since the port was opened; 0 normally.

A port keeps up to 4096 events. When more than that wait, the oldest are dropped to make room, and counted here.

### `serialStatus`

`serialStatus(in pPort as Integer) returns Array`

Returns the counts a port has kept since it was opened.

- pPort: A port from `serialOpen`.

Returns: An array with the keys "connected", "bytesRead", "bytesWritten", "framingErrors", "parityErrors", "bytesLost", "breaks", "full" and "lostReason"; an empty array if the port is not open.

"connected" is false once the device is gone, and "lostReason" then says why in a few words. "bytesRead" and "bytesWritten" count what has arrived and what has been sent. "bytesLost" counts bytes lost to overruns. "full" is true while the receive buffer is full and the port has stopped taking bytes in.

The errors, breaks and lost bytes of a real port are counted by the system. On Windows each report of one adds 1, however many bytes were hit, and on macOS they stay at 0 (see `serialNextEvent`).

```
put serialStatus(sPort) into tStatus
if not tStatus["connected"] then answer "Gone:" && tStatus["lostReason"]
```

## The simulated ports' outside world

### `serialSimStep`

`serialSimStep(in pPort as Integer, in pMilliseconds as Number) returns Boolean`

Moves a simulated port's clock forward.

- pPort: A simulated port from `serialOpen`.
- pMilliseconds: How far to move its clock, 0 to 3600000.

Returns: True if the clock was moved; false for a real port.

A simulated port normally keeps time with the real clock. The first call of this stops that, and from then on the port's time moves only when it is stepped, which makes a test exact: it gets the same bytes at the same moments every run, however fast the machine is. The two ends of a simulated cable share one clock.

```
put serialOpen("sim:board", 9600) into tPort
get serialSimStep(tPort, 1100)
put serialReadLine(tPort)   -- READY serialxt simulated board
```

### `serialSimInject`

`serialSimInject(in pPort as Integer, in pWhat as String) returns Boolean`

Makes something happen to a simulated port, as the outside world would.

- pPort: A simulated port from `serialOpen`.
- pWhat: "framing", "parity", "overrun", "break", "ring on", "ring off" or "unplug".

Returns: True if it was done; false for a real port.

This is for trying the parts of a stack that are hard to try with a real device. "framing", "parity", "overrun" and "break" report one such error. "ring on" and "ring off" move the RING line. "unplug" takes the device away, as pulling out a USB plug does.

```
get serialSimInject(tPort, "unplug")
put serialNextEvent(tPort) into tEvent   -- its kind is "lost"
```
