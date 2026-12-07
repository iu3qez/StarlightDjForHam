---
title: Step 1 MIDI message set and jog output - Plan
type: feat
date: 2026-09-22
topic: step1-midi-message-set
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-brainstorm
execution: code
deepened: 2026-09-22
---

# Step 1 MIDI message set and jog output - Plan

## Goal Capsule

- **Objective:** IU3QEZ operates deskHPSDR (primary) and Thetis (secondary) from the Starlight with no mouse for the 12 functions in `docs/functions.md`, except break-in in deskHPSDR until upstream adds a MIDI action for it.
- **Means:** a new firmware that emits one MIDI message set, plus host mapping files generated from one layout description.
- **Product authority:** `STRATEGY.md` (track "Host interface", step 1 clean MIDI) and the decisions in this document. SSB/CW profiles, CAT over USB and the latency histogram are not active scope.
- **Open blockers:** none for implementation. Before the first flash, the Bass/Filter input must be identified (see Risks & Dependencies, P1).
- **Execution profile:** host-testable logic and tooling first, then firmware drivers, then on-hardware bring-up. Every flash follows the `CLAUDE.md` flashing rule.
- **Stop conditions:** stop and ask before any flash or `dfu-util` write. Stop before the first flash if P1 is unresolved. Stop and report if evidence shows a settled decision cannot work.
- **Who finishes:** `ce-work` builds U1-U11 and runs the host tests. IU3QEZ performs every flash and the on-hardware checks, and files the upstream issue from the U10 draft.

---

## Product Contract

### Summary

The first MIDI build of the custom Starlight firmware enumerates as `StarlightDjForHam` and puts all 12 functions on the console in one flat layout. A single `profiles.toml` describes that layout. It generates the firmware's control table, a Thetis `.m2c` mapping file, and the input for a script that injects the same mapping into deskHPSDR's props file. The jogs send one-step relative values accelerated in firmware, and the pots send 7-bit absolute values.

### Problem Frame

The stock firmware's MIDI output does not suit ham software. The jog velocity filter needed a byte patch. The PA4 control leaks into PA5 (ch 1 CC 4), and the leaked CC has to be left unbound. Every analog control is sent as a 14-bit pair that no host combines. A FlexRadio user of this same console reported the stock jog sending only 1 and 127 and the tuning jumping, and fixed sensitivity on the host with extra tools.

The two target hosts read MIDI differently. Thetis accepts a relative wheel value only when it is above 125 (clockwise) or below 3 (anticlockwise), and moves one step per accepted message. deskHPSDR maps configurable value bands to 1, 4 or 16 steps. deskHPSDR has no importable mapping file: mappings live in its props file and are normally created with its learn dialog. Thetis imports `.m2c` files. Thetis also has hardcoded handling for a device named "DJControl Starlight" that drops specific stock-firmware notes.

### Key Decisions

- KD1. **One message set for both hosts; only the host mapping files differ.** (session-settled: user-directed - chosen over a per-host message variant and over deskHPSDR only: one firmware behaviour to test, host differences stay in configuration.) Governs R4, R14, R15.
- KD2. **Jog acceleration is done in firmware by message count.** (session-settled: user-directed - chosen over no acceleration and over two CCs with different step sizes: Thetis drops any value outside 0-2 and 126-127, so neither host can carry acceleration in the value.) Governs R5, R6.
- KD3. **One flat layout; no profile switching in this build.** (session-settled: user-directed - chosen over profile selection at plug-in and over live switching: a replug may force re-enabling the MIDI device in each host, and all 12 functions fit without layers.) Governs R3.
- KD4. **deskHPSDR receives its mapping through a script that injects it into the props file.** (session-settled: user-directed - chosen over entering the mapping once with the deskHPSDR learn dialog: deskHPSDR has no import.) Governs R15.
- KD5. **The USB device name is `StarlightDjForHam`.** (session-settled: user-directed - chosen over keeping "DJControl Starlight": Thetis matches that name and drops notes the new layout may use.) Governs R1.
- KD6. **Step 1 is a new firmware, with no stock-image boot layer and no stock-patch emitter path.** (session-settled: user-directed - chosen over keeping the stock image as a boot layer in sectors 0-4, and over hooking the stock send functions: both judged unneeded complication.) Governs R2.
- KD7. **Metric checks are advisory.** (session-settled: user-directed - chosen over a grader used as an acceptance gate: testing on real hardware is slow.) Governs R18.
- KD8. **Filter width is two buttons, not a pot.** (session-settled: user-approved - proposed with the trade-off shown: neither host accepts an absolute filter-width control, and deskHPSDR filter actions are keys or wheels only.) Governs R3.
- KD9. **Pots send 7-bit values only.** No host combines 14-bit CC pairs, so an LSB would only double the message rate. Governs R9.
- KD10. **The latency histogram is deferred.** (session-settled: user-directed - left out of the first build when the first-build set was chosen.) The VFO latency metric stays operator judgement in this build.
- KD11. **DFU is entered only by holding Bass/Filter at plug-in.** (session-settled: user-directed - chosen over adding a runtime button chord as a second DFU path: two entry paths caused confusion.) Governs R2.

### Requirements

**Device identity and recovery**

- R1. The console enumerates as a class-compliant USB MIDI device named `StarlightDjForHam`.
- R2. Holding Bass/Filter while plugging in enters the ST ROM DFU bootloader, as on the stock firmware.

**Layout**

- R3. One layout makes all 12 functions reachable with no layer, no SHIFT and no mode: jog A drives VFO, jog B drives RIT, three pots drive transmit power, CW WPM and AGC gain, and buttons drive filter width down, filter width up, APF, SNB, NB, NR, CW Spot, AGC mode and break-in.
- R4. The firmware emits the same bytes whichever host is listening.

**Jogs**

- R5. Every jog message is a one-step relative CC value: 127 for clockwise, 1 for anticlockwise.
- R6. Below a speed threshold the jog emits one message per decoded count, and above it several messages per count, with thresholds and multipliers taken from `profiles.toml`.
- R7. A single one-count reversal with the wheel at rest emits nothing.
- R8. Slow jog movement is never dropped, with or without a hand on the wheel.

**Pots**

- R9. Each pot sends an absolute 7-bit CC value, MSB only.
- R10. A pot that is not being moved emits no messages.
- R11. Each pot reaches 0 and 127 across its physical travel.

**Buttons**

- R12. Each button sends note on at press and note off at release, on channels and notes defined in `profiles.toml`.

**Layout description and host files**

- R13. `profiles.toml` is the single description of which physical control drives which function with which message, and the firmware control table is generated from it.
- R14. A Thetis `.m2c` file generated from `profiles.toml` imports through Thetis's Midi2Cat import dialog and binds every function in R3.
- R15. The deskHPSDR injection script writes the mapping from `profiles.toml` into one radio's props file, including wheel bands that read 127 as one step right and 1 as one step left.
- R16. The injection script refuses to run while deskHPSDR is running, keeps a backup of the props file, and leaves `property_version` unchanged.
- R17. Function coverage per host is computed from `profiles.toml` against `docs/functions.md`: 12/12 for Thetis and 11/12 for deskHPSDR.

**Upstream and metrics**

- R18. Captures and metric checks for silence when idle and full travel are advisory: no flash, merge or next step waits on them.
- R19. One upstream issue to deskHPSDR asks for a MIDI key action for CW break-in, which today is only a checkbox in the CW menu.

```mermaid
flowchart TB
  T[profiles.toml] --> F[firmware control table]
  T --> M[Thetis .m2c file]
  T --> I[deskHPSDR injection script input]
  T --> C[coverage per host]
  I --> P[deskHPSDR props file, one radio]
```

### Acceptance Examples

- AE1. **Covers R5, R6.** Given the jog turned slowly clockwise, when it moves 10 decoded counts, then 10 messages with value 127 are sent. Given it spun above the threshold, when it moves 10 counts, then the multiplier from `profiles.toml` times 10 messages are sent.
- AE2. **Covers R7, R10.** Given hands off the console, when the optical sensor dithers on one edge and produces +1 then -1, then no message is sent.
- AE3. **Covers R8.** Given a hand resting on the jog edge without touching the top, when the jog is turned slowly, then every count produces its message.
- AE4. **Covers R16.** Given deskHPSDR is running, when the injection script is started, then it stops with a message and the props file is unchanged.
- AE5. **Covers R14, R17.** Given the generated `.m2c` imported into Thetis, when each of the 12 functions is operated from the console, then each one acts in Thetis.

### Success Criteria

- The four `STRATEGY.md` metrics are observed on this build: silence when idle and full travel pass on a capture, function coverage matches R17, and VFO latency is not perceptibly laggy in operator judgement. deskHPSDR applies VFO changes at most every 100 ms, so any lag below that is on the host side.
- A QSO can be worked in deskHPSDR with the mouse used only for break-in.

### Scope Boundaries

**Deferred for later**

- SSB and CW profiles and any profile switching. `STRATEGY.md` names both profiles "to begin with", and that line needs updating to match this build.
- Firmware latency histogram over SysEx.
- CAT over USB and a CDC interface (step 2).
- CW paddle, key line and keyer (phase 2).

**Outside this build**

- Host-driven LED feedback. deskHPSDR never sends MIDI out.
- Any change to deskHPSDR or Thetis source. A missing capability becomes an upstream issue (R19).
- Soft takeover and pickup logic, which is not needed without profile switching.

### Dependencies / Assumptions

- The jog decodes 480 counts per revolution, as assumed by the deskHPSDR ANDROMEDA code. This is unmeasured, and R6 thresholds are tuned once it is measured.
- The deskHPSDR props key format (`midi[%d].entry[%d]...`, `midi_menu.c:1116`) stays stable across deskHPSDR versions. A change breaks R15 until the script is updated.
- Which physical pot and button sits on which ADC rank or input bit is only partly known (`docs/hardware.md`, open question 7). R3 assigns functions to control types, and the physical choice is made when the identity is known.

### Outstanding Questions

**Deferred to Implementation**

- Which three pots and which buttons carry the R3 functions. `profiles.toml` keys controls by hardware source (KTD6), and the physical labels are filled in once the control-identity capture is done. PA5 carries no function until the PA5 sweep capture (KTD8).

Resolved in planning: the R6 starting values are in KTD7. The RGB base is not driven in this build (KTD13). The R19 issue also asks for a mapping import, citing the unimplemented `ReadLegacyMidiFile` (U10).

### Sources / Research

- deskHPSDR, commit `5d36ec1`: wheel bands `src/midi_layer.h:99-104`, `src/midi2.c:92-105`, band editor `src/midi_menu.c:743`; VFO 100 ms merge `src/midi3.c:66-77`; mapping storage `src/midi_menu.c:1116`; props save on exit `src/exit_menu.c:66`, `src/radio.c:3301-3303`; props file per radio `src/radio.c:1707`; version check `src/property.c:131-135`; action table `src/actions.c:77-283`, AGC cycle `src/actions.c:532-543`; break-in checkbox `src/cw_menu.c:183-189`.
- Thetis, commit `852bf0e`: wheel values `Project Files/Source/Console/Midi2CatCommands.cs:1206-1208`; tune-step throttle `console.cs`, `midi_messages_per_tune_step`; device quirks `Midi2Cat/Midi2Cat.IO/MidiDevice.cs:111`, `:683-686`; `.m2c` import `Midi2Cat.IO/MidiDeviceSetup.cs:894-923`; break-in actions `CatCmdDb.cs:318-321`.
- FlexRadio Community thread 8026804, stock Starlight with SmartSDR.
- `docs/hardware.md`, `docs/functions.md`, `STRATEGY.md`; `~/starlight/PINOUT.md` for the stock CC and note tables.
- `docs/ideation/2026-09-22-open-ideation.html`, ideas I1 and I2.

**Product Contract preservation:** changed: KD11 added (DFU single entry path, session-settled at planning). Outstanding Questions resolved in place. No R, AE or scope change.

---

## Planning Contract

### Key Technical Decisions

- KTD1. **Firmware in C with TinyUSB, ST CMSIS device headers and the LL drivers, built with CMake and Homebrew `arm-none-eabi-gcc`.** (session-settled: user-directed - chosen over Rust with Embassy and over C with libopencm3: TinyUSB's DWC2 driver and MIDI class cover the F401 OTG_FS core, the ROM DFU jump is a known C pattern, and embedded C is the owner's existing skill.)
- KTD2. **Third-party code is vendored as git submodules pinned to tags:** TinyUSB (latest 0.x release at implementation time), `cmsis-device-f4`, CMSIS core, and `stm32f4xx-hal-driver` for its LL subset only. Pinning makes a build reproducible, and no vendor code is modified.
- KTD3. **All decision logic lives in hardware-independent C modules under `firmware/lib/` with no CMSIS include.** The same sources compile for the target and for a host test build with CTest and Unity. Drivers under `firmware/src/` only move bytes between registers and these modules.
- KTD4. **Boot reads Bass/Filter before any clock, USB or peripheral init, and a held button jumps to the ROM bootloader at `0x1FFF0000`.** Reading from reset state avoids a deinit sequence. The minimum steps, on the 16 MHz HSI:
  1. Enable the GPIO port clock.
  2. Set the stock pull on the Bass/Filter pin, because pins float at reset.
  3. Busy-wait a few microseconds, then sample several times.
  4. Enable the SYSCFG clock (`APB2ENR.SYSCFGEN`), write `SYSCFG_MEMRMP` to map system memory, and disable the GPIO clock again.
  5. Load the stack pointer and reset vector from `0x1FFF0000`, and jump.

  If P1 puts Bass/Filter on the SPI expander, the minimal read repeats the full stock expander init, because an MCU reset does not reset the expander. SPI1 and GPIO are then reset through the RCC reset registers before the jump. Implements KD11 (Governs R2).
- KTD5. **The linker script targets 256 KB flash (STM32F401RC).** The same image runs on an RE part, so the open RC/RE question does not block the build.
- KTD6. **Control numbering:** all messages on MIDI channel 1, with one number per physical control, unique across notes and CCs. Thetis keys a generic device's mappings on that number alone (`MidiDevice.cs:59-60`). The generator rejects numbers 32-63 for notes and CCs alike, because Thetis's 14-bit filter drops both (`MidiDevice.cs:667` tests the number before the status byte). It also rejects CC 120-127 (channel mode messages) and duplicate numbers. `profiles.toml` names each control by hardware source: jog A or B, ADC rank 1-9, or stock button image bit 0-23 (`docs/hardware.md`, "Buttons"). Bit 22 is rejected as a duplicate of PB1 at bit 18.
- KTD7. **Jog pipeline:**
  1. 4x Gray-code transition-table decode in the EXTI handlers. Invalid transitions count 0. EXTI is forced by the pins: timer encoder mode needs CH1 and CH2 of one timer, and on the F401 PD2 has only TIM3_ETR, PC11 and PC5 have no timer channel, and PB10 is TIM2_CH3.
  2. Rest rule for R7: after 50 ms with no count while moving, the wheel is at rest. From rest, counts are held until the net count reaches 2 in one direction, then both counts are emitted. Held counts do not time out; they clear only when the net count returns to 0, so a very slow genuine turn is never lost (R8).
  3. Acceleration for R6: the interval between counts, smoothed over the last 4 counts, selects a multiplier. Each band has separate rising and falling thresholds. Starting values, stored in `profiles.toml`: ×1 above 2.5 ms, ×2 from 2.5 ms down to 1.0 ms, ×4 below 1.0 ms, and each falling threshold 20 % longer than its rising one. At 480 counts per revolution, 1 rev/s is 2.08 ms per count. A hand on the jog top multiplies the band multiplier by a touch factor: `docs/plans/2026-12-07-1950-feat-touch-jog-speed-plan.md`.
  4. A reversal while moving resets the multiplier to ×1 and enters the arming rule of step 2 in the new direction. The opposite count is held until the net count reaches 2 that way, and returns to rest if it nets to 0. Edge dither right after a turn is therefore absorbed like dither from rest.
  5. Each jog keeps a pending signed message count. When the USB queue is full, new steps add to it, so no step is dropped. The pending count is capped at 512 messages, so a stalled host cannot cause a large overshoot later. Each jog may send at most 8 messages per 1 ms tick, so jog A cannot starve jog B. Queued notes go out before the jog backlog.
- KTD8. **Pot pipeline:** sample time 480 cycles on every channel, with ADCCLK at 21 MHz (at most 36 MHz allowed). One conversion then takes about 23.4 us and one 9-channel scan about 211 us, so a 32-scan block averages over about 6.8 ms. ADC1 runs in continuous scan mode with circular DMA and half-transfer and transfer-complete interrupts on a double buffer, replacing the stock re-arm after every scan. The block average gives a 16-bit value, and the 7-bit output is value >> 9. A new value is sent only when the raw value differs from the raw value at the last send by at least 256 counts. The bottom and top 1.5 % of raw travel clamp to 0 and 127. No value is sent at USB mount. ADC rank 3 (PA5) is left unassigned until the PA5 sweep capture.
- KTD9. **Button pipeline:** one 24-bit stock-layout image per 1 ms poll, carrying 23 distinct inputs: the expander word plus the 7 direct GPIO lines. At start-up the firmware runs the stock expander init from `FUN_080074a0` once: writes `0x0000` and `0x0041`, two 16-bit words read back, with the same SPI1 mode, prescaler and PB8 chip-select timing. Each poll then copies the stock per-poll read from `FUN_08007d80`: one 16-bit SPI1 read, inverted. Debounce is symmetric at 20 ms. The buttons are active low, so a raw expander word of `0xFFFF` is the normal all-released state. Only a raw `0x0000`, all 16 pressed at once, is treated as a bus fault and ignored. A button already pressed at USB mount emits nothing until it has been released once.
- KTD10. **`profiles.toml` is turned into a C header at build time by a Python script run through `uv`, invoked from CMake.** (session-settled: user-approved - chosen over a generated header committed to the repo: one source, and the header cannot go stale.) The same script produces the Thetis file, the deskHPSDR injection input and the coverage report.
- KTD11. **Thetis output:** the table name is `StarlightDjForHam step1 v<N>`, with a version number and no `-`. Thetis hides imported tables whose name contains `-`, and never overwrites on name clash. The XML carries an inline `xs:schema`, as Thetis's own `WriteXml(WriteSchema)` does, so integer columns import as integers. Break-in maps to `CWBreakIn`. `MidiMessagesPerTuneStep` must stay at 1, and the import note says so.
- KTD12. **The deskHPSDR injection script works on an explicit props path** and runs these steps in order:
  1. Refuse while a process named `deskhpsdr` is running.
  2. Refuse unless the file has `property_version=3.00`.
  3. Abort, listing each number and its existing entries, if a layout number already has an entry that differs from the entry this layout generates. The props file records no owning device per entry (`midi_menu.c:1090-1141`), and deskHPSDR rebuilds the file from memory on exit, so a marker key would not survive. Identical content therefore counts as already injected. `--replace` skips the abort after printing the differing entries.
  4. Write a timestamped backup.
  5. Remove every existing `midi[N]` block for this layout's numbers, and write them again.
  6. Add the device name to the first free `mididevice[]` slot, if absent.
  7. Write through a temporary file and a rename.

  `--restore` puts back the latest backup. The device name comes from `profiles.toml`, and is filled in with the port name deskHPSDR logs at start-up.
- KTD13. **USB and LEDs:** VBUS sensing is off, because PA9 drives LED PWM. While the device is not mounted or is suspended, input events are discarded and the jog pending counts are cleared, so nothing bursts out on resume. Incoming MIDI is read and discarded. TIM1 and TIM3 are not started, so the RGB base stays dark in this build. The LED pins (PA8-PA10, PC7-PC9) are driven low as plain outputs, and the codec control line PB2 is driven low as on the stock firmware.
- KTD14. **Timing and concurrency:**
  - Timestamps come from TIM5, a free-running 32-bit timer at 1 MHz (PSC 41 from 42 MHz), read with wrap-safe unsigned subtraction. DWT CYCCNT was rejected, because attaching a debugger can reset it.
  - SysTick gives the 1 ms tick for the button poll, the 50 ms rest timeout and the per-jog message budget.
  - The EXTI handlers only decode and push the direction and timestamp into a single-producer single-consumer ring per wheel. On overflow they fold the step into a signed counter. The rest rule, the acceleration and `midi_queue` run in the main loop only, so they need no critical section.
  - Jog A is served by EXTI2 and by the shared EXTI15_10 vector, and jog B by EXTI9_5 and EXTI15_10. All three jog vectors get the same highest preemption priority, and the shared handler checks both pending bits. Below them: DMA2 stream 0, then OTG_FS, then SysTick.
  - The main loop calls `tud_task` on every pass, and runs the per-tick work when the tick flag is set.
  - Whether TinyUSB's `OPT_OS_NONE` build needs a millisecond time hook is checked in the pinned source. If it does, the hook is fed from SysTick.
  - The pure modules take configuration structs. Only `app.c` and `main.c` include the generated `control_table.h`.

### High-Level Technical Design

Data flow from the controls to the USB endpoint. Pure modules (KTD3) are the middle column.

```mermaid
flowchart TB
  subgraph Drivers
    EX[EXTI jog A/B]
    AD[ADC1 + DMA2 scan]
    SP[SPI1 expander + GPIO poll]
  end
  subgraph Pure_logic
    QD[quadrature decode]
    JR[rest rule + acceleration]
    PF[pot filter]
    DB[debounce + mount gate]
    MQ[message queue with per-jog pending count]
  end
  EX --> QD --> JR --> MQ
  AD --> PF --> MQ
  SP --> DB --> MQ
  CT[generated control table] --> JR
  CT --> PF
  CT --> DB
  MQ --> TU[TinyUSB MIDI IN endpoint]
```

Boot sequence (KTD4, KD11):

```mermaid
flowchart TB
  R[reset] --> B{Bass/Filter held?}
  B -->|yes| J[remap system memory, load MSP and reset vector from 0x1FFF0000, jump]
  B -->|no| C[clock 84 MHz from HSE]
  C --> U[USB, ADC, EXTI, SPI init]
  U --> L[main loop: tud_task, 1 ms poll, drain queue]
```

Jog state per wheel (KTD7):

```mermaid
stateDiagram-v2
  [*] --> Rest
  Rest --> Arming: count
  Arming --> Rest: net count back to 0
  Arming --> Moving: net count reaches 2 in one direction, emit 2
  Moving --> Moving: count, emit multiplier messages
  Moving --> Arming: reversal, multiplier back to x1, hold the opposite count
  Moving --> Rest: 50 ms idle
```

### Output Structure

```text
CMakeLists.txt
cmake/arm-none-eabi.cmake
profiles.toml
firmware/
  linker/stm32f401xc.ld
  include/tusb_config.h
  lib/        app, quadrature, jog_filter, jog_accel, pot_filter, debounce, midi_queue, boot_decision (.c/.h, no CMSIS)
  src/        main.c, boot.c, clock.c, usb.c, usb_descriptors.c, jog_exti.c, adc.c, buttons.c
third_party/  tinyusb, cmsis-device-f4, cmsis-core, stm32f4xx-hal-driver (submodules)
tests/        CMakeLists.txt, test_*.c, unity (submodule)
tools/
  profiles/   generate.py, thetis_m2c.py, tests/
  deskhpsdr_inject.py
  tests/      test_deskhpsdr_inject.py, fixtures/
docs/
  upstream/deskhpsdr-cw-breakin.md
  host-setup.md
```

---

## Implementation Units

| U-ID | Title | Key files | Depends on |
|---|---|---|---|
| U1 | Build scaffold, toolchain and host test harness | `CMakeLists.txt`, `cmake/arm-none-eabi.cmake`, `tests/CMakeLists.txt` | none |
| U2 | Layout file and generator | `profiles.toml`, `tools/profiles/generate.py` | U1 |
| U3 | Boot, clock and DFU entry | `firmware/src/boot.c`, `firmware/lib/boot_decision.c` | U1, P1 |
| U4 | USB MIDI device and message queue | `firmware/src/usb_descriptors.c`, `firmware/lib/midi_queue.c` | U1, U3 |
| U5 | Jog decode, rest rule and acceleration | `firmware/lib/quadrature.c`, `jog_filter.c`, `jog_accel.c`, `firmware/src/jog_exti.c` | U4 |
| U6 | Pot acquisition and filter | `firmware/lib/pot_filter.c`, `firmware/src/adc.c` | U4 |
| U7 | Button acquisition and debounce | `firmware/lib/debounce.c`, `firmware/src/buttons.c` | U4 |
| U8 | Thetis mapping file | `tools/profiles/thetis_m2c.py` | U2 |
| U9 | deskHPSDR injection script | `tools/deskhpsdr_inject.py` | U2 |
| U10 | Upstream issue draft and project docs | `docs/upstream/deskhpsdr-cw-breakin.md`, `docs/host-setup.md`, `CLAUDE.md` | U1, U8, U9, U11 |
| U11 | Firmware integration and main loop | `firmware/lib/app.c`, `firmware/src/main.c` | U3, U4, U5, U6, U7 |

### U1. Build scaffold, toolchain and host test harness

- **Goal:** one CMake project that builds the firmware `.bin` for the STM32F401 and, separately, the host test binaries.
- **Requirements:** enables all R; KTD1, KTD2, KTD3, KTD5.
- **Dependencies:** none.
- **Files:** `CMakeLists.txt`, `cmake/arm-none-eabi.cmake`, `firmware/linker/stm32f401xc.ld`, `.gitmodules`, `third_party/`, `tests/CMakeLists.txt`, `tests/test_smoke.c`, `pyproject.toml`.
- **Approach:**
  1. Add the submodules pinned to tags (KTD2), including Unity.
  2. Write a toolchain file for `arm-none-eabi-gcc` with Cortex-M4F flags.
  3. Use `startup_stm32f401xc.s` and `system_stm32f4xx.c` from `cmsis-device-f4`.
  4. Write the linker script by hand: flash at `0x08000000`, 256 KB, and 64 KB of RAM.
  5. Make the target build produce an ELF and a raw `.bin`.
  6. Add a host build switch that compiles only `firmware/lib/` and `tests/`.
- **Execution note:** this is scaffolding. Prove it with a clean target build and a passing host smoke test, not with unit coverage.
- **Patterns to follow:** `slemanz/tinyusb-examples`, for the F411 Black Pill layout.
- **Test scenarios:** Test expectation: none -- scaffolding, apart from the smoke test that proves the harness runs.
- **Verification:** the target build yields a `.bin` under 256 KB. The host build runs `ctest` with one passing test.

### U2. Layout file and generator

- **Goal:** `profiles.toml` describes the flat layout, and one script validates it and generates the firmware header, the coverage report and the inputs for U8 and U9.
- **Requirements:** R3, R4, R9, R12, R13, R17; KTD6, KTD10.
- **Dependencies:** U1.
- **Files:** `profiles.toml`, `tools/profiles/generate.py`, `tools/profiles/tests/test_generate.py`, a CMake custom command in `CMakeLists.txt`.
- **Approach:**
  1. Each control row has these fields: `source`, `label`, `function` (from `docs/functions.md`), `kind` (jog, pot or button), `number`, `desk_action` (a deskHPSDR `ActionTable` short string), `thetis_cmd` (a `CatCmd` name) and an optional `desk_wheel_bands`.
  2. A global section holds `device_name`, `channel` and the jog acceleration table (KTD7).
  3. The script embeds the valid action strings and command names of the pinned host commits.
  4. The CMake step writes `build/gen/control_table.h`.
  5. The coverage report follows R17. SNB/NB counts as covered only when both SNB and NB have a row.
- **Patterns to follow:** a standalone script with a PEP 723 header, run through `uv`, as in the owner's Python conventions.
- **Test scenarios:**
  - The complete layout validates and reports coverage 12/12 for Thetis and 11/12 for deskHPSDR.
  - Two rows with the same number, one a note and one a CC, are rejected with both rows named.
  - A row using CC 40, note 40, or CC 121, is rejected.
  - A button row on stock image bit 22 is rejected as a duplicate of PB1.
  - A function from `docs/functions.md` with no row makes coverage fail and names the function.
  - A `desk_action` not in the pinned action table is rejected, for example `TX_DRIVE` instead of `TXDRV`.
  - A pot row on ADC rank 3 is rejected while `pa5_reserved = true`.
  - The generated header lists every row, and running the generator twice gives the same output.
- **Verification:** the generator tests pass, and the firmware build consumes the generated header.

### U3. Boot, clock and DFU entry

- **Goal:** Bass/Filter at plug-in reaches the ROM DFU bootloader, and otherwise the core runs at 84 MHz from the 8 MHz HSE.
- **Requirements:** R2; KD11, KTD4.
- **Dependencies:** U1, and P1 before any flash.
- **Files:** `firmware/src/main.c`, `firmware/src/boot.c`, `firmware/src/clock.c`, `firmware/lib/boot_decision.c`, `tests/test_boot_decision.c`.
- **Approach:**
  1. `boot_decision` turns a raw input sample into jump or continue. It holds the P1 bit position and polarity.
  2. `boot.c` reads that input from reset state and jumps per KTD4.
  3. `clock.c` sets `FLASH_ACR` to 2 wait states before switching SYSCLK, then sets `PLLCFGR` to M8 N336 P4 Q7, the stock value `0x07415408`. That gives SYSCLK 84 MHz, APB1 21 MHz, APB2 42 MHz with ADCCLK at 21 MHz, and a 48 MHz USB clock.
  4. `clock.c` also starts TIM5 at 1 MHz and SysTick at 1 ms (KTD14).
- **Execution note:** the first flash of any image built from this unit is followed at once by the DFU re-entry check, before anything else is tested.
- **Patterns to follow:** the F4 jump sequence documented in AN2606. The stock clock values are in `docs/hardware.md`, "Clock tree".
- **Test scenarios:**
  - A sample with the Bass/Filter bit active gives the jump decision, and a sample with it inactive gives continue.
  - The polarity is honoured: an active-low line reads 0 when pressed.
  - The other buttons pressed together with Bass/Filter still give the jump decision.
  - A raw expander word of `0x0000` gives continue, when P1 places Bass/Filter on the expander.
- **Verification:** the host tests pass. On hardware: holding Bass/Filter at plug-in shows `0483:df11` in `dfu-util -l`, and plugging in without it enumerates the application.

### U4. USB MIDI device and message queue

- **Goal:** the console enumerates as `StarlightDjForHam` and sends queued MIDI events without blocking or losing jog steps.
- **Requirements:** R1, R4, R5, R12; KTD7 (queue part), KTD13.
- **Dependencies:** U1, U3.
- **Files:** `firmware/include/tusb_config.h`, `firmware/src/usb_descriptors.c`, `firmware/src/usb.c`, `firmware/lib/midi_queue.c`, `tests/test_midi_queue.c`.
- **Approach:**
  1. Configure TinyUSB for STM32F4, device mode, full speed, with the MIDI class and VBUS sensing off.
  2. Set the product string to `StarlightDjForHam`. Enumerate with VID:PID `1209:0001`, the pid.codes test ID for private builds, not the stock Hercules `06F8:0822`. A new VID:PID makes Windows create a new device instance and read the product string fresh, so neither a cached name nor the Hercules driver can bring back Thetis's Starlight handling. The serial string comes from the MCU unique ID. VID, PID and product string are recorded in `profiles.toml`.
  3. `midi_queue` holds pot and button events in FIFO order, plus one signed pending count per jog (KTD7).
  4. The main loop drains the queue into `tud_midi_packet_write` once per `tud_task` pass, within the per-jog frame budget.
  5. While the device is not mounted, events are discarded.
- **Test scenarios:**
  - One note queued with ten pending jog A steps leaves the queue as the note first, then eight value-127 CC messages in that tick and the last two in the next tick.
  - With the output closed, 50 jog A steps collapse into a pending count of +50. When it opens, 8 messages go out per frame until the count is spent.
  - Jog A pending at +40 and jog B pending at +3: both are served in the first frame.
  - Opposite steps cancel in the pending count: +5 then -3 leaves +2.
  - Events arriving before mount are discarded, and nothing is sent at mount.
- **Verification:** the host tests pass. On hardware, the macOS MIDI port list shows `StarlightDjForHam`, and `~/starlight/tools/midilog.py StarlightDjForHam` opens it.

### U5. Jog decode, rest rule and acceleration

- **Goal:** each jog produces one-step messages with the rest rule and speed-dependent message count.
- **Requirements:** R5, R6, R7, R8, R10; KTD7, KTD14.
- **Dependencies:** U4.
- **Files:** `firmware/lib/quadrature.c`, `firmware/lib/jog_filter.c`, `firmware/lib/jog_accel.c`, `firmware/src/jog_exti.c`, `tests/test_quadrature.c`, `tests/test_jog_filter.c`, `tests/test_jog_accel.c`.
- **Approach:**
  1. `jog_exti.c` configures EXTI2, 5, 10 and 11 on both edges for PD2/PC11 and PC5/PB10.
  2. It reads both phases, decodes with `quadrature`, and pushes the direction and TIM5 timestamp into the wheel's ring (KTD14).
  3. `jog_filter` applies the rest rule.
  4. `jog_accel` maps smoothed intervals to multipliers from its configuration struct.
  5. The results feed `midi_queue`.
- **Execution note:** write the acceleration and rest-rule tests first. This logic has no reference implementation to port.
- **Test scenarios:**
  - Covers AE1. Ten counts clockwise at 5 ms each emit ten value-127 messages.
  - Covers AE1. Ten counts at 0.8 ms each, after the first two, emit at the ×4 rate.
  - Covers AE2. +1 then -1 from rest emits nothing.
  - Covers AE3. A slow turn of one count every 40 ms, from rest, emits after the second count, then one message per count.
  - A count every 60 ms in one direction, from rest, emits two messages at every second count, so 10 counts give 10 messages.
  - A single +1 from rest followed 2 s later by -1 emits nothing.
  - Invalid transitions (00 to 11) emit nothing.
  - An interval that alternates between 2.4 ms and 2.6 ms does not flip the multiplier on every count.
  - A reversal while at ×4 drops to ×1 and emits from the second opposite count.
  - A turn at 5 ms per count followed by +1/-1 alternating every 5 ms for 1 s emits nothing after the turn.
- **Verification:** the host tests pass. On hardware, 10 slow turns in one direction give a consistent message count per revolution. That run doubles as next action 2 in `HANDOFF.md`.

### U6. Pot acquisition and filter

- **Goal:** each assigned pot sends a 7-bit value only when it moves, and reaches 0 and 127 at its end stops.
- **Requirements:** R9, R10, R11; KTD8.
- **Dependencies:** U4.
- **Files:** `firmware/src/adc.c`, `firmware/lib/pot_filter.c`, `tests/test_pot_filter.c`.
- **Approach:**
  1. Configure ADC1 for a 9-channel scan in the stock rank order, with DMA2 stream 0 channel 0.
  2. Set the sample time to 480 cycles, and average 32 scans.
  3. `pot_filter` holds the raw value at the last send for each rank, and applies the threshold and clamps.
  4. Only ranks enabled in the filter's configuration struct emit.
- **Patterns to follow:** the stock scan order and averaging in `docs/hardware.md`, "Analog inputs".
- **Test scenarios:**
  - A raw value wandering by ±100 counts around a fixed point emits nothing after the first send.
  - A sweep from 0 to 65520 emits values from 0 to 127 in rising order, including 127.
  - Raw values inside the bottom 1.5 % emit 0, even when noise keeps them above 0.
  - An unassigned rank never emits.
  - Nothing is emitted before mount, and the first value after mount is sent only once the pot moves.
- **Verification:** the host tests pass. On hardware, a capture with hands off shows no pot message for 60 s, and one sweep per assigned pot shows 0 and 127 (advisory, R18).

### U7. Button acquisition and debounce

- **Goal:** each assigned button sends note on at press and note off at release, with no bounce and no bursts at start-up.
- **Requirements:** R12; KTD9.
- **Dependencies:** U4.
- **Files:** `firmware/src/buttons.c`, `firmware/lib/debounce.c`, `tests/test_debounce.c`.
- **Approach:**
  1. Run the stock expander init once at start-up. Then poll every 1 ms: the stock per-poll read (KTD9) with CS on PB8, plus the direct GPIO lines.
  2. Build the combined bit image. PC13 is active high, PB1 appears on two bits, and the rest are active low, as in `docs/hardware.md`, "Buttons".
  3. `debounce` does the rest per KTD9.
- **Test scenarios:**
  - A press that bounces for 5 ms, then stays stable, emits one note on 20 ms after it settles.
  - A release emits one note off.
  - Two buttons pressed together emit two independent notes.
  - A raw expander word of `0x0000` on a single poll emits nothing and does not change state.
  - A raw `0xFFFF` right after a button was held is a normal release, and emits its note off.
  - A button held at mount emits nothing until released, and then behaves normally.
  - Only bits enabled in the configuration struct emit.
- **Verification:** the host tests pass. On hardware, each assigned button shows one note on and one note off per press in a capture.

### U8. Thetis mapping file

- **Goal:** a generated `.m2c` file imports into Thetis and binds all 12 functions.
- **Requirements:** R14, R17; KTD6, KTD11.
- **Dependencies:** U2.
- **Files:** `tools/profiles/thetis_m2c.py`, `tools/profiles/tests/test_thetis_m2c.py`, `tools/profiles/tests/golden/step1.m2c`.
- **Approach:**
  1. Emit one DataTable named per KTD11, with the columns found in `Database.cs:101-123`: `MidiControlId`, `MidiControlName`, `MidiControlType`, `MinValue`, `MaxValue`, `CatCmdId`, and the three `MidiOutCmd*` columns left empty.
  2. Set the control type from `kind`: Wheel for the jogs, Knob_or_Slider for the pots, Button for the buttons.
  3. Write an inline schema.
- **Test scenarios:**
  - The output equals the golden file for the committed `profiles.toml`.
  - Every `MidiControlId` is unique, and each equals the row's `number`.
  - Every `CatCmdId` resolves to a known command at the pinned Thetis commit.
  - The table name contains no `-`, and does not equal the device name.
- **Verification:** the tests pass. On the Windows machine, the manual check is: import, load the mapping onto `StarlightDjForHam`, operate each function (AE5), then export from Thetis and diff the result against the generated file (advisory).

### U9. deskHPSDR injection script

- **Goal:** one command puts the layout into a deskHPSDR props file safely, and one command takes it out.
- **Requirements:** R15, R16; KTD12.
- **Dependencies:** U2.
- **Files:** `tools/deskhpsdr_inject.py`, `tools/tests/test_deskhpsdr_inject.py`, `tools/tests/fixtures/`.
- **Approach:**
  1. Parse the props file as ordered `name=value` lines.
  2. Apply the steps in KTD12.
  3. Write the entry keys in the `midiSaveState` shape (`midi_menu.c:1090-1254`): event and type as strings (`CTRL`, `NOTE`, `WHEEL`, `KNOB/SLIDER`, `KEY`), and the action as its `ActionTable` short string.
  4. Jog wheel bands read 127 as one step right and 1 as one step left. The other bands are disabled with -1.
- **Test scenarios:**
  - Covers AE4. With a `deskhpsdr` process present, the script exits non-zero and leaves the file byte-identical.
  - A fixture without `property_version=3.00` is refused.
  - A fixture with a different existing entry on CC 16 aborts and names it. The same fixture with `--replace` succeeds.
  - Running the script twice gives the same file as running it once.
  - `--restore` brings back the pre-injection content byte for byte.
  - Unrelated keys, such as radio and band settings, survive unchanged, in their original order.
  - An interrupted write (simulated failure before the rename) leaves the original file intact.
- **Verification:** the tests pass. On the Mac, the manual check is: inject with deskHPSDR closed, start deskHPSDR with the console plugged in, and operate each function (advisory).

### U10. Upstream issue draft and project docs

- **Goal:** the deskHPSDR break-in gap is written up for DL1BZ, and the repo documents how to build, flash and set up both hosts.
- **Requirements:** R19; Success Criteria; Scope Boundaries (the `STRATEGY.md` line).
- **Dependencies:** U1, U8, U9, U11.
- **Files:** `docs/upstream/deskhpsdr-cw-breakin.md`, `docs/host-setup.md`, `CLAUDE.md`, `STRATEGY.md`.
- **Approach:**
  1. The issue asks for a `CW_BREAKIN` key action, citing `cw_menu.c:183-189`, and for a mapping import, citing the unimplemented `ReadLegacyMidiFile` at `midi_layer.h:129`.
  2. `docs/host-setup.md` covers these steps for each host:
     - Thetis import, then loading the mapping onto the device, with the re-import and Organise note, and `MidiMessagesPerTuneStep` kept at 1.
     - deskHPSDR injection, then ticking the device in the MIDI menu after a replug.
  3. `CLAUDE.md` gets the real build and test commands, as its own "State of the repository" section requires.
  4. `STRATEGY.md` says the first build is one flat layout, with profiles deferred.
- **Test scenarios:** Test expectation: none -- documentation only.
- **Verification:** the issue draft is ready for the owner to file. Filing is outward-facing and needs the owner's confirmation. `CLAUDE.md` lists commands that exist in the repo.

### U11. Firmware integration and main loop

- **Goal:** the drivers, the pure modules and TinyUSB run together in one main loop with the timing and priorities of KTD14.
- **Requirements:** R1, R4, R10, R12; KTD13, KTD14.
- **Dependencies:** U3, U4, U5, U6, U7.
- **Files:** `firmware/src/main.c`, `firmware/lib/app.c`, `tests/test_app.c`.
- **Approach:**
  1. `main.c` runs the init order: boot check (U3), clock and timers, idle pin states (KTD13), USB, ADC, EXTI, SPI, and the interrupt priorities.
  2. `app.c` is pure. It builds the module configuration structs from `control_table.h`, drains the jog rings, runs the per-tick work and feeds `midi_queue`.
  3. Mount and suspend callbacks gate input per KTD13.
- **Test scenarios:**
  - Scripted jog A events, ADC blocks and button images fed into `app` with a fake MIDI sink produce the expected message sequence.
  - A note queued while jog A has a backlog of 100 goes out in the next tick, ahead of the jog messages.
  - Both jogs spinning at the maximum rate share each tick's budget: 8 messages each.
  - A suspend with jog A pending +30 clears it, and after resume only new movement is sent.
- **Verification:** the host tests pass. On hardware, advisory and after P1:
  - 60 s idle capture with USB live;
  - jog spin, pot sweep and button press at the same time;
  - replug, and host sleep and resume while turning;
  - enumeration with a button held;
  - the port name as Thetis sees it on Windows: `StarlightDjForHam` at first enumeration, not a cached name.

---

## Risks & Dependencies

- P1. **Bass/Filter input identity (prerequisite for the first flash).** No file names the pin or expander bit. Find it in `~/starlight`, either in the stock code path that jumps to DFU or in the `FUN_0800776c` bit table, and record it in `docs/hardware.md`. Without it, a wrong boot check leaves only BOOT0 (pin 60, case open) as recovery. P1 gates every on-hardware verification of U3-U7 and U11, because each one needs a flash.
  - **Update 2026-12-05: the premise of P1 is probably wrong.** The stock code path that jumps to DFU reads no button. Its only jump to the ROM bootloader (`0x08004508`) runs at start-up when `RCC_FLAG_SFTRST` is set, and its only `NVIC_SystemReset()` (`0x08005730`) follows a USB vendor request (`bRequest 0xF2`, `wIndex 0xB128`). A plug-in is a power-on reset, so Bass/Filter + plug most likely drives BOOT0 (pin 60) directly. Detail in `docs/hardware.md`, "How Bass/Filter at plug-in reaches DFU". **Inferred, not measured.** If a measurement on pin 60 confirms it, DFU recovery does not depend on what is in flash. KD11 and KTD4 then no longer need a firmware boot check, and P1 no longer gates the first flash. The Bass/Filter input during normal operation is still needed, but only for the layout. Until then P1 stands as written.
  - **Update 2026-12-06: P1 resolved, by test rather than by measuring pin 60.** The step-1 firmware was flashed with no Bass/Filter check (the build named it `starlight-NO-DFU-DO-NOT-FLASH.bin`), and Bass/Filter + plug still enumerated as `0483:df11`. DFU entry is therefore in hardware (BOOT0). KD11 holds without firmware support: `boot.c`, `boot_decision.c`, `test_boot_decision.c` and `cmake/name_image.cmake` are removed, KTD4 no longer applies, and the build writes `build/starlight.bin`. The same flash verified on hardware, as advisory checks: enumeration as `1209:0001` `StarlightDjForHam`, 15 s idle with no messages, both jogs, pots on ranks 1, 2 and 4, and buttons on image bits 0-8.
- The SPI expander part is unconfirmed. U7 repeats the stock init sequence, which works on the stock firmware whatever the part is.
- The deskHPSDR props format and action strings can change upstream. U2 embeds the values of commit `5d36ec1`. A deskHPSDR update means checking them again.
- The deskHPSDR device name must match the RtMidi port name exactly (`midi_menu.c:1167-1176`). CoreMIDI may add a suffix. The name is taken from deskHPSDR's start-up log and stored in `profiles.toml`.
- A deskHPSDR session run without the console plugged in drops the device enable on exit, although the entries survive. The recovery is ticking the device in the MIDI menu, as documented in `docs/host-setup.md`.
- Counts per revolution is unmeasured. The KTD7 thresholds are starting values in `profiles.toml`, tuned after next action 2.

---

## Verification Contract

| Check | Command or procedure | Gate |
|---|---|---|
| Host unit tests (firmware logic) | `cmake -S . -B build-host -DSTARLIGHT_HOST_TESTS=ON && cmake --build build-host && ctest --test-dir build-host` | must pass |
| Tool tests (generator, Thetis, injection) | `uv run --with pytest pytest tools` | must pass |
| Firmware build | `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake && cmake --build build` produces `build/starlight.bin` | must pass |
| Flash | per `CLAUDE.md` "Flashing rule": owner confirmation, read back and `cmp`, then the DFU re-entry check | owner only |
| On-hardware checks | `~/starlight/tools/midilog.py` captures for idle silence, pot sweeps, button presses and jog turns | advisory (R18) |
| Host checks | AE5 on Thetis, and the U9 manual check on deskHPSDR | advisory (R18) |

## Definition of Done

- Every unit's host tests pass, and the firmware builds with no warnings under `-Wall -Wextra`.
- The generator reports coverage 12/12 for Thetis and 11/12 for deskHPSDR for the committed `profiles.toml`.
- `CLAUDE.md`, `STRATEGY.md` and `docs/host-setup.md` are updated per U10. The issue draft exists and has not been filed without the owner's confirmation.
- No code from abandoned attempts remains in the diff.
- On-hardware and host checks, when the owner runs them, are recorded as results. They do not gate completion (R18).
