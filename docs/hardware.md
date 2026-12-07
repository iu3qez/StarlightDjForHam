# DJControl Starlight hardware

Everything below was recovered by reverse engineering the stock firmware image
(`flash_lo.bin`, read out over DFU) in Ghidra, cross-checked against PCB
silkscreen visible in repair videos.

Board revision seen on those videos: `(C) 2022 DJC STARLIGHT`.

## Confidence levels

The distinction matters, so it is marked throughout:

- **Verified**: read directly out of the firmware disassembly, or measured on
  this unit over USB.
- **Inferred**: follows from the firmware plus the STM32F401 datasheet, with no
  alternative left open.
- **Unconfirmed**: needs the case open and a meter.

All PCB component positions are **unconfirmed** on this unit. They come from
video stills of a different console of the same revision.

## MCU

`U2`, **STM32F401RCT6**, LQFP64. The package is confirmed from photographs. The
part number is inferred, not read: the marking is covered by a QC paint pen mark in red
and yellow. Isopropyl alcohol on a cotton bud normally lifts it without
damaging the laser marking. Avoid acetone near the silkscreen.

**RC, 256 KB flash: inferred** from two observations, 2026-12-07.

- The ROM DFU bootloader reports `@Internal Flash /0x08000000/04*016Kg,01*064Kg,01*128Kg`,
  256 KB. That is the F401xB/xC layout (device ID `0x423`). An xD/xE part
  (`0x433`, 512 KB) reports more sectors, so RE is ruled out.
- On 2026-09-17, `0x08020000-0x0803FFFF` was readable over DFU
  (`~/starlight/starlight_full.bin`, 262144 B, all `0xFF` in the upper half). An
  xB part has 128 KB, so xB is ruled out.

Not read directly. To confirm: read the flash size register `F_SIZE` at
`0x1FFF7A22` (16 bit, KB), over SWD or by one DFU attempt that the bootloader may
refuse (`dfu-util -a 0 -s 0x1FFF7A22:2 -U fsize.bin`), or remove the paint pen
and read the marking. `DBGMCU_IDCODE` at `0xE0042000` gives the device ID
(`0x423` for xB/xC, `0x433` for xD/xE, RM0368), not the exact size.

## Clock tree (verified)

- HSE crystal on PH0/PH1, **8 MHz**, hardcoded as `HSE_VALUE` in the firmware.
- `PLLCFGR` = `0x07415408`, so M=8, N=336, P=4, Q=7.
- SYSCLK **84 MHz**, APB1 = SYSCLK/4 = 21 MHz, so TIM2CLK = **42 MHz**.
- USB clock from PLLQ = 48 MHz.

The stock firmware runs TIM2 with PSC=100 and ARR=210, giving a 507.4 us
interrupt and a 1.015 ms software tick used for debounce and LED animation.

## Pin map

| Pin | Stock configuration | Role |
|---|---|---|
| PA0 | analog | ADC1_IN0, scan rank 8, left Bass/Filter knob (verified 2026-12-07) |
| PA1 | analog | ADC1_IN1, rank 4, left volume (verified 2026-12-07) |
| PA2 | analog | ADC1_IN2, rank 9, right Bass/Filter knob (verified 2026-12-07) |
| PA3 | analog | ADC1_IN3, rank 5, right volume (verified 2026-12-07) |
| PA4 | analog | ADC1_IN4, rank 2, master volume knob (verified 2026-12-07) |
| PA5 | analog | ADC1_IN5, rank 3, headphone volume knob (verified 2026-12-07) |
| PA6 | analog | ADC1_IN6, rank 6, left tempo (verified 2026-12-07) |
| PA7 | analog | ADC1_IN7, rank 1, crossfader (verified 2026-12-07) |
| PA8 | AF1, push-pull, pull-up, 25 MHz | TIM1_CH1, LED0 green |
| PA9 | AF1 | TIM1_CH2, LED0 red |
| PA10 | AF1 | TIM1_CH3, LED0 blue |
| PA11 | AF10, 100 MHz | OTG_FS_DM |
| PA12 | AF10, 100 MHz | OTG_FS_DP |
| PA13 | never configured | SWDIO, keeps its reset alternate function |
| PA14 | never configured | SWCLK, keeps its reset alternate function |
| PA15 | AF6 | I2S3_WS, audio codec |
| PB0 | input, pull-up | button, active low, right hot cue (image bit 20) |
| PB1 | input, pull-up | button, active low, right vinyl (image bits 18 and 22) |
| PB2 | output, driven low | codec control (also BOOT1) |
| PB3 | AF5 | SPI1_SCK |
| PB4 | AF5 | SPI1_MISO |
| PB5 | AF5 | SPI1_MOSI |
| PB6 | AF4, open drain, conditional | I2C1_SCL, codec control |
| PB7 | AF4, open drain, conditional | I2C1_SDA, codec control |
| PB8 | output, low then high | SPI1 chip select |
| PB9 | input, no pull | jog A touch sense input (operating build: AF2 TIM4_CH4 input capture) |
| PB10 | EXTI10 | jog B phase |
| PB11 | **never configured** | **free** |
| PB12 | AF5 | I2S2_WS, codec |
| PB13 | AF5 | I2S2_CK, codec |
| PB14 | input, no pull | jog B touch sense input (EXTI14) |
| PB15 | AF5 | I2S2_SD, codec |
| PC0 | input, pull-up | button, active low, left headphone cue (image bit 17) |
| PC1 | input, pull-up | button, active low, left hot cue (image bit 16) |
| PC2 | input, pull-up | button, active low, left vinyl / SHIFT (image bit 23) |
| PC3 | input, pull-up | button, active low, right headphone cue (image bit 21) |
| PC4 | analog | ADC1_IN14, rank 7, right tempo (verified 2026-12-07) |
| PC5 | EXTI5 | jog B phase |
| PC6 | AF5, 25 MHz | I2S2_MCK, codec |
| PC7 | AF2, push-pull, pull-up | TIM3_CH2, LED1 green |
| PC8 | AF2 | TIM3_CH3, LED1 red |
| PC9 | AF2 | TIM3_CH4, LED1 blue |
| PC10 | AF6 | I2S3_CK, codec |
| PC11 | EXTI11 | jog A phase |
| PC12 | AF6 | I2S3_SD, codec |
| PC13 | input, **no pull** | button, active **high**, external pull fitted, Bass/Filter button (image bit 19) |
| PC14 | output | jog touch drive line (also OSC32_IN) |
| PC15 | **never configured** | **free** (OSC32_OUT) |
| PD2 | EXTI2 | jog A phase |
| PH0, PH1 | oscillator | HSE crystal, 8 MHz |

Pin numbers on the LQFP64 package still need checking against the datasheet
before soldering: NRST is pin 7, BOOT0 is pin 60, PA13 is pin 46, PA14 is
pin 49.

## Analog inputs

Nine potentiometers: six knobs and three sliders. Nine ADC channels are
configured, so nothing is unpopulated.

ADC1 with DMA2 stream 0 channel 0, halfword transfers, FIFO enabled, buffer
size 9, **normal mode not circular**, so the transfer is re-armed after every
scan. Sample time is **28 cycles on every channel**.

The firmware accumulates 32 scans and shifts right by 1, giving a 16 bit
result. That is a block average with no memory between blocks, so any slow
drift observed on the output is physical, not firmware smoothing.

Scan order and identity, verified end to end because the array index is
preserved from DMA buffer through the averaging to the MIDI table:

| Rank | ADC ch | Pin | Stock MIDI |
|---|---|---|---|
| 1 | 7 | PA7 | ch 1, CC 0 |
| 2 | 4 | PA4 | ch 1, CC 3, **master volume** |
| 3 | 5 | PA5 | ch 1, CC 4 |
| 4 | 1 | PA1 | ch 2, CC 0 |
| 5 | 3 | PA3 | ch 3, CC 0 |
| 6 | 6 | PA6 | ch 2, CC 8 |
| 7 | 14 | PC4 | ch 3, CC 8 |
| 8 | 0 | PA0 | ch 2, CC 2 |
| 9 | 2 | PA2 | ch 3, CC 2 |

Which physical control sits on each rank is only known for PA4. The rest needs
either SWD (watch the averaged output array while turning each control) or a
MIDI capture moving one control at a time.

### Leak from the PA4 control into PA5

**Measured.** Moving the master knob on PA4 also moves the PA5 reading by about
6 percent of the applied change. The capture is `captures/capture_master.log` in
the `starlight` repository.

**Hypothesis, untested.** PA4 and PA5 are consecutive ranks and share the
sample-and-hold, and 28 cycles is short for a source with series resistance and
no filter capacitor, so an insufficiently settled conversion would carry part of
the previous one. This explanation has not been verified, and verifying it is
not being attempted now. Treat the leak as a defect to be removed, not as a
diagnosed mechanism.

Two candidate causes, **not yet separated**:

- a large series resistor on PA5 by design, in which case a custom firmware
  simply uses a longer sample time. Nine channels at 480 cycles still leaves a
  scan rate in the kHz;
- a bad wiper connection on this unit, which would be a repair.

The cheap test is a MIDI capture while sweeping the PA5 control through its
full travel. A full 0 to 16383 sweep means the pot is fine.

## Jog wheels

**Optical**, silkscreened `OPTO_DA` and `OPTO_DB`, not mechanical encoders.
Quadrature, decoded 4x, one EXTI line per phase:

| Wheel | Phase A pin | Phase B pin |
|---|---|---|
| Jog A | PD2 (EXTI2) | PC11 (EXTI11) |
| Jog B | PC5 (EXTI5) | PB10 (EXTI10) |

The interrupt handlers do no filtering. They increment a signed counter, rearm
the edge polarity and timestamp the edge.

Counts per revolution are **not yet measured**. This matters for a custom
firmware, because the ANDROMEDA host code assumes 480 counts per revolution.
Counting chopper slots on a photograph answers the wrong question, since what
matters is decoded counts after 4x quadrature.

**Note, inferred** from disassembly of `~/starlight/starlight_128k_backup.bin`,
not measured. The four phase pins (PD2, PC11, PC5, PB10) are configured as
inputs with no pull, in `GPIO_Init` at `0x08000a28`. `EXTI_Init` at
`0x080032bc` arms the two phases of each wheel alternately rather than both
edges of all four lines together, so the stock decoder never counts a single
dithering phase more than once. This project's firmware does not follow that
scheme: it uses both edges on all four lines and a software rest rule instead
(see U5 in `docs/plans/2026-09-22-2235-feat-step1-midi-message-set-plan.md`).

## Jog touch sensing

No touch IC. The electrodes are bare PCB pads silkscreened `JOG_TOUCH_DA` and
`JOG_TOUCH_DB`.

PC14 is driven as a plain output and PB9 and PB14 are counted inputs, one per
wheel, each on an EXTI line feeding a 16 bit counter. The firmware compares
those counts against a threshold to decide "hand on the wheel".

### Stock firmware measurement cycle

Read from `~/starlight/flash_lo.bin` with capstone and confirmed with the Ghidra
decompiler (2026-12-07). Addresses are in the stock image. `ctx` = `0x20003F2C`.

1. `0x080038DC` configures EXTI lines 9 (PB9, jog A) and 14 (PB14, jog B) as
   interrupt, **rising edge only** (`EXTI_InitTypeDef.Trigger = 0x08`).
2. `0x08003908` opens a window: PC14 high (`GPIOC->BSRR` set), the TIM2 IRQ
   counter at byte `ctx+0x74` cleared, `ctx+0x158` bit 18 set.
3. `EXTI9_5_IRQHandler` (`0x080031C0`) and `EXTI15_10_IRQHandler` (`0x08002FA4`)
   increment the u16 at `ctx+0x11E` (A) or `ctx+0x128` (B) per rising edge. No
   timestamp, no level check.
4. `TIM2_IRQHandler` (`0x0800474C`, period 507.4 us) increments `ctx+0x74`. When
   bit 18 is set and the count reaches 10, it drives PC14 low, clears bit 18 and
   sends signal `0x08` to the main loop thread. Window length **5.074 ms**.
5. The main loop (`0x080008C2`) calls `0x080041E8`, which evaluates both wheels,
   zeroes both counters and tail-calls `0x08003908` to open the next window.

`0x080041E8` keeps one 10 byte block per wheel at `ctx+0x11C + 10*j`:

| Offset in block | Type | Meaning |
|---|---|---|
| +0 | u16 | `prev`: last count, or running maximum while stable |
| +2 | u16 | `cnt`: rising edges in the window just closed |
| +4 | u16 | `base`: untouched baseline |
| +6 | s16 | `delta`: `base - cnt`, or 1 when `cnt > base` |
| +8 | u8 | touch flag (the `param+0xB0` / `+0xBA` byte that `FUN_08003e9c` reads) |
| +9 | u8 | stable-window counter |

Per window:

- If `|cnt - prev| < 32` and `cnt > 512`, the window is "stable": `prev` takes
  the larger of the two, the stable counter increments, `delta` is forced to 0.
  After more than 50 stable windows (about 0.26 s) `base = prev` and the
  counter restarts. Otherwise the stable counter is cleared and `prev = cnt`.
- Threshold: `base / 4` when `ctx+0x158` bit 8 is set, else `2 * base / 5`.
- `delta > threshold` sets the flag. `delta == 0` clears it. Any value in
  between keeps the previous state, which gives hysteresis.

A touch therefore reads as the edge count falling by more than 40 percent (or
25 percent) below a baseline that tracks slow drift. The 512 floor means a
touched count is expected to stay below 512 per window, otherwise a steady
touch would be taken as stable and clear the flag.

Not read: what sets `ctx+0x158` bit 8 (it is cleared at `0x0800161E`).

### Measured counts (verified 2026-12-07, this console)

The touch test build (`firmware/touch/`, same cycle as above, 100 us gap with
PC14 low between windows) reported the rising edges per 5.074 ms window over
MIDI. Logs: `~/starlight/touch.log` and `touch2.log`, about 290 reports per
wheel each.

| Wheel | Untouched | Hand on top (counts below 800) | Hand, count / baseline |
|---|---|---|---|
| Jog A (PB9) | 801-998 | 417-796 | 0.40-0.85, run 2 spread over 0.50-0.80 |
| Jog B (PB14) | 822-1105 | 478-798 | 0.40-0.85, mostly 0.45-0.60 |

Untouched windows sit at 0.95-1.00 x baseline in about 98 percent of reports;
the few at 0.85-0.90 are at approach or release. An edge source runs on both
inputs with PC14 high, at about 165-220 kHz untouched, and a hand roughly
halves it. Jog A drops less than jog B for the same contact, more so in the
middle of the jog top. The owner has a label stuck on that jog and takes it to
be the cause (observation 2026-12-07, not tested by removing the label).

The stock rule does not fit these numbers. Touched counts straddle its fixed
512 floor, so a held touch above 512 read as stable and cleared the flag (jog
A, run 1: 59 of 115 touched windows). Its 40 percent drop also misses light
contact at 0.60-0.85 x baseline. `firmware/lib/touch.c` therefore uses two
levels: set below 0.8 x base, clear above 0.9 x base. The stable floor is the
set level while untouched and the release level while touched. Whether the
stock firmware drops touches the same way on this console has not been tested.

With the two-level rule (`~/starlight/touch3.log`): every window below 0.8 x
base set the flag (jog A 113, jog B 39), every window in 0.8-0.9 held it, no
window above 0.9 set it, and untouched windows stayed at or above 0.91 x base.
No held touch dropped out.

**Inferred, not measured:** the edge source is an oscillator per pad, powered
or enabled by PC14, whose frequency falls with finger capacitance. The parts
have not been identified on the PCB and the waveform has not been scoped.

Because PC14 is OSC32_IN and is used as a GPIO, **no 32.768 kHz crystal is
fitted**. That makes PC15, which is OSC32_OUT, very likely unconnected on the
PCB as well. Confirm with the board open before committing it to anything.

### Operating build: touch-selected jog speed

The operating image measures both pads all the time with the cycle above
(`firmware/lib/touch_cycle.c`: 5.074 ms window, 100 us gap, run from the main
loop) and the two-level rule of `firmware/lib/touch.c`. A touched jog
multiplies its acceleration band multiplier by `global.jog.touch_multiplier`
in `profiles.toml` (4: x1/x2/x4 becomes x4/x8/x16). A pad with no edge in a
window counts as untouched, because `touch_update()` reads a count of 0 as a
hand once a baseline exists. Plan:
`docs/plans/2026-12-07-1950-feat-touch-jog-speed-plan.md`.

The two pads are counted by different routes (`firmware/src/touch_sense.c`):

| Pad | Pin | Count route | NVIC priority |
|---|---|---|---|
| Jog A | PB9 | TIM4_CH4 input capture (AF2), input prescaler /8, 8 edges per capture | 1, TIM4 vector |
| Jog B | PB14 | EXTI14, rising edge, in the shared EXTI15_10 handler of `jog_exti.c` | 0, with the jog phases |

Why, verified from documents (DS9716 alternate function table, RM0368 rev 6),
not on the console:

- PB9 alternate functions: AF2 TIM4_CH4, AF3 TIM11_CH1, AF4 I2C1_SDA, AF5
  SPI2_NSS/I2S2_WS, AF12 SDIO_D5. No timer can be clocked from it: TIM4
  `SMCR.TS` selects only ITR0-3, TI1F_ED, TI1FP1, TI2FP2 or ETRF, TIM4_ETR is
  PE0 (not on LQFP64), TIM10/TIM11 have no `SMCR` (RM0368 table 61), and DMA1
  has no TIM4_CH4 request (table 28). Input capture with a prescaler is the
  remaining route: one interrupt per 8 edges, on a vector below the jog
  phases.
- PB14 alternate functions: AF1 TIM1_CH2N (a complementary output), AF5
  SPI2_MISO, AF6 I2S2ext_SD. The F401 has no TIM12. EXTI14 shares the
  EXTI15_10 vector with the jog phase lines 10 and 11, and NVIC priority is
  per vector, so jog B touch counting runs at priority 0 as on the stock
  firmware.

TIM4 runs from the 42 MHz APB1 timer clock with no input filter. Clearing
`CC4E` at each window open resets the /8 prescaler (RM0368, `IC1PSC` note), so
each jog A count is a multiple of 8, rounded down by up to 7 edges. A capture
that arrives while the previous one is still pending sets `CC4OF`, and the
interrupt then adds 16 instead of 8; two missed in a row are lost.

**Unconfirmed:** jog A counts through TIM4 have not been compared on the
console with the touch test build, which counts both pads on EXTI. The CPU
load of EXTI14 at 165-220 kHz is a cycle estimate (about 10 percent), not
measured.

## Buttons

There is **no scan matrix**. The firmware builds a 5 byte image from three
sources:

| Image bits | Source |
|---|---|
| bytes 0 and 1, 16 buttons | one 16 bit SPI1 read, inverted |
| byte 2 bit 0 | PC1, active low |
| byte 2 bit 1 | PC0, active low |
| byte 2 bit 3 | PC13, active **high** |
| byte 2 bit 4 | PB0, active low |
| byte 2 bit 5 | PC3, active low |
| byte 2 bits 2 and 6 | PB1, active low, sets both bits |
| byte 2 bit 7 | PC2, active low |
| byte 3 bit 0 | jog A touch flag |
| byte 3 bit 1 | jog B touch flag |

Debounce is 20 ticks of the 1.015 ms software tick, so about 20.3 ms.

The SPI1 device on PB3/PB4/PB5 with chip select on PB8 is therefore a 16 bit
input expander. The init writes `0x0000` then `0x0041` and reads back two 16
bit words. `0x41` matches the MCP23S17 read opcode, but the part number is
**unconfirmed** and must be read off the package.

**Correction, inferred** from disassembly of `~/starlight/flash_lo.bin`, not
measured on hardware. SPI1 runs as master, mode 3 (CPOL high, CPHA second
edge), 16-bit frames, LSB first, prescaler /16 (2.625 MHz), `CR1 = 0x0B9F`.
Init is `FUN_080074a0`, called once at `0x080006f0`. The per-poll transfer is
`FUN_080075f0`, called from the TIM2 update ISR at `0x08004756`, twice per
1.015 ms tick; `FUN_08007d80` inverts the first received word, which becomes
the byte 0/1 image above.

`0x41` is not simply a read opcode sent to the expander. The words written to
MOSI (RAM address `0x20000372`, written at `0x08008072` and `0x080080d4`) are
output data: the stock poll also sends a 3-phase output mask from the table
at `0x0800a1e6` (`0xFF00`, `0x00FF`, `0xFF00`). The expander chain therefore
also drives outputs; what those outputs drive has not been traced.

**Verified 2026-12-07 with the LED probe build** (`firmware/probe/`,
`tools/led_probe.py`, log `~/starlight/captures/led_probe_20261207.jsonl`):

- The input side is a shift-register chain, not an MCP23S17. An MCP23S17
  read (`0x41`, register, dummy; 8-bit frames, MSB first) returned `FF FF FF`
  with no button held and `DF FF FF` with one held: the button shows in the
  first byte, while the opcode is clocked, and the data byte stays `FF`. An
  MCP23S17 does not drive MISO during the opcode byte. The behaviour fits a
  parallel-in shift register such as the 74HC165. The part number is still
  not read.
- The output side is a 32-bit word, word 0 in bits 0-15 and word 1 in bits
  16-31 of the two 16-bit LSB-first frames, latched on the chip select edge.
  One bit lights one button LED, steadily, active high; no multiplexing is
  needed. The stock 3-phase cycle is therefore not required to light them.

| Output bit | LED | Output bit | LED |
|---|---|---|---|
| 8 | right pad 2 | 20 | right headphone cue |
| 9 | right pad 1 | 21 | right vinyl |
| 10 | right play/pause | 22 | right hot cue |
| 11 | right cue | 24 | left pad 3 |
| 12 | right sync | 25 | left pad 4 |
| 13 | right pad 4 | 26 | left sync |
| 14 | right pad 3 | 27 | left cue |
| 15 | right loop | 28 | left play/pause |
| 16 | left hot cue | 29 | left pad 1 |
| 17 | left headphone cue | 30 | left pad 2 |
| 18 | Bass/Filter | 31 | left loop |

Bits 0-7, 19 and 23 lit nothing, alone or added to all the others. The left
vinyl / SHIFT button has no LED on this chain. The stock start-up words
`{0x0000, 0x0041}` set bits 16 and 22, the two hot cue LEDs; the operating
firmware sends the same words, so both hot cue LEDs are lit while it runs.

Risk, unverified until hardware test: if those outputs gate part of the
button matrix, some buttons may not read correctly with firmware that omits
the output phase. **Closed 2026-12-07:** with the StarlightDjForHam firmware
all 16 expander bits read one distinct button each (see "Control map").

## Control map

**Verified 2026-12-07** on this console with the identify build
(`tools/profiles/identify/`), which gives every free source its own MIDI
number, and `tools/button_id.py`. Names are the operator's. Captures:
`~/starlight/captures/button_id_identify_20261207.jsonl` and
`identify_shift_20261207.log`.

| Image bit | Source | Control | Image bit | Source | Control |
|---|---|---|---|---|---|
| 0 | expander | left play/pause | 12 | expander | right pad 3 |
| 1 | expander | left pad 2 | 13 | expander | right sync |
| 2 | expander | left pad 1 | 14 | expander | right cue |
| 3 | expander | left loop | 15 | expander | right play/pause |
| 4 | expander | left cue | 16 | PC1 | left hot cue |
| 5 | expander | left sync | 17 | PC0 | left headphone cue |
| 6 | expander | left pad 3 | 18 | PB1 | right vinyl |
| 7 | expander | left pad 4 | 19 | PC13 | Bass/Filter button |
| 8 | expander | right pad 4 | 20 | PB0 | right hot cue |
| 9 | expander | right loop | 21 | PC3 | right headphone cue |
| 10 | expander | right pad 2 | 22 | PB1 | copy of bit 18 |
| 11 | expander | right pad 1 | 23 | PC2 | left vinyl / SHIFT |

| ADC rank | Pin | Control |
|---|---|---|
| 1 | PA7 | crossfader |
| 2 | PA4 | master volume knob |
| 3 | PA5 | headphone volume knob |
| 4 | PA1 | left volume |
| 5 | PA3 | right volume |
| 6 | PA6 | left tempo |
| 7 | PC4 | right tempo |
| 8 | PA0 | left Bass/Filter knob |
| 9 | PA2 | right Bass/Filter knob |

Jog A (CC 1 in the identify build) is the left wheel, jog B the right one.
Each of the 23 buttons gave one note-on and one note-off per press. Ranks 8
and 9 were verified earlier the same day through the night light, which
reads them; the identify build cannot map them.

## RGB base lighting

Two independently driven RGB zones, `LED0` and `LED1`, presumably deck A and
deck B. Nine bit PWM, computed as brightness (0, 1 or 2) times colour (0 to
255), so full scale is `0x1FE`.

| Zone | Green | Red | Blue |
|---|---|---|---|
| LED0 | PA8, TIM1_CH1 | PA9, TIM1_CH2 | PA10, TIM1_CH3 |
| LED1 | PC7, TIM3_CH2 | PC8, TIM3_CH3 | PC9, TIM3_CH4 |

LED1 sits on TIM3 channels 2, 3 and 4 rather than 1, 2 and 3 because the only
port C pin for TIM3_CH1 is PC6, which this design assigns to I2S2_MCK.

The stock firmware animates these from the 1.015 ms tick with six modes:
static, blink at 1 Hz, strobe, a 87 step breathing curve at 5.2 s per cycle,
breathing with colour rotation, and stepped colour rotation. Crossfades run 50
linear steps of 11 ticks, about 0.56 s.

The custom firmware drives both zones from the same 12-bit duty, at about
10.25 kHz, with the pins at the lowest output speed and no pull
(`firmware/src/led_pwm.c`). That a zone lights when its pin is high is
inferred, not measured: driving the pins low as plain outputs gives a dark
base.

## Audio codec

An I2S codec occupies PA15, PB2, PB6, PB7, PB12, PB13, PB15, PC6, PC10 and
PC12, with I2C1 on PB6/PB7 for its control registers. The part has not been
identified.

Dropping USB audio in a custom firmware frees all ten pins, which is where a
key line or PTT output would come from. Reusing them requires checking what
the codec drives when its control interface is left unconfigured, and the
headphone output must be physically disconnected from the jack before that
jack is reused for anything else. The amplifier output is low impedance and a
paddle shorting it to ground will destroy it.

## USB

- Application: VID `06F8`, PID `0822`, bcdDevice `0x08B3`, full speed,
  composite MIDI plus USB audio class.
- ST ROM DFU bootloader: VID `0483`, PID `DF11`, bootloader version 2.2.

There is **no proprietary bootloader**.

### How Bass/Filter at plug-in reaches DFU

**Verified** from disassembly of `~/starlight/starlight_128k_backup.bin`
(2026-12-05): the stock application has exactly one path to the ROM DFU, and
no button is read on it.

1. The ROM vector table address `0x1FFF0000` appears once in the image, as a
   literal at `0x0800451C`. No `movt #0x1FFF` builds it elsewhere. It is used
   only by the jump function at `0x08004508`, which loads SP and PC from the
   ROM vector table.
2. That function has one caller, in the start-up code:
   `0x08008448 movs r0,#0x7C; bl 0x080043DC; cbz r0,skip; bl 0x08004508`.
   `FUN_080043DC` is `RCC_GetFlagStatus()`: it reads `RCC_CSR`
   (`0x40023874`), and `0x7C` is `RCC_FLAG_SFTRST`, bit 28. The jump happens
   only after a software reset.
3. `NVIC_SystemReset()` (`0x05FA0004` written to `0xE000ED0C`) appears once,
   inlined at `0x08005730`, at the end of a USB control request handler. It
   resets only on a host-to-device request with `bRequest 0xF2`,
   `wIndex 0xB128`, `wValue 0`. This is the path the vendor's updater uses.

A plug-in is a power-on reset, which never sets `SFTRSTF`, so the firmware
cannot be what sends Bass/Filter + plug to DFU.

**Verified by test, 2026-12-06:** with the step-1 firmware in flash, which
contains no DFU code and reads no button at reset, Bass/Filter + plug
enumerated as `0483:df11`. DFU entry therefore does not depend on what is in
flash. On the STM32F401 the only way to boot system memory from a power-on
reset is BOOT0 = 1 with BOOT1 (PB2) = 0, and the F4 has no empty-flash boot
check, so Bass/Filter must pull **BOOT0 (pin 60)** high.

**Not measured:** the voltage on pin 60, and how the button reaches it. The
button also works as an ordinary input while the application runs, so it is
presumably wired to BOOT0 and to a GPIO or expander input at once, through a
resistor or diode. With the case open: pin 60 against GND, console powered
from USB, should read about 0 V released and about 3.3 V held.

**Consequence:** a firmware written from scratch needs no DFU jump, and a
broken image is recoverable with Bass/Filter + plug. The earlier note here,
that the application jumps to DFU when the button is held, was an assumption
that this disassembly and test contradict.

DFU enumerates correctly through a VIA hub, so a dock is fine.

## Debug and recovery

Read protection is at **level 0**: option byte `0x1FFFC001` = `0xAA`, nWRP
`0x7FFF`. Flash reads out and writes back without restriction.

### J_DEBUG

An **unpopulated connector footprint** silkscreened `J_DEBUG`, two rows of four
or five SMD pads inside a rectangular outline with a corner notch as the pin 1
marker. Rail and ground test points sit right beside it: `TP_3.3VD_MAIN`,
`TP_DGND1`, `TP_DGND5`, `5VD_USB_CON`.

This is the production test and programming footprint, so the pads are on real
nets. Almost certainly SWD, because the design has no spare UART: USART1 would
be PA9/PA10 (LED PWM), USART2 would be PA2/PA3 (ADC), USART6 would be PC6/PC7
(codec and LED). All taken.

SWD itself is definitely alive, because PA13 and PA14 appear in no GPIO init
call and therefore keep their reset alternate function. PB3 and PB4 are JTDO
and NJTRST but are assigned to SPI1, so full JTAG is gone. Two wire SWD is
unaffected.

Identify the pads with a continuity meter, console unplugged:

| Target | MCU pin, LQFP64 |
|---|---|
| SWDIO | PA13, pin 46 |
| SWCLK | PA14, pin 49 |
| NRST | pin 7 |
| BOOT0 | pin 60 |
| 3V3 | `TP_3.3VD_MAIN` |
| GND | `TP_DGND1` or `TP_DGND5` |

Power the console from USB as usual and connect only SWDIO, SWCLK, GND and
NRST, letting the probe sense 3.3 V on VTref. Do not feed power in from the
probe.

### Recovery routes, in order of convenience

1. DFU: hold Bass/Filter while plugging in, then `dfu-util`. This is the same
   route as 3 with the case closed, and it works whatever is in flash
   (verified 2026-12-06).
2. SWD through `J_DEBUG`, independent of whatever is in flash.
3. BOOT0 high at reset, pin 60, case open.

## Free GPIO

Only **PB11** and **PC15** are never configured by the stock firmware, and both
are **unconfirmed as unconnected on the PCB**. Check before committing them.

EXTI availability: EXTI11 is taken by PC11 for jog A, so PB11 cannot have its
own external interrupt. EXTI15 appears unused, so PC15 could. For a CW paddle
this is irrelevant: at 40 WPM a dit is 30 ms and the main loop already runs on
a 1.015 ms tick, so polling with debounce is ample.

Dropping the audio codec adds the ten codec pins listed above.

## Open hardware questions

1. Full travel sweep of the PA5 control: settles whether the PA4 to PA5 leak is
   sample timing or a faulty wiper.
2. Decoded jog counts per revolution, measured over 10 slow turns.
3. MCU marking under the paint pen: RC or RE.
4. `J_DEBUG` pad count and pinout.
5. Part number of the SPI shift registers. Behaviour verified 2026-12-07
   (shift-register chain, not an MCP23S17); the marking is still not read.
6. Whether PB11 and PC15 are really unconnected.
7. ~~Which physical control sits on each ADC rank.~~ Closed 2026-12-07, see
   "Control map".
8. How Bass/Filter is wired to BOOT0 (pin 60), which the 2026-12-06 test
   implies but did not measure. During normal operation the same button
   reads on PC13 (image bit 19, verified 2026-12-07); the pin 60 wiring is
   still not measured. See "How Bass/Filter at plug-in reaches DFU".

The silkscreen is fully annotated with functional names (`VOL_MASTER`,
`XFADER`, `BASS_FILTER_DA`, `K1_DA_BTN`, `OPTO_DA`, `JOG_TOUCH_DA` and so on),
so high resolution photographs of both sides of the board are worth more than
any amount of probing.
