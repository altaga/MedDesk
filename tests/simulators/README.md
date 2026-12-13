# Instrument simulators

Development and demo tools that stand in for the ECG and SpO₂ instruments. They replay
recorded public data (for example PhysioNet) or generate synthetic signals, and send them over the same
protocols the adapters expect.

Rules:

- Simulators are **development tools**. They are never imported by services under `services/`.
- Every simulated stream is identified as simulated in its configuration (`simulated: true` in the device config),
  and the dashboard shows that status from the data, not from hard-coded labels in product code.
- Public datasets keep their own license and citation; record them in `docs/` before use.

Status: synthetic ECG and SpO₂ (`python -m meddesk_sim --host <address>`) and replay of
BIDMC-style CSV files (`python -m meddesk_sim.replay`, see [datasets](../../docs/datasets.md)). The ECG and SpO₂ adapters now read the real boards over USB and no
longer accept these TCP streams, so today the simulators only serve the tests that predate the boards.
