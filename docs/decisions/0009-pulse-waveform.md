# 0009: The SpO₂ board sends its pulse curve

## Status

Implemented.

## Context

The board drew a moving pulse curve on its own screen, but sent the gateway only one SpO₂ number a second.
The page could show nothing but a history of that number, full of holes whenever the finger moved.

## Decision

- Firmware 3 also sends the curve it draws, 50 samples a second, as `P=<n>` lines, and only while its
  reading is valid.
- A new signal, `MD_SIGNAL_PLETH_WAVEFORM`, in relative sensor units. The adapter publishes it only while it
  publishes the SpO₂ number, so start-up noise never looks like a pulse.
- It travels like the ECG curve: both share the live ring, and each sample says which curve it belongs to.
- The page draws it with the percentage beside it, scaled to fit, with no scale bar.

## Consequences

- It shows the shape and rhythm of the pulse. Its height means nothing, and it is not a clinical
  plethysmogram.
- Recording grows by about 50 records a second while a finger is on the sensor.
- Samples are timed on arrival at the gateway, as every signal is, so the curve carries the jitter of the
  serial link.
- A board with older firmware still gives the number; the page says there is no pulse waveform.
- Gateway, recorder, adapter, bridge and page change together.
