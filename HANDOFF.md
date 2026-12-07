# StarlightDjForHam handoff

Updated 2026-12-07.

## Where the project stands

Step 1 firmware (clean MIDI, one flat layout) and the night light (lighting stage 1) are on
`main` and flashed on the console. The console runs commit `6dcbb35`, image 18172 B, copy
`~/starlight/cfw_night_6dcbb35.bin`.

Read `STRATEGY.md` first, then `CLAUDE.md` for build, test and flash commands, then
`docs/hardware.md`.

## What happened since 2026-09-22

- Step 1 built, reviewed and flashed (PRs #1-#3). Plan:
  `docs/plans/2026-09-22-2235-feat-step1-midi-message-set-plan.md`.
- 2026-12-06: Bass/Filter + plug reaching DFU was shown to be BOOT0 in hardware, so the
  firmware DFU check was removed (`4b18344`).
- 2026-12-07: `STRATEGY.md` staged the lighting work. The night light was brainstormed,
  planned, implemented, reviewed, flashed and tested (PR #4, merge `88247b8`). Plan:
  `docs/plans/2026-12-07-0013-feat-rgb-night-light-plan.md`.

## Night light as built

- Both RGB base zones show one steady light. No stored setting gives dim white.
- Boot mode: hold any button except Bass/Filter at plug-in. The left Bass/Filter knob
  (ADC rank 8, PA0) sets the hue, the top 8 % of its travel is white. The right one
  (rank 9, PA2) sets the level, fully down is off. Pressing the same button again stores
  the setting and continues as a MIDI controller. Unplugging in boot mode discards the change.
- The setting is an append-only 8-byte record log with CRC in flash sector 3
  (`0x0800C000`). The linker caps the image at 48 KB.
- The light is on only while USB is mounted and not suspended.

## Measured on 2026-12-07

- Flash size: the ROM bootloader reports `@Internal Flash /0x08000000/04*016Kg,01*064Kg,01*128Kg`,
  256 KB, which rules out RE. With the readable upper 128 KB from 2026-09-17 this makes
  the part an STM32F401RC, inferred, not read from `F_SIZE`. `docs/hardware.md` now says so.
- ADC rank 8 (PA0) is the left Bass/Filter deck knob, rank 9 (PA2) the right one.
- Pre-flash backup `~/starlight/readback_pre_night_20261207_090531.bin` matched the
  expected image. The 18172 B read-back matched the build. Sector 3 was erased before
  first use. Bass/Filter + plug still reaches DFU with the new image.
- AE1 to AE6 of the night light plan all pass. MIDI captures for AE5:
  `~/starlight/captures/capture_night_ae5_20261207_090704.log` and
  `captures/capture_night_store_20261207_090824.log`, 0 messages each.
- AE4: level 0 stored, the base stayed dark after a plain replug.
- MIDI after leaving boot mode: `~/starlight/captures/capture_ae4_midi_20261207.log`, 2711 CC on
  channel 1. CC 1 (jog_a) 1001, CC 2 (jog_b) 777, CC 3 (rank 1) 244, CC 4 (rank 2) 370,
  CC 5 (rank 4) 319. No note messages, so the exit press did not leak as a button note.
- AE6: `pmset -g log` shows Sleep at 09:22:12 and Wake at 09:22:18. The base went dark
  and lit again on wake, and the console was enumerated afterwards. The console is behind
  two hubs: whether it saw a bus suspend or a VBUS cut is not measured. A first attempt
  logged only display off and on, no Sleep, and the base stayed lit: the Mac never slept.
- First AE2 attempt: sector 3 held one record, hue 389 at level 255 (yellow-green). The
  console showed exactly that record after the replug, so store and load were correct and
  the knob had not reached red at the press.
- Control map, every control identified (`docs/hardware.md`, "Control map"): 23 buttons on
  image bits 0-21 and 23 (SHIFT is bit 23, PC2; the Bass/Filter button is bit 19, PC13),
  ADC ranks 1-9, jog A left, jog B right. Method: the identify build
  (`tools/profiles/identify/`) flashed, `tools/button_id.py` run over every control,
  then `cfw_night_6dcbb35.bin` flashed back. Every flash had a matching pre-flash backup and
  read-back (`~/starlight/readback_pre_identify_20261207_182135.bin`,
  `readback_pre_restore_20261207_183329.bin`). The console runs `6dcbb35` again.
- The three review duplications are shared now (`pot_filter_rail_band()`,
  `debounce_bus_fault()`, `firmware/src/gpio_pin.h`). Host tests pass. The image is 18172 B
  but not byte-identical to `6dcbb35`: `gpio_pin_mode()` writes MODER last. Not flashed yet.
- Button LEDs mapped with the LED probe build (`firmware/probe/`, `tools/led_probe.py`): the
  SPI1 chain is shift registers, not an MCP23S17, and 22 button LEDs sit on output bits 8-18,
  20-22 and 24-31, one bit each, static, active high (`docs/hardware.md`, "Buttons"). Probe
  flashed and reverted with matching backups and read-backs
  (`~/starlight/readback_pre_probe_20261207_185003.bin`,
  `readback_pre_restore2_20261207_190051.bin`). The console runs `6dcbb35` again.

## Next actions

1. **Revise the layout against the control map.** The nine buttons sit on the left deck
   plus right pad 4, and CW WPM sits on the master volume knob: both were placeholders.
   `docs/hardware.md` now names every control, so the functions can go where they belong.
2. **Lighting later stages** per `STRATEGY.md`. The button LED bits are now known, so the
   firmware can drive them. Console state (SHIFT, layer, boot mode) needs no host. Radio
   state needs CAT: deskHPSDR opens no MIDI output, and Thetis sends MIDI only to a device
   named "CMD PL-1" (`Midi2Cat/MidiMessageManager.cs:94-121`, commit `852bf0e`).

## Tooling

- Build, test and flash commands are in `CLAUDE.md`. The pre-flash compare stops at
  `0x0800BFFF`, because sector 3 differs from any image once a setting is stored.
- MIDI capture runs from `~/starlight` with no virtualenv:
  `uv run tools/midilog.py StarlightDjForHam 60 > capture.log`.
- Read the stored light records without flashing: console in DFU, then
  `dfu-util -a 0 -s 0x0800C000:16384 -U s3.bin`. Each record is 8 bytes: magic `0x4C53`,
  hue LE16, level, pad, CRC-16/CCITT-FALSE LE16.
- Enter DFU by holding Bass/Filter **before** the cable goes in. Never flash without
  verifying the original bytes first and confirming with the user.
