# Firmware

For the CH32V003 on the Mini and the Midi. Built with [ch32fun](https://github.com/cnlohr/ch32fun), which the Makefile fetches at a fixed commit.

**Not yet run on a real board.** It has only been tested against simulated hardware.

## Build

```sh
nix develop      # or install riscv64-unknown-elf-gcc, make and git yourself
make             # build/mini.bin and build/midi.bin
make test        # the logic, against a simulated board
make emulate     # the compiled programs, on an emulated chip (about 40s)
```

On Debian or Ubuntu: `apt install gcc-riscv64-unknown-elf libnewlib-dev`, and `pip install unicorn` for `make emulate`.

## Flash

You need a WCH-LinkE.

1. Connect its **SWIO** and **GND** to the pads on the board. Don't connect its 3V3 or 5V.
2. Plug the board into a USB-C charger, so it powers itself.
3. Run `make flash-mini` or `make flash-midi`.

The image stops short of the flash that holds the Mini's saved voltage and lock, so reflashing should keep them.

## Using the Mini

| Do | Get |
|---|---|
| First tap | output off, current choice blinks |
| More taps | next voltage the charger can supply |
| Stop for a second | the choice turns on and is saved |
| Hold 2 seconds | lock or unlock the button, or clear a fault |

| Lights | Meaning |
|---|---|
| ambers chasing | new board, nothing picked yet |
| amber | on |
| amber blinking | not applied yet, output off |
| three quick winks | locked |
| one long wink | unlocked |
| red, amber blinking | this charger can't supply the saved voltage |
| red and amber | the charger dropped the voltage |
| red | short, overload or another fault |
| red double-blink | another supply is on the output |

If the charger sends too much voltage, the chip on the output holds it near 14V and the firmware turns it off within a few milliseconds.

After a fault it retries three times, then stays off until you hold the button or unplug it.

## Using the Midi

5V and 3V3 don't involve the firmware. It runs only the RAW rail.

| Do | Get |
|---|---|
| VOLTS | RAW off, then swap between 9V and 12V |
| RAW | turn RAW on or off |

The amber lights show what the charger is giving, and flicker when something can't be done. After a fault the red RAW light stays on, and RAW stays off, until you press a button.

## Layout

| File | |
|---|---|
| `src/mini.c`, `src/midi.c` | what each board does |
| `src/pd.c` | the HUSB238 USB-C chip. The only code that can ask for a voltage, and it can only ask for 5V, 9V or 12V |
| `src/settings.c` | saved settings that survive a power cut mid-write |
| `src/hw.c` | the CH32V003 itself: pins, ADC, lights, flash, watchdog |
| `src/hal.h` | the line between the logic and the hardware |
| `tests/sim.c` | the simulated board. It fails the test if an output turns on when it shouldn't |
