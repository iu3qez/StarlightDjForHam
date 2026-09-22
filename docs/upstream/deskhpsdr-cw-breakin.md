# Upstream issue draft: dl1bz/deskhpsdr

**Status: draft. Not filed.** This is prepared for the owner (IU3QEZ) to review
and file. See `CLAUDE.md` "Documentation conventions" and `STRATEGY.md`
"Boundaries": a missing host capability gets an upstream issue, not a fork
this project maintains.

Target repository: `dl1bz/deskhpsdr`. References below are to commit
`5d36ec1`.

---

## Title

CW break-in has no MIDI/key action; also request a mapping import

## The problem

CW break-in can only be turned on or off from the mouse. `cw_breakin` is a
checkbox in the CW menu (`src/cw_menu.c:183-189`) with no entry in
`src/actions.c`'s `ActionTable`. Every other function a MIDI console needs is
reachable as a key, a wheel or a knob action there; break-in is not. A MIDI
console bound to deskHPSDR's other actions therefore still needs a mouse
click for this one function.

## Request 1: a `CW_BREAKIN` key action

Add a key action, for example `CW_BREAKIN`, to the `ActionTable` in
`src/actions.c`, that toggles the same state `cw_breakin` currently sets from
`src/cw_menu.c:183-189`. A toggle on key-down is enough; no wheel or knob
behaviour is needed.

## Request 2: a MIDI mapping import

Separately, deskHPSDR has no way to import a MIDI mapping. `ReadLegacyMidiFile`
is declared at `src/midi_layer.h:129` with no implementation, and mappings
today can only be entered through the MIDI menu's learn dialog, one control at
a time. An import path, even for deskHPSDR's own native format, would let a
mapping be generated once and loaded, instead of re-entered by hand after
every fresh install or every props file rebuild.

## Context

This request comes from building a third-party MIDI control panel from a
repurposed DJ console (Hercules DJControl Starlight) for deskHPSDR and
Thetis. The panel's firmware and host tooling are open source, at
`github.com/iu3qez/StarlightDjForHam`. Everything else the panel needs
already exists as an `ActionTable` entry; break-in is the one function that
has to stay on the mouse until this is added.

Happy to test a patch on real hardware if useful.
