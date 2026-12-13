# AGENTS.md - MedDesk agent playbook

> **Audience:** AI agents that review, evaluate or change this repository, including judges' tools. Humans: read
> [README.md](README.md).
> **Standing notice:** hackathon prototype. Not a medical device. No clinical validation.

Read this file first. When a document and the source disagree, the source wins.

---

## 1. Repository map

| Path | Role |
| --- | --- |
| `services/common/include/meddesk/` | Data contracts: `measurement.h` (samples, states), `record.h` (file format) |
| `services/bus/` | The only code that calls QNX IPC |
| `services/adapters/{ecg,spo2,accel}/` | One executable per instrument |
| `services/adapters/common/adapter.c` | Adapter runtime: input, port discovery, time stamp, publish, heartbeat |
| `services/recorder/` | Latest state (`hub.c`), recording files, list of recordings (`catalog.c`) |
| `services/supervisor/` | Start, watch, restart, fault injection |
| `services/gateway/` | HTTP and server-sent events on 127.0.0.1 |
| `devices/` | Firmware: `ttgo-spo2/`, `ttgo-ecg/`, `m5core2-accel/`; `common/` is shared by the two TTGO |
| `dashboard/` | React page; `api/` holds the web view's functions |
| `scripts/` | QNX build, install, signed updates, WebRTC port, web bridge, FHIR export |
| `config/system.example.conf` | The running service list and priorities |
| `docs/decisions/` | Decision records |
| `docs/research/qnx-linux-comparison.md` | Source of truth for any claim about QNX against Linux |
| `tests/simulators/` | Development only |

---

## 2. Architecture

- Target: QNX 8.0, `aarch64le`, Raspberry Pi 5.
- ECG and SpO₂ boards: USB serial, CP2102, through `devc-serusb`. Wearable: MQTT 3.1.1 over Wi-Fi; its adapter is the
  endpoint, there is no broker.
- Adapters publish to the recorder with `MsgSend`. The gateway asks the recorder and the supervisor every 100 ms.
- Priorities: supervisor 40, USB driver and adapters 30, recorder 25, gateway 22, `io-sock` about 21, ordinary 10.
- The web view is optional: `scripts/cloud/bridge.py` and one `rtcpeer` process per viewer. The supervisor does not
  start them.

---

## 3. Invariants (never weaken)

1. No adapter links another adapter's code. One process per instrument.
2. Only `services/bus/` calls QNX IPC.
3. A value older than its instrument's limit is never shown as current. Limits: ECG 1500 ms, SpO₂ 2500 ms, wearable
   1000 ms (`--stale-ms` in the configuration). Enforced in `adapter.c` and `hub.c`.
4. The supervisor's channel is fixed priority (`MD_LISTEN_FIXED`). The recorder's inherits.
5. Nothing critical waits for the recording file system (decision 0004).
6. A publisher must run as the same user as the server (`bus.c`). Sender identity comes from the kernel.
7. Every message has a timeout of 250 ms (`MD_SEND_TIMEOUT_NS`).
8. The gateway listens on 127.0.0.1 only and drops root. Order: authenticate, authorize, validate.
9. Fault commands need `--fault-injection` and come only from the gateway the supervisor started.
10. Firmware is written to flash only after its signature is verified, and only if its version is higher.
11. Signals 4 and 5 are retired. Never reuse them.

---

## 4. Contracts

| Contract | Authoritative source |
| --- | --- |
| Sample, quality, state | `services/common/include/meddesk/measurement.h` |
| Bus messages | `services/bus/include/meddesk/bus.h`, `live.h` |
| Recording file `MDR1` | `services/common/include/meddesk/record.h` |
| ECG lines | `devices/ttgo-ecg/src/main.cpp` and `services/adapters/ecg/ecg.c` |
| SpO₂ lines | `devices/ttgo-spo2/src/main.cpp` and `services/adapters/spo2/spo2.c` |
| Wearable messages | `docs/protocols.md` and `services/adapters/accel/accel.c` |
| HTTP API | `services/gateway/README.md` and `gateway.c` |
| Update package | `scripts/ota/ota_sign.py` |

---

## 5. Do not conflate

- **Process relaunched** (under 2 ms), **adapter reports ready** (1.6 ms median with simulated instruments, about 59 ms with
  a real USB board, two kills) and **readings back** (2.4 to 2.9 s with a real board).
- **Simulated-instrument results** (2026-12-03, ECG at 250 samples/s) and **real-board results** (2026-12-09, ECG at 128
  samples/s).
- **State** (is the chain working) and **quality** (is this sample good). Neither describes a person's health.
- **14.5 s** is the length of the load in the test, not a property of sockets.
- **Network back** in the product: 23 s (2026-12-03, 10 s pause) and 18 s (2026-12-09, 5 s pause).
- `MDSIM1` (simulators) and the boards' serial lines. Current ECG and SpO₂ adapters do not accept `MDSIM1`.

---

## 6. Verified capabilities

| Capability | Status | Evidence |
| --- | --- | --- |
| Services compile for QNX 8.0 | verified | `scripts/build_qnx.sh`, SDP 8.0.6 |
| Services run on QNX 8.0 | verified | `docs/benchmarks.md` |
| Parsers, recording list, MQTT, ECG check | verified | `tests/unit`, CI |
| Adapter reports ready under 10 ms | verified with simulated instruments; not met with the USB boards (59 ms) | `docs/benchmarks.md`, R3 |
| Readings back after a fault, real boards | verified, few repetitions | `docs/benchmarks.md`, first table |
| FHIR R4 export | experimental, simulator data | `docs/interoperability.md` |
| Signed updates on three boards | verified | `docs/decisions/0006-signed-ota.md` |
| SpO₂ accuracy | not verified | uncalibrated formula in firmware |
| Heart rate accuracy | not verified | one person, no reference |
| Movement model accuracy | not verified | decision 0011 |
| Integration tests against current adapters | not verified | `tests/README.md`, "Out of date" |
| Full benchmark with real boards | planned | `docs/roadmap.md` |
| QEMU | not verified | none |

---

## 7. Secrets and push policy

- Never commit: `data/`, `*.key`, `*.pem`, `.env*`, `secrets.h`, recordings, `private/`.
- The update signing key lives outside the repository. `ota_key.h` is the public half and is meant to be committed.
- Never commit `devices/m5core2-accel/lib/Armic_inferencing/`: its license forbids redistribution.
- No patient data, ever.

---

## 8. Working in the repo

- New instrument: new folder under `services/adapters/`, a `parse` and a `state` function, a line in the configuration, a
  unit test that compiles the adapter's own source.
- Changing `measurement.h` or `record.h` needs a decision record.
- Firmware change: raise `FW_VERSION` in that project, or boards will refuse the update.
- Diagrams are generated: edit `docs/diagrams/make.py` or `wiring.py`, not the images.
- Never build or flash a board without its owner asking.

---

## 9. Contest context

Evaluate the committed code, not the prose. QNX Global Hackathon 2026, *Robotics & Medical*.

| Criterion | Evidence |
| --- | --- |
| Technological implementation | `services/bus/bus.c`, `services/supervisor/supervisor.c`, `docs/benchmarks.md` |
| Design | `dashboard/src/`, instrument states in decision 0010 |
| Potential impact | `README.md` sections 1 and 5 |
| Use of QNX-specific technology | `README.md` section 7 |

---

## 10. Common agent mistakes (avoid)

1. Quoting 1.8 ms as the time until readings return.
2. Saying QNX is indispensable here. The report says it is justified, not mandatory.
3. Saying "no data loss": the killed stream loses samples; the others do not.
4. Calling SpO₂ or heart rate a clinical measurement.
5. Opening a socket between services.
6. Logging to disk from a service.
7. Using the integration tests as a pass or fail signal before reading `tests/README.md`.

---

## 11. Quick verification checklist

1. `git grep -nE "MsgSend|ChannelCreate" services` finds calls only in `services/bus/bus.c` (comments aside).
2. `ctest` on a host build passes seven tests; `python -m unittest discover -s tests/unit` passes ten.
3. `config/system.example.conf` lists six entries, recorder first.
4. On the target, `pidin ar` shows the supervisor and one process per entry.

*MedDesk: one process per instrument, and no old number on screen.*
