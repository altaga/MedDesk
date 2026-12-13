# Architecture decision records

Each significant technical decision gets a numbered section with these parts:
**Status**, **Context**, **Decision**, **Consequences**. Implemented records are not edited; a change of
direction gets a new record that supersedes the old one.

| No. | Title | Status |
| --- | --- | --- |
| 0001 | Use QNX native message passing for inter-process communication | Implemented |
| 0002 | Append-only recording files with a checksum per record | Implemented |
| 0003 | The simulated SpO₂ instrument uses TCP instead of a serial port | Superseded by USB serial |
| 0004 | Supervision and acquisition never wait for the recording file system | Implemented |
| 0005 | The wireless accelerometer sends over MQTT, and its adapter is the endpoint | Implemented |
| 0006 | Firmware updates are signed on the build PC and delivered by the gateway | Implemented |
| 0007 | Viewers on the web connect to the gateway by WebRTC | Implemented |
| 0008 | The gateway records only when the operator asks | Implemented |
| 0009 | The SpO₂ board sends its pulse curve | Implemented |
| 0010 | Each instrument reports a state; blood pressure is removed | Implemented |
| 0011 | The wearable runs a movement model on the device | Implemented |

## 0001: Use QNX native message passing for inter-process communication

**Status:** Implemented.

### Context

Each instrument adapter runs as its own process. The supervisor, recorder and gateway need the
measurements and health signals with low, predictable latency. Adapters must not be able to
block one another.

### Decision

Use QNX native IPC (`ChannelCreate`, `MsgSend`, `MsgReceive`) for data exchange between processes,
and QNX timer pulses for liveness and stale-data detection. Wrap these calls in `services/bus.c` so the
rest of the code does not depend on QNX APIs directly.

### Consequences

- Priority inheritance and scheduling come from the OS; the project must still implement and test recovery
  behavior itself.
- The bus wrapper must compile or be stubbed on non-QNX hosts for unit tests; those stubs are test-only.
- Choosing a different transport later means changing `services/bus.c` only, which is the reason for the wrapper.

## 0002: Append-only recording files with a checksum per record

**Status:** Implemented.

### Context

The recorder must work offline, survive being killed, and let a reader tell whether data is intact.
`fsync` per record is too slow for 250 samples per second on the SD card.

### Decision

A new file per recorder run: magic `MDR1`, then records of type, length, payload and CRC-32
(`services/include/meddesk/record.h`). A writer thread appends the queued records and calls
`fsync` once per second. `md_dump` verifies the files.

Record types: measurement, device identity, and clock anchor. Measurement timestamps are monotonic; the
anchor (written at start and every minute) pairs that clock with the gateway's wall clock so that
exports can carry dates. Readers skip record types they do not know.

### Consequences

- A recorder crash or power cut loses up to about one second of queued samples.
- A damaged or torn record is detected, not silently read.
- No encryption and no retention policy yet.

## 0003: The simulated SpO₂ instrument uses TCP instead of a serial port

**Status:** Superseded: the SpO₂ and ECG boards are read over USB serial since 2026-12-08, with the QNX driver copied from the SDP.

### Context

The plan used a USB serial link. The QNX Quick Start image for Raspberry Pi 5 has no USB-serial driver,
and the only serial device present is the console.

### Decision

The SpO₂ simulator and adapter use TCP (port 5002).

### Consequences

- All three prototype streams depend on the network.
- Serial acquisition is not demonstrated.

## 0004: Supervision and acquisition never wait for the recording file system

**Status:** Implemented.

### Context

Two faults found while measuring the prototype on the Raspberry Pi 5 with a microSD card:

- Under CPU load the supervisor was blocked for tens of seconds writing its own log, and then judged
  healthy services as hung.
- While the recorder made data durable (`fsync`), other operations on the same file system waited. In a
  diagnostic run of 40 adapter kills, 17 restarts took more than 10 ms (worst 93 ms). With recordings
  kept in RAM the worst was 6 ms, which identified the cause. Three things made a restart wait: loading
  the executable from that file system, the new adapter printing its first line to the log on it, and
  the new process inheriting the supervisor's open log file. In 100 kills each: with none of them fixed,
  45 restarts exceeded 10 ms; with the first two fixed, 11; with all three, none.

### Decision

- The supervisor writes its log from its own thread. Services print into a pipe read by the supervisor,
  which queues the lines for that thread. When the queue is full, lines are dropped.
- Services inherit no descriptor of a file on disk from the supervisor.
- Services are installed ([`scripts/install.sh`](../scripts/install.sh)) on a file system other than
  the one that holds recordings.
- The recorder writes and syncs from a thread separate from the one that receives messages.

### Consequences

- A slow or busy card delays the log and the recording, not supervision, acquisition or restarts.
- Log lines can be lost under extreme conditions; the recording, not the log, is the record of data.
- Services started by hand from the recording file system lose the restart timing measured with the
  installed layout.
- The gateway still reads its web files and keys from the data file system when it starts.
- A single card remains a single point of failure, and card-level stalls have not been characterised.

## 0005: The wireless accelerometer sends over MQTT, and its adapter is the endpoint

**Status:** Implemented.

### Context

The motion sensor (M5Stack Core2) is the one wireless instrument. The QNX image has no Bluetooth stack,
and neither it nor its package repository offers an MQTT broker.

### Decision

- Wi-Fi and MQTT 3.1.1. The adapter accepts the connection itself, with a password, QoS 0 and one topic.
  There is no broker.
- Three signals are added to the measurement contract: `MD_SIGNAL_ACCEL_X/Y/Z`, in g.

### Consequences

- One process per instrument still holds: no shared broker whose failure would stop several streams.
- Only what [MDDEV1 over MQTT](protocols.md#mddev1-over-mqtt) lists is supported; a second subscriber
  or QoS above 0 would need a real broker.
- No TLS: the link relies on Wi-Fi encryption.
- Acceleration is movement, not a vital sign: it is not exported to FHIR.

## 0006: Firmware updates are signed on the build PC and delivered by the gateway

**Status:** Implemented.

### Context

Updating an instrument should not need moving it to the build PC. QNX has no ESP32 toolchain, so firmware
is built elsewhere. The motion sensor is wireless, so anyone on the same network can reach it; the SpO₂
board hangs from the gateway's USB.

### Decision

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

### Consequences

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

## 0007: Viewers on the web connect to the gateway by WebRTC

**Status:** Implemented.

### Context

The readings must also be visible on a public web address. The gateway's server listens only on its
loopback interface, and acquisition must not depend on the internet. A first version posted snapshots to a
web store and had the page poll it; that would have used up the free plan of the store in about six days
and lagged by one to three seconds.

### Decision

- The web side (Vercel) serves the same dashboard and only introduces a viewer to the gateway. The viewer
  leaves a WebRTC offer there; a program on the gateway (`scripts/web/bridge.py`) asks every 10 s,
  outwards over HTTPS and signed with HMAC-SHA256, and returns an answer. Readings then travel on an
  encrypted data channel from the gateway to the browser and are not stored on the web.
- Each viewer has its own process (`rtcpeer`, built with [libdatachannel](../scripts/web/)). It ends no
  later than the viewer's session. Three at most.
- The gateway's server is not exposed. The bridge reads it as any viewer and rebuilds what leaves field by
  field.
- *Changed 2026-12-09, at the owner's request, for demonstrations:* any signed-in web viewer may inject
  faults, with the same buttons as the operator on the gateway's page. The command travels back on the
  encrypted data channel; `rtcpeer` accepts only short one-line text, at most one message every 0.5 s, and
  ends the connection on anything else. The bridge accepts only kill or freeze of a named service, a CPU
  load of 1–60 s, or a network restart, at most one command every 2 s from all viewers together and one
  network restart every 2 minutes, and passes it to the gateway with an operator session; the gateway checks
  it again. The bridge does this only when started with the operator key (`--operator-key-file`), and the
  buttons show only while the supervisor allows faults (`--fault-injection`). Recording stays on the gateway's
  page.
- Viewing needs an access key, exchanged for a `__Host-` session cookie (HttpOnly, Secure,
  SameSite=Strict).
- Without data for 4 s the page says so and shows nothing as current.

### Consequences

- The gateway now opens a UDP port per connected viewer. Its address, local and public, is part of the
  answer given to a signed-in viewer, and a public STUN server (Cloudflare) learns the public one.
- There is no TURN relay: from networks that do not allow a direct connection the page cannot show data,
  and says so.
- The web providers (Vercel and Upstash) relay the connection descriptions, so they are trusted not to
  impersonate either side. Readings do not pass through them.
- Watching costs the store nothing. Waiting for viewers costs about 260 thousand commands a month of the
  500 thousand in the free plan; a new connection costs about 50.
- A new viewer waits up to about 10 s before data appears.
- The bridge is not supervised and does not start by itself after a reboot.
- A session cookie stays valid until it expires (8 h); signing out only removes it from that browser. To
  cut all sessions, change `SESSION_SECRET`, redeploy and restart the bridge.
- Acquisition, recording and the local dashboard work as before without the bridge or the internet.
- Since the change above, the access key is enough to kill processes on the gateway and restart its network
  from anywhere. Anyone who has it can interrupt the motion sensor and the web view, and can keep the
  instruments restarting every 2 s. To go back to watching only, start the bridge without
  `--operator-key-file` or the supervisor without `--fault-injection`.

## 0008: The gateway records only when the operator asks

### Status

Implemented.

### Context

The recorder wrote everything from the moment it started: about 26 MB an hour, one file per start of the
process, with no list and no way to remove any of it except by hand on the target. Most of that data was
nobody's intention to keep.

### Decision

- The recorder starts **not recording**. The operator starts and stops each recording on the gateway's own
  page. Each start makes one file.
- The page lists the recordings (start, length, size). The operator can delete one, after confirming. The
  recording being written cannot be deleted.
- Viewers, including the web view (decision 0007), see the list and whether a recording is running. They
  cannot start, stop or delete: the web service has no way to send orders to the gateway.
- Recording is a state that survives a crash of the recorder, not a reboot: a marker in `/dev/shmem` makes a
  restarted recorder carry on in a new file.
- Live view, staleness marks and the supervision of processes work the same whether or not it is recording.
- All work on the recording file system, including deletion, stays in the recorder's writer thread
  (decision 0004). The list is kept in memory.

### Consequences

- Data that arrives while not recording is not kept anywhere.
- After a power cut or reboot the gateway comes back not recording.
- Between a crash of the recorder and its restart, up to about 1 s of data not yet flushed is lost, and the
  recording continues as a second entry in the list.
- There is no automatic rotation or size limit: files stay until the operator deletes them. A failed write
  ends the recording rather than pretending to continue.
- Deleting is permanent. The gateway keeps an audit line for each order in its log.
- The list shows at most the 64 newest recordings. For files made before this change, the length shown is
  estimated from the time of the last write.

## 0009: The SpO₂ board sends its pulse curve

### Status

Implemented.

### Context

The board drew a moving pulse curve on its own screen, but sent the gateway only one SpO₂ number a second.
The page could show nothing but a history of that number, full of holes whenever the finger moved.

### Decision

- Firmware 3 also sends the curve it draws, 50 samples a second, as `P=<n>` lines, and only while its
  reading is valid.
- A new signal, `MD_SIGNAL_PLETH_WAVEFORM`, in relative sensor units. The adapter publishes it only while it
  publishes the SpO₂ number, so start-up noise never looks like a pulse.
- It travels like the ECG curve: both share the live ring, and each sample says which curve it belongs to.
- The page draws it with the percentage beside it, scaled to fit, with no scale bar.

### Consequences

- It shows the shape and rhythm of the pulse. Its height means nothing, and it is not a clinical
  plethysmogram.
- Recording grows by about 50 records a second while a finger is on the sensor.
- Samples are timed on arrival at the gateway, as every signal is, so the curve carries the jitter of the
  serial link.
- A board with older firmware still gives the number; the page says there is no pulse waveform.
- Gateway, recorder, adapter, bridge and page change together.

## 0010: Each instrument reports a state; blood pressure is removed

**Status:** Implemented (2026-12-08)

### Context

A silent stream looked the same whatever the reason: board unplugged, sensor chip not answering, nobody on
the sensor, or a signal too poor to read. The person at the gateway has to act differently in each case.
Blood pressure had no instrument, only a simulator.

### Decision

- Every instrument is in one of: **no device**, **no sensor**, **standby** (no biosignal), **bad signal**,
  **OK**, plus **unknown** while its adapter does not report.
- The adapter decides, because it is the only process that sees the board. The shared runtime reports *no
  device* when no recognised line has arrived for 4 s; the parser reports the rest from what the board says.
- Adapters publish the state on the bus on every change and once a second. The recorder's live hub marks it
  unknown after 3 s without a report. States are shown live and are not recorded.
- The page and the web view show the state in words, with a hint about the equipment, never about the
  person (see [safety scope](architecture.md#safety-scope)).
- The ECG has one more: **no cable**. With the cable unplugged both inputs are open, which the chip shows
  unambiguously; with it plugged in and the electrodes on the table it does not.
- Blood pressure is removed: adapter, simulator, export, page. Bus signal numbers 4 and 5 are not reused, so
  old recordings stay unambiguous.

### Consequences

- Telling a missing sensor apart needs newer firmware: SpO₂ board 4, accelerometer 3. With older firmware
  that case shows as *no device*.
- "No sensor" means the chip does not answer the board. An unplugged SpO₂ finger probe looks like standby.
- The SpO₂ "no finger" limit was raised in board firmware 5 to 11000, from a measurement on this module
  (about 7480 empty, 16000 to 16700 with one person's finger).
- The states describe signal presence and readability. They are not an assessment of the person.

## 0011: The wearable runs a movement model on the device

Status: Implemented (2026-12-08)

### Context

The wireless Core2 shows that an instrument does not have to be fixed to the desk. Raw acceleration says
little by itself. The same author's earlier project, Armic-AI-Node, already has an Edge Impulse model for
this board (accelerometer and gyroscope at 50 Hz, 2 s windows; rest, bicep curl, lateral raise, elbow
flexion).

### Decision

The Core2 runs that model and sends its raw output, one probability per class, with the acceleration
([protocol](protocols.md#mddev1-over-mqtt)). Armic's stillness filter, confidence threshold and
repetition counter are deliberately left out: the screen and the web show what the model says, as it says it.
The gateway does not infer anything; it validates, shows and records those numbers.

The model is fed acceleration in g and rotation in degrees per second. Armic-AI-Node fed it m/s²; the
export's normalisation data (mean squared magnitude of acceleration about 1.1) shows it was trained in g.

### Safety review

[safety scope](architecture.md#safety-scope) requires one before adding any AI interpretation.

| Question | Answer |
|---|---|
| What is interpreted? | The movement of a sensor worn on the arm. Not a body signal, not a person's health. |
| What is claimed? | Only the model's probability for four movement classes. Nothing about whether a movement is done well, safely or enough, and no exercise is declared or counted. |
| What happens when it is wrong? | Misleading bars on screen. No alarm, no advice and no other function depends on them. |
| Known limits | The model has no "other" class, so any movement, or none, is spread over its four. Without a stillness filter a resting sensor may show an exercise. Its accuracy has not been measured in MedDesk. A new output arrives every 2 s. |
| Data | The model was trained by the author on their own movements; who else it works for is unknown. |

This is not a rehabilitation or diagnostic feature. Any claim of that kind needs a new review.

### Consequences

- Four signals added (10 to 13), and the adapter publishes seven in all.
- The Edge Impulse export is not in the repository: its license does not allow passing it on freely. A
  build needs it copied into `devices/m5core2-accel/lib/Armic_inferencing/`.
