# StarlightDjForHam

Replacement firmware for the Hercules DJControl Starlight (board revision
`(C) 2022 DJC STARLIGHT`, STM32F401). It turns the DJ controller into a front
panel for openHPSDR software: [Thetis](https://github.com/ramdor/Thetis) and
[deskHPSDR](https://github.com/dl1bz/deskhpsdr).

The console becomes a class-compliant USB MIDI device named
`StarlightDjForHam` (USB `1209:0001`). It needs no driver on macOS, Linux or
Windows. The stock DJ functions, the built-in sound card and the stock lighting
effects are not part of this firmware. The base lighting is a steady night
light instead.

## Controls

All messages are on MIDI channel 1.

| Control | MIDI | Function | Thetis | deskHPSDR |
|---|---|---|---|---|
| Jog A | CC 1, relative | VFO | yes | yes |
| Jog B | CC 2, relative | RIT | yes | yes |
| Pot on ADC rank 1 (PA7) | CC 3, 0-127 | Transmit power | yes | yes |
| Master volume knob (PA4) | CC 4, 0-127 | CW speed (WPM) | yes | yes |
| Pot on ADC rank 4 (PA1) | CC 5, 0-127 | AGC gain | yes | yes |
| Button, image bit 0 | note 10 | Filter narrower | yes | yes |
| Button, image bit 1 | note 11 | Filter wider | yes | yes |
| Button, image bit 2 | note 12 | APF on/off | yes | yes |
| Button, image bit 3 | note 13 | SNB on/off | yes | yes |
| Button, image bit 4 | note 14 | NB on/off | yes | yes |
| Button, image bit 5 | note 15 | NR on/off | yes | yes |
| Button, image bit 6 | note 16 | CW Spot | yes | yes |
| Button, image bit 7 | note 17 | AGC mode | yes | yes |
| Button, image bit 8 | note 18 | Break-in | yes | no |

"Image bit" is the button's position in the console's 24-bit button scan
([docs/hardware.md](docs/hardware.md), "Buttons"). Which printed button sits on
each bit, and which pot sits on ADC ranks 1 and 4, is not yet labelled.

The layout is defined in [`profiles.toml`](profiles.toml). The firmware control
table and both host mapping files are generated from it.

**Jogs.** One message per step: value 127 is one step up (+1), value 1 is one
step down (−1). Small movements from rest are ignored until the wheel
has moved two counts in one direction. Faster turning sends more messages per
count, ×1, ×2 or ×4, so the host needs no acceleration setting.

**Pots.** 7-bit absolute values. A new value is sent only after a real change,
and the bottom and top 1.5 % of the electrical travel read 0 and 127.

**Buttons.** Note on with velocity 127 on press, note off on release, 20 ms
debounce.

The console sends nothing while no control is touched.

## Night light

Both RGB zones in the base show one steady light, so the controls can be
found in a dark room. The light is on while the host has the console connected
and awake, and off while the host sleeps. With no stored setting it is dim
white.

To change it:

1. Hold any button except Bass/Filter while plugging the console in, and keep
   holding it until the light comes on. Bass/Filter at plug-in starts the DFU
   bootloader instead.
2. Turn the pot on ADC rank 8 (PA0) to choose the colour. The lower 92 % of its
   travel sweeps red, yellow, green, cyan, blue and magenta. The top 8 % is
   white.
3. Turn the pot on ADC rank 9 (PA2) to set the level. Fully down is off.
4. Release the button, then press the same button again. The console stores
   the setting and works as a MIDI controller from then on, without a replug.

A pot changes the light only after it has been turned a little, so the stored
light shows until a pot is touched. Nothing is sent over MIDI in this mode,
and the held button sends nothing after it either. Unplugging before step 4
keeps the previous setting.

Neither pot has a MIDI function. Ranks 8 and 9 are inferred to be the two deck
knobs whose function changes with Bass/Filter on the stock firmware. This is
not verified: the knob that changes the light is the one.

## Host setup

[docs/host-setup.md](docs/host-setup.md) has the full procedure for both hosts.

- **Thetis:** import the generated `.m2c` file into Midi2Cat.
  `uv run tools/profiles/thetis_m2c.py --out <path>`
- **deskHPSDR:** there is no import function, so the mapping is written into
  the radio's props file with deskHPSDR closed. A backup is made first, and
  `--restore` puts it back.
  `uv run tools/deskhpsdr_inject.py --props <path>`

deskHPSDR has no MIDI action for CW break-in, so that button does nothing there.

## Building

Needs the Arm GNU Toolchain (`brew install --cask gcc-arm-embedded`; the
Homebrew formula `arm-none-eabi-gcc` lacks newlib and does not work), CMake,
Ninja and [uv](https://docs.astral.sh/uv/).

```bash
git submodule update --init
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
      -DARM_TOOLCHAIN_DIR=/Applications/ArmGNUToolchain/<version>/arm-none-eabi/bin -G Ninja
cmake --build build
```

The image is `build/starlight.bin`, about 18 KB.

## Flashing

The console has the ST ROM DFU bootloader. Hold **Bass/Filter** while
plugging the console in, and check that `dfu-util -l` lists `0483:df11`. This
works whatever is in flash, so the console can always be recovered.

Back up the stock firmware first. It is not distributed with this project.

```bash
dfu-util -a 0 -s 0x08000000:0x20000 -U stock_backup.bin
dfu-util -a 0 -s 0x08000000:leave -D build/starlight.bin
```

The night light setting lives in flash sector 3 (`0x0800C000`, 16 KB), above
the image. Writing `build/starlight.bin` again should keep it: dfu-util erases
only the sectors an image covers. That is read in the dfu-util source, not yet
tested on this console.

To go back to the stock firmware, enter DFU the same way and write the backup.
This also erases the night light setting, so the next custom flash starts
with dim white:

```bash
dfu-util -a 0 -s 0x08000000:leave -D stock_backup.bin
```

## Limitations

- Only the controls listed above send messages. The other pots, faders and
  buttons are not assigned.
- The console has no audio interface.
- Only the base lighting is driven. The button LEDs stay off.
- The hardware notes in [docs/hardware.md](docs/hardware.md) separate what was
  measured from what was inferred. Read them before modifying the console.

73 de IU3QEZ
