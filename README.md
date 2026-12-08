> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# MedDesk

**Real-time interoperability gateway for medical devices, built on QNX.**

MedDesk is an edge appliance that acquires physiological data from independent instruments,
normalizes it into one timestamped format, and keeps running when a single device, adapter or
software component fails. Each instrument is handled by its own isolated process, so a crash in
one acquisition path does not stop the others.

**Status:** early prototype. Adapters, bus, supervisor, recorder, gateway and dashboard run on QNX with
simulated instruments. See the [safety scope and limitations](docs/safety-scope.md).

![MedDesk Live with one simulated instrument silent: the ECG is marked unavailable and its heart rate removed while SpO₂ and blood pressure keep receiving](docs/images/dashboard-one-stream-down.png)

*The dashboard on the Raspberry Pi with simulated instruments, after the ECG instrument went silent.*

## Scope of the prototype

- Three instrument streams: ECG (waveform and heart rate), SpO₂ and non-invasive blood pressure.
- Native QNX services: process isolation, message passing, priority-aware scheduling, supervision and restart.
- Unified live dashboard and a local recorder that works offline.
- Instruments are simulated for development and demos (see [simulators/](simulators/)).

Out of scope: diagnosis, clinical recommendations, AI models, patient registration, hospital
management, and integration with any specific commercial device until documented and tested.

## Why QNX: two requirements

QNX is not the only way to build a gateway like this. We use it because the product requires the
following, and the prototype and demo must prove each one. What the product itself has measured is in
[benchmarks](docs/benchmarks.md); the case for QNX over Linux rests on the
[measured comparison with Linux](docs/research/qnx-linux-comparison.md).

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
- [Benchmarks: targets and measured results](docs/benchmarks.md)
- [Roadmap](docs/roadmap.md)
- [Architecture decision records](docs/decisions/)
- [Team technical review sheet](docs/review/technical-review.md)
- [Public datasets](docs/datasets.md), [demo script](docs/submission/demo-script.md), [pitch](docs/submission/pitch.md)
- [Brand specification](brand/docs/brand-spec.md) and [naming status](brand/docs/naming.md)

## Run it

Build the dashboard on a computer with Node.js and copy `dashboard/dist` to the same place on the target:

```sh
cd dashboard && npm install && npm run build
```

On the QNX target, from the repository:

```sh
cmake -S services -B build
cmake --build build
sudo sh scripts/install.sh
sudo /usr/local/meddesk/bin/meddesk-supervisor --config config/system.example.conf --bin /usr/local/meddesk/bin
```

Add `--fault-injection` only for demos and tests: it lets an operator kill, freeze and load the system.

Instruments are simulated from another computer on the same isolated network:

```sh
cd simulators
python -m meddesk_sim --host <target address> --duration 600
```

Open the dashboard through SSH (the gateway listens on the target's loopback interface only), and sign in
with one of the keys the gateway created:

```sh
ssh -L 8080:127.0.0.1:8080 <target>        # then open http://localhost:8080
ssh <target> sudo cat <repository>/data/secrets/viewer.key
```

Stop the supervisor with Ctrl+C. Check the recordings (owned by root) with
`sudo ./build/md_dump data/recordings/*.mdr` (recording is off until the operator starts it), and export them with
`python scripts/export_fhir.py <files> -o bundle.json` (experimental; [validator result](docs/interoperability.md)).

Tests are listed in [tests/](tests/).

## License

Not yet chosen. Until a license file is added, all rights are reserved by the authors.
