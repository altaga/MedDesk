# Roadmap

Plan for the QNX Global Hackathon 2026 (official deadline December 15, 2026, 1:00 PM Mexico City time;
internal target December 14). This is a plan, not a commitment.

## Hackathon checklist

- [x] QNX 8.0 running on Raspberry Pi 5 or QEMU
- [x] Three independent instrument data streams (simulated)
- [x] Native QNX interprocess communication between adapters, supervisor, recorder and gateway
- [x] Normalized measurement format with timestamps
- [x] Unified live dashboard
- [x] Process failure detection and restart
- [x] Local recording and offline operation (30 min with internet blocked)
- [x] Latency and recovery benchmarks (see [benchmarks.md](benchmarks.md))
- [ ] Demo video, including R1 and R3 on camera ([script](submission/demo-script.md))
- [ ] Stretch: R2 scene, network stack killed and restored without reboot
- [ ] Public open-source repository with a license chosen
- [ ] At least five conversations with clinicians or biomedical engineers ([guide](submission/interviews.md))
- [ ] Stretch: one commercial device with a documented interface
- [ ] Stretch: FHIR-compatible export (experimental exporter exists; not checked with a FHIR validator)
- [ ] Stretch: custom enclosure
- [ ] Bonus: QNX educational codelab ([priority inheritance](codelab/priority-inheritance/) verified; not published)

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
