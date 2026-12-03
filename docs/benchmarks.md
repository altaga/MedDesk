# Benchmark targets

These are **engineering targets for the prototype**. They are not achieved results and not medically
validated requirements. A target becomes a claim only after a benchmark in [tests/benchmarks/](../tests/benchmarks/)
produces the measurement, and that measurement is recorded below with the hardware and commit used.

| Metric | Target | Measured | Hardware / commit |
| --- | --- | --- | --- |
| Continuous ECG acquisition | 250 samples/s | not yet measured | — |
| Internal message latency | p99 < 5 ms | not yet measured | — |
| Disconnection detection (continuous stream) | < 2 s | not yet measured | — |
| Adapter restart after crash | < 3 s | not yet measured | — |
| Data loss on unaffected streams during an adapter crash | 0 in controlled tests | not yet measured | — |
| Offline collection | 30 min continuous run | not yet measured | — |
| CPU and memory use | measured and documented | not yet measured | — |
| R1: critical request answered while the server is starved by load | worst < 1 ms | not yet measured | — |
| R2 (optional): network restored after the stack is killed, without reboot | < 30 s | not yet measured | — |
| R3: adapter back after a crash under CPU load | worst < 10 ms | not yet measured | — |

"Measured" refers to the product. Experiments run before the product existed are recorded separately
in the [comparison with Linux](research/qnx-linux-comparison.md) and do not fill this table.

## Comparison with Linux

Done with experimental programs on the same Raspberry Pi 5, including the cases where QNX performed
worse. See the [report](research/qnx-linux-comparison.md).
