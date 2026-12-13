# 0006 — Firmware updates are signed on the build PC and delivered by the gateway

**Status:** Implemented.

## Context

Updating an instrument should not need moving it to the build PC. QNX has no ESP32 toolchain, so firmware
is built elsewhere. The motion sensor is wireless, so anyone on the same network can reach it; the SpO₂
board hangs from the gateway's USB.

## Decision

- The build PC signs each image (ECDSA P-256 over product, version, size and SHA-256). The private key
  never leaves that PC; the gateway only forwards the package.
- The device checks the signature **before** writing flash, installs only a higher version, and switches
  partitions only if the received image matches the signed hash.
- A new image is provisional. If it crashes or restarts before being confirmed, the previous one returns.
  - Motion sensor (Wi-Fi): confirms itself after 10 s connected to MedDesk; rolls back after 90 s without.
  - SpO₂ board (USB serial): the gateway confirms it once it receives measurements again. Without that it
    rolls back at its next restart, or after 90 s of its own clock (about 2.5 min: its 26 MHz crystal makes
    it run slow). The SpO₂ adapter releases the port for the update, so only one process reads it.
- Updates are pushed by hand (`scripts/ota/ota_push.py`); devices do not look for them.
- The ROM bootloader is not used to flash from the gateway: it would skip the signature and the rollback.

## Consequences

- A compromised gateway or network cannot install other firmware; losing the private key means flashing
  each device by USB with a new one.
- Measuring pauses during an update, and the stream is marked unavailable.
- The SpO₂ board restarts once when its adapter takes the port back, also after a refused package.
- A client that connects to the motion sensor's update port and says nothing pauses it for up to 2 s.
- Any user of the gateway can make a serial adapter let go of its port, for at most 5 minutes per request.
  The ports are already world-writable, so this adds no access.
- Images are not encrypted. The motion sensor's contains the Wi-Fi and MQTT passwords from `secrets.h`:
  anyone who can read an update's traffic (which still needs the Wi-Fi password) or the package file can
  extract them.
- Rollback protects against a build that cannot report to MedDesk, not against one that does but can no
  longer receive updates (over Wi-Fi); that one needs USB.
- A SpO₂ board whose sensor does not respond cannot confirm a new version.
- USB flashing is not restricted: secure boot is not enabled.
- The ECG board got the same serial update on 2026-12-08, with its own product name.
