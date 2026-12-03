# MedDesk

**Real-time interoperability gateway for medical devices, built on QNX.**

MedDesk is an edge appliance that acquires physiological data from independent instruments,
normalizes it into one timestamped format, and keeps running when a single device, adapter or
software component fails. Each instrument is handled by its own isolated process, so a crash in
one acquisition path does not stop the others.

> **Status: early prototype.** Adapters, bus, supervisor and recorder run on QNX with simulated
> instruments. The gateway and the dashboard do not exist yet. MedDesk is **not a medical device**, is not
> validated for clinical use, and must not be used to make clinical decisions. See [docs/safety-scope.md](docs/safety-scope.md).

## Scope of the prototype

- Three instrument streams: ECG (waveform and heart rate), SpO₂ and non-invasive blood pressure.
- Native QNX services: process isolation, message passing, priority-aware scheduling, supervision and restart.
- Unified live dashboard and a local recorder that works offline.
- Instruments are simulated for development and demos (see [simulators/](simulators/)).

Out of scope: diagnosis, clinical recommendations, AI models, patient registration, hospital
management, and integration with any specific commercial device until documented and tested.

## Why QNX: two requirements

QNX is not the only way to build a gateway like this. We use it because the product requires the
following, and the prototype and demo must prove each one. They are **requirements, not achieved
features**: so far they have only been exercised in throwaway experiments
([measured comparison with Linux](docs/research/qnx-linux-comparison.md)).

| # | Requirement | Prototype target |
| --- | --- | --- |
| R1 | A critical request is answered promptly even when lower-priority services are starved by CPU load | worst case < 1 ms on native QNX message paths |
| R3 | A crashed adapter is back quickly even under CPU load | worst case < 10 ms from death to running again |

**Optional extra (R2):** the network stack can be killed and restored without rebooting. Network
instruments stop meanwhile and must be shown as unavailable. It is not required and needs no extra
hardware.

## Repository layout

| Path | Purpose |
| --- | --- |
| [services/](services/) | C/C++ QNX services: adapters, bus, supervisor, recorder, gateway |
| [simulators/](simulators/) | Python instrument simulators and replay tools (development only) |
| [dashboard/](dashboard/) | React + TypeScript live dashboard |
| [config/](config/) | Example device and system configuration |
| [scripts/](scripts/) | Helper scripts, including QEMU run setup |
| [tests/](tests/) | Integration tests and benchmarks |
| [hardware/](hardware/) | Enclosure and wiring documentation |
| [brand/](brand/) | Logo, colours, naming status and brand rules |
| [docs/](docs/) | Architecture, safety scope, benchmarks, roadmap, decision records |

## Documentation

- [Architecture](docs/architecture.md)
- [Why QNX: measured comparison with Linux](docs/research/qnx-linux-comparison.md) (source of truth for any QNX claim)
- [Safety scope and limitations](docs/safety-scope.md)
- [Benchmark targets](docs/benchmarks.md)
- [Roadmap](docs/roadmap.md)
- [Architecture decision records](docs/decisions/)
- [Brand specification](brand/docs/brand-spec.md) and [naming status](brand/docs/naming.md)

## Development

On the QNX target:

```sh
cmake -S services -B build
cmake --build build
mkdir -p data/recordings
sudo ./build/meddesk-supervisor --config config/system.example.conf --bin "$PWD/build"
```

On another computer on the same isolated network:

```sh
cd simulators
python -m meddesk_sim --host <gateway address> --duration 60
```

Stop the supervisor with Ctrl+C, then check the recordings (owned by root) with
`sudo ./build/md_dump data/recordings/*.mdr`.

## License

Not yet chosen. Until a license file is added, all rights are reserved by the authors.
