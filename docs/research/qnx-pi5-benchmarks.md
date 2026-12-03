# QNX on Raspberry Pi 5: measurement summary

Status: **superseded for comparisons** by the 10-run results in
[qnx-linux-comparison.md](qnx-linux-comparison.md), which includes the corrected priority test and
the network-stack restart. The figures below are the earlier single runs.

**Hardware and software:** Raspberry Pi 5 8 GB, 4 Cortex-A76 cores at 1500 MHz, QNX 8.0 (Quick Start
image 2026-09-02, kernel built 2026-06-05), microSD with qnx6. 48–52 °C. All streams are
**simulated**; nothing here has clinical value.

## Measured on an idle system

| What | Result |
| --- | --- |
| Native message round trip (`MsgSend`), 100k samples | median 2.6 µs, p99 2.8 µs, max 14.7 µs |
| POSIX message queue | median 3.8 µs, p99 4.4 µs |
| Unix socket | median 31 µs, p99 35 µs |
| ECG adapter killed (`kill -9`) and restarted by our supervisor, 40 kills | 1.7–2.1 ms from death to back online |
| Outage seen by the client | 10–11 ms (bounded by the client's 10 ms retry) |
| SpO₂ and blood-pressure streams during those kills | 0 errors; largest gap = one period |
| Simulated ECG rate | 248/s (repo target: 250/s) |
| Killing a driver process (`spi-dwc`) | system, network and SSH kept running; **nothing restarts it** (`slm.cfg` has no restart policy) |
| 64 B record + `fsync` | median 18 ms, p99 71 ms: **too slow for 250/s**, the recorder must batch |
| 64 B write without `fsync` | median 8 µs |
| Sequential write to SD | 13.3 MB/s |
| Fan and temperature | fan commanded at 77/255 under load, 0 at idle; ~52 °C with 4 cores busy |

## Under CPU load (load = one program with 8 busy threads)

Round trip, median / p99. `srv`/`cli` = server and client priority.

| Condition | `MsgSend` | POSIX queue | Unix socket |
| --- | --- | --- | --- |
| Load 10, `srv`=`cli`=10 (equal) | 5.0 ms / 8.0 ms | 11.0 ms / 12.0 ms | 11.0 ms / 16.0 ms |
| Load 10, `srv`=`cli`=30 | 2.3 / 2.4 µs | 2.9 / 3.2 µs | 30.1 / 41.1 µs |
| Load 20, `srv`=`cli`=30 | 2.4 / 2.4 µs | 2.9 / 3.1 µs | 29.9 / 40.2 µs |
| Load 20 with a priority-10 server | **invalid** | **invalid** | **invalid** |

The two priority-10-server scenarios are invalid: the server could not even start until the load
ended, so the values measured earlier were taken without load. A corrected test is defined in the
[protocol](qnx-linux-protocol.md) and still has to be run on QNX.

ECG adapter restart after `kill -9` (40 kills per condition):

| Condition | Death → back online | ECG delivered |
| --- | --- | --- |
| Idle | p50 1.9 ms, max 2.1 ms | 248/s |
| Load 10, system 10 | p50 2.1 s, p90 5.0 s, max 7.5 s (31 restarts) | 8.5/s |
| Load 10, system 30 | p50 2.2 ms, max 3.3 ms | 248/s |
| Load 20, system 30 | p50 2.3 ms, max 2.9 ms | 248/s |

## Multicore scheduling behaviour

With 8 priority-20 threads, only 3 ran and 5 waited while an already-running priority-10 thread kept
its core. This matches the documented displacement rule: a thread that becomes ready displaces a
lower-priority thread on another core only if it is higher priority than **every** running thread
([Thread displacement on multicore systems](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/multicore_thread_displacement.html)).
Design rule: critical threads need a priority **strictly higher than any load**.

## Retracted claims

- "The QNX clock runs slow" and "5 cores of throughput" were **my measurement errors**. Timed
  against an external clock (network packets received on the PC), the clock is exact.
- Timer-jitter figures are discarded: the metric was dominated by the 1 ms tick.

## Not measured

Process memory and CPU use, boot time, killing the network stack.

## Design implications

1. Process isolation and fast recovery work. The supervisor is ours to write.
2. Native message passing is far faster than sockets on QNX: use it between adapters, bus and recorder.
3. The recorder must write in batches and accept losing the last unsynced window on power loss.
4. Isolating and restarting processes alone can also be done on Linux; it is not a differentiator.
