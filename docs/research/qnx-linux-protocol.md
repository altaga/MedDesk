# QNX 8.0 vs Raspberry Pi OS: comparison protocol

Written **before measuring Linux**. Later changes are logged at the bottom with the reason.

## Question

Which measurable advantages does QNX have over Linux on the same Raspberry Pi 5 for MedDesk, and
where does it lose or tie? Unfavourable results are published too.

## Controlled conditions

| Variable | QNX | Linux |
| --- | --- | --- |
| Hardware | same Pi 5 8 GB, official fan and power supply | identical |
| CPU clock | 1500 MHz | fixed at 1500 MHz (`performance` governor, verified) |
| Storage | microSD, qnx6 | another microSD, ext4 |
| Interface | SSH, no desktop use | Raspberry Pi OS 64-bit, SSH |
| Code | C, `-O2` | same source where possible; API differences documented |

## Method

- Validate each system's clock against an external reference before using it.
- At least 10 runs per scenario; report median, p99, p99.9 per run and the range between runs.
  Percentiles from different runs are not averaged.
- Record kernel version, clock frequency, temperature and exact command.

## Tests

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

## When "QNX is better" may be claimed

Only if the QNX median is better **and** the between-run ranges do not overlap. Otherwise: "no
difference" or "Linux better".

## Prediction for test 11 (stated before running it)

QNX should stay fast with native messages, because the server inherits the client's priority
([documented](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
Linux sockets, queues and pipes do not pass priority to the receiver, so the Linux server should be
starved and latency should rise by orders of magnitude. If this does not happen, it is reported.
Note: on Linux a priority-inheritance mutex or `FUTEX_LOCK_PI` can address some inversions; it is
not part of this IPC test.

## Change log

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
