# QNX 8.0 vs Raspberry Pi OS on the same Raspberry Pi 5

Status: **complete (2026-12-02/03)**. 10 runs per scenario on both systems unless stated.
Method and predictions: [protocol](#method-and-predictions). All data streams are simulated; nothing
here has clinical meaning.

**Conditions:** Raspberry Pi 5 8 GB, official power supply and fan, 1500 MHz on both, same C code
(`-O2`). QNX 8.0, Quick Start image 2026-09-02 (kernel 2026-06-05), round-robin quantum 4 ms.
Linux: Debian 13, kernel `6.18.60+rpt-rpi-2712` (PREEMPT, **not** PREEMPT_RT),
`sched_rt_runtime_us`=950000, quantum 100 ms. **Each system used a different microSD card**
(Linux: SanDisk SC32G; QNX: model not recorded).

A winner is named only if the medians differ **and** the between-run ranges do not overlap.

## 1. Priority test (headline)

A server at priority 10 and a client at priority 30 connect; then 8 CPU-bound threads at priority
20 start; the client then calls the server.

| Mechanism | System | Result (10 runs each) |
| --- | --- | --- |
| **Native message (`MsgSend`)** | QNX | **median 2.3 µs, worst 17 µs** (20,000 calls per run) |
| Native message, measured for the full 8 s under load | QNX | **3.16–3.19 million calls per run, median 2.3 µs, p99.9 6.2 µs, worst 17 µs** |
| Unix socket, POSIX queue, pipe | QNX | 1 call completed, **14.5 s** wait |
| Unix socket, POSIX queue, pipe | Linux | 1 call completed, **14.6 s** wait |

With QNX native messages the server inherits the caller's priority automatically
([documented](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
Every other mechanism, on both systems, left the server starved for the whole life of the load.
A snapshot during a QNX run confirmed the load threads were running. Linux can avoid this by design
(raising the server's priority, priority-inheritance futexes); it does not happen by itself.
The prediction for this test was written before it was run.

## 2. Restarting the whole network stack (QNX only, 1 run)

`kill -9` on `io-sock`, the entire network stack and Wi-Fi driver, while the three streams ran;
then restarted by script.

- Network back **13 s** after restart, same IP, SSH usable again, **no reboot** (same boot time).
- The three simulated streams had **0 outages**; ECG's largest gap stayed at one period (5 ms).
- Nothing restarted it automatically: our script did.
- **Scope of "0 outages":** the streams were generated inside the adapter processes and read locally.
  **No instrument data travelled over the network.** A real TCP or UDP instrument would stop while the
  stack is down. The test shows that local processing is unaffected, not that network acquisition is.

On Linux the network stack is part of the kernel; there is no equivalent operation, and this was
not attempted there. One run: it shows the capability, not its reliability.

## 3. Message round trips, 64 B (median of 10 runs; p99)

| Scenario | Mechanism | QNX | Linux | Ahead |
| --- | --- | --- | --- | --- |
| Idle | native message | 2.6 µs; 2.7 | no equivalent | QNX (vs best Linux 6.2) |
| Idle | POSIX queue | 3.8 µs; 4.4 | 6.3 µs; 6.7 | **QNX** |
| Idle | Unix socket | 31.4 µs; 35.5 | 6.2 µs; 8.7 | **Linux** |
| Idle | named pipe | 20.6 µs; 31.1 | 6.5 µs; 6.9 | **Linux** |
| Load 10, system 30 | POSIX queue | 2.9 µs; 3.2 | 7.5 µs; 7.8 | **QNX** |
| Load 10, system 30 | Unix socket | 29.8 µs; 40.3 | 8.4 µs; 10.8 | **Linux** |
| Load 10, system 30 | named pipe | 11.8 µs; 18.6 | 7.7 µs; 8.4 | **Linux** |
| Load 20, system 30 | POSIX queue | 2.9 µs; 3.1 | 7.5 µs; 7.9 | **QNX** |
| Equal priority under load | native message | 5.0 ms; 7.0 | no equivalent | QNX |
| Equal priority under load | POSIX queue | 11 ms; 12 | 250 ms; 300 | **QNX** |
| Equal priority under load | Unix socket | 11.5 ms; 16 | 350 ms; 403 | **QNX** |

The equal-priority gap largely comes from the default quantum, which can be changed on Linux.

## 4. Adapter recovery after `kill -9` (our supervisor, 10 runs × 40 kills)

| Condition | QNX median / worst | Linux median / worst | ECG delivered QNX / Linux |
| --- | --- | --- | --- |
| Idle | 1.89 ms / 2.26 ms | **0.60 ms** / 0.73 ms | 248.1 / 247.5 per s |
| Load 10, system 30 | 2.28 ms / **3.39 ms** | **0.59 ms** / 49.5 ms | 248.2 / 247.4 per s |
| Load 20, system 30 | 2.26 ms / **3.24 ms** | **0.59 ms** / 854 ms | 248.1 / 247.4 per s |
| Load 10, system 10 | 801 ms / 6.2 s | **200 ms** / 1.6 s | **10.7** / 0.7 per s |

- Linux restarts about 3x faster in the typical case.
- **QNX was more predictable under load:** 0 of 800 restarts above 5 ms (worst 3.4 ms) against
  4 of 800 on Linux (25, 28, 49 and 854 ms). These are rare events; the counts are small.
- At equal priority both systems miss the 250 samples/s target by far.
- SpO₂ and blood-pressure streams: 0 read errors during ECG restarts on both.
- Linux with `systemd` instead of our supervisor: 27 ms median, 45 ms worst (idle).

## 5. Storage (64 B records, median of 10 runs)

| Test | QNX | Linux |
| --- | --- | --- |
| write + `fsync` per record | 14.4 ms (p99 49) | 2.3 ms (p99 11) |
| write without `fsync` | 8.4 µs | 1.5 µs |
| `fsync` after 250 records | 17.8 ms | 3.1 ms |
| sequential write | 15.6 MB/s [12.1–23.6] | 17.1 MB/s [14.6–23.5] |

Linux measured much faster at `fsync`, but **the SD cards differ**, so this cannot be attributed to
the operating system. Sequential throughput: no difference.

## 6. Boot and memory

- Reboot command → SSH answering, 5 runs: QNX **22.4 s** median [22.3–29.7]; Linux 34.2 s
  [26.1–37.9]. The ranges overlap, so no winner is declared. The images run different services.
- Memory is not comparable: the QNX image runs a desktop (about 650 MB used, 45 processes); the
  Linux install used 440 MB. Our processes are small on both (about 1.5 MB each on Linux).

## 7. Linux periodic wake-up latency (`cyclictest`, 1 ms)

p99 3 µs; worst 29 µs idle and about 12 ms under load. No comparable QNX measurement.

## Summary

**QNX is clearly better at:**
1. Keeping a low-priority server responsive for a high-priority caller under load (microseconds
   against 14.6 s), with native messages and no extra design work.
2. Restarting its entire network stack without rebooting while local processing continues.
3. Native messages and POSIX queues.
4. Bounded restart times under load (small sample of rare events).

**Linux is better at:** Unix sockets, pipes, typical restart time, and measured `fsync` latency
(confounded by the cards).

**Design consequence for MedDesk:** use native QNX messages between adapters, bus and recorder (not
sockets or pipes, which lose both advantages), give critical processes a priority strictly above any
load, and batch disk writes.

## Verdict: is QNX indispensable for MedDesk?

**No.** MedDesk as currently scoped (three simulated streams, one process per adapter, a supervisor
that restarts them, a local recorder and a dashboard) can be built on Linux. On adapter restart in
the typical case, sockets and storage, Linux measured better.

**QNX is a justified choice, not a mandatory one**, and only if these are stated requirements of
the product and the demo exercises them:

| Requirement | What QNX gave us | What Linux would need |
| --- | --- | --- |
| A critical request is answered quickly even when lower-priority work is starved by load | native messages inherit the caller's priority: µs against 14.6 s | deliberate design: server priorities set correctly or priority-inheritance primitives (not measured here) |
| The network stack can fail and be brought back while local processing continues | restarted in 13 s, no reboot, locally generated streams uninterrupted (1 run, our script) | no equivalent for the kernel stack |
| Restart time stays bounded under load | worst 3.4 ms in 800 restarts | measured worst 854 ms; a PREEMPT_RT kernel and tuning were not tested |

If the product does not need these, QNX adds configuration cost for little gain.

This report is the **source of truth** for any claim about why MedDesk uses QNX. Claims not
supported here must not appear in the README, the demo or the submission.

## Limits

One board, one image per system. Linux real-time kernel (PREEMPT_RT) not tested. Tuned Linux
settings (shorter quantum, priority inheritance, isolated cores) not tested. The Linux Pi rebooted
twice during early real-time load runs (watchdog or software reset, cause not confirmed); later
suites completed without reboots, and this is not used against Linux.

## Method and predictions

Written **before measuring Linux**. Later changes are logged at the bottom with the reason.

### Question

Which measurable advantages does QNX have over Linux on the same Raspberry Pi 5 for MedDesk, and
where does it lose or tie? Unfavourable results are published too.

### Controlled conditions

| Variable | QNX | Linux |
| --- | --- | --- |
| Hardware | same Pi 5 8 GB, official fan and power supply | identical |
| CPU clock | 1500 MHz | fixed at 1500 MHz (`performance` governor, verified) |
| Storage | microSD, qnx6 | another microSD, ext4 |
| Interface | SSH, no desktop use | Raspberry Pi OS 64-bit, SSH |
| Code | C, `-O2` | same source where possible; API differences documented |

### Method

- Validate each system's clock against an external reference before using it.
- At least 10 runs per scenario; report median, p99, p99.9 per run and the range between runs.
  Percentiles from different runs are not averaged.
- Record kernel version, clock frequency, temperature and exact command.

### Tests

| # | What | Metric |
| --- | --- | --- |
| 1 | IPC round trip, 64 B: native message (QNX), POSIX queue, Unix socket, named pipe | median, p99, p99.9, max |
| 2 | Same under load: system priority above and equal to the load | same |
| 3 | Adapter recovery with our `waitpid` supervisor, 40 `kill -9` | time back online, ECG rate, errors on other streams |
| 4 | Recovery with `systemd` (`Restart=always`) | same |
| 5 | Recovery under load | same |
| 6 | Writes with `fsync`, per record and per 250-record batch | median, p99, throughput |
| 7 | Periodic wake-up latency (`cyclictest` and a QNX equivalent) | p99.9, max |
| 8 | Memory and CPU | resident MB, % CPU |
| 9 | Boot time to SSH, 5 runs | seconds |
| 10 | Failure of a system component (driver, network stack) | can it be restarted without reboot |
| 11 | **Priority test (corrected):** server priority 10 and client priority 30 connect first, then 8 load threads at priority 20 start, then the client measures | median, p99, max, samples completed in 8 s |

### When "QNX is better" may be claimed

Only if the QNX median is better **and** the between-run ranges do not overlap. Otherwise: "no
difference" or "Linux better".

### Prediction for test 11 (stated before running it)

QNX should stay fast with native messages, because the server inherits the client's priority
([documented](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
Linux sockets, queues and pipes do not pass priority to the receiver, so the Linux server should be
starved and latency should rise by orders of magnitude. If this does not happen, it is reported.
Note: on Linux a priority-inheritance mutex or `FUTEX_LOCK_PI` can address some inversions; it is
not part of this IPC test.

### Change log

- 2026-12-02: block order instead of alternating runs (each OS lives on its own microSD).
- 2026-12-02: clocks validated. Linux 20 s = 20.0 s real; one thread: 2717 loops/s (Linux) vs ~2710 (QNX).
- 2026-12-02: Linux clock fixed at 1500 MHz (measured 1500.02 MHz).
- 2026-12-02: only a generic Debian `rt-arm64` kernel was found, not a Raspberry Pi real-time
  package; the real-time Linux variant is **not measured**.
- 2026-12-02: Linux default `sched_rt_runtime_us`=950000 and round-robin quantum 100 ms are kept
  and reported (QNX quantum: 4 ms).
- 2026-12-02: priorities 10/20/30 map to Linux `SCHED_RR` 10/20/30.
- 2026-12-02: the first "inversion" and "all starved" scenarios were invalid on both systems (the
  server started only after the load ended). Replaced by test 11.
