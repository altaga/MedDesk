> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Pitch

**MedDesk: real-time interoperability for medical devices.**

> What happens when one medical device fails? Should the entire system fail with it?

## One paragraph

MedDesk is a research prototype of an edge gateway for bedside instruments, built on QNX 8.0 and a
Raspberry Pi 5. Each instrument has its own isolated process. A supervisor restarts what crashes or
hangs, a stream that stops is shown as unavailable instead of keeping its last value, and measurements
are recorded locally without any internet connection. Instruments are simulated.

## Problem

Instruments on a bench or at a bedside speak different protocols, and joining their data is often done
with software where one fault can take everything down, or leave an old number on screen looking
current. **To be supported by interviews** ([guide](interviews.md)); none has been recorded yet, so do not
state it as a finding.

## What is built

- ECG with heart rate, SpO₂ with its pulse curve, and motion, normalized to one timestamped format.
- Native QNX message passing between adapters, recorder and supervisor.
- Detection and recovery of crashed, hung and silent sources.
- Local recording with checksums, and an experimental FHIR R4 export (no errors in the HL7 validator on simulator data; not certified).
- A live dashboard behind a same-origin session, reachable only through SSH, with operator-only fault
  injection that acts on the real processes.

## Why QNX

In our [comparison on the same board](../research/qnx-linux-comparison.md), a QNX native message made a
starved low-priority server answer in microseconds because it inherited the caller's priority, while
sockets, queues and pipes waited about 14.5 s on both systems. Linux can be engineered to avoid this; on
QNX it comes with the message. The same report lists where Linux was faster, including idle sockets and
pipes. Say both.

## How we know

Measured targets, results and the commit and hardware used are in [benchmarks.md](../benchmarks.md).

## Mapping to judging criteria

| Criterion | What to show |
| --- | --- |
| Technical | Priority inheritance, supervision, measured restart and loss figures, security model of the gateway |
| Design | One screen that never shows a stale value as current; accessible states in words and shapes |
| Impact | Interview findings (pending) and the local-first behaviour |
| Innovation | Fault behaviour as the product: failures are injected live, not described |

## Limits to state when asked

- Not a medical device; no clinical validation; no alarms or interpretation.
- Simulated instruments with our own protocol; no commercial device has been integrated.
- One Raspberry Pi: no redundancy against hardware or power failure.
- The network stack runs as one process: CPU load above its priority stops network input.
- No TLS, audit trail or key rotation in the gateway; it relies on SSH.
- QNX Everywhere is licensed for non-commercial use.
