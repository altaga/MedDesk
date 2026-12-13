# 0003 — The simulated SpO₂ instrument uses TCP instead of a serial port

**Status:** Superseded: the SpO₂ and ECG boards are read over USB serial since 2026-12-08, with the QNX driver copied from the SDP.

## Context

The plan used a USB serial link. The QNX Quick Start image for Raspberry Pi 5 has no USB-serial driver,
and the only serial device present is the console.

## Decision

The SpO₂ simulator and adapter use TCP (port 5002).

## Consequences

- All three prototype streams depend on the network.
- Serial acquisition is not demonstrated.
