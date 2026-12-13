# Tests

| What | Where | Runs on |
| --- | --- | --- |
| Request parser unit test | [unit/test_json.c](unit/test_json.c), `ctest --test-dir build` | any host with CMake and a C compiler |
| Marking of silent streams | [unit/test_hub.c](unit/test_hub.c), `ctest --test-dir build` | target |
| ECG, SpO₂ and wearable line parsers, MQTT, recording list, ECG signal check | `unit/test_*.c`, `ctest --test-dir build` | any host |
| FHIR export and dataset replay | [unit/test_tools.py](unit/test_tools.py), `python -m unittest discover -s tests/unit` | any host |
| Gateway API: authentication, roles, CSRF, validation, faults | [target/gateway_api.py](target/gateway_api.py) | target, as root |
| Dashboard in a browser with faults injected, and accessibility rules | [target/dashboard_e2e.py](target/dashboard_e2e.py) | development computer + target |
| Interruptions are written to the recording, also when the adapter is replaced | [target/silent_streams.py](target/silent_streams.py) | target, as root, MedDesk stopped |
| Process faults without the gateway | [target/pi_end_to_end.sh](target/pi_end_to_end.sh) | target + simulators |
| Product benchmarks | [target/product_bench.py](target/product_bench.py) | development computer + target |
| Repeated service kills, with an optional CPU load | [target/kill_loop.c](target/kill_loop.c) (used by the benchmarks) | target, as root |

Benchmark results go to [docs/benchmarks.md](../docs/benchmarks.md) with the hardware and commit used.

Test-only data and fakes live under `tests/` and are never linked into production services.

Continuous integration runs the host tests and builds the dashboard. The QNX services need the licensed SDP, so
they are built with [`scripts/build_qnx.sh`](../scripts/build_qnx.sh) and not in CI.

**Out of date.** `dashboard_e2e.py`, `silent_streams.py`, `pi_end_to_end.sh` and `product_bench.py` feed the
ECG and SpO₂ adapters from simulators over TCP. Those adapters now read USB boards, so these scripts do not pass
against the current services. They produced the results dated 2026-12-03. `gateway_api.py` does not depend on the
simulators.

## Integration tests

End-to-end scenarios: normal operation, one adapter crashing while the others continue, a stream disconnecting,
and network loss with local recording.

`pi_end_to_end.sh` runs on the QNX target with the simulators on another host: it kills the ECG adapter and
the recorder, freezes the SpO₂ adapter, and verifies the recordings. It reports; it does not yet assert.
Network loss is not covered.

`silent_streams.py` runs entirely on the target and asserts that an interruption of the ECG stream is
written to the recording, whether the adapter survives it or is replaced.

## Benchmarks

Measurement scripts for the targets in [docs/benchmarks.md](../docs/benchmarks.md). Each run must record
the hardware, OS build and commit.

| File | Runs on | What it does |
| --- | --- | --- |
| [product_bench.py](target/product_bench.py) | development computer | latency, loss, restart and offline runs of the product |
| [target.sh](target/target.sh) | target | helpers for those runs |
| [kill_loop.c](target/kill_loop.c) | target | repeated adapter kills |
| [r2_network.py](target/r2_network.py) and [net_recovery.sh](target/net_recovery.sh) | both | R2: network stack killed and restored. Reboot rehearsal passed on 2026-12-03 (reachable again 117 s after arming a 90 s timer); first network run: not restored, the reboot brought the target back; second run, after the fixes: restored without reboot ([results](../docs/benchmarks.md#network-stack-restart-r2)) |

R2 safety rule: a reboot is armed before anything is touched, and only a new SSH connection from the other
computer cancels it. Run `preflight`, then `rehearse` (reboots the target), and only then `run`.

## Simulators

Development and demo tools that stand in for the ECG and SpO₂ instruments. They replay
recorded public data (for example PhysioNet) or generate synthetic signals, and send them over the same
protocols the adapters expect.

Rules:

- Simulators are **development tools**. They are never imported by services under `services/`.
- Every simulated stream is identified as simulated in its configuration (`simulated: true` in the device config),
  and the dashboard shows that status from the data, not from hard-coded labels in product code.
- Public datasets keep their own license and citation; record them in `docs/` before use.

Status: synthetic ECG and SpO₂ (`python -m meddesk_sim --host <address>`) and replay of
BIDMC-style CSV files (`python -m meddesk_sim.replay`, see [datasets](../docs/protocols.md#public-datasets)). The ECG and SpO₂ adapters now read the real boards over USB and no
longer accept these TCP streams, so today the simulators only serve the tests that predate the boards.
