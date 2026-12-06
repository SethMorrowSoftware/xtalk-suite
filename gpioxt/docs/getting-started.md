# Getting started with gpioxt

gpioxt drives the pins of a Raspberry Pi (or another Linux board) from xTalk script. This
page goes from a first LED to sensors, and shows how to do all of it with no board at all.

## Before you start

- **Pin numbers** are the board's own. On a Raspberry Pi they are the "GPIO" numbers of the
  pinout (GPIO 17 is pin 11 of the header), not the positions on the header.
- **3.3 volts only.** A Pi's pins are damaged by 5 volts. An LED needs a resistor (330 ohms
  is fine) in series. A motor, a relay or a servo must be powered from its own supply, with
  only the signal wire on a pin.
- **Permission.** On Raspberry Pi OS the first user may use the pins. Another user must be
  in the `gpio` group (and `i2c`, `spi` for those buses).
- **No board?** Use the simulator: everything below works with `gpioOpenSimulator(28)` in
  place of `gpioOpen(0)`.

## Open the chip

```livecodescript
local sChip

on openStack
   put gpioOpen(0) into sChip
   if sChip is 0 then
      answer "No pins here:" && gpioLastError()
      put gpioOpenSimulator(28) into sChip
   end if
end openStack

on closeStack
   gpioClose sChip
end closeStack
```

A Raspberry Pi's header is chip 0. (A Pi 5 with a system older than 2024 calls it chip 4.)
`gpioChipInfo(sChip)` tells you its name and how many pins it has.

Nothing here throws. A call that cannot do what you asked returns false, 0, -1 or empty,
and `gpioLastError()` says why in a sentence.

## An LED

```livecodescript
get gpioSetOutput(sChip, 17, false)  -- GPIO 17 is an output, off
get gpioWrite(sChip, 17, true)       -- on
get gpioWrite(sChip, 17, false)      -- off
```

A pin must be made an output before it is written. Writing a pin you have not claimed is
refused, so a mistyped number cannot switch something else.

## A button

Wire the button between GPIO 27 and a ground pin.

```livecodescript
get gpioSetInput(sChip, 27, "up")
if gpioRead(sChip, 27) is 0 then put "pressed" into field "status"
```

`"up"` turns on a resistor inside the Pi that holds the pin at 1 until the button joins it
to ground, when it reads 0. Without a pull, a pin connected to nothing reads at random.

## Being told, instead of asking

Reading a pin in a loop misses a quick press. Watch it instead:

```livecodescript
on openStack
   -- (after opening sChip)
   get gpioWatch(sChip, 27, "both", "up")
   get gpioSetDebounce(sChip, 27, 5000)
   send "checkPins" to me in 50 milliseconds
end openStack

on checkPins
   local tEvent
   repeat
      put gpioNextEvent(sChip) into tEvent
      if tEvent["kind"] is empty then exit repeat
      if tEvent["gpio"] is 27 and tEvent["kind"] is "low" then buttonPressed
   end repeat
   send "checkPins" to me in 50 milliseconds
end checkPins
```

Every change waits in a queue, with the time it happened, until your stack reads it. No
message is sent to your stack by itself: read the queue from a timer, as above. An event is
an array:

| Key | What it holds |
|---|---|
| `gpio` | The pin's number |
| `kind` | `"high"` (it went from low to high), `"low"`, or `"timeout"` |
| `level` | The same as a number: 1, 0 or 2 |
| `time` | When, in seconds with fractions. Subtract two to time something. |

`gpioSetDebounce` makes a button's chatter one event. `gpioSetWatchdog(sChip, 27, 2000000)`
gives you a `"timeout"` event whenever the pin has been silent for two seconds, which is how
to notice that a sensor has stopped.

The queue holds 10000 events. `gpioEventsDropped(sChip)` counts any lost beyond that.

## Dimming and speed: PWM

```livecodescript
get gpioSetOutput(sChip, 18, false)
get gpioPWM(sChip, 18, 1000, 25)   -- 1000 times a second, on a quarter of the time
get gpioPWM(sChip, 18, 1000, 80)   -- brighter
get gpioStopOutput(sChip, 18)
```

The timing is done in software, by a thread inside the library. It is steady enough for
lights and motors. It is not exact enough for audio or for protocols with tight timing.

## A servo

```livecodescript
get gpioSetOutput(sChip, 12, false)
get gpioServo(sChip, 12, 1500)   -- centre
get gpioServo(sChip, 12, 1000)   -- one way
get gpioServo(sChip, 12, 2000)   -- the other
get gpioStopOutput(sChip, 12)    -- let it go slack
```

The number is the pulse's length in microseconds, 500 to 2500. Most servos use 1000 to
2000. Software timing makes a servo tremble slightly; for steadier servos use a servo
driver board on I2C.

## A few flashes

```livecodescript
get gpioPulse(sChip, 17, 100000, 400000, 3)  -- on 0.1 s, off 0.4 s, three times
-- gpioIsBusy(sChip, 17) is true until the last one
```

## I2C sensors and chips

Turn I2C on first (`sudo raspi-config`, Interface Options). The header's bus is 1.

```livecodescript
local sSensor
put gpioI2COpen(1, 72) into sSensor            -- address 0x48 is 72
put gpioI2CReadByte(sSensor, 0) into tValue    -- register 0
get gpioI2CWriteByte(sSensor, 1, 96)
put gpioI2CReadWord(sSensor, 0) into tWord     -- two bytes, low byte first
put gpioI2CRead(sSensor, 0, 6) into tData      -- six bytes, as binary data
gpioClose sSensor
```

Many sensors send a two-byte number high byte first. Swap the halves:
`(tWord mod 256) * 256 + tWord div 256`. Opening a device does not talk to it, so the open
succeeds even when nothing is at the address; the first read is what fails.

`gpioI2CReadRaw` and `gpioI2CWriteRaw` talk to a device with no register number.

## SPI

Turn SPI on first (`sudo raspi-config`). The header is bus 0, channels 0 and 1.

```livecodescript
local sADC
put gpioSPIOpen(0, 0, 1000000, 0) into sADC
put gpioSPITransfer(sADC, numToByte(1) & numToByte(128) & numToByte(0)) into tReply
gpioClose sADC
```

SPI sends and receives together: you get back exactly as many bytes as you send. To read,
send zeros.

## The simulator

`gpioOpenSimulator(28)` gives you a chip of 28 pins that exists only in memory, on Windows,
macOS and Linux. Every call above works on it, with the same refusals. Your stack plays the
outside world:

```livecodescript
get gpioSimDrive(sChip, 27, 0)     -- "press" the button on GPIO 27
get gpioSimDrive(sChip, 27, -1)    -- let go: the pull takes over
put gpioSimOutput(sChip, 18) into tPin
-- tPin["running"] is "pwm", tPin["dutyCycle"] is 80: draw the lamp that bright
get gpioSimAdvance(sChip, 5000)    -- move the simulator's clock on 5 milliseconds
```

The simulator's clock stands still until `gpioSimAdvance` moves it, so a debounce or a
watchdog happens exactly when your test says. In a stack you are trying by hand, call it
from your timer with the time that has passed.

`gpioI2COpenSimulator(72)` is a device of 256 registers that keep what is written to them.
`gpioSPIOpenSimulator()` returns the bytes it is sent.

A simple way to write for both:

```livecodescript
if gpioHasHardware() then put gpioOpen(0) into sChip
if sChip is 0 or sChip is empty then put gpioOpenSimulator(28) into sChip
```

## What goes wrong on a real board

- **"can not open gpiochip"**: the chip number is wrong, or you may not use the pins (see
  Permission above).
- **A claim is refused as busy**: another program, or the kernel, holds that pin.
  `put gpioLineInfo(sChip, 17) into tInfo`, and `tInfo["user"]` names who.
- **An input flickers**: it has no pull and nothing is driving it.
- **I2C reads fail**: wrong address, I2C not turned on, or SDA and SCL swapped. `i2cdetect
  -y 1` in a terminal shows what is on the bus.
- **Nothing happens at all on Windows or macOS**: there are no pins there.
  `gpioHasHardware()` is false, and only the simulator opens.
