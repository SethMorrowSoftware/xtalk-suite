# Getting started with serialxt

serialxt talks to serial devices from xTalk script: an Arduino or another board on USB, a
USB-to-serial adapter, a Bluetooth serial device, a built-in COM port. This page goes from
a first port to a board that answers commands, and shows how to do all of it with nothing
plugged in.

## Install

Download the `serialxt` package, an `.lce` file, from the
[extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#serialxt), open **Tools >
Extension Manager**, click **+** and choose it. The native library ships inside it, one per
platform, and the engine loads the right one by itself.

To make the package yourself, open `src/serialxt.lcb` in **Tools > Extension Builder** and
press **Package**: the `.lce` it makes carries the libraries of `src/code/`, and the
Extension Manager installs it.

`put serialLibraryVersion()` in the message box is a good first line to try: it answers
something like `serialxt ABI 1; Windows`.

## Before you start

- **Nothing here waits for a device.** A read gives what has arrived so far, and a write
  queues the bytes and returns. So a stack reads from a **timer**
  (`send "readPort" to me in 100 milliseconds`), never from a loop that sits and waits.
- **A refusal is an answer.** A call that cannot do what you asked returns false, 0 or
  empty, and `serialLastError()` says why in a sentence. Nothing is thrown for a port that
  is missing, busy, closed or unplugged.
- **A port is a number.** `serialOpen` returns it and every other call takes it. 0 is never
  a port, so start with `local sPort = 0`: a call given a number that is no port does
  nothing, but one given an empty variable, where a number or a true or false belongs, is
  a script error. Look at such a value first (`if tSpeed is an integer`) rather than
  `try` the call: LiveCode Community 9 and OpenXTalk Lite give that error to the next
  extension call as well, a good one too.
- **`serialClose` is a command** (`serialClose sPort`). Everything else is a function, so
  call it with `get` or `put ... into`.
- **No device?** Use a simulated port: everything below works with `"sim:board"` in place
  of a real port's name. See "With nothing plugged in".
- **The engine's own serial ports** (`open driver`, `read from driver`) are untouched by
  serialxt and still work. Use one or the other on a port, not both at once.

## Find the port

```livecodescript
put serialPorts() into field "ports"
```

One name to a line: `COM3` on Windows, `/dev/cu.usbmodem14101` on macOS, `/dev/ttyACM0` or
`/dev/ttyUSB0` on Linux. A COM number or a device name can change when a board is moved to
another socket, so it is better to ask for the device by what it is:

```livecodescript
put line 1 of serialFindPorts("Arduino") into tName      -- by its description
put line 1 of serialFindPorts("2341:0043") into tName    -- by its USB numbers (an Uno)
put line 1 of serialFindPorts("usb") into tName          -- the first USB port of any kind
```

`serialPortInfo(tName)` returns what the system knows about one port, as an array:

```livecodescript
put serialPortInfo(tName) into tInfo
put tInfo["description"] && "by" && tInfo["manufacturer"] into field "what"
-- also: "product", "serialNumber", "vendorID", "productID", "transport", "location"
```

To keep a menu of ports up to date while boards come and go:

```livecodescript
on watchPorts
   if serialPortsChanged() then put serialPorts() into button "Port"
   send "watchPorts" to me in 1 second
end watchPorts
```

## Open it

```livecodescript
local sPort = 0

on openPort pName
   put serialOpen(pName, 9600) into sPort
   if sPort is 0 then
      answer serialLastError()
      exit openPort
   end if
   send "readPort" to me in 100 milliseconds
end openPort

on closeStack
   serialClose sPort
end closeStack
```

The speed must be the one the device uses (the number in an Arduino sketch's
`Serial.begin(9600)`). The port opens as 8 data bits, no parity and 1 stop bit, which is
what nearly every device wants.

**Opening a port restarts most Arduino boards.** It raises the DTR line, as every terminal
program does, and the board takes that as a reset. Give it a second or two before you
write to it, or better, wait for the first line it sends.

## Read lines

Most devices send text a line at a time. `serialReadLine` hands over one whole line, without
its ending, however the bytes were chunked on the way:

```livecodescript
on readPort
   repeat while serialLineCount(sPort) > 0
      handleLine serialReadLine(sPort)
   end repeat
   if serialIsOpen(sPort) then send "readPort" to me in 100 milliseconds
end readPort

on handleLine pLine
   put pLine & return after field "monitor"
end handleLine
```

A line counts once its ending has arrived. The start of a line that is still arriving is
left on the port until the rest comes, so `handleLine` never sees half a line.

A line ends with a line feed, and a carriage return before it is taken off too, so devices
that send CR and LF and devices that send LF alone both read clean. For anything else:

```livecodescript
get serialSetLineEnding(sPort, numToByte(13))   -- a carriage return alone
get serialSetLineEnding(sPort, ">")             -- a prompt
```

## Write

```livecodescript
get serialWriteText(sPort, "LED ON" & return)
```

Nothing is added to what you send, so end a command with what the device expects: usually
`return` (a line feed), sometimes a carriage return before it (`numToChar(13) & return`).
The text goes out in the background as UTF-8. `serialWritePending(sPort)` says how many
bytes have not gone yet, which at 9600 baud is about 960 a second. Closing a port still
sends what is waiting, for up to a second.

## An Arduino, start to finish

`examples/serialxt-board/serialxt-board.ino` is a sketch for an Uno, a Nano or a Mega. Open
it in the Arduino IDE and upload it, then close the IDE's own serial monitor, which would
keep the port to itself. The board now speaks a small language at 9600 baud:

| It sends | When |
|---|---|
| `READY serialxt board` | once, when it starts |
| `n=1 temp=21.5 light=300 led=0` | a reading, every second: a count, pin A1 as a temperature sensor, pin A0, and its lamp |

| You send | It answers |
|---|---|
| `PING` | `PONG` |
| `LED ON`, `LED OFF` | `OK LED ON`, `OK LED OFF`, and the lamp on the board follows |
| `LED?` | `LED ON` or `LED OFF` |
| `RATE 250` | `OK RATE 250`: a reading every 250 milliseconds (10 to 60000; `RATE 0` stops them). Below about 35 they come as fast as 9600 baud carries them, one behind the other |
| `ID`, `ECHO text`, `HELP` | its name, the text, the list of commands |
| anything else | `ERR unknown command:` and what you sent |

Nothing needs wiring: with nothing on its pins the two numbers wander, which is still
something to draw.

This stack finds the board, waits for it, shows its readings and switches its lamp:

```livecodescript
local sPort = 0
local sReady = false

on openStack
   local tName
   put line 1 of serialFindPorts("Arduino") into tName
   if tName is empty then put line 1 of serialFindPorts("usb") into tName
   if tName is empty then put "sim:board" into tName      -- no board: the simulated one
   put serialOpen(tName, 9600) into sPort
   if sPort is 0 then
      put serialLastError() into field "status"
      exit openStack
   end if
   put false into sReady
   put "Waiting for the board on" && tName into field "status"
   send "readPort" to me in 100 milliseconds
end openStack

on readPort
   local tLine, tWord
   repeat while serialLineCount(sPort) > 0
      put serialReadLine(sPort) into tLine
      put true into sReady                   -- any line at all: the board is there
      if tLine begins with "n=" then
         set the itemDelimiter to "="
         repeat for each word tWord in tLine
            if item 1 of tWord is "light" then set the thumbPosition of scrollbar "light" to item 2 of tWord
            if item 1 of tWord is "led" then set the hilite of button "Lamp" to (item 2 of tWord is 1)
         end repeat
      else
         put tLine into field "status"       -- READY, PONG, OK LED ON, an error
      end if
   end repeat
   checkEvents
   if serialIsOpen(sPort) then send "readPort" to me in 100 milliseconds
end readPort

-- from a button: setLamp true
on setLamp pOn
   if not sReady then exit setLamp
   if pOn then
      get serialWriteText(sPort, "LED ON" & return)
   else
      get serialWriteText(sPort, "LED OFF" & return)
   end if
end setLamp

on closeStack
   serialClose sPort
end closeStack
```

(`checkEvents` is in the next section. Scrollbar "light" is a progress bar whose end value
is 1023.)

The simulated board, `"sim:board"`, speaks the same language, which is why the stack can
fall back on it: write the stack on a train, plug the board in at home. The suite's demo,
`examples/serial-bench.livecodescript`, draws the same readings from either: with the
sketch on a board, click the board's port in the demo's list.

## Events: a line changed, a byte was damaged, the board is gone

A port keeps a queue of what happened to it. Read it from the same timer:

```livecodescript
on checkEvents
   local tEvent
   repeat while serialEventCount(sPort) > 0
      put serialNextEvent(sPort) into tEvent
      switch tEvent["kind"]
         case "lost"
            put "The board was unplugged." into field "status"
            serialClose sPort
            put 0 into sPort
            break
         case "framing"
         case "parity"
            put "Damaged bytes: is the speed right?" into field "status"
            break
         case "cts"
         case "dsr"
         case "dcd"
         case "ring"
            put tEvent["kind"] && "is now" && tEvent["on"] into field "status"
            break
      end switch
   end repeat
end checkEvents
```

- **"lost"** means the device is gone, for instance pulled out of its USB socket. The port
  then refuses everything; close it. When `serialPortsChanged()` next answers true the
  board may be back, perhaps under another name, and `serialFindPorts` finds it again.
- **"framing"** and **"parity"** nearly always mean the speed or the shape set here is not
  the device's.
- **"overrun"** means bytes were lost because they came faster than they were taken, and
  **"full"** that the port's own buffer filled because the stack was not reading. (macOS
  does not report "framing", "parity", "overrun" or "break", and Windows says only that one
  happened, so its "count" there is always 1.)
- **"sent"** means everything written has gone out. Write twice, and it may come twice: once
  for each, if the first had gone before you wrote the second.
- **"cts"**, **"dsr"**, **"dcd"** and **"ring"** mean that line changed. A port that has
  just been opened reports the lines that are already on.

`serialStatus(sPort)` has the totals since the port was opened: bytes read and written,
errors counted, and whether the device is still connected.

## Bytes, not text

For a device that speaks in bytes, read and write binary data:

```livecodescript
get serialWrite(sPort, numToByte(2) & numToByte(255) & numToByte(3))

put serialRead(sPort, 0) into tBytes          -- everything that has arrived
repeat with i = 1 to the number of bytes in tBytes
   put byteToNum(byte i of tBytes) & space after field "hex"
end repeat
```

A read gives what has arrived so far, which may be part of a message. For packets of a
fixed size, wait until they are whole:

```livecodescript
if serialAvailable(sPort) >= 8 then put serialRead(sPort, 8) into tPacket
```

For packets that end with a marker byte, make that byte the line ending and read "lines"
as data: `serialReadLineData(sPort)`.

## The signal lines

```livecodescript
get serialSetDTR(sPort, false)
wait 100 milliseconds
get serialSetDTR(sPort, true)        -- restarts most Arduino boards

put serialSignals(sPort) into tLines
set the hilite of button "CTS" to tLines["cts"]   -- also "dsr", "dcd", "ring", "dtr", "rts", "break"
```

DTR and RTS are this end's, and both are on from the moment a port opens. CTS, DSR, DCD and
RING belong to the device; many USB devices have no real lines and leave all four off.
`serialSendBreak(sPort, 250)` sends a break, which some instruments read as "attention".

A break takes its turn among the bytes: it begins when what you wrote before it has gone
out, and what you write after it waits for its end. So a frame that begins with a break, as
those for DMX lights do, is written in one go, and the next one right behind it:

```livecodescript
get serialSendBreak(sPort, 1)
get serialWrite(sPort, numToByte(0) & tLevels)   -- one byte for each channel
```

## Speed, shape and flow control

```livecodescript
get serialSetBaud(sPort, 115200)
get serialSetFormat(sPort, 7, "even", 1)       -- 7E1, for older instruments and scales
get serialSetFlowControl(sPort, "hardware")    -- RTS and CTS; needs a cable that has them
```

Any speed the device's driver takes can be asked for, not only the usual ones: 250000 for
DMX, 31250 for MIDI, 74880 for an ESP8266's boot messages. A port opens with no flow
control, which is right for an Arduino. `serialSettings(sPort)` reads it all back.

## With nothing plugged in

A name that begins `sim:` opens a simulated port: no device, the same calls, the same
refusals, on every system.

| Name | What it is |
|---|---|
| `sim:loopback` | A loopback plug: what you write comes back. |
| `sim:board` | A small board at 9600 baud, speaking the language of the sketch above. A second after it opens it says `READY serialxt simulated board`, then sends a reading every second: `n=1 temp=18.5 light=341 led=0` is its first. |
| `sim:link-a`, `sim:link-b` | The two ends of one cable, so a stack can talk to itself, or to another stack in the same program. |

Add a colon and a name of your own to have more than one of a kind: `sim:board:two`.

Bytes cross a simulated port at the speed it is set to, so a line arrives in pieces as it
does from a device. A port opened at the wrong speed reads rubbish and reports framing
errors, as a real one does, and what it sends the board does not hear.

### Testing a stack

A simulated port keeps time with the real clock until you step it. After the first
`serialSimStep` its clock moves only when told, so a test gets the same bytes at the same
moments on every run, however fast the machine is:

```livecodescript
put serialOpen("sim:board", 9600) into tPort
get serialSimStep(tPort, 1100)                    -- 1.1 seconds pass
put serialReadLine(tPort)                         -- READY serialxt simulated board
get serialWriteText(tPort, "PING" & return)
get serialSimStep(tPort, 50)
put serialReadLine(tPort)                         -- PONG
```

`serialSimInject` plays the outside world, for the parts of a stack that are hard to try
with a real device:

```livecodescript
get serialSimInject(tPort, "unplug")              -- as pulling the USB plug does
checkEvents                                       -- the stack's own handler now meets "lost"
-- also: "framing", "parity", "overrun", "break", "ring on", "ring off"
```

The demo is built this way: it steps the simulated board from its own timer and draws what
arrives.

## What goes wrong with real devices

No serial device has been opened by serialxt on the project's own machines yet (the README
says what has run: on Linux, the kernel's own drivers with devices that are emulated). This
list is the library's own refusals, which the tests do reach, and what these systems are
known to do; it has not been checked at a bench.

- **"this user may not open /dev/ttyACM0"** (Linux): add your user to the group that owns
  the device, `dialout` on Debian, Ubuntu and Raspberry Pi OS or `uucp` on Arch, then log
  out and in again. (A board that was plugged in a moment ago belongs to nobody but root
  until the system has given it to that group. `serialOpen` waits for that, up to a second,
  before it says this.)
- **"COM3 is in use by another program"**: something else has the port, often the Arduino
  IDE's own serial monitor, or an upload in progress. Close it there. On Linux a newly
  plugged board may be held for a few seconds by the system's modem service; try again.
- **"... is already open here"**: this program has it. While you are writing a stack, an
  earlier run may have left a port open: `get serialCloseAll()` frees them.
- **Nothing arrives after opening**: the board restarted when the port opened and is still
  starting. Wait for its first line. If it never comes, check the speed.
- **Rubbish arrives**, and "framing" events with it: the speed here is not the device's.
  (Boards whose USB is built into the chip, such as a Leonardo, a Micro or a Pico, ignore
  the speed altogether, and do not restart when the port opens.)
- **The device does not answer a command**: it is waiting for a line ending you did not
  send. Try `return`, then `numToChar(13) & return`.
- **Lines never come though bytes do** (`serialAvailable` grows, `serialLineCount` stays
  0): the device ends its lines with something else. See `serialSetLineEnding`.
- **A write never finishes with hardware flow control on**: the cable has no CTS wire, or
  the device does not raise it. Use "none".
- **An adapter and a device joined by single wires say nothing to each other**: each one's TX
  goes to the other one's RX, and their grounds are joined as well.
- **Which of them is at fault?** Take the device off the adapter and join the adapter's own
  TX and RX pins with one wire. What you write then comes back to you. If it does, the
  adapter, its driver and your stack are well, and the trouble is the device, its wiring or
  its speed.
- **The device was unplugged**: a "lost" event arrives once and the port refuses everything
  after it. Close the port; open it again when the device is back.
- **A Bluetooth port is a connection**, and when it is made depends on the system. Windows
  and macOS make it first, so `serialOpen` takes seconds to return. On Linux `serialOpen`
  returns at once and the connection is made behind it: what you write meanwhile is sent
  once it is there, most devices then turn their lines on (a "dsr" event), and a device that
  does not answer gives a "lost" event after some seconds.
- **A Bluetooth port refuses, or is lost at once, just after it was closed**: the old
  connection is still ending. Wait a second and open it again. On Linux `serialOpen` does
  that for you: opened within a second of closing it, a Bluetooth port waits for what is
  left of the second.
- **A Bluetooth board has two ports on Windows**, and one of them never answers. The one to
  open has the board's name in its description, so `serialFindPorts("HC-05")` finds it. The
  other is described as "Bluetooth (incoming)": it waits for devices that call this PC.
- **On macOS** every port has two names. Use the ones `serialPorts()` lists, which begin
  `/dev/cu.`; the `/dev/tty.` twins are for programs that wait to be called by a modem.

## Limits

| What | Limit |
|---|---|
| Ports open at once | 64 |
| Speed | 50 to 20,000,000 baud |
| Data bits, stop bits | 5 to 8; 1 or 2 |
| Bytes kept waiting, each way | 1,048,576 by default; 64 to 67,108,864 with `serialSetBufferSize` |
| Events kept unread | 4096 (the oldest are dropped past that, and counted) |
| A line ending | 1 to 16 bytes |
| A timed break | 1 to 10,000 milliseconds |
| Breaks waiting for their turn | 64 |
| One step of a simulated port's clock | up to 3,600,000 milliseconds (an hour) |

[api-reference.md](api-reference.md) has every handler.
