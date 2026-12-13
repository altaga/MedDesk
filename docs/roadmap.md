# Roadmap

## Working now

- ECG, SpO₂ with its pulse curve, and motion, each from a real board and each in its own QNX process.
- Native messages between processes, supervision, restart, and explicit instrument states.
- Local recording on request, with a checksum per record, and an experimental FHIR R4 export.
- Dashboard on the gateway and on the web, with real faults injected from the page.
- Signed firmware updates with rollback for the three boards.
- [Measured results](benchmarks.md) and a [comparison with Linux](research/qnx-linux-comparison.md).

## Next

1. Repeat the full benchmark set with the real boards instead of simulators.
2. Give the integration tests an input that the USB adapters accept.
3. SpO₂ calibration against a reference oximeter. Today the number is an uncalibrated estimate.
4. One commercial instrument with a documented interface.
5. TLS, key rotation and an audit trail in the gateway.

## Known constraints

- QNX Everywhere is a non-commercial license. Commercial use needs separate QNX licensing.
- Any commercial product falls under medical device regulation ([safety scope](safety-scope.md)).
- One Raspberry Pi: no redundancy against a hardware or power failure.
