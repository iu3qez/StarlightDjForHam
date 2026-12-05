# Host setup: deskHPSDR and Thetis

Procedure for loading the StarlightDjForHam MIDI layout into deskHPSDR
(primary) and Thetis (secondary). Both host mapping files are generated from
`profiles.toml`, the single layout description (KD1: one message set for
both hosts; KD4: deskHPSDR gets its mapping through an injection script,
because it has no import). Run all commands from the repository root; they
need `uv` on PATH.

## Before you flash

The console only becomes a flashable image once `firmware/include/board_config.h`
names the Bass/Filter input (plan P1). Until then the build writes
`build/starlight-NO-DFU-DO-NOT-FLASH.bin`, not `build/starlight.bin`. Read
CLAUDE.md "Flashing rule" before any `dfu-util` write: verify the original
bytes and confirm with the user first, then read back and `cmp` after
flashing, then confirm Bass/Filter plus plug still reaches DFU.

## deskHPSDR (primary)

deskHPSDR has no mapping import, so the layout is injected directly into its
props file.

1. **Check the layout.** Confirm `profiles.toml` validates and see the
   coverage figures (11/12 for deskHPSDR, break-in is the one gap, see
   `docs/upstream/deskhpsdr-cw-breakin.md`):

   ```bash
   uv run tools/profiles/generate.py validate
   ```

2. **Close deskHPSDR.** The injection script refuses to run while a process
   named `deskhpsdr` is active (R16).

3. **Find the props file.** On macOS it is
   `~/Library/Application Support/deskHPSDR/<MAC-address>.props`, named
   after the radio's MAC address (`radio.c:1699`). deskHPSDR chdirs into
   `$HOME/Library/Application Support/deskHPSDR` at start-up, before any
   props file is read or written (`src/startup.c:179`, commit `40ee3716`),
   so this location does not depend on where deskHPSDR was launched from.
   On Linux the same start-up code uses `$HOME/.config/deskhpsdr` instead.

4. **Dry run first.** Prints the lines that would be written; writes
   nothing:

   ```bash
   uv run tools/deskhpsdr_inject.py --props <path-to-props-file> --dry-run
   ```

5. **Inject.** Refuses unless `property_version=3.00`, aborts and lists any
   existing entry that differs from what this layout would write (add
   `--replace` to overwrite after reviewing that list; deskHPSDR's own
   `entries=0` filler for a number nothing is bound to is not treated as a
   conflict), writes a timestamped backup next to the props file, then
   writes the layout:

   ```bash
   uv run tools/deskhpsdr_inject.py --props <path-to-props-file>
   # or, after reviewing a conflict list:
   uv run tools/deskhpsdr_inject.py --props <path-to-props-file> --replace
   ```

   Running this command twice is safe: the second run finds nothing to
   change, writes no extra backup, and reports "already injected, nothing
   written".

6. **Start deskHPSDR** with the console plugged in.

7. **Tick the device.** deskHPSDR scans MIDI devices only at start-up and
   when the MIDI menu opens (`midi_menu.c:568` and `:1157`). Open the MIDI
   menu and tick `StarlightDjForHam` if it is not already enabled.

8. **Replug note.** If deskHPSDR was run without the console plugged in, or
   the console was replugged mid-session, the device enable is dropped on
   exit even though the entries survive. Recovery is the same as step 7:
   open the MIDI menu and tick the device again.

9. **Restore, if needed.** Puts back the latest backup that does not
   already hold this layout, byte for byte. Before overwriting, it also
   saves the file's current content to a timestamped `.prerestore` copy
   (printed on success), so nothing already on disk is lost:

   ```bash
   uv run tools/deskhpsdr_inject.py --props <path-to-props-file> --restore
   ```

## Thetis (secondary)

Thetis imports a `.m2c` file through its Midi2Cat import dialog.

1. **Generate the `.m2c` file:**

   ```bash
   uv run tools/profiles/thetis_m2c.py --out StarlightDjForHam.m2c
   ```

   This writes a table named `StarlightDjForHam step1 v1` (KTD11). Thetis
   hides any imported table whose name contains `-`, so this name never has
   one.

2. **Settings that must hold, before or right after import:**
   - `MidiMessagesPerTuneStep` = 1. A higher value divides the firmware's own
     jog acceleration a second time on the host side.
   - Setup, "MIDI control ID includes channel" (`chkMidiControlIDincludesChannel`,
     `setup.cs` around line 28521): **unticked**. Ticked, every imported
     control ID misses (`MidiDevice.cs:695-701`).
   - "Ignore 14 bit MIDI messages" may stay either setting; this layout uses
     no control number 32-63, so it is not affected either way.

3. **Import.** Open the Midi2Cat import dialog and load the `.m2c` file.

4. **Load the mapping onto the device.** Select the generated mapping and
   load it onto the device named `StarlightDjForHam`.

5. **Re-import note.** Importing the same file again does not overwrite the
   existing mapping: `AddFromImport` always adds a new one, and a name clash
   gets " Imported on \<date\>" appended. Remove stale copies through
   Thetis's Organise dialog before re-importing an updated `.m2c` file.
