# Tests

| What | Where | Runs on |
| --- | --- | --- |
| Request parser unit test | [unit/test_json.c](unit/test_json.c), `ctest --test-dir build` | any host with CMake and a C compiler |
| Marking of silent streams | [unit/test_hub.c](unit/test_hub.c), `ctest --test-dir build` | target |
| FHIR export and dataset replay | [unit/test_tools.py](unit/test_tools.py), `python -m unittest discover -s tests/unit` | any host |
| Gateway API: authentication, roles, CSRF, validation, faults | [integration/gateway_api.py](integration/gateway_api.py) | target, as root |
| Dashboard in a browser with faults injected, and accessibility rules | [integration/dashboard_e2e.py](integration/dashboard_e2e.py) | development computer + target |
| Interruptions are written to the recording, also when the adapter is replaced | [integration/silent_streams.py](integration/silent_streams.py) | target, as root, MedDesk stopped |
| Process faults without the gateway | [integration/pi_end_to_end.sh](integration/pi_end_to_end.sh) | target + simulators |
| Product benchmarks | [benchmarks/product_bench.py](benchmarks/product_bench.py) | development computer + target |
| Repeated service kills, with an optional CPU load | [benchmarks/kill_loop.c](benchmarks/kill_loop.c) (used by the benchmarks) | target, as root |

Benchmark results go to [docs/benchmarks.md](../docs/benchmarks.md) with the hardware and commit used.

Test-only data and fakes live under `tests/` and are never linked into production services.
There is no continuous integration yet.
