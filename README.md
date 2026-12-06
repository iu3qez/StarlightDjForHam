# StarlightDjForHam

Replacement firmware for the Hercules DJControl Starlight (board revision
`(C) 2022 DJC STARLIGHT`, STM32F401). It turns the DJ controller into a front
panel for openHPSDR software: [Thetis](https://github.com/ramdor/Thetis) and
[deskHPSDR](https://github.com/dl1bz/deskhpsdr).

The console becomes a class-compliant USB MIDI device named
`StarlightDjForHam` (USB `1209:0001`). It needs no driver on macOS, Linux or
Windows. The stock DJ functions, the built-in sound card and the lighting are
not part of this firmware.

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

The image is `build/starlight.bin`, about 16 KB.

## Flashing

The console has the ST ROM DFU bootloader. Hold **Bass/Filter** while
plugging the console in, and check that `dfu-util -l` lists `0483:df11`. This
works whatever is in flash, so the console can always be recovered.

Back up the stock firmware first. It is not distributed with this project.

```bash
dfu-util -a 0 -s 0x08000000:0x20000 -U stock_backup.bin
dfu-util -a 0 -s 0x08000000:leave -D build/starlight.bin
```

To go back to the stock firmware, enter DFU the same way and write the backup:

```bash
dfu-util -a 0 -s 0x08000000:leave -D stock_backup.bin
```

## Limitations

- Only the controls listed above send messages. The other pots, faders and
  buttons are not assigned.
- The base lighting stays off, and the console has no audio interface.
- The hardware notes in [docs/hardware.md](docs/hardware.md) separate what was
  measured from what was inferred. Read them before modifying the console.

73 de IU3QEZ
