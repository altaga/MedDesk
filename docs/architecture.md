# Architecture

MedDesk is split into independent processes running on QNX 8.0 (Raspberry Pi 5). Each process has one job and
talks to the others only through native QNX messages.

![Processes, priorities and messages](diagrams/architecture.png)

The web page is reached through two more programs on the gateway, `bridge.py` and one `rtcpeer` per viewer
([decision 0007](decisions/0007-cloud-view.md)). They are optional and the supervisor does not start them.

## Components

| Component | Location | Responsibility |
| --- | --- | --- |
| Adapters | [services/adapters/](../services/adapters/) | Read one instrument protocol, convert to the common measurement format, timestamp on arrival |
| Common types | [services/common/](../services/common/) | Measurement contract shared by every component |
| Bus | [services/bus/](../services/bus/) | Wrapper around QNX native messages (`MsgSend` / `MsgReceive`) and heartbeat pulses |
| Supervisor | [services/supervisor/](../services/supervisor/) | Restarts services that exit and kills those that stop sending heartbeats (adapters mark their own stale streams; the recorder marks those whose adapter cannot) |
| Recorder | [services/recorder/](../services/recorder/) | Stores measurements locally so the system works without network |
| Gateway | [services/gateway/](../services/gateway/) | Serves the dashboard, measurements and process health over HTTP on the loopback interface |
| Dashboard | [dashboard/](../dashboard/) | Live view of streams and their health |
| Firmware | [devices/](../devices/) | Reads the sensor, filters, judges the signal and sends lines to its adapter |
| Simulators | [tests/simulators/](../tests/simulators/) | Development only: synthetic or recorded data over TCP. The current ECG and SpO₂ adapters read USB and do not accept it |

## Design principles

1. **Isolation.** A failing adapter must not affect other streams.
2. **Explicit unavailability.** When a stream is lost, the system marks it as unavailable; it never
   holds or repeats old values as if they were current.
3. **Timestamps at the edge.** Every measurement carries the time it was received by the gateway.
4. **Local first.** Processing and recording continue without internet or an upstream network. If the
   link to an instrument is lost, its stream is marked unavailable until it returns.
5. **Measure, don't assume.** Reliability claims come from benchmarks in [benchmarks.md](benchmarks.md).

## Requirements that justify QNX

| # | Requirement | Prototype target |
| --- | --- | --- |
| R1 | A critical request is answered promptly even when lower-priority services are starved by CPU load | worst case < 1 ms on native QNX messages |
| R2, optional | The network stack can be killed and restored without a reboot | < 30 s |
| R3 | A crashed adapter is running again quickly even under CPU load | worst case < 10 ms |

Evidence and limits are in the [comparison report](research/qnx-linux-comparison.md). The design rules
below follow from the measurements.

| Rule | Reason | Serves |
| --- | --- | --- |
| Critical paths between adapters, bus, supervisor and recorder use native messages (`MsgSend`), **never** sockets, pipes or POSIX queues | only native messages passed the caller's priority to a starved server; the others waited about 14.5 s | R1 |
| Acquisition, bus, supervisor and recorder run at priorities **strictly above** any other CPU-bound work | with equal priorities, adapter restart took a median of 0.8 s and the ECG stream collapsed | R1, R3 |
| Internal paths (bus, supervisor, recorder) do not depend on the network stack (`io-sock`) | local processing goes on while the network stack is down | R2 (optional) |
| The recorder writes in batches | `fsync` per record is far too slow for 250 samples/s | local recording |
| The supervisor's channel keeps a fixed priority | a QNX server also takes on the priority of a *lower* priority sender; the supervisor then dropped to the gateway's priority and misjudged healthy services | R3 |
| Nothing critical waits for the recording file system: services log through the supervisor and are installed on another file system | restarts waited tens of milliseconds while the recorder synced ([decision 0004](decisions/0004-nothing-critical-waits-for-the-disk.md)) | R3 |

## Priorities

Supervisor 40, adapters 30, recorder 25, gateway 22, the network stack about 21, ordinary processes 10.
**Limit:** a CPU-bound task above the network stack stops instrument input, whatever the services'
priorities are.

R2 is optional: `io-sock` can be killed and restored without a reboot ([results](benchmarks.md#network-stack-restart-r2)).
The ECG and SpO₂ boards are on USB and do not notice. The wearable and the dashboard are on the network and stop
while it is down.

## Measurement contract

The shared type is defined in [services/common/include/meddesk/measurement.h](../services/common/include/meddesk/measurement.h).
Changing it is an architectural decision and needs a record in [decisions/](decisions/).

## Open questions

- Protocols of commercial instruments: none has been integrated. Ours are in [protocols](protocols.md).
- TLS, key rotation and an audit trail for the gateway, if it is ever reached other than through SSH.
- Retention and protection of recordings.
