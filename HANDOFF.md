# StarlightDjForHam handoff

Updated 2026-09-22.

## Where the project stands

Documentation only. No firmware source, no build system, no tests. The repository was
created on 2026-09-22 at `github.com/iu3qez/StarlightDjForHam`, private.

Read `STRATEGY.md` first, then `docs/hardware.md`.

## What happened on 2026-09-22

1. Repository created and pushed, private, under `iu3qez`.
2. `docs/hardware.md` written from the reverse engineering held in the sibling `starlight`
   repository: pin map, ADC configuration, buttons, RGB lighting, debug access, and seven
   open hardware questions.
3. Strategy interview run. `STRATEGY.md` written: purpose, positioning, users,
   boundaries, four metrics, three tracks.
4. `docs/functions.md` written: the twelve functions the coverage metric counts against.
5. Compound Engineering setup: repo config, `doc/` renamed to `docs/` so CE artifacts and
   the project's own notes share one tree, scratch space gitignored, `CLAUDE.md` created
   with the knowledge-store mention and the `ce-compound` offer-first directive.

## Decisions taken

- **Host interface is sequenced, not chosen.** Step 1 is a clean MIDI implementation that
  suits ham software and needs nothing upstream. Step 2 is CAT over USB. **This
  supersedes the sibling repository's `HANDOFF.md`**, which records ANDROMEDA over USB
  CDC as the decided interface.
- **No host application named.** Thetis, piHPSDR and deskHPSDR are all still open.
- **Reverse engineering stays in the `starlight` repository.** Out of scope here.
- **One console, the Starlight.** No portable core until it is on the air.
- **A missing host capability produces an upstream issue**, not a fork this project
  maintains.
- **CW paddle, key line and any keyer are phase 2.** The question of whether the keyer
  runs in firmware or on the host was deferred with them, unanswered.
- **Audio codec: open.** Dropping it was decided during the reverse engineering, which is
  what frees ten pins for a key line. That could still be reverted, and reverting it
  leaves only PB11 and PC15.
- **Two profiles planned, SSB and CW.** Which function sits on which physical control is
  not decided.

## Corrections to earlier notes

The leak from the PA4 control into PA5: the 6 percent figure is **measured**, and the
shared sample-and-hold explanation is an **untested hypothesis**. Testing it is not being
attempted now. Treat the leak as a defect to remove, not as a diagnosed mechanism.
`docs/hardware.md` carries the corrected wording.

## Next actions

1. **PA5 capture, 60 s, no hardware needed.** Sweep that control through its full travel.
   This baselines two of the four metrics, silence when idle and full travel, and settles
   whether the leak is sampling time or a bad wiper. Run from the `starlight` repository.
2. **Jog counts per revolution**, 10 slow turns, summed signed deltas divided by 10.
   Needed to scale whatever the jogs end up emitting.
3. **Enumerate the functions the Andromeda console supported** and compare against
   `docs/functions.md`. See the research item at the end of that file.
4. **Design the step 1 MIDI message set**: channels, CC numbers, what the jogs emit, and
   how the two profiles are selected.
5. **Open the case.** The probe list is in `docs/hardware.md`, "Open hardware questions".

## Tooling lives in the sibling repository

The MIDI capture tools, the flash dumps, the Ghidra project and `flash.sh` are all in
`~/starlight`. The capture virtualenv is not tracked and has to be recreated:

```bash
python3 -m venv midienv && ./midienv/bin/pip install python-rtmidi
./midienv/bin/python tools/midilog.py DJControl 30 > capture.log
./midienv/bin/python tools/bursts.py capture.log
```

Enter DFU by holding Bass/Filter while plugging the console in. Never flash without
verifying the original bytes first and confirming with the user.
