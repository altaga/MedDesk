# Architecture

MedDesk is split into independent processes running on QNX 8.0 (Raspberry Pi 5). Each process has one job and
talks to the others only through native QNX messages.

![Processes, priorities and messages](images/architecture.png)

The web page is reached through two more programs on the gateway, `bridge.py` and one `rtcpeer` per viewer
([decision 0007](decisions.md#0007-viewers-on-the-web-connect-to-the-gateway-by-webrtc)). They are optional and the supervisor does not start them.

## Components

| Component | Location | Responsibility |
| --- | --- | --- |
| Adapters | [services/adapters/](../services/adapters/) | Read one instrument protocol, convert to the common measurement format, timestamp on arrival |
| Common types | [services/include/meddesk/](../services/include/meddesk/) | Measurement contract shared by every component |
| Bus | [services/bus.c](../services/bus.c) | Wrapper around QNX native messages (`MsgSend` / `MsgReceive`) and heartbeat pulses |
| Supervisor | [services/supervisor.c](../services/supervisor.c) | Restarts services that exit and kills those that stop sending heartbeats (adapters mark their own stale streams; the recorder marks those whose adapter cannot) |
| Recorder | [services/recorder/](../services/recorder/) | Stores measurements locally so the system works without network |
| Gateway | [services/gateway/](../services/gateway/) | Serves the dashboard, measurements and process health over HTTP on the loopback interface |
| Dashboard | [dashboard/](../dashboard/) | Live view of streams and their health |
| Firmware | [devices/](../devices/) | Reads the sensor, filters, judges the signal and sends lines to its adapter |
| Simulators | [tests/meddesk_sim/](../tests/meddesk_sim/) | Development only: synthetic or recorded data over TCP. The current ECG and SpO₂ adapters read USB and do not accept it |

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

Evidence and limits are in the [comparison report](qnx-linux.md). The design rules
below follow from the measurements.

| Rule | Reason | Serves |
| --- | --- | --- |
| Critical paths between adapters, bus, supervisor and recorder use native messages (`MsgSend`), **never** sockets, pipes or POSIX queues | only native messages passed the caller's priority to a starved server; the others waited about 14.5 s | R1 |
| Acquisition, bus, supervisor and recorder run at priorities **strictly above** any other CPU-bound work | with equal priorities, adapter restart took a median of 0.8 s and the ECG stream collapsed | R1, R3 |
| Internal paths (bus, supervisor, recorder) do not depend on the network stack (`io-sock`) | local processing goes on while the network stack is down | R2 (optional) |
| The recorder writes in batches | `fsync` per record is far too slow for 250 samples/s | local recording |
| The supervisor's channel keeps a fixed priority | a QNX server also takes on the priority of a *lower* priority sender; the supervisor then dropped to the gateway's priority and misjudged healthy services | R3 |
| Nothing critical waits for the recording file system: services log through the supervisor and are installed on another file system | restarts waited tens of milliseconds while the recorder synced ([decision 0004](decisions.md#0004-supervision-and-acquisition-never-wait-for-the-recording-file-system)) | R3 |

## Priorities

Supervisor 40, adapters 30, recorder 25, gateway 22, the network stack about 21, ordinary processes 10.
**Limit:** a CPU-bound task above the network stack stops instrument input, whatever the services'
priorities are.

R2 is optional: `io-sock` can be killed and restored without a reboot ([results](benchmarks.md#network-stack-restart-r2)).
The ECG and SpO₂ boards are on USB and do not notice. The wearable and the dashboard are on the network and stop
while it is down.

## Measurement contract

The shared type is defined in [services/include/meddesk/measurement.h](../services/include/meddesk/measurement.h).
Changing it is an architectural decision and needs a record in [decisions/](decisions.md).

## Open questions

- Protocols of commercial instruments: none has been integrated. Ours are in [protocols](protocols.md).
- TLS, key rotation and an audit trail for the gateway, if it is ever reached other than through SSH.
- Retention and protection of recordings.

## Safety scope

MedDesk is a research and engineering prototype. It is **not a medical device** and it is not
cleared, certified or validated for clinical use in any jurisdiction.

### What MedDesk does

- Receives measurements from our own prototype boards and normalizes them. No commercial or certified instrument
  is connected, and the SpO₂ value is an uncalibrated estimate.
- Timestamps, records and displays those measurements.
- Detects when a stream stops arriving or a process stops responding, and says so.
- Shows the raw output of the movement model that runs on the wearable
  ([review](decisions.md#0011-the-wearable-runs-a-movement-model-on-the-device)): movement only, not an assessment.

### What MedDesk does not do

- It does not diagnose, interpret waveforms, or recommend treatment.
- It does not raise clinical alarms. Any display of a stream being unavailable is a technical status,
  not a patient alert.
- It does not replace the instrument's own monitoring or alarms.
- It makes no claim that QNX, or this architecture, guarantees clinical safety. Fault tolerance has to be
  implemented and tested.

### Rules for contributors

1. Do not present simulated data as real patient data. Simulated streams must be labelled as simulated
   at the source (the simulator's configuration and the protocol identity), not with fake clinical values in
   product code.
2. Do not add diagnostic or AI interpretation features without a separate, documented safety review.
3. Do not use real patient data in the repository. Public datasets (for example PhysioNet) are allowed,
   with their license and citation recorded in `docs/`.
4. Do not claim measured performance that has not been produced by a benchmark in [benchmarks.md](benchmarks.md).
5. Report any gap, stub or limitation honestly in the docs and in the change description.
