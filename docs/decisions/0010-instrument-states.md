# 0010. Each instrument reports a state; blood pressure is removed

**Status:** Implemented (2026-12-08)

## Context

A silent stream looked the same whatever the reason: board unplugged, sensor chip not answering, nobody on
the sensor, or a signal too poor to read. The person at the gateway has to act differently in each case.
Blood pressure had no instrument, only a simulator.

## Decision

- Every instrument is in one of: **no device**, **no sensor**, **standby** (no biosignal), **bad signal**,
  **OK**, plus **unknown** while its adapter does not report.
- The adapter decides, because it is the only process that sees the board. The shared runtime reports *no
  device* when no recognised line has arrived for 4 s; the parser reports the rest from what the board says.
- Adapters publish the state on the bus on every change and once a second. The recorder's live hub marks it
  unknown after 3 s without a report. States are shown live and are not recorded.
- The page and the web view show the state in words, with a hint about the equipment, never about the
  person (see [safety scope](../safety-scope.md)).
- The ECG has one more: **no cable**. With the cable unplugged both inputs are open, which the chip shows
  unambiguously; with it plugged in and the electrodes on the table it does not.
- Blood pressure is removed: adapter, simulator, export, page. Bus signal numbers 4 and 5 are not reused, so
  old recordings stay unambiguous.

## Consequences

- Telling a missing sensor apart needs newer firmware: SpO₂ board 4, accelerometer 3. With older firmware
  that case shows as *no device*.
- "No sensor" means the chip does not answer the board. An unplugged SpO₂ finger probe looks like standby.
- The SpO₂ "no finger" limit was raised in board firmware 5 to 11000, from a measurement on this module
  (about 7480 empty, 16000 to 16700 with one person's finger).
- The states describe signal presence and readability. They are not an assessment of the person.
