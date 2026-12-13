# Services

C components that run on QNX 8.0 (Raspberry Pi 5), cross-compiled with
[`scripts/build_qnx.sh`](../scripts/build_qnx.sh). The portable parts and their tests also build on any computer
with [CMakeLists.txt](CMakeLists.txt). See [build and run](../docs/build.md).

| Folder | Component |
| --- | --- |
| [include/meddesk/](include/meddesk/) | Shared measurement and recording contracts (header-only) |
| [bus.c](bus.c) | QNX native IPC wrapper: publish, request/reply, heartbeats, sender identity |
| [adapters/](adapters/) | One process per instrument: [ecg](adapters/ecg.c), [spo2](adapters/spo2.c), [accel](adapters/accel.c) |
| [supervisor.c](supervisor.c) | Starts, watches and restarts services; optional fault injection |
| [recorder/](recorder/) | Offline recording and the latest state of every stream |
| [gateway/](gateway/) | Dashboard and API over HTTP on the loopback interface |
| [load.c](load.c) | Bounded CPU load for fault injection and benchmarks |

Rules:

- Each adapter is a separate executable. No adapter links another adapter's code.
- Only `bus.c` may call QNX IPC APIs directly.
- Every service includes `meddesk/measurement.h` for the data format; do not define a second one.
- Every service runs strictly above ordinary processes (priority 10). Nothing else on the system may be
  CPU-bound at or above the network stack (21): instrument input would stop.

## Adapters

One adapter process per instrument. Each reads one protocol, converts samples to `md_measurement_t`,
timestamps them, and publishes them on the bus.

| Adapter | Transport | Signals |
| --- | --- | --- |
| [adapters/ecg.c](adapters/ecg.c) | USB serial | ECG waveform, heart rate |
| [adapters/spo2.c](adapters/spo2.c) | USB serial | SpO₂, pulse curve |
| [adapters/accel.c](adapters/accel.c) | MQTT over Wi-Fi | Acceleration X, Y, Z and the movement model's four classes |

Each adapter also reports its instrument's state once a second: no device, no sensor, standby, bad signal
or OK, plus no cable for the ECG ([decision 0010](../docs/decisions.md#0010-each-instrument-reports-a-state-blood-pressure-is-removed)).

## ECG adapter

Reads the ECG 3 Click (MikroE, MAX30003) board over USB serial and publishes `MD_SIGNAL_ECG_WAVEFORM`
and `MD_SIGNAL_HEART_RATE`.

Firmware: [devices/ttgo-ecg](../devices/ttgo-ecg/) (TTGO LoRa32 V1 + MAX30003), 115200 baud.
On the QNX Pi the board appears as `/dev/serusbN` through `devc-serusb` (the CP2102 bridge).

```
meddesk-adapter-ecg --serial auto --device-id <id> --stale-ms 2000
```

`--serial auto` tries `/dev/serusb1…8` and keeps the port whose lines this parser recognises (3 lines). A port
that sends foreign lines or nothing for 5 s is released. The port in use is marked with
`/tmp/meddesk-serial-<port>.lock` (owner pid), so the SpO₂ adapter never reads it at the same time.
A fixed path (`--serial /dev/serusb1`) still works.

The port it identified is remembered in `/tmp/meddesk-serial-<adapter>.last` and tried first after a restart, so
the two adapters do not first probe each other's port (each wrong guess cost seconds). After a USB driver restart
the ports come back one by one, so an adapter waits up to 2 s for its remembered port before probing the others;
a remembered port that sends no byte within 1.5 s of being opened is opened again. The hint is dropped as soon as
the port turns out to belong to another instrument. Measured on the Pi with both boards plugged in: after a
USB driver kill both are back in 3.2–3.5 s (3 to 11 s before the hint); after an adapter kill, 2.4–2.9 s.

ESP32 boards wire the bridge's DTR and RTS to the chip's reset: on the Pi (devc-serusb, cp210x) both lines must be
high or the ESP32 stays in reset. The adapter raises them when it opens the port.

### Lines it reads

| Line | Meaning | Published |
| --- | --- | --- |
| `>ecg_mV:<v>` | one sample, millivolts | ECG waveform, quality GOOD while leads are on, UNAVAILABLE otherwise |
| `ecg=ok ... leads=on|off ... bpm=<n>` | status, once per second | heart rate when `bpm` is a number and leads are on |
| `ecg=ok ... bpm=--` | no valid beat | nothing |
| `ecg=not found` | chip did not answer | nothing; later samples are UNAVAILABLE |

Anything else is rejected and counted. Values outside −10…10 mV or 30…240 bpm are rejected too.

### State

`leads=` and `bpm=` are the board's judgement of the signal (see
[its firmware](../devices/ttgo-ecg/)), not the chip's lead-off detector.

| Seen | State |
| --- | --- |
| no board recognised on a port, or no known line for 4 s | no device |
| `ecg=not found` | no sensor |
| `leads=nocable` | no cable |
| `leads=off` | standby |
| `leads=on` and `bpm=--` | bad signal |
| `leads=on` and a heart rate | OK |

### Status

- Parser: `tests/unit/test_ecg.c` (`ctest --test-dir <build> -R ecg`). Verified on the Pi with the QNX
  aarch64 toolchain.
- Serial input: verified on the Pi against `/dev/serusb1` (the stream arrives, leads and bpm are parsed).
- Publishing to the bus needs `meddesk-recorder` running. Without it the adapter counts the samples as dropped.

### Not verified

- Heart-rate accuracy. The firmware finds beats in the last 5 s of signal
  ([`ecg_check.h`](../devices/ttgo-ecg/src/ecg_check.h)); it has not been checked against a reference.
- More than one person. With one person wearing dry copper electrodes it reported OK and 60 to 89 bpm, and
  standby with the electrodes off.
- Clinical use: this is a prototype. Nothing here is a clinical measurement.

## SpO₂ adapter

Reads the TTGO LoRa32 V1 + MAX30100 board (firmware in `devices/ttgo-spo2/src/main.cpp`) over USB serial at 115200 baud
and publishes `MD_SIGNAL_SPO2` and the pulse curve, `MD_SIGNAL_PLETH_WAVEFORM`
(firmware 3 or newer).

```
meddesk-adapter-spo2 --serial auto --device-id <id> --stale-ms 2500
```

`--serial auto` finds the board on whichever `/dev/serusbN` it got (see [ECG adapter](#ecg-adapter)).

| Line | Published |
| --- | --- |
| `SpO2=<pct> R=… PI=…% IR=… RED=… [status]` | SpO₂, 50…100 %, from the 4th number in a row (see below) |
| `P=<n>` | pulse curve sample, relative sensor units, only while the SpO₂ number is published |
| `SpO2=-- … [status]` | nothing; the stream goes unavailable after `--stale-ms` |
| `[…]`, `=== … ===`, blank | nothing (boot information) |

### State

| Seen | State |
| --- | --- |
| no board recognised on a port, or no known line for 4 s | no device |
| `[Sin sensor]` (firmware 4 or newer) or `[max30100] no response` | no sensor |
| `[Pon el dedo]`, or the first three numbers in a row | standby |
| any other `SpO2=--` | bad signal |
| a number, from the 4th in a row | OK |

Anything else is rejected and counted. Parser test: `tests/unit/test_spo2.c`.

The first three numbers in a row are held back: with older firmware the board was seen reporting 84.9 % with
no finger on it, from the start-up transient. Firmware 5 treats a mean IR below 11000 as no finger (this
module reads about 7480 empty and 16000 to 16700 with a finger, measured with one person). A weaker contact
could read below the limit and show as standby.

The firmware's SpO₂ is an uncalibrated estimate (110 − 25·R). It is not a clinical measurement.

## Accelerometer adapter

Receives X, Y and Z acceleration in g from the wireless Core2 ([firmware](../devices/m5core2-accel/))
and publishes `MD_SIGNAL_ACCEL_X/Y/Z`, and the raw probabilities of the wearable's movement model
([decision 0011](../docs/decisions.md#0011-the-wearable-runs-a-movement-model-on-the-device)).
Movement only: it is not a vital sign.

The adapter is its own MQTT endpoint ([protocol](../docs/protocols.md#mddev1-over-mqtt)). It needs
`--secret-file`, one line with the instrument's password; without it every connection is refused.

### State

No authenticated link, or no message for 4 s: no device. `ACC-NOSENSOR` (firmware 3 or newer): no sensor.
Readings arriving: OK.

## Bus

Wrapper around QNX native IPC. Other services use it instead of calling QNX APIs directly. See
[decision 0001](../docs/decisions.md#0001-use-qnx-native-message-passing-for-inter-process-communication).

- Publishing is a synchronous native message with a send timeout. Only processes of the same user as the
  server may publish.
- Requests (live state, status, fault commands) are replied to without blocking the server.
- Heartbeats are pulses; the unprivileged gateway proves it is alive through its status requests.
- Servers learn the sender's process and user from the kernel.
- A server either inherits each sender's priority or keeps its own (`md_listen_mode_t`). The recorder
  inherits; the supervisor does not.

## Supervisor

Starts the services in [`system.example.conf`](system.example.conf), restarts any that exit, and kills those that send no
heartbeat for 2 s. It runs at priority 40 on a fixed-priority channel. The services print into a pipe that the
supervisor reads, and one thread writes the log, so that neither its clients' priorities nor a slow disk
delay supervision or the services ([decision 0004](../docs/decisions.md#0004-supervision-and-acquisition-never-wait-for-the-recording-file-system)). Stale data is marked by
the adapters and the recorder.

A line whose executable is an absolute path is a **system driver**, such as the USB serial driver
(`/system/bin/devc-serusb -o nodaemon`) that the ECG and SpO₂ boards need. It must be owned by root and
writable by nobody else, since root runs it. It gets no `--service-id`, sends no heartbeats and is
restarted when it exits; `nodaemon` keeps it in the process the supervisor started. The QNX image does not
start this driver, so without this line a reboot leaves both boards without a port.

It keeps its newest 32 log lines in memory and sends them with every status reply, so the dashboard can
show what it did (a death the kernel reported, the replacement started and its first heartbeat, the steps
of a network restart). A line equal to one in the last 3 s is left out of that list, so a service retried
every second while the network is down does not push out the rest; `run.log` keeps every line.

`--fault-injection` (off by default) lets the gateway it started:

- kill or freeze a service (a driver can only be killed: with no heartbeat, a frozen one would go unseen);
- run a CPU load for up to 60 s;
- restart the network stack, through [`scripts/netrestart.sh`](../scripts/netrestart.sh) (installed as
  `netrestart`). It arms a reboot first, kills `io-sock` and the network daemons, waits 5 s, starts them
  again and cancels the reboot once the board has an address, reaches its router and runs its SSH server.
  If the network is not back within 2 minutes, the board reboots. One at a time.

Measured on the Pi on 2026-12-09, one run each, with the boards unplugged: the USB serial driver was
running again 0.47 ms after a kill; the network was back 18 s after the stack was killed (5 s of that on
purpose), with no reboot. The gateway and the motion adapter exited with the stack and were restarted by
the supervisor; the motion sensor and the web bridge reconnected by themselves.

With both boards plugged in (2026-12-09, three driver kills): the driver is back in about 0.5 ms and both ports
in 0.43 s; the ECG and SpO₂ adapters exit with their ports, are restarted, and both instruments report again
3.2–3.5 s after the kill. Most of that is the boards answering on a newly opened port (see
[ECG adapter](#ecg-adapter)).

A network restart with both boards plugged in (same day): network back in 18 s, no reboot. The USB driver and the
ECG and SpO₂ adapters were not restarted and logged nothing; the recorder marked only the motion sensor's
signals unavailable. The gateway and the motion adapter need `io-sock` even for 127.0.0.1, so they crash-loop
until it is back, then start again.

## Recorder

Stores measurements locally in the format of [decision 0002](../docs/decisions.md#0002-append-only-recording-files-with-a-checksum-per-record),
only while the operator has asked for it ([decision 0008](../docs/decisions.md#0008-the-gateway-records-only-when-the-operator-asks)),
and keeps the latest state of every stream in memory for the gateway (`hub.c`); a value older than its
instrument's limit is reported unavailable even if the adapter died without saying so. If no adapter says
so within 0.5 s after that limit, the recorder also writes the "unavailable" mark to the file, so a
recording never shows such an interruption only as missing time. `md_dump` verifies and summarizes
recordings.

Each start makes one file, `md-<unix seconds>-<number>.mdr`. The recorder keeps the list of files in memory
(`catalog.c`) and deletes only files on that list, never the one being written. While recording is on it keeps
a marker, `/dev/shmem/meddesk-recording` (`--state <file>`), so that a restarted recorder carries on in a new
file; the marker does not survive a reboot.

A crash of the recorder loses what was not yet flushed, up to about 1 s in normal operation.

## Gateway

Serves the dashboard and a small API from the same origin. One thread pulls state from the recorder and
supervisor over the bus every 100 ms; HTTP clients only read that copy, so they add no load to
acquisition. Unavailable streams are reported without a value.

### API

| Route | Role | Notes |
| --- | --- | --- |
| `POST /api/session` `{"key": "…"}` | public | Exchanges an access key for a session cookie |
| `GET /api/session` | viewer | Role and CSRF value |
| `DELETE /api/session` | viewer + CSRF | Sign out |
| `GET /api/live` | viewer | Server-sent events, one state object about every 100 ms |
| `GET /api/snapshot` | viewer | The same object once |
| `POST /api/recording` | operator + CSRF | `{"action":"start"\|"stop"}` or `{"action":"delete","id":"md-…"}`; 202 when accepted |
| `POST /api/fault` | operator + CSRF | `{"action":"kill"\|"freeze","service":"ecg"}` or `{"action":"load","seconds":1..60}` |

### Security model

- Listens on `127.0.0.1` only and has no TLS of its own. Remote access is through SSH:
  `ssh -L 8080:127.0.0.1:8080 <target>`, then open `http://localhost:8080`. Do not expose the port.
- Two random 256-bit keys, `viewer.key` and `operator.key`, are created on first start in
  `data/secrets/` (owner-only). Read them with `sudo cat`.
- Sessions live in memory. The cookie is `__Host-md_session; Secure; HttpOnly; SameSite=Strict`;
  idle expiry 30 minutes (an open live view counts as use), absolute expiry 8 hours, 8 sessions at most.
- Order for every request: authenticate, authorize (route, method, role, CSRF, same origin), validate.
- `Host` must be a loopback name. No CORS headers are sent. Strict Content-Security-Policy.
- Request size, time, connection (16) and live view (4) limits; failed sign-ins and per-session requests
  are rate limited. Logs contain route, outcome and role only.
- The process drops root to an unprivileged user before accepting connections. The supervisor accepts
  fault commands only from the gateway process it started, and only with `--fault-injection`.

- A connection that never sends a byte is closed without a response. Browsers open spare connections, and
  an unsolicited error waiting on one would be read as the reply to the next request.

Tests: [`tests/target/gateway_api.py`](../tests/target/gateway_api.py) (negative
authentication, authorization, CSRF, validation) and
[`dashboard_e2e.py`](../tests/target/dashboard_e2e.py).

### Limits

- Anyone with root on the target can read the keys and recordings.
- No audit trail beyond the log, no key rotation command (delete the key file and restart), no TLS.
