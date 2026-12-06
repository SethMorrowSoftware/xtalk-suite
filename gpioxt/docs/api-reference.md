# gpioxt API reference

The 44 public handlers, from the doc blocks in `src/gpioxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions, the limits and
worked examples: loading a library, passing data, timers and events.

## The library

### `gpioABIVersion`

`gpioABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `gpioLibraryVersion`

`gpioLibraryVersion() returns String`

Returns the versions of the native library and of the lg code inside it.

Returns: Text such as "gpioxt ABI 1; lg 0.2.2", or "gpioxt ABI 1; simulator only" on Windows and macOS.

A good first call. It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put gpioLibraryVersion() into field "status"
```

### `gpioLastError`

`gpioLastError() returns String`

Returns why the last call was refused.

Returns: A sentence, or empty if the last call was not refused.

Every call that can be refused clears this first, so it always describes the most recent call. On hardware the sentence ends with the reason Linux gave, such as "can not open gpiochip" when the chip is not there or the person may not use it.

### `gpioHasHardware`

`gpioHasHardware() returns Boolean`

Returns whether this copy of the library can reach real pins.

Returns: True on Linux, false on Windows and macOS, where the simulator is the whole library.

```
if gpioHasHardware() then
put gpioOpen(0) into sChip
else
put gpioOpenSimulator(28) into sChip
end if
```

### `gpioOpen`

`gpioOpen(in pChip as Integer) returns Integer`

Opens a chip of GPIO pins.

- pChip: The chip's number. A Raspberry Pi's header pins are chip 0.

Returns: A handle, or 0 if the chip could not be opened (<gpioLastError> says why).

The chip is the Linux device /dev/gpiochip followed by the number. Nothing changes on any pin until you claim one with <gpioSetOutput>, <gpioSetInput> or <gpioWatch>.

```
put gpioOpen(0) into sChip
if sChip is 0 then answer gpioLastError()
```

### `gpioOpenSimulator`

`gpioOpenSimulator(in pLines as Integer) returns Integer`

Opens a simulated chip of GPIO pins, with no hardware.

- pLines: How many pins it has, 1 to 256. A Raspberry Pi has 28 on its header (GPIO 0 to 27).

Returns: A handle, or 0 (<gpioLastError> says why).

Works on every platform. Every call that works on a real chip works on this one the same way, with the same refusals. Your stack plays the outside world: <gpioSimDrive> puts a voltage on a pin, <gpioSimOutput> says what the stack is putting out, and <gpioSimAdvance> moves the simulator's clock, which debounce and watchdog times are measured on.

```
put gpioOpenSimulator(28) into sChip
get gpioWatch(sChip, 17, "both", "up")
get gpioSimDrive(sChip, 17, 0) -- the button is pressed
put gpioNextEvent(sChip) into tEvent -- gpio 17, kind "low"
```

### `gpioClose`

`gpioClose(in pHandle as Integer)`

Closes a chip, an I2C device or an SPI device.

- pHandle: A handle from any of the opens.

A chip's pins are given back: outputs stop being driven and PWM stops. Closing a handle twice, or one that was never open, does nothing.

### `gpioIsOpen`

`gpioIsOpen(in pHandle as Integer) returns Boolean`

Returns whether a handle is open.

- pHandle: A handle.

Returns: True if it is an open chip, I2C device or SPI device.

### `gpioOpenCount`

`gpioOpenCount() returns Integer`

Returns how many handles are open.

Returns: The number of chips, I2C devices and SPI devices open now.

### `gpioHandleInfo`

`gpioHandleInfo(in pHandle as Integer) returns Array`

Returns what a handle is.

- pHandle: A handle.

Returns: An array with the keys "kind" ("gpio", "i2c" or "spi") and "simulated" (true or false); an empty array if the handle is not open.

### `gpioChipInfo`

`gpioChipInfo(in pChip as Integer) returns Array`

Returns a chip's name and how many pins it has.

- pChip: A chip.

Returns: An array with the keys "name", "label" and "lines"; an empty array if the handle is not an open chip.

"name" is the Linux name ("gpiochip0"), "label" says which part of the board it is ("pinctrl-bcm2711" on a Raspberry Pi 4), and "lines" is the number of pins: they are numbered from 0 to one less.

```
put gpioChipInfo(sChip) into tInfo
put tInfo["label"] && "has" && tInfo["lines"] && "pins" into field "status"
```

### `gpioLineInfo`

`gpioLineInfo(in pChip as Integer, in pGpio as Integer) returns Array`

Returns what is known about one pin.

- pChip: A chip.
- pGpio: The pin's number.

Returns: An array with the keys "name", "user" and "mode"; an empty array if there is no such pin.

"name" is what the board calls the pin ("GPIO17"), "user" is the program holding it now (empty if none), and "mode" is what this handle has made of it, one of "free", "input", "output" or "watched".

### `gpioSetInput`

`gpioSetInput(in pChip as Integer, in pGpio as Integer, in pPull as String) returns Boolean`

Makes a pin an input.

- pChip: A chip.
- pGpio: The pin's number.
- pPull: "up", "down" or "none".

Returns: True if the pin is now an input; false if it was refused (<gpioLastError> says why).

A pin connected to nothing reads at random. The pull is a weak resistor inside the board that decides what it reads then: "up" makes it read 1, so a button wired from the pin to ground reads 0 when pressed; "down" makes it read 0, for a button wired to 3.3 volts.

```
get gpioSetInput(sChip, 27, "up")
put gpioRead(sChip, 27) into tLevel -- 1 until the button joins the pin to ground
```

### `gpioSetOutput`

`gpioSetOutput(in pChip as Integer, in pGpio as Integer, in pHigh as Boolean) returns Boolean`

Makes a pin an output.

- pChip: A chip.
- pGpio: The pin's number.
- pHigh: True to start it high (3.3 volts), false to start it low (0 volts).

Returns: True if the pin is now an output; false if it was refused (<gpioLastError> says why).

The pin drives its level from this call on. Change it with <gpioWrite>, or start <gpioPWM>, <gpioServo> or <gpioPulse> on it.

```
get gpioSetOutput(sChip, 17, false)
get gpioWrite(sChip, 17, true) -- the LED lights
```

### `gpioWatch`

`gpioWatch(in pChip as Integer, in pGpio as Integer, in pEdge as String, in pPull as String) returns Boolean`

Makes a pin an input whose changes are remembered as events.

- pChip: A chip.
- pGpio: The pin's number.
- pEdge: "rising" (low to high), "falling" (high to low) or "both".
- pPull: "up", "down" or "none".

Returns: True if the pin is now watched; false if it was refused (<gpioLastError> says why).

Every change of the kind asked for waits in the chip's queue with the time it happened, however briefly the pin changed, until the stack reads it with <gpioNextEvent>. No message is sent: read the queue from a timer.

```
get gpioWatch(sChip, 27, "falling", "up")
get gpioSetDebounce(sChip, 27, 5000)
-- then, in a handler sent every 50 milliseconds
put gpioNextEvent(sChip) into tEvent
if tEvent["gpio"] is 27 then beep
```

### `gpioRelease`

`gpioRelease(in pChip as Integer, in pGpio as Integer) returns Boolean`

Gives a pin back.

- pChip: A chip.
- pGpio: The pin's number.

Returns: True if the pin was claimed and is now free.

An output stops being driven, PWM on it stops, and a watched pin makes no more events.

### `gpioRead`

`gpioRead(in pChip as Integer, in pGpio as Integer) returns Integer`

Reads a pin.

- pChip: A chip.
- pGpio: The pin's number.

Returns: 1 if the pin is high, 0 if it is low, and -1 if it could not be read (<gpioLastError> says why).

The pin must be an input, a watched input or an output first. An output reads back the level it drives.

```
if gpioRead(sChip, 27) is 0 then put "pressed" into field "button"
```

### `gpioWrite`

`gpioWrite(in pChip as Integer, in pGpio as Integer, in pHigh as Boolean) returns Boolean`

Sets an output pin high or low.

- pChip: A chip.
- pGpio: The pin's number.
- pHigh: True for high (3.3 volts), false for low (0 volts).

Returns: True if the pin was set; false if it was refused (<gpioLastError> says why).

The pin must be an output first (<gpioSetOutput>). PWM, servo pulses or a pulse train running on the pin stop.

```
get gpioWrite(sChip, 17, the hilite of button "Lamp")
```

### `gpioSetDebounce`

`gpioSetDebounce(in pChip as Integer, in pGpio as Integer, in pMicroseconds as Integer) returns Boolean`

Makes a watched pin ignore changes shorter than a given time.

- pChip: A chip.
- pGpio: The number of a watched pin.
- pMicroseconds: How long a new level must hold before it is an event, 0 to 5000000. 0 turns it off.

Returns: True if it was set.

5000 (five thousandths of a second) suits most buttons.

### `gpioSetWatchdog`

`gpioSetWatchdog(in pChip as Integer, in pGpio as Integer, in pMicroseconds as Integer) returns Boolean`

Makes a watched pin report when nothing has happened for a given time.

- pChip: A chip.
- pGpio: The number of a watched pin.
- pMicroseconds: The time, 0 to 300000000. 0 turns it off.

Returns: True if it was set.

When the pin has made no event for this long, it makes one whose "kind" is "timeout", and again each time the same silence passes. It is how a stack notices that a sensor that should be pulsing has stopped.

### `gpioPWM`

`gpioPWM(in pChip as Integer, in pGpio as Integer, in pFrequency as Number, in pDutyCycle as Number) returns Boolean`

Switches an output pin on and off many times a second, to dim a light or set a motor's speed.

- pChip: A chip.
- pGpio: The number of an output pin.
- pFrequency: How many times a second, 0.1 to 10000.
- pDutyCycle: The percentage of each cycle the pin is high, 0 to 100.

Returns: True if it started; false if it was refused (<gpioLastError> says why).

It runs until <gpioStopOutput>, <gpioWrite> or another call that starts something on the pin. Call it again to change the frequency or the percentage.

```
get gpioSetOutput(sChip, 18, false)
get gpioPWM(sChip, 18, 1000, the thumbPosition of scrollbar "Brightness")
```

### `gpioServo`

`gpioServo(in pChip as Integer, in pGpio as Integer, in pPulseWidth as Integer) returns Boolean`

Sends the pulses that hold a hobby servo at a position.

- pChip: A chip.
- pGpio: The number of an output pin, wired to the servo's signal wire.
- pPulseWidth: The pulse's length in microseconds, 500 to 2500. 1500 is the middle.

Returns: True if it started; false if it was refused (<gpioLastError> says why).

A pulse is sent 50 times a second until <gpioStopOutput>. Most servos turn through their range between about 1000 and 2000; some go further. Power the servo from its own supply, not from the board's pins.

```
get gpioSetOutput(sChip, 12, false)
get gpioServo(sChip, 12, 1500) -- centre
get gpioServo(sChip, 12, 1000) -- one way
```

### `gpioPulse`

`gpioPulse(in pChip as Integer, in pGpio as Integer, in pOnMicroseconds as Integer, in pOffMicroseconds as Integer, in pCount as Integer) returns Boolean`

Sends a train of pulses on an output pin.

- pChip: A chip.
- pGpio: The number of an output pin.
- pOnMicroseconds: How long each pulse is high, 1 to 60000000.
- pOffMicroseconds: How long the pin is low between pulses, 1 to 60000000.
- pCount: How many pulses, 1 to 1000000, or 0 to go on until stopped.

Returns: True if it started; false if it was refused (<gpioLastError> says why).

<gpioIsBusy> is true until the last pulse has been sent.

```
get gpioPulse(sChip, 17, 100000, 400000, 3) -- three short flashes
```

### `gpioStopOutput`

`gpioStopOutput(in pChip as Integer, in pGpio as Integer) returns Boolean`

Stops PWM, servo pulses or a pulse train on a pin.

- pChip: A chip.
- pGpio: The number of an output pin.

Returns: True if the pin is an output with nothing running on it now.

The pin stays an output. Set its level with <gpioWrite>.

### `gpioIsBusy`

`gpioIsBusy(in pChip as Integer, in pGpio as Integer) returns Boolean`

Returns whether PWM, servo pulses or a pulse train is running on a pin.

- pChip: A chip.
- pGpio: The pin's number.

Returns: True while something started by <gpioPWM>, <gpioServo> or <gpioPulse> is still running.

### `gpioEventCount`

`gpioEventCount(in pChip as Integer) returns Integer`

Returns how many events are waiting to be read.

- pChip: A chip.

Returns: The number of changes of watched pins not yet read.

### `gpioNextEvent`

`gpioNextEvent(in pChip as Integer) returns Array`

Returns the oldest event that is waiting, and removes it.

- pChip: A chip.

Returns: An array with the keys "gpio", "kind", "level" and "time"; an empty array when no event is waiting.

"gpio" is the pin's number. "kind" is "high" if the pin went from low to high, "low" if it went from high to low, and "timeout" if nothing happened for the time set with <gpioSetWatchdog>. "level" is the same as a number, 1, 0 or 2. "time" is when it happened, in seconds since the start of 1970 with fractions (the simulator counts from when the chip was opened), so the time between two events is one subtracted from the other.

```
on checkPins
repeat
put gpioNextEvent(sChip) into tEvent
if tEvent["kind"] is empty then exit repeat
if tEvent["gpio"] is 27 and tEvent["kind"] is "low" then buttonPressed
end repeat
send "checkPins" to me in 50 milliseconds
end checkPins
```

### `gpioEventsDropped`

`gpioEventsDropped(in pChip as Integer) returns Number`

Returns how many events were thrown away because nobody read them.

- pChip: A chip.

Returns: A count, 0 unless more than 10000 events were left waiting.

### `gpioSimDrive`

`gpioSimDrive(in pChip as Integer, in pGpio as Integer, in pLevel as Integer) returns Boolean`

Puts a voltage on a simulated pin, as the outside world would.

- pChip: A simulated chip.
- pGpio: The pin's number.
- pLevel: 1 for high, 0 for low, -1 for nothing (the pin goes where its pull takes it).

Returns: True if it was done; false on a real chip or a bad argument.

An input pin then reads that level, and a watched pin makes its event. An output pin is not moved: the stack drives it.

```
get gpioSimDrive(sChip, 27, 0) -- press the simulated button
get gpioSimDrive(sChip, 27, -1) -- let it go
```

### `gpioSimAdvance`

`gpioSimAdvance(in pChip as Integer, in pMicroseconds as Number) returns Boolean`

Moves a simulated chip's clock forward.

- pChip: A simulated chip.
- pMicroseconds: How far, 0 to 3600000000.

Returns: True if it was done; false on a real chip or a bad argument.

The simulator's time stands still until this is called, so a test gets the same answer every run. Event times, debounce, watchdogs and the length of a counted pulse train are all measured on this clock.

```
get gpioSetDebounce(sChip, 27, 5000)
get gpioSimDrive(sChip, 27, 0)
get gpioSimAdvance(sChip, 5000) -- the press has now held long enough to count
```

### `gpioSimOutput`

`gpioSimOutput(in pChip as Integer, in pGpio as Integer) returns Array`

Returns what a stack is putting out on a simulated pin.

- pChip: A simulated chip.
- pGpio: The pin's number.

Returns: An array describing the pin; an empty array on a real chip or a bad pin number.

"level" is the pin's level now, 1 or 0, or -1 if the pin is not claimed. "running" is "level" for a steady level, or "pwm", "servo" or "pulse". With "pwm" there are "frequency" and "dutyCycle"; with "servo" there is "pulseWidth"; with "pulse" there are "on", "off" and "count". It is how a stack draws the lamp or the servo it would be driving.

```
put gpioSimOutput(sChip, 18) into tPin
if tPin["running"] is "pwm" then set the blendLevel of graphic "Lamp" to 100 - tPin["dutyCycle"]
```

### `gpioI2COpen`

`gpioI2COpen(in pBus as Integer, in pAddress as Integer) returns Integer`

Opens a device on an I2C bus.

- pBus: The bus's number. The header pins of a Raspberry Pi are bus 1.
- pAddress: The device's address, 0 to 127.

Returns: A handle, or 0 if the bus could not be opened (<gpioLastError> says why).

The bus is the Linux device /dev/i2c- followed by the number. On Raspberry Pi OS, I2C must be turned on first (raspi-config, Interface Options). An address is usually written in hexadecimal on a chip's data sheet: 0x48 is 72.

```
put gpioI2COpen(1, 72) into sSensor -- address 0x48
put gpioI2CReadWord(sSensor, 0) into tRaw
```

### `gpioI2COpenSimulator`

`gpioI2COpenSimulator(in pAddress as Integer) returns Integer`

Opens a simulated I2C device, with no hardware.

- pAddress: An address, 0 to 127.

Returns: A handle, or 0 (<gpioLastError> says why).

Works on every platform. The device is 256 registers, all 0 at first, that keep whatever is written to them, as a small memory chip does. Every I2C call works on it.

### `gpioI2CReadByte`

`gpioI2CReadByte(in pDevice as Integer, in pRegister as Integer) returns Integer`

Reads one byte from a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The register's number, 0 to 255.

Returns: The byte, 0 to 255, or -1 if it could not be read (<gpioLastError> says why).

### `gpioI2CWriteByte`

`gpioI2CWriteByte(in pDevice as Integer, in pRegister as Integer, in pValue as Integer) returns Boolean`

Writes one byte to a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The register's number, 0 to 255.
- pValue: The byte, 0 to 255.

Returns: True if it was written.

### `gpioI2CReadWord`

`gpioI2CReadWord(in pDevice as Integer, in pRegister as Integer) returns Integer`

Reads a two-byte number from a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The register's number, 0 to 255.

Returns: The number, 0 to 65535, or -1 if it could not be read (<gpioLastError> says why).

The low byte comes first, which is the SMBus order. Many sensors send the high byte first: for those, swap the two halves with (tWord mod 256) * 256 + tWord div 256.

### `gpioI2CWriteWord`

`gpioI2CWriteWord(in pDevice as Integer, in pRegister as Integer, in pValue as Integer) returns Boolean`

Writes a two-byte number to a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The register's number, 0 to 255.
- pValue: The number, 0 to 65535. The low byte is sent first.

Returns: True if it was written.

### `gpioI2CRead`

`gpioI2CRead(in pDevice as Integer, in pRegister as Integer, in pCount as Integer) returns Data`

Reads several bytes starting at a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The first register's number, 0 to 255.
- pCount: How many bytes, 1 to 32.

Returns: The bytes, as binary data; empty if they could not be read (<gpioLastError> says why).

```
put gpioI2CRead(sSensor, 0, 6) into tData
put byteToNum(byte 1 of tData) * 256 + byteToNum(byte 2 of tData) into tX
```

### `gpioI2CWrite`

`gpioI2CWrite(in pDevice as Integer, in pRegister as Integer, in pBytes as Data) returns Boolean`

Writes several bytes starting at a register of an I2C device.

- pDevice: An I2C device.
- pRegister: The first register's number, 0 to 255.
- pBytes: The bytes, as binary data, 1 to 32 of them.

Returns: True if they were written.

### `gpioI2CReadRaw`

`gpioI2CReadRaw(in pDevice as Integer, in pCount as Integer) returns Data`

Reads bytes straight from an I2C device, with no register sent first.

- pDevice: An I2C device.
- pCount: How many bytes, 1 to 65536.

Returns: The bytes, as binary data; empty if they could not be read (<gpioLastError> says why).

For devices that have no registers, or that go on from the place the last <gpioI2CWriteRaw> named.

### `gpioI2CWriteRaw`

`gpioI2CWriteRaw(in pDevice as Integer, in pBytes as Data) returns Boolean`

Writes bytes straight to an I2C device, with no register sent first.

- pDevice: An I2C device.
- pBytes: The bytes, as binary data, 1 to 65536 of them.

Returns: True if they were written.

What the bytes mean is the device's to say. The simulated device takes the first byte as the register to go on from, as memory chips do.

### `gpioSPIOpen`

`gpioSPIOpen(in pBus as Integer, in pChannel as Integer, in pSpeed as Integer, in pMode as Integer) returns Integer`

Opens a device on an SPI bus.

- pBus: The bus's number. The header pins of a Raspberry Pi are bus 0.
- pChannel: Which chip-select line the device is on, 0 or 1 on a Raspberry Pi.
- pSpeed: Bits a second, such as 1000000.
- pMode: The SPI mode, 0 to 3, from the device's data sheet. Most use 0.

Returns: A handle, or 0 if the device could not be opened (<gpioLastError> says why).

The device is the Linux device /dev/spidev followed by the bus, a dot and the channel. On Raspberry Pi OS, SPI must be turned on first (raspi-config, Interface Options).

```
put gpioSPIOpen(0, 0, 1000000, 0) into sADC
put gpioSPITransfer(sADC, numToByte(1) & numToByte(128) & numToByte(0)) into tReply
```

### `gpioSPIOpenSimulator`

`gpioSPIOpenSimulator() returns Integer`

Opens a simulated SPI device, with no hardware.

Returns: A handle, or 0 (<gpioLastError> says why).

Works on every platform. Its output is wired straight back in: <gpioSPITransfer> returns the bytes it was given.

### `gpioSPITransfer`

`gpioSPITransfer(in pDevice as Integer, in pBytes as Data) returns Data`

Sends bytes to an SPI device and returns the bytes it sent back at the same time.

- pDevice: An SPI device.
- pBytes: The bytes to send, as binary data, 1 to 65536 of them.

Returns: As many bytes as were sent, as binary data; empty if the transfer failed (<gpioLastError> says why).

SPI sends and receives together: for every byte that goes out, one comes in. To read from a device, send as many bytes (zeros, usually) as you want back.
