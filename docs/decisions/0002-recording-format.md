# 0002 — Append-only recording files with a checksum per record

**Status:** Proposed

## Context

The recorder must work offline, survive being killed, and let a reader tell whether data is intact.
`fsync` per record is too slow for 250 samples per second on the SD card.

## Decision

A new file per recorder run: magic `MDR1`, then records of type, length, payload and CRC-32
(`services/common/include/meddesk/record.h`). A writer thread appends the queued records and calls
`fsync` once per second. `md_dump` verifies the files.

## Consequences

- A recorder crash or power cut loses up to about one second of queued samples.
- A damaged or torn record is detected, not silently read.
- No encryption and no retention policy yet.
