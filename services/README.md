# Services

C components that run on QNX (Raspberry Pi 5 or QEMU). Built with CMake from [CMakeLists.txt](CMakeLists.txt).

| Folder | Component |
| --- | --- |
| [common/](common/) | Shared measurement and recording contracts (header-only) |
| [bus/](bus/) | QNX native IPC wrapper: publish, request/reply, heartbeats, sender identity |
| [adapters/](adapters/) | One process per instrument: [ecg](adapters/ecg/), [spo2](adapters/spo2/), [accel](adapters/accel/) |
| [supervisor/](supervisor/) | Starts, watches and restarts services; optional fault injection |
| [recorder/](recorder/) | Offline recording and the latest state of every stream |
| [gateway/](gateway/) | Dashboard and API over HTTP on the loopback interface |
| [load/](load/) | Bounded CPU load for fault injection and benchmarks |

Rules:

- Each adapter is a separate executable. No adapter links another adapter's code.
- Only `bus/` may call QNX IPC APIs directly.
- Every service includes `meddesk/measurement.h` for the data format; do not define a second one.
- Every service runs strictly above ordinary processes (priority 10). Nothing else on the system may be
  CPU-bound at or above the network stack (21): instrument input would stop.
