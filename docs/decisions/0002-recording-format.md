# 0002 — Append-only recording files with a checksum per record

**Status:** Implemented.

## Context

The recorder must work offline, survive being killed, and let a reader tell whether data is intact.
`fsync` per record is too slow for 250 samples per second on the SD card.

## Decision

A new file per recorder run: magic `MDR1`, then records of type, length, payload and CRC-32
(`services/common/include/meddesk/record.h`). A writer thread appends the queued records and calls
`fsync` once per second. `md_dump` verifies the files.

Record types: measurement, device identity, and clock anchor. Measurement timestamps are monotonic; the
anchor (written at start and every minute) pairs that clock with the gateway's wall clock so that
exports can carry dates. Readers skip record types they do not know.

## Consequences

- A recorder crash or power cut loses up to about one second of queued samples.
- A damaged or torn record is detected, not silently read.
- No encryption and no retention policy yet.
