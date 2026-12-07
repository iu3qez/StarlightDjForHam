---
name: StarlightDjForHam
last_updated: 2026-12-07
---

# StarlightDjForHam Strategy

## Purpose

There is no commercial SDR front panel for openHPSDR. The purpose-built controller,
Andromeda, is not a commercial product anymore and is poorly documented. What is
commercially available is DJ consoles: cheap, mass-produced, good form factor and
reflashable, but built for a different job.

## Positioning

Not every MIDI console the SDR software nominally supports is actually compatible, and
this one's MIDI implementation is not usable. Patching the stock firmware proved the
access and proved it is not enough, so the fix is radical rather than compensatory:
replace what the device emits at the source. The protocol is not the target, the emitter
is, so step 1 is a clean MIDI implementation that suits ham software and needs nothing
upstream, and deeper integration such as CAT over USB comes after.

## Users

**Primary:** openHPSDR operator with a DJControl Starlight, starting with IU3QEZ. They
are hiring StarlightDjForHam to put the controls their operating mode needs under their
hands instead of driving the radio with a mouse. The first build is one flat layout
covering all functions with no profile switching; separate SSB and CW profiles are
deferred.

## Boundaries

- Reverse engineering is not this repo's job. It lives in the `starlight` repo; this
  project consumes the results.
- One console, the Starlight. No portable core or per-board abstraction until the
  Starlight is on the air.
- No long-lived patch to the radio software. A missing host capability gets an upstream
  issue describing the problem, not a fork this project maintains.
- CAT over USB and any deeper host integration are step 2. Step 1 is clean MIDI.
- CW paddle, key line and any keyer are phase 2.
- The LEDs give a steady light or show a state. No decorative animation (strobe,
  breathing, colour rotation) carried over from the stock firmware.

_Resist a change when:_ it requires maintaining code in someone else's repository, or it
makes the firmware fit a second console before the Starlight is on the air.

## Key metrics

- **VFO latency** - the VFO must not perceptibly lag while tuning. Bench: jog edge to
  command out. In use: operator judgement.
- **Function coverage** - how many of the functions in `docs/functions.md` are reachable
  from the console, per profile.
- **Silence when idle** - binary. Hands off the console, no events emitted. Measured with
  a logger.
- **Full travel** - binary. Every pot and fader reaches 0 and full scale across its
  physical travel. Measured with a logger, one sweep per control.

## Tracks

### Host interface

How the console talks to the radio software: the protocol, what the host already
supports, whether the host needs modification, and the config profile shipped with a MIDI
build. Step 1 is MIDI, step 2 is CAT over USB. Later, the radio state the host sends back
drives the LEDs, where the host already sends it.

_Why it serves the approach:_ replacing the emitter only helps if what it emits is
something the radio software can already use.

### Console firmware

USB, control acquisition, the SSB and CW profiles, the fixes for the defects the
stock firmware has, and the lighting. Lighting is staged: first the two RGB zones as a
steady desk light for night operating, colour and level set from the console itself;
later radio or console state on the LEDs, and the button LEDs once `starlight` has
traced the expander output bits that drive them.

_Why it serves the approach:_ three of the four metrics live here, and this is where
"radical rather than compensatory" actually happens.

### Hardware additions (phase 2)

CW paddle, key line towards a rig, and the keep-or-drop decision on the audio codec,
which was decided as drop and could still be reverted.

_Why it serves the approach:_ deferred so the panel ships first; the console becomes more
than a panel only once it carries the operator's own key line.
