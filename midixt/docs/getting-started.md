# Getting started with midixt

midixt sends and receives MIDI from OpenXTalk (OXT), and from LiveCode 9.6.3 or later: the
messages keyboards, pad controllers, synthesizers, lighting desks and music software use to
talk to each other. It is RtMidi (Gary P. Scavone's C++ library) behind a small C shim and
an LCB binding, and it uses each system's own MIDI service: ALSA on Linux, CoreMIDI on
macOS, Windows MM on Windows. No driver or other program is needed.

- [1. Install](#1-install)
- [2. Check that it loaded](#2-check-that-it-loaded)
- [3. Receive: let the helper call you](#3-receive-let-the-helper-call-you)
- [4. Receive by hand](#4-receive-by-hand)
- [5. Send](#5-send)
- [6. No hardware: virtual ports and loopback drivers](#6-no-hardware-virtual-ports-and-loopback-drivers)
- [7. The self-test](#7-the-self-test)
- [8. On the web](#8-on-the-web)
- [Troubleshooting](#troubleshooting)

## 1. Install

Download the `midixt` package, an `.lce` file, from the
[extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#midixt), open **Tools >
Extension Manager**, click **+** and choose it. The native library ships inside it, one per
platform, and the engine loads the right one for the machine by itself: no `/usr/lib`, no
`sudo`, no renaming.

To make the package yourself, open `src/midi.lcb` in **Tools > Extension Builder** and press
**Package**: the `.lce` it makes carries the libraries of
`src/code/<arch>-<platform>/midixt.{so,dll,dylib}`, and the Extension Manager installs it.
While developing, **Test** in the Extension Builder loads the `.lcb` in place, with the
`code/` folder beside it. The library is opened at the first call of a `midi...` handler,
not when the extension loads.

On Linux the library uses the system's ALSA library (`libasound.so.2`), which every desktop
Linux has; it is not bundled.

## 2. Check that it loaded

In the Message Box:

```livecodescript
put midiVersion()      -- 2: the extension and its library are loaded, and they match
put midiInputPorts()   -- the inputs this machine has (possibly none)
```

A "handler not found" error means the extension is not loaded. "unable to load foreign
library" on the first call means it loaded without its library: install the packaged `.lce`,
or Test with the `code/` folder beside the `.lcb`. An error naming the ABI means the library
and the extension come from different releases.

## 3. Receive: let the helper call you

MIDI that arrives is never pushed into your script: nothing may call script from the MIDI
service's thread (the suite's rule 1). RtMidi queues every message with its timing, and you
collect the queue with `midiPoll`. `examples/midi-helpers.livecodescript` runs that poll for
you on a timer and sends one message per event. Paste it into your stack's script (or a
library stack you `start using`), then:

```livecodescript
local sIn

on openCard
   put midiOpenInput(0) into sIn             -- the first input midiInputPorts lists
   if sIn is 0 then
      answer "No MIDI input:" && midiLastError()
      exit openCard
   end if
   scMidiStartListening sIn                    -- polls every 3 ms
end openCard

on scNoteOn pChannel, pNote, pVelocity
   put "note" && pNote && "velocity" && pVelocity && "channel" && pChannel & return after field "Log"
end scNoteOn

on scMidiCC pChannel, pController, pValue
   if pController is 7 then set the thumbPosition of scrollbar "Volume" to pValue
end scMidiCC

on closeCard
   scMidiStopListening sIn
   midiClose sIn
end closeCard
```

The messages are `scNoteOn`, `scNoteOff` (a note-on of velocity 0 arrives as one, as MIDI
means it), `scMidiCC`, `scProgramChange`, `scPitchBend` (0 to 16383, 8192 is no bend) and
`scMidiOther` for everything else, with the whole event array as its third parameter. They
go to the object that called `scMidiStartListening`, and up its message path, or to the
object whose long id you give as the third parameter.

- Each input has its own listener: listen to several, each with its own target.
- `scMidiStopListening pHandle` stops one; `scMidiStopListening` alone stops them all.
  Messages that arrive meanwhile wait in the queue for the next start.
- `scMidiIsListening(pHandle)` says whether an input is being listened to. It turns false
  by itself when the port is closed, and when one of your handlers throws an error: the
  error is reported as usual, and listening stops until you start it again.
- A handle of 0 (an open that failed) starts nothing; `the result` says why.

The poll interval (the second parameter, 3 ms when empty) only sets the delay. Messages and
their timing wait in the queue between polls, so a slower timer loses nothing.

## 4. Receive by hand

The helper is a convenience; `midiPoll` is the whole mechanism. One call returns every
message waiting (at most 256: call again at once when you get 256), oldest first, each an
array:

| Key | What |
|---|---|
| `kind` | `noteOn`, `noteOff`, `controlChange`, `programChange`, `pitchBend`, `channelPressure`, `polyAftertouch`, `sysex`, `system` or `other` |
| `channel` | 1 to 16 (0 for `sysex` and `system`) |
| `data1`, `data2` | the data bytes: note and velocity, controller and value, ... |
| `value14` | pitch bends only: 0 to 16383 |
| `bytes` | the raw message, as binary data |
| `delta` | seconds since the message before it, as RtMidi timed it |

```livecodescript
on pollMidi
   local tEvent
   repeat for each element tEvent in midiPoll(sIn)
      if tEvent["kind"] is "noteOn" then playNote tEvent["data1"], tEvent["data2"]
   end repeat
   send "pollMidi" to me in 3 milliseconds
end pollMidi
```

A new input skips SysEx, timing clock and active sensing, as RtMidi does:
`midiIgnoreTypes sIn, false, true, true` lets SysEx through. `midiDecode` reads raw bytes
from anywhere else (a file, a test) into the same array.

## 5. Send

Channels are 1 to 16. The senders build the status byte for you:

```livecodescript
local sOut

on playChord
   put midiOpenOutput(0) into sOut
   midiNoteOn sOut, 1, 60, 100                 -- channel 1, middle C, velocity 100
   midiNoteOn sOut, 1, 64, 100
   midiNoteOn sOut, 1, 67, 100
   send "stopChord" to me in 500 milliseconds
end playChord

on stopChord
   midiNoteOff sOut, 1, 60, 64
   midiNoteOff sOut, 1, 64, 64
   midiNoteOff sOut, 1, 67, 64
   midiClose sOut
end stopChord
```

`midiControlChange`, `midiProgramChange`, `midiChannelPressure` and `midiPitchBend` work the
same way, and `midiSend` sends any bytes (a SysEx message, say). Pass whole numbers, and
`round` a computed one: 60.6 is not refused, it plays note 60, because the engine cuts a
fraction toward zero where it becomes a byte (the suite's engine note 6.17). An empty value
is an error at the call (engine note 6.4).

Nothing here throws for a mistake in what you pass. A send that cannot go out does nothing,
and `midiLastError()` says why: a closed handle, empty data, or, on macOS and Windows, a
non-SysEx message longer than 3 bytes (those systems send one message at a time; Linux
splits a longer run itself).

## 6. No hardware: virtual ports and loopback drivers

On macOS and Linux, `midiOpenVirtualOutput("My Show Out")` makes a new output that other
programs (a DAW, a synthesizer) list as an input, and `midiOpenVirtualInput("My Show In")`
one they can send to. On macOS the **IAC Driver** in Audio MIDI Setup connects programs
too; on Linux `aconnect -l` lists what ALSA sees.

Windows has no virtual ports: the two calls return 0, and the error names the fix. Install
a loopback driver such as **loopMIDI**: its ports appear in `midiInputPorts()` and
`midiOutputPorts()` like any device. Every Windows machine also has an output named
"Microsoft GS Wavetable Synth" that plays what you send.

## 7. The self-test

`examples/midi-selftest.livecodescript` checks the extension on your machine with no MIDI
hardware. Paste it into a stack script and run `put runMidiSelfTest()` in the Message Box.
Tier 1 decodes every kind of message, Tier 2 lists the ports and opens a virtual output,
and Tier 3 sends a note, a controller, a bend and a SysEx through a virtual output and reads
them back through the system's MIDI service (Linux and macOS; on Windows it says why it
skipped).

## 8. On the web

A web engine that links midixt in (OXT-Beyond's links the suite's web archives) runs the
same `midi*` handlers in a browser page, over the browser's Web MIDI (most desktop browsers
have it; Safari does not). Three things differ from a desktop:

- **The browser decides.** A page may use MIDI only if the browser allows it, and it may
  ask the person first. midixt asks at the first call that needs a port
  (`midiInputPorts()`, `midiOutputPorts()`, an open), for SysEx too. The answer comes
  later, so that first call lists nothing and `midiLastError()` says the question is out:
  call again a moment later, from a timer or the next press of a button, and once the
  person has allowed it the ports are there. A refusal stands for the life of the page
  (midixt asks again only after a reload, and a browser that remembers it refuses again);
  a page that is not secure (plain `http`) gets no MIDI; and a page shown in a frame that
  does not allow MIDI is refused at once, with nothing asked.
- **No virtual ports.** `midiOpenVirtualInput` and `midiOpenVirtualOutput` return 0 and
  say why. A loopback driver on the computer (loopMIDI on Windows, the IAC Driver on
  macOS) is listed like any device once the page may use MIDI.
- **A port opens later, too.** An open answers with a handle at once. If the browser then
  cannot open the port (another program holds it), every `midiPoll` or send through that
  handle does nothing and `midiLastError()` says why, until you close it.

Everything else is the same: the helper's listener, the decoded messages and their timing,
SysEx. This is verified against a stand-in for the browser's Web MIDI (`docs/building.md`
says what that stand-in cannot show); no browser has run it yet: verified statically;
needs a pass in a browser.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| "handler not found" on a `midi...` call | The extension is not loaded: install the `.lce`, or Test the `.lcb`. |
| "unable to load foreign library" | The extension loaded without its library. Install the packaged `.lce`, or keep `code/` beside the `.lcb`. On Linux, also check that `libasound.so.2` is installed. |
| `midiInputPorts()` is empty, and `midiLastError()` says "no MIDI input backend" | The system's MIDI service is not running or not reachable (a Linux server without the ALSA sequencer, a sandbox). |
| A device is plugged in but not listed | The ports are read at each call: re-plug it and call again. On Linux check `aconnect -l`. |
| Nothing arrives | The wrong port number (the list's position minus 1), the timer stopped (`scMidiIsListening`), or SysEx or clock you have not enabled with `midiIgnoreTypes`. |
| A burst of messages arrives cut short | More than 1024 messages arrived between two polls: poll more often. |
| A long non-SysEx send does nothing on macOS or Windows | Send one message per call; `midiLastError()` says this too. |
| On the web, the ports are empty and `midiLastError()` says the browser has not answered | The browser is asking the person: call again once they have answered. |
| On the web, it says the frame the page is shown in does not allow MIDI | The page is inside a frame without MIDI in its `allow` list: open the page itself. |
| On the web, it says the browser refused this page MIDI | The person (or the browser's settings for the site) said no: change the site's setting and reload. |
