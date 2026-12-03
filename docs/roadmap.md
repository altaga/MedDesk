# Roadmap

Plan for the QNX Global Hackathon 2026 (official deadline December 15, 2026, 1:00 PM Mexico City time;
internal target December 14). This is a plan, not a commitment.

## Hackathon checklist

- [x] QNX 8.0 running on Raspberry Pi 5 or QEMU
- [x] Three independent instrument data streams (simulated)
- [x] Native QNX interprocess communication between adapters, supervisor and recorder
- [x] Normalized measurement format with timestamps
- [ ] Unified live dashboard
- [x] Process failure detection and restart
- [ ] Local recording and offline operation (recording works; 30 min offline run not done)
- [ ] Latency and recovery benchmarks (see [benchmarks.md](benchmarks.md))
- [ ] Demo of R1: critical request answered while a lower-priority server is starved by load
- [ ] Demo of R3: adapter crash and restart under CPU load
- [ ] Stretch: R2 scene, network stack killed and restored without reboot
- [ ] Public open-source repository with a license chosen
- [ ] Stretch: one commercial device with a documented interface
- [ ] Stretch: FHIR-compatible export
- [ ] Stretch: custom enclosure
- [ ] Bonus: QNX educational codelab

## Early go/no-go checkpoint

After native QNX services run end to end (adapter → bus → supervisor → recorder), decide whether to
continue with the full scope. Budget cap: about $250 of hardware and two weeks of development.

## Division of work (proposed)

- QNX services, communications, process isolation and recovery.
- Biomedical architecture, simulators, hardware integration and product design.
- Clinical customer discovery, market research, demo narrative and submission. Target at least five
  conversations with physicians, nurses or biomedical engineers before submitting.

## Known constraints

- QNX Everywhere has a non-commercial development license. Commercial use needs separate QNX licensing.
- Medical-device regulatory requirements apply to any commercial product (see [safety-scope.md](safety-scope.md)).
- The hackathon requires a public repository, so release decisions about foundational code must be deliberate.
