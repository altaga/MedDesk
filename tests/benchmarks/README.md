# Benchmarks

Measurement scripts for the targets in [docs/benchmarks.md](../../docs/benchmarks.md). Each run must record
the hardware, OS build and commit.

| File | Runs on | What it does |
| --- | --- | --- |
| [product_bench.py](product_bench.py) | development computer | latency, loss, restart and offline runs of the product |
| [target.sh](target.sh) | target | helpers for those runs |
| [kill_loop.c](kill_loop.c) | target | repeated adapter kills |
| [r2_network.py](r2_network.py) and [net_recovery.sh](net_recovery.sh) | both | R2: network stack killed and restored. Reboot rehearsal passed on 2026-12-03 (reachable again 117 s after arming a 90 s timer); first network run: not restored, the reboot brought the target back; second run, after the fixes: restored without reboot ([results](../../docs/benchmarks.md#network-stack-restart-r2)) |

R2 safety rule: a reboot is armed before anything is touched, and only a new SSH connection from the other
computer cancels it. Run `preflight`, then `rehearse` (reboots the target), and only then `run`.
