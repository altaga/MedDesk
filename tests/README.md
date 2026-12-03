# Tests

- [integration/](integration/): end-to-end checks across adapters, supervisor, recorder and gateway, including
  fault injection (kill an adapter, disconnect a stream, disable network).
- [benchmarks/](benchmarks/): latency, detection, restart and throughput measurements. Results go to
  [docs/benchmarks.md](../docs/benchmarks.md) with the hardware and commit used.

Test-only mocks and fakes live under `tests/` and are never linked into production services.

Status: no tests yet.
