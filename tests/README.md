# Tests

| What | Where | Runs on |
| --- | --- | --- |
| Request parser unit test | [unit/test_json.c](unit/test_json.c), `ctest --test-dir build` | any host with CMake and a C compiler |
| Marking of silent streams | [unit/test_hub.c](unit/test_hub.c), `ctest --test-dir build` | target |
| ECG, SpO₂ and wearable line parsers, MQTT, recording list, ECG signal check | `unit/test_*.c`, `ctest --test-dir build` | any host |
| FHIR export and dataset replay | [unit/test_tools.py](unit/test_tools.py), `python -m unittest discover -s tests/unit` | any host |
| Gateway API: authentication, roles, CSRF, validation, faults | [integration/gateway_api.py](integration/gateway_api.py) | target, as root |
| Dashboard in a browser with faults injected, and accessibility rules | [integration/dashboard_e2e.py](integration/dashboard_e2e.py) | development computer + target |
| Interruptions are written to the recording, also when the adapter is replaced | [integration/silent_streams.py](integration/silent_streams.py) | target, as root, MedDesk stopped |
| Process faults without the gateway | [integration/pi_end_to_end.sh](integration/pi_end_to_end.sh) | target + simulators |
| Product benchmarks | [benchmarks/product_bench.py](benchmarks/product_bench.py) | development computer + target |
| Repeated service kills, with an optional CPU load | [benchmarks/kill_loop.c](benchmarks/kill_loop.c) (used by the benchmarks) | target, as root |

Benchmark results go to [docs/benchmarks.md](../docs/benchmarks.md) with the hardware and commit used.

Test-only data and fakes live under `tests/` and are never linked into production services.

Continuous integration runs the host tests and builds the dashboard. The QNX services need the licensed SDP, so
they are built with [`scripts/build_qnx.sh`](../scripts/build_qnx.sh) and not in CI.

**Out of date.** `dashboard_e2e.py`, `silent_streams.py`, `pi_end_to_end.sh` and `product_bench.py` feed the
ECG and SpO₂ adapters from simulators over TCP. Those adapters now read USB boards, so these scripts do not pass
against the current services. They produced the results dated 2026-12-03. `gateway_api.py` does not depend on the
simulators.
