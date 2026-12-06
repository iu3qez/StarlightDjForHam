# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Read this first

`STRATEGY.md` is the decision record. It carries the purpose, the positioning, the
primary user, the boundaries, four metrics and three tracks. Read it before proposing
work, because it is what decides whether a piece of work belongs here.

Two boundaries in it are load-bearing and get violated by accident:

- **Reverse engineering is not this repo's job.** It happens in the separate `starlight`
  repository and this project consumes the results.
- **One console, the Starlight.** No portable core, no per-board abstraction, until the
  Starlight is on the air.

## State of the repository

Firmware and host tooling for step 1 (clean MIDI, one flat layout) exist. `firmware/lib/`
holds the hardware-independent modules (quadrature decode, jog rest rule and
acceleration, pot filter, debounce, MIDI queue, boot decision, `app.c`); `firmware/src/`
holds the STM32F401 drivers (boot, clock, USB descriptors, ADC, EXTI jog, SPI1/GPIO
buttons) and `main.c`. `profiles.toml` is the single layout description; `tools/profiles/generate.py`
turns it into the firmware control table, the coverage report and the JSON other tools
consume; `tools/profiles/thetis_m2c.py` and `tools/deskhpsdr_inject.py` produce the host
mapping files. See `docs/host-setup.md` for how to load those into deskHPSDR and Thetis,
and the plan at `docs/plans/2026-09-22-2235-feat-step1-midi-message-set-plan.md` for the
requirements and decisions behind this build.

| Path | Contents |
|---|---|
| `STRATEGY.md` | purpose, positioning, users, boundaries, metrics, tracks |
| `docs/hardware.md` | full LQFP64 pin map, ADC, buttons, LEDs, debug access |
| `docs/functions.md` | the functions the console must reach, counted by the coverage metric |
| `docs/host-setup.md` | loading the generated mapping into deskHPSDR and Thetis |
| `docs/upstream/` | draft issues for third-party projects this build depends on |
| `profiles.toml` | the layout: which control drives which function, with which MIDI message |
| `firmware/lib/` | hardware-independent C modules, built for the target and for host tests |
| `firmware/src/` | STM32F401 drivers and `main.c`, target build only |
| `tools/profiles/` | the layout generator and the Thetis `.m2c` writer |
| `tools/deskhpsdr_inject.py` | writes and removes the layout in a deskHPSDR props file |

Compound Engineering artifacts (`solutions/`, `plans/`, `ideation/`) also resolve under
`docs/`, which is why that directory is plural while the project's own notes live beside
them. `docs/solutions/` holds documented solutions to past problems (bugs, best
practices, workflow patterns), organized by category with YAML frontmatter (`module`,
`tags`, `problem_type`), and is worth searching when implementing or debugging in an area
it covers.

### Build, test and tool commands

Target build, needs the Arm GNU Toolchain 15.3.rel1 from `brew install --cask
gcc-arm-embedded` (the Homebrew formula `arm-none-eabi-gcc` has no newlib and does not
work), and `uv` on PATH (`profiles.toml` is turned into `build/gen/control_table.h` at
build time):

```bash
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -G Ninja
cmake --build build
```

Override the toolchain location with `-DARM_TOOLCHAIN_DIR=<path>`. Default build type is
`MinSizeRel` (`-Os`). A cask upgrade changes the path (`15.3.rel2` as of 2026-12-06):
`ls /Applications/ArmGNUToolchain/` and pass `<dir>/arm-none-eabi/bin`.

A new worktree or clone has empty submodules: run `git submodule update --init` before
either build. `git archive` also omits them.

**The only flashable image name is `build/starlight.bin`.** `cmake/name_image.cmake`
names the output after reading `starlight_dfu_check_configured` back out of the built
ELF: only when `firmware/include/board_config.h` names a real Bass/Filter input (plan P1)
does that symbol read 1, and the image is written as `starlight.bin`. Otherwise it is
written as `build/starlight-NO-DFU-DO-NOT-FLASH.bin` and `starlight.bin` is removed, so an
image with no DFU recovery path never carries the flashable name.

Host tests (firmware logic, Unity, 10 suites):

```bash
cmake -S . -B build-host -DSTARLIGHT_HOST_TESTS=ON -G Ninja
cmake --build build-host
ctest --test-dir build-host
```

Tool tests (generator, Thetis writer, deskHPSDR injector, 60 tests):

```bash
uv run --with pytest pytest tools
```

Generator subcommands, run through `uv`:

```bash
uv run tools/profiles/generate.py validate   # coverage: Thetis 12/12, deskHPSDR 11/12
uv run tools/profiles/generate.py header --out <path>
uv run tools/profiles/generate.py coverage
uv run tools/profiles/generate.py json [--out <path>]
```

Host mapping files, also documented end to end in `docs/host-setup.md`:

```bash
uv run tools/profiles/thetis_m2c.py --out <path>
uv run tools/deskhpsdr_inject.py --props <path> [--replace] [--dry-run]
uv run tools/deskhpsdr_inject.py --props <path> --restore
```

## The sibling repository

The reverse engineering lives in `~/starlight`, a separate git repository, not a
submodule. It holds the flash dumps, the Ghidra project, `HANDOFF.md`, the MIDI capture
tooling and `flash.sh`. Everything in `docs/hardware.md` was derived there.

`~/starlight/HANDOFF.md` is the running log of that work. It is authoritative on the
stock firmware and on hardware measurements. It is **not** authoritative on this
project's direction: where it records a decision that `STRATEGY.md` contradicts,
`STRATEGY.md` wins. As of 2026-09-22 the handoff records ANDROMEDA over USB CDC as the
chosen host interface, and `STRATEGY.md` supersedes that with clean MIDI first, CAT over
USB second.

## The target, in one paragraph

A Hercules DJControl Starlight, board revision `(C) 2022 DJC STARLIGHT`, built on an
STM32F401RxT6 in LQFP64 at 84 MHz from an 8 MHz crystal. Nine potentiometers on ADC1 with
DMA, two optical jog wheels decoded 4x through four EXTI lines, 16 buttons behind an SPI
input expander plus 7 on direct GPIO, two RGB zones on TIM1 and TIM3, and an I2S audio
codec this project plans to drop. Read protection is at level 0 and the ST ROM DFU
bootloader is reachable, so the console is always recoverable. `docs/hardware.md` has the
detail and marks every claim as verified, inferred or unconfirmed.

## Working with the physical console

These commands run from `~/starlight`, not from this repository.

Enter DFU by holding **Bass/Filter while plugging the console in**. Confirm with
`dfu-util -l`, which should show `0483:df11`.

```bash
dfu-util -a 0 -s 0x08000000:0x20000 -U dump.bin
```

Capture MIDI. `tools/midilog.py` declares `python-rtmidi` as PEP 723 inline metadata, so
`uv run` installs it on first use and no virtualenv is needed. The port name is
`StarlightDjForHam` with the custom firmware and `DJControl` with the stock one:

```bash
uv run tools/midilog.py StarlightDjForHam 30 > capture.log
uv run tools/bursts.py capture.log
```

There is no command-line MIDI tool installed on this Mac. `aseqdump` is Linux only, and
the `midi-monitor` cask is a GUI.

### Flashing rule

**Never flash without first verifying the original bytes and confirming with the user.**
This is inherited from the `starlight` project instructions and it still applies. The
working practice there: copy the known-good backup, patch the copy in Python after
asserting the bytes about to be overwritten are the expected ones, flash, then read back
and `cmp`. `~/starlight/flash.sh` does the read-back and compare, but it uses `read -q`
for its confirmation prompt, so run its steps individually rather than invoking it.

The known-good image is `~/starlight/starlight_128k_backup.bin`. After any flash, confirm
Bass/Filter plus plug still reaches DFU, because that is the only recovery path that does
not require opening the case.
The stock firmware has no button-driven DFU jump: Bass/Filter + plug most likely drives
BOOT0 (pin 60), so recovery does not depend on what is in flash. Inferred, not measured;
see `docs/hardware.md`, "How Bass/Filter at plug-in reaches DFU".

Custom firmware sequence, console in DFU:

```bash
dfu-util -a 0 -s 0x08000000:0x20000 -U readback_pre_<date>.bin   # backup, cmp vs expected
dfu-util -a 0 -s 0x08000000 -D <image>.bin                       # no :leave, stays in DFU
dfu-util -a 0 -s 0x08000000:<image size> -U readback_<date>.bin  # cmp vs <image>.bin
```

After replug the custom firmware enumerates as `1209:0001`, `StarlightDjForHam`:
`ioreg -p IOUSB -w0 -l | grep StarlightDjForHam`.

## Documentation conventions

**Separate what was measured from what explains it.** `docs/hardware.md` marks claims as
verified, inferred or unconfirmed, and a mechanism that has not been tested says so. The
PA4 to PA5 leak is the worked example: the 6 percent figure is measured, the
sample-and-hold explanation is an untested hypothesis, and the document says both.

Every PCB observation so far comes from repair-video stills of a different console of the
same revision, not from this unit. Say so when citing one.

Write in English, including commit messages.

After a solved, verified problem, offer once to invoke the `ce-compound` skill at the
completion checkpoint only when the work produced durable project reasoning that is not
readily recoverable from the final code, tests, types, comments, or existing
documentation, and losing it would plausibly cause recurrence, material risk, or
substantial rediscovery. Apply this counterfactual: if the learning document disappeared,
would a future engineer reading the final implementation still be likely to repeat the
mistake or redo substantial investigation? If not, do not offer. Completion, effort, and
diff size alone are not enough. Offer at the checkpoint so a qualifying learning can ship
in the PR that produced it, and only where the repository treats captured learnings as
tracked, committed knowledge.
