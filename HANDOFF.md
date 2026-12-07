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
  256 KB. The part is an STM32F401RC. This closes the RC versus RE question in
  `docs/hardware.md`, which still says it is open.
- ADC rank 8 (PA0) is the left Bass/Filter deck knob, rank 9 (PA2) the right one.
- Pre-flash backup `~/starlight/readback_pre_night_20261207_090531.bin` matched the
  expected image. The 18172 B read-back matched the build. Sector 3 was erased before
  first use. Bass/Filter + plug still reaches DFU with the new image.
- AE1, AE2, AE3 and AE5 of the night light plan pass. MIDI captures:
  `~/starlight/capture_night_ae5_20261207_090704.log` and
  `capture_night_store_20261207_090824.log`, 0 messages each.
- First AE2 attempt: sector 3 held one record, hue 389 at level 255 (yellow-green). The
  console showed exactly that record after the replug, so store and load were correct and
  the knob had not reached red at the press.

## Next actions

1. **Finish the on-console checks** not run on 2026-12-07:
   - AE4: store level zero, replug, the base stays dark.
   - AE6: put the host to sleep, the base goes dark, and lights again on wake.
   - After leaving boot mode, move a mapped control (Transmit power pot) and capture MIDI.
2. **Record the 2026-12-07 measurements in `~/starlight/HANDOFF.md`**, the log that is
   authoritative on hardware: flash size RC, ranks 8 and 9.
3. **Update `docs/hardware.md`**: mark the flash size as measured (RC, 256 KB).
4. **Stuck button bit at plug-in** (review residual risk): a bit that reads pressed from
   reset would enter boot mode on every plug-in. The 15 s idle capture of 2026-12-06 cannot
   rule it out, because debounce suppresses a bit held at mount.
5. **Review follow-ups outside the night light diff**: three duplications can only be
   shared by editing other files. The rail band arithmetic (`pot_filter.c` and `light.c`),
   the expander bus-fault check (`debounce.h` and `light_boot.c`), and GPIO bit setting
   (`buttons.c` and `led_pwm.c`).
6. **Match the physical buttons to image bits 0-8.** All nine are still provisional in
   `profiles.toml`. The press order from 2026-12-06 is in `~/starlight/HANDOFF.md`.
7. **Lighting later stages** per `STRATEGY.md`: radio or console state on the LEDs, then the
   button LEDs once `~/starlight` has traced the expander output bits.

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
