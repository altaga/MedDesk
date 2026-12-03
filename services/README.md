# Services

C/C++ components that run on QNX (Raspberry Pi 5 or QEMU). Built with CMake from [CMakeLists.txt](CMakeLists.txt).

| Folder | Component |
| --- | --- |
| [common/](common/) | Shared measurement contract (header-only) |
| [bus/](bus/) | QNX IPC and timer wrapper |
| [adapters/](adapters/) | One process per instrument: [ecg](adapters/ecg/), [spo2](adapters/spo2/), [bp](adapters/bp/) |
| [supervisor/](supervisor/) | Liveness checks and restart of adapters |
| [recorder/](recorder/) | Offline local storage of measurements |
| [gateway/](gateway/) | HTTP / WebSocket API for the dashboard |

Rules:

- Each adapter is a separate executable. No adapter links another adapter's code.
- Only `bus/` may call QNX IPC APIs directly.
- Every service includes `meddesk/measurement.h` for the data format; do not define a second one.
