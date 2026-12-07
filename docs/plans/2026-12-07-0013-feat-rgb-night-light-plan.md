---
title: RGB Night Light - Plan
type: feat
date: 2026-12-07
topic: rgb-night-light
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-brainstorm
execution: code
---

# RGB Night Light - Plan

## Goal Capsule

- **Objective:** At night the operator finds the console's controls by the console's own steady base light, set once from the console and kept across plug-ins, while radio control over MIDI stays exactly as it is.
- **Means:** a boot mode entered by holding a button at plug-in, two pots for hue and level, an append-only record in flash sector 3, and TIM1/TIM3 PWM on the two RGB zones (KTD1-KTD6).
- **Product authority:** `STRATEGY.md`, Console firmware track, lighting stage 1. This plan covers only the two RGB base zones. State shown on the LEDs and the button LEDs are later stages and not active scope.
- **Authority order:** Product Contract requirements, then KTDs, then unit Approach text.
- **Execution profile:** one PR. Host tests for `firmware/lib/`, generator tests for `tools/`, target build for `firmware/src/`.
- **Stop conditions:** stop and ask if the target image no longer fits below `0x0800C000` (48 KB), or if a change to existing MIDI behaviour turns out to be needed.
- **Who finishes:** the implementing session builds and tests. The user flashes and checks on the console; the implementing session never flashes (`CLAUDE.md`, "Flashing rule").
- **Open blockers:** none.

---

## Product Contract

Product Contract preservation: changed: R7 and R15 - any button held at plug-in enters boot mode and the same button leaves it, instead of one named button, because no button's physical identity is known (user-confirmed 2026-12-07). R8 gains a white band at the top of the hue pot (user-confirmed 2026-12-07). Other R, F and AE IDs unchanged.

### Summary

Both RGB base zones give one steady light whose hue and level are stored in the console.
The operator changes it in a boot mode: hold any button while plugging in, set hue and level with two unassigned pots, press the same button again to store and continue.
A console with no stored setting lights dim white.
The light follows the USB state: on while the host has the console configured and the bus awake, off otherwise.

### Problem Frame

The operator works the radio in a dim room at night.
Step 1 firmware leaves the base dark: TIM1 and TIM3 are not started and the LED pins are driven low (`firmware/src/main.c:45-60`, plan `docs/plans/2026-09-22-2235-feat-step1-midi-message-set-plan.md` KTD13).
Finding a control then means turning on a room light or looking away from the screen, which defeats the reason for having the controls under the hands.

### Key Decisions

- **Boot mode is the only way to change the light.** Normal operation gains no combo or extra button. Governs R7-R12. (session-settled: user-directed - chosen over a runtime button combo and over dedicated spare buttons: a runtime combo would need MIDI suppression on mapped controls, and spare buttons are not yet identified and may be wanted for ham functions)
- **The setting is stored in the console's flash.** Without storage, boot mode would be needed at every plug-in. Governs R13, R14. (session-settled: user-approved - chosen over a compiled-in default at every plug-in: boot mode alone would not keep the light)
- **Colour is hue plus level.** One pot sweeps the colour wheel, one sets the level down to off. Governs R8. (session-settled: user-directed - chosen over R/G/B plus level and over a fixed palette: two controls, any colour)
- **Both zones share one setting.** Governs R2. (session-settled: user-directed - chosen over independent zones: boot mode stays at two controls and one stored value)
- **The out-of-box light is dim white.** Governs R6. (session-settled: user-directed - chosen over off and over red or amber: the console works as a night light before boot mode is ever used, and labels read best in white)
- **The stored setting lives in flash, not in pot positions.** (session-settled: user-approved - chosen over two pots that permanently drive the light with no storage: that spends two pots and a knock changes the light)
- **Off is a level, not a mode.** A stored level of zero gives a dark console, so no separate on/off control exists. Governs R8.
- **Any held button enters boot mode.** Governs R7, R10, R15. (session-settled: user-approved - chosen over one fixed button bit in `profiles.toml`: no button's physical identity is known, and Bass/Filter excludes itself because it reaches DFU through BOOT0 before any firmware runs)
- **White sits at the top of the hue pot.** Governs R8. (session-settled: user-approved - chosen over a pure colour wheel: without it the R6 white could not be chosen again after the first use of boot mode)

### Requirements

**Normal operation**

- R1. In normal operation both zones show the stored hue and level from plug-in onwards.
- R2. Both zones always show the same hue and level.
- R3. The lighting adds no MIDI message and changes no existing message, mapping or timing.
- R4. The light is steady: no blink, fade, breathing or colour rotation (`STRATEGY.md`, Boundaries).
- R5. The light is off while the host has the USB bus suspended and returns on resume.

**Default**

- R6. With no valid stored setting, both zones show white at a low level.

**Boot mode**

- R7. Holding any button while plugging in enters boot mode. Bass/Filter cannot be that button, because Bass/Filter at plug-in reaches the ROM DFU bootloader through BOOT0.
- R8. In boot mode one pot sweeps the full hue range and, at the top of its travel, white; another sets the level from off to full. Both pots carry no radio function, and both zones follow live.
- R9. Boot mode sends no MIDI.
- R10. Pressing the button that entered boot mode again, after releasing it, stores the current hue and level and continues into normal operation without a replug.
- R11. Unplugging while in boot mode leaves the stored setting unchanged.
- R12. After leaving boot mode, every control behaves as after a plug-in: nothing is sent until a control moves.

**Storage**

- R13. The stored setting survives power cycles and is written only when boot mode is left through R10.
- R14. A missing or corrupt stored setting is treated as no setting, so R6 applies.

**Documentation**

- R15. `README.md` explains how to enter boot mode, names the two pots and how to leave boot mode, and drops the "base lighting stays off" limitation.

### Key Flows

- F1. Changing the light
  - **Trigger:** The operator wants a different colour or level.
  - **Steps:** Hold a button and plug in; the zones show the stored setting (or the R6 default); turn the hue and level pots until the light looks right; release and press the same button; the console continues as a normal MIDI controller with the new light.
  - **Outcome:** The new setting is stored and shown at every later plug-in.
  - **Covered by:** R7, R8, R9, R10, R12, R13

```mermaid
flowchart TB
  P[Plug in] --> E{Button held?}
  E -->|no| N[Normal operation, stored or default light]
  E -->|yes| B[Boot mode: pots set hue and level, no MIDI]
  B -->|same button pressed again| S[Store setting] --> N
  B -->|unplugged| X[Stored setting unchanged]
  N -->|USB suspend| D[Light off]
  D -->|resume| N
```

### Acceptance Examples

- AE1. **Covers R6, R14.** Given a console flashed for the first time, when it is plugged in with no button held, then both zones show dim white and MIDI works as before.
- AE2. **Covers R10, R13, R1.** Given boot mode with hue set to red and a low level, when the entry button is pressed and the console is later unplugged and plugged in again, then both zones show the same dim red.
- AE3. **Covers R11.** Given a stored dim red, when the operator enters boot mode, turns the hue pot to blue and unplugs without pressing the entry button, then the next plug-in shows dim red.
- AE4. **Covers R8, R1.** Given boot mode, when the level pot is turned fully down and the entry button is pressed, then the console runs with a dark base until boot mode is used again.
- AE5. **Covers R9, R12.** Given a MIDI logger on the port, when the operator enters boot mode, moves both pots and leaves boot mode with hands then off the console, then the logger records no message.
- AE6. **Covers R5.** Given the light on, when the host PC sleeps and suspends the bus, then both zones go dark, and they light again when the PC wakes.

### Success Criteria

- The `STRATEGY.md` metrics hold with the light on: "Silence when idle" still passes (AE5 and the idle capture), and VFO latency shows no perceptible change.
- Dim white and a low level of any hue are usable in a dark room without glare, judged by eye at the desk.
- No LED PWM noise is heard on the receiver at the operating position, checked by ear on HF with the light on and off.

### Scope Boundaries

- Deferred: radio or console state shown on the LEDs (`STRATEGY.md`, lighting later stage).
- Deferred: the button LEDs, which need the SPI expander output bits traced in `~/starlight` first.
- Deferred: setting the light from the host over MIDI; incoming MIDI stays discarded (`firmware/src/usb.c:132`).
- Deferred: independent hue and level per zone.
- Outside this product: any decorative animation from the stock firmware (`STRATEGY.md`, Boundaries).
- Not built: lighting before the host configures the device or with no host present. The light follows `usb_active()` (KTD5); the USB 2.0 limit before configuration is 100 mA and the LED current is not measured. Revisit if the dark interval at plug-in turns out to matter.
- Not built: colour balance per LED channel. White is equal duty on R, G and B. Revisit if white looks tinted on the console.

#### Deferred to Follow-Up Work

- Identify which physical knobs sit on ADC ranks 8 and 9 and record it in `docs/hardware.md` (open question 7). Boot mode itself shows it: the knob that changes the light is the one.

### Dependencies / Assumptions

- ADC ranks 8 (PA0) and 9 (PA2) are knobs, not sliders: in the stock firmware they are the two pots whose CC changes from 2 to 1 with the Bass/Filter mode (`~/starlight/PINOUT.md:175`). This is inferred, not verified on hardware. Neither rank carries a function in `profiles.toml`.
- The LEDs light when their pin is high. Inferred from step 1: driving the pins low gave a dark base (`firmware/src/main.c:45-60`).
- R5 follows the USB 2.0 suspend current limit (2.5 mA, section 7.2.3), which two lit RGB zones exceed.
- The MCU flash size is open between 256 KB (RC) and 512 KB (RE) (`docs/hardware.md:29`). Sector 3 (`0x0800C000`, 16 KB) exists on both.

### Sources / Research

- `docs/hardware.md`, "RGB base lighting": pins PA8-PA10 on TIM1_CH1-3 and PC7-PC9 on TIM3_CH2-4, green, red, blue in that order.
- `firmware/src/clock.c:107-110`: APB1 /4, APB2 /2, so TIM1 runs at 84 MHz and TIM3 at 42 MHz.
- `firmware/src/usb.c:9`: VBUS sensing is off because PA9 drives LED PWM. `firmware/src/usb.c:26-60`: the queue gate opens at mount and closes at suspend, independently of `app.c`.
- `firmware/lib/debounce.h`: a held button at activation is suppressed until released; a raw expander word of `0x0000` is a bus fault.
- `firmware/lib/pot_filter.c:47-60`: baseline on the first sample after activation, first send only after a move of at least the hysteresis.
- `CLAUDE.md` and `docs/hardware.md:312-321`: Bass/Filter at plug-in drives BOOT0 in hardware, verified by test on 2026-12-06.
- No code under `firmware/` erases or programs internal flash today; `firmware/src/clock.c:100` writes only `FLASH->ACR`. The current image is 16520 bytes (`build/starlight.bin`, 2026-12-06).
- RM0368 (STM32F401 reference manual), section 3 "Embedded Flash memory interface": sector layout (4 x 16 KB, 1 x 64 KB, then 128 KB), unlock keys, PSIZE, the sector erase sequence, and the instruction about flushing the data cache after an erase.

---

## Planning Contract

### Key Technical Decisions

- KTD1. **Settings live in flash sector 3, and the linker caps the image at 48 KB.** Sector 3 (`0x0800C000-0x0800FFFF`, 16 KB) is the highest 16 KB sector, so an erase stalls the CPU for the shortest time of any sector. The linker script gives `FLASH` a length of 48K and declares the settings region, so an image that grows into it fails the link. `dfu-util -D` erases only the sectors the image covers, so reflashing the custom image keeps the setting. Restoring the 128 KB stock backup overwrites it, and R14 then applies.
- KTD2. **Append-only log of 8-byte records, erase only when full.** A record holds a 16-bit magic, 16-bit hue, 8-bit level, one pad byte and a CRC-16/CCITT-FALSE over the first six bytes. At boot the last record with a valid magic and CRC wins. A store appends after the last slot that is not all `0xFF`, and erases the sector first when no slot is left. This gives 2048 stores per erase, keeps the previous record valid if power is lost during a write, and makes leftover stock code in sector 3 read as "no setting" (R14). The record is the only stored format: changing it later means a new magic.
- KTD3. **Hue is 0-1535 over six 256-step segments, and 1536 means white.** The hue pot maps its lowest 92 % of travel to 0-1535 and its top 8 % to white (R8). Level is 0-255. The level pot uses the same rail bands as `pot_filter` (`profiles.toml` `rail_clamp_percent`), so the bottom band gives exactly 0 (off, AE4) and the top band 255.
- KTD4. **12-bit PWM at about 10.3 kHz, squared level curve, slowest GPIO slew.** TIM1 (84 MHz, prescaler 2) and TIM3 (42 MHz, prescaler 1) both count to 4095. Duty for a channel is `level^2 x 4095 / 255^2`, at least 1 count when level > 0, then scaled by the hue's channel weight. The squared curve keeps more steps at the dim end. The LED pins run at the lowest `OSPEEDR` setting to slow the edges and limit HF harmonics. The R6 default level is 24, about 0.9 % duty, and is a single constant to tune by eye.
- KTD5. **The light is on only while `usb_active()` is true.** That is mounted and not suspended, which gives R5 directly, also in boot mode. USB therefore initialises and enumerates in boot mode exactly as in normal operation. The MIDI queue opens at mount as today and stays empty because nothing is pushed (R9).
- KTD6. **Boot mode is a pure state machine in `firmware/lib/`, fed from the main loop.** States: entry window, boot, normal. The entry window is the first 20 polls (`button.debounce_ms`), and the entry mask is the set of bits pressed in all of them. Bit 22 is folded into bit 18. A bus-fault poll counts toward the 20 but clears bits 0-15 from the mask, so a stuck expander (`buttons_read_expander()` returns `0x0000` on every timeout) still reaches normal operation and only the direct GPIO bits can enter boot. A non-empty mask enters boot. Boot waits until every entry bit has read released for 20 polls, then leaves on any entry bit pressed for 20 polls. Each pot keeps the stored value until it moves by the pot hysteresis from its first sample, so the zones first show the stored setting (F1).
- KTD7. **Boot mode keeps `app` inactive but still ticks it.** While not in the normal state, `main.c` holds `app_set_active(false)` and calls `app_tick()` with zero jog messages and no ADC block. Debounce keeps tracking the buttons, so at the switch to active the held entry button is suppressed until released (R12). Jog counts are drained and discarded. Activation restarts the jog filters and takes a new pot baseline, as at mount.
- KTD8. **The two pots are named in `profiles.toml`.** A new `[global.light]` table carries `hue_source = "adc_rank_8"` and `level_source = "adc_rank_9"`, marked provisional. `generate.py` rejects a light source that is not an ADC rank, carries a `[[control]]` row, is the reserved PA5 rank, or is the same as the other light source. It emits `STARLIGHT_LIGHT_HUE_RANK` and `STARLIGHT_LIGHT_LEVEL_RANK` (1-based, as `source_index`). `app.c` builds the light configuration, keeping `control_table.h` inside `app.c` and `main.c` (step 1 KTD14).

### High-Level Technical Design

Boot-mode state machine (KTD6). Pots and light output apply in every state; MIDI only in Normal.

```mermaid
stateDiagram-v2
  [*] --> EntryWindow
  EntryWindow --> Normal: 20 polls, no bit held in all of them
  EntryWindow --> Boot: 20 polls, entry mask not empty
  Boot --> Boot: pot moved, live hue or level
  Boot --> Armed: every entry bit released for 20 polls
  Armed --> Normal: an entry bit pressed for 20 polls, store record
  Normal --> Normal: light = stored setting while usb_active
```

Data flow per 1 ms tick in `main.c`:

```mermaid
flowchart TB
  BTN[buttons_poll image] --> LB[light_boot_tick]
  ADC[adc block if new] --> LB
  LB -->|state, hue, level| COL[light_rgb]
  USB[usb_active] --> OUT{active?}
  COL --> OUT
  OUT -->|yes| PWM[led_pwm_set]
  OUT -->|no| OFF[led_pwm_set 0,0,0]
  LB -->|store request once| ST[light_store_append via flash ops]
  LB -->|normal?| GATE[app_set_active usb_active and normal]
  BTN --> APP[app_tick]
```

### Assumptions

- A 16 KB sector erase stalls flash fetches for typically a few hundred ms. It happens at most once per 2048 stores, from the main loop, while the operator is pressing the exit button. The OTG core NAKs on its own during the stall, so the host sees a short pause, not a disconnect.
- A one-count pulse at 42 MHz is 24 ns. With the slowest slew it may not fully turn the LED on, so the bottom few counts may be non-linear. The default level sits well above that.

### Sequencing

U1 first (generated constants), then U2 and U3 in either order, then U4, then U5 and U6, then U7.

---

## Implementation Units

### U1. Light sources in profiles.toml and the generator

- **Goal:** name the hue and level pots in the layout file and emit them to the firmware header.
- **Requirements:** R8, R3.
- **Dependencies:** none.
- **Files:** `profiles.toml`, `tools/profiles/generate.py`, `tools/profiles/tests/test_generate.py`, `tools/tests/conftest.py`.
- **Approach:**
  1. Add `[global.light]` with `hue_source` and `level_source`, each with a provisional comment citing KTD8 and the stock CC toggle inference.
  2. Validate per KTD8 inside `validate_layout`, collecting issues like the existing checks.
  3. Emit the two rank defines in `render_header`. Add them to the JSON output only if `render_json` already carries global settings.
  4. Add the same `[global.light]` table to the two inline profile fixtures that existing tests validate: `VALID_PROFILE_TEXT` in `test_generate.py` and the profile in `tools/tests/conftest.py` (the deskHPSDR injector calls `validate_layout`).
- **Patterns to follow:** the `pa5_reserved` check and the `[global.pot]` defines in `generate.py`.
- **Test scenarios:**
  - The committed `profiles.toml` validates and the header carries both rank defines with values 8 and 9.
  - A light source that is also a `[[control]]` source is rejected with a message naming the source.
  - `adc_rank_3` as a light source is rejected when `pa5_reserved = true`.
  - Equal hue and level sources are rejected.
  - A light source that is not `adc_rank_N`, or N outside 1-9, is rejected.
  - A missing `[global.light]` table is rejected.
- **Verification:** `uv run tools/profiles/generate.py validate` passes with coverage unchanged (Thetis 12/12, deskHPSDR 11/12).

### U2. Colour and pot mapping

- **Goal:** pure maths from pot raw values to hue and level, and from hue and level to three 12-bit duties.
- **Requirements:** R2, R4, R6, R8.
- **Dependencies:** none.
- **Files:** `firmware/lib/light.h`, `firmware/lib/light.c`, `tests/test_light.c`.
- **Approach:** implements KTD3 and KTD4. One function maps raw to hue, one maps raw to level with the rail bands, one maps hue and level to `{red, green, blue}` duties. The default setting (white, level 24) and the PWM top value are constants in `light.h`.
- **Patterns to follow:** `firmware/lib/pot_filter.c` for the rail band arithmetic, and the module header style that states the rules first.
- **Test scenarios:**
  - Level 0 gives all three duties 0 for any hue.
  - Level 255 with white gives 4095 on all three channels.
  - Level 1 with white gives 1 on each channel, not 0.
  - Hue 0 gives red only, hue 512 green only, hue 1024 blue only, at full level.
  - Hue 256 gives equal red and green.
  - Duty is monotonic in level for a fixed hue across 0-255.
  - Raw 0 and raw in the bottom rail band give level 0; raw in the top band gives 255.
  - Raw at the start of the top 8 % of travel gives white; raw just below gives hue 1535 or less.
  - The default setting gives equal duties near 0.9 % of 4095.
- **Verification:** `test_light` passes in `ctest`.

### U3. Settings record log

- **Goal:** find the last valid setting in a flash region and append a new one, through injected flash operations.
- **Requirements:** R11, R13, R14.
- **Dependencies:** none.
- **Files:** `firmware/lib/light_store.h`, `firmware/lib/light_store.c`, `tests/test_light_store.c`.
- **Approach:** implements KTD2. The module takes a read-only base pointer, a size, and two callbacks (erase region, program words). It never touches registers. Load returns the newest valid record or "none". Append writes after the last non-erased slot, erases first when full, reads the record back, and reports success.
- **Patterns to follow:** the callback style of `midi_queue_drain()` in `firmware/lib/midi_queue.h`.
- **Test scenarios:**
  - An all-`0xFF` region loads "none".
  - One appended record loads back with the same hue and level.
  - Three appends load the third.
  - A record with a flipped bit after a valid one loads the earlier valid one.
  - A region filled with non-record bytes (stock code) loads "none", and the next append erases then writes at slot 0.
  - A full region of valid records triggers an erase on the next append, which lands at slot 0.
  - A program callback that fails makes append report failure and leaves the previous record loadable.
  - Hue 1536 (white) and level 0 round-trip.
- **Verification:** `test_light_store` passes in `ctest`.

### U4. Boot-mode state machine and app wiring

- **Goal:** decide entry, follow the pots, detect exit and request the store, as a pure module.
- **Requirements:** R7, R8, R9, R10, R11, R12.
- **Dependencies:** U1, U2.
- **Files:** `firmware/lib/light_boot.h`, `firmware/lib/light_boot.c`, `firmware/lib/app.h`, `firmware/lib/app.c`, `tests/test_light_boot.c`.
- **Approach:**
  1. Implement KTD6: `light_boot_init(stored or default setting, config)` and `light_boot_tick(image, adc block or NULL)`, returning state, current hue and level, and a one-shot store request.
  2. Add `app_light_config()` in `app.c` that fills the config from `control_table.h` (ranks, debounce polls, hysteresis, rail clamp), per KTD8.
- **Patterns to follow:** `firmware/lib/debounce.c` for consecutive-poll counting and the bus-fault rule; `pot_filter` for baseline-then-hysteresis.
- **Test scenarios:**
  - No button held for the first 20 polls goes to normal and never requests a store.
  - A bit held for 20 polls enters boot. Covers AE5: no state in boot has MIDI-side output, checked at the `app` level in U6.
  - A bit held for 19 polls then released goes to normal.
  - 20 consecutive bus-fault polls (bits 0-15 all set) go to normal.
  - Bus-fault polls mixed with a held direct GPIO bit (16-23) still enter boot through that bit.
  - Bit 22 held with bit 18 enters boot through bit 18 only.
  - In boot, hue and level stay at the stored values until a pot moves by the hysteresis, then follow it.
  - Covers AE3. In boot, the hue moved and no exit press: no store request is ever raised.
  - Covers AE2. Entry bit released for 20 polls, then pressed for 20 polls: one store request with the live hue and level, state normal.
  - Entry bit still held from plug-in for a long time: no exit until it has been released.
  - A different, non-entry bit pressed in boot: no exit.
  - Covers AE4. Level pot in the bottom rail band at exit: store request with level 0.
- **Verification:** `test_light_boot` passes in `ctest`, and `test_app` still passes unchanged.

### U5. Drivers: LED PWM, flash operations, linker

- **Goal:** drive the two RGB zones from timer PWM and give `light_store` real erase and program operations on sector 3.
- **Requirements:** R1, R2, R4, R5, R13.
- **Dependencies:** U3.
- **Files:** `firmware/src/led_pwm.h`, `firmware/src/led_pwm.c`, `firmware/src/flash_store.h`, `firmware/src/flash_store.c`, `firmware/linker/stm32f401xc.ld`.
- **Approach:**
  1. `led_pwm_init()`: TIM1 and TIM3 per KTD4, PWM mode 1 with preload, TIM1 `BDTR.MOE` set, outputs at 0. Then switch PA8-PA10 to AF1 and PC7-PC9 to AF2 at low speed. `led_pwm_set(r, g, b)` writes the same duties to both zones, in the green, red, blue channel order of `docs/hardware.md`.
  2. `flash_store.c`: unlock, `PSIZE` x32, sector 3 erase, word program, wait on `BSY`, check the `SR` error flags, flush the data cache after an erase (RM0368), lock. Expose the two callbacks `light_store` expects.
  3. Linker: `FLASH` length 48K, a `SETTINGS` region at `0x0800C000` of 16K, and start and size symbols for `flash_store.c`.
- **Patterns to follow:** register style of `firmware/src/adc.c` and `firmware/src/jog_exti.c`; the `pin_output_low()` BSRR-first ordering in `main.c`.
- **Test expectation:** none on the host. These are register drivers. The target build and the on-console checks in the Verification Contract cover them.
- **Verification:** the target build links, and `--print-memory-usage` shows `FLASH` below 48 KB and `SETTINGS` at 0 bytes used.

### U6. main.c integration

- **Goal:** run boot mode, the light output and the store from the main loop without changing MIDI behaviour.
- **Requirements:** R1, R3, R5, R9, R10, R12, R13.
- **Dependencies:** U4, U5.
- **Files:** `firmware/src/main.c`.
- **Approach:**
  1. Keep `idle_pins_init()` driving the LED pins low until `led_pwm_init()` takes them over, after `clock_init()` succeeds.
  2. Load the stored setting with `light_store`, falling back to the R6 default, and initialise `light_boot`.
  3. In each tick: feed `light_boot`, gate the app per KTD7, run `app_tick` with zero jogs and no ADC block outside the normal state, and run the store once on request.
  4. On every pass, set the PWM to the current setting when `usb_active()` is true and to 0 otherwise, writing only on change (KTD5).
  5. Update the file header and the KTD13 comment to say what changed.
- **Patterns to follow:** the existing tick structure and `_Static_assert` checks in `main.c`.
- **Test expectation:** none on the host. `main.c` is target-only. U4's tests cover the logic and the Verification Contract covers the console checks.
- **Verification:** the target build is clean with no new warnings.

### U7. README and project notes

- **Goal:** tell the operator how to set the light, and keep the project notes accurate.
- **Requirements:** R15.
- **Dependencies:** U6.
- **Files:** `README.md`, `CLAUDE.md`, `docs/hardware.md`.
- **Approach:**
  1. `README.md`: a short "Night light" section with entry, the two pots (ADC ranks 8 and 9, inferred to be knobs, provisional), white at the top of the hue pot, level fully down means off, and how to leave. Remove the "base lighting stays off" limitation. Note that restoring the stock backup clears the setting.
  2. `CLAUDE.md`: add the new modules to the state paragraph and the path table. State that sector 3 holds the setting, and change the custom firmware sequence so the pre-flash compare covers `0x08000000-0x0800BFFF` only, because sector 3 differs from any image once a setting is stored.
  3. `docs/hardware.md`, "RGB base lighting": one line that the custom firmware drives the zones at 12-bit PWM, with the LED polarity marked inferred.
- **Test expectation:** none -- documentation only.
- **Verification:** the README covers every point in R15.

---

## Verification Contract

| Gate | Command or check | Proves |
|---|---|---|
| Host tests | `cmake -S . -B build-host -DSTARLIGHT_HOST_TESTS=ON -G Ninja`, `cmake --build build-host`, `ctest --test-dir build-host` | U2, U3, U4 logic; the existing 9 suites unchanged |
| Tool tests | `uv run --with pytest pytest tools` | U1 generator rules; the existing 60 tests pass, with only the two shared fixtures gaining `[global.light]` |
| Coverage | `uv run tools/profiles/generate.py validate` | Thetis 12/12, deskHPSDR 11/12 unchanged |
| Target build | `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -G Ninja`, `cmake --build build` | U5, U6 compile and link; image below 48 KB |
| On console (user) | Flash per `CLAUDE.md`, then AE1-AE6 with `tools/midilog.py` from `~/starlight` | R1-R14 on hardware |
| On console (user) | HF receiver at the desk, light at full white, then off | No added PWM noise (Success Criteria) |
| On console (user) | Bass/Filter + plug still enumerates as `0483:df11` | Recovery path intact |

---

## Definition of Done

- U1-U7 are implemented, and every gate above that runs on the host or in the target build passes.
- No existing test was changed to pass, except where a unit names the change.
- The plan's flash commands are handed to the user. Nothing was flashed by the implementing session.
- No dead code or abandoned approaches are left in the diff.
