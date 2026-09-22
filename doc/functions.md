# Functions the console must reach

Reference list for the **function coverage** metric in `STRATEGY.md`. Coverage is
counted against this file, per profile.

## The list

| Function | Notes |
|---|---|
| VFO | The one control where latency matters. |
| RIT | |
| Transmit power | |
| CW WPM | Keyer speed on the host side, at least in step 1. |
| Filter width | |
| APF | Audio peak filter. Type selection eventually, on/off first. |
| SNB / NB | Spectral and ordinary noise blanker. |
| NR | Noise reduction. |
| CW Spot | |
| AGC gain | |
| AGC mode | Fast, slow, auto, and setting the level. |
| Break-in | On and off. |

Twelve functions. The list is open and will grow.

## Not yet decided

- **Which profile gets which control.** Two profiles are planned, SSB and CW. The
  assignment of each function above to a physical knob, fader or button is open.
- **How each function is reached.** Depends on the host interface decision in
  `STRATEGY.md`, track 1.

## Research item

Enumerate the functions the Andromeda console supported, as the reference for what a
panel of this kind is expected to cover, and compare it against the list above. Any
function Andromeda had that is missing here is a candidate to add; any function here that
Andromeda lacked is a deliberate difference worth stating.
