# Benchmarks

Targets are **engineering targets for the prototype**, not medically validated requirements. "Measured"
refers to the product, produced by [tests/target/product_bench.py](../tests/target/product_bench.py)
on 2026-12-03.

Blood pressure appears below because it was part of the product when these were measured. It was removed
later ([decision 0010](decisions.md#0010-each-instrument-reports-a-state-blood-pressure-is-removed)).

**Conditions.** Raspberry Pi 5 8 GB, official power supply and fan, QNX 8.0 (Quick Start image 2026-09-02,
kernel 2026-06-05), microSD. Simulated instruments on a computer wired to the local network, sending to
the Pi over Wi-Fi. Services installed with [`scripts/install.sh`](../scripts/install.sh) and priorities
from [`services/system.example.conf`](../services/system.example.conf). Code: the working tree on top of
commit `afbcd04`, committed together with this file after the measurements.

**What changed since.** The figures in the next sections were taken with simulated instruments over TCP. The ECG
and SpO₂ now come from real boards over USB; what has been measured with them is in the next table. The full
set has not been repeated with the boards.

## With the real boards

Raspberry Pi 5, both TTGO boards on USB and the wearable on Wi-Fi, 2026-12-09. Few repetitions: they show what
happens, not a distribution.

| Fault | Process back | Readings back | Others |
| --- | --- | --- | --- |
| ECG or SpO₂ adapter killed | relaunched in under 2 ms, ready in 59 ms (59.3 and 59.1 ms, one kill each) | 2.4–2.9 s | the other adapters are not restarted |
| USB serial driver killed (3 times) | about 0.5 ms, both ports in 0.43 s | both instruments in 3.2–3.5 s | the wearable does not depend on it |
| Network stack killed (once) | network in 18 s, 5 s of it on purpose, no reboot | wearable and dashboard reconnect by themselves | USB driver, ECG and SpO₂ adapters untouched |

"Relaunched" is the supervisor starting the new process. "Ready" is that process's first heartbeat, which the adapter
sends after trying to open its USB port. The 59 ms were read from the supervisor's log on the dashboard, so **the R3
target of 10 ms, met with simulated instruments, was not met in those two kills**. The likely cause is opening the
port; it has not been measured separately. The seconds after that are spent waiting for the board to answer.

![From the death of the adapter to readings on screen](images/recovery.png)

## Results with simulated instruments

| Metric | Target | Measured | Met |
| --- | --- | --- | --- |
| Continuous ECG acquisition | 250 samples/s | 449 999 of 449 999 samples sent were recorded over 30 min | yes |
| Internal message latency (adapter publish to recorder reply) | p99 < 5 ms | p99 ≤ 27 µs on every stream in every run; worst 165 µs outside the starved test | yes |
| Disconnection detection, continuous stream (ECG) | < 2 s | 1.51–1.52 s (configured limit 1.5 s) | yes |
| Adapter restart after crash | < 3 s | see R3 | yes |
| Data loss on unaffected streams during adapter crashes | 0 in controlled tests | SpO₂ 340/340 and blood pressure 68/68 in each run of 100 ECG adapter kills | yes |
| Offline collection | 30 min continuous run | 30 min with internet blocked: ECG 449 999/449 999, SpO₂ 1 800/1 800, blood pressure 360/360; all record checksums correct, nothing dropped | yes |
| R1: request answered while the server is starved by load | worst < 1 ms | 5 runs of 60 s, recorder at priority 14, load at 20: worst publish 81 µs, no loss | yes |
| R2 (optional): network restored after the stack is killed | < 30 s | 23 s to the network, 21–25 s without instrument data; 1 successful run, after 1 failed one (see below) | yes, once |
| R3: adapter back after a crash under CPU load | worst < 10 ms | 300 kills, idle and under load: worst 1.81 ms | yes, simulated only |

The SpO₂ stream sends one value per second and is declared unavailable after 2.5 s of silence by
configuration, and blood pressure, which is intermittent, after 12 s. The 2 s target applies to ECG only.

## Adapter restart (R3)

Time from the supervisor learning that the ECG adapter died to the first heartbeat of its replacement,
100 kills per case.

| Case | Median | Worst | Over 10 ms | ECG samples lost (of about 84 900) |
| --- | --- | --- | --- | --- |
| No load | 1.58 ms | 1.67 ms | 0 | 399, plus 100 sends refused while the adapter was down |
| CPU load below every service (priority 10, 8 threads) | 1.60 ms | 1.81 ms | 0 | 407, plus 100 |
| CPU load above ordinary processes, below the network stack and the services (priority 20, 8 threads) | 1.64 ms | 1.78 ms | 0 | 406, plus 100 |

Each load used about 1 064 CPU seconds in 270 s on four cores. The kills were made by
[one process started before the load](../tests/target/kill_loop.c): in an earlier attempt, a shell
script under the priority 20 load stalled when it had to start another program, and only 14 of its
kills happened (after the load had ended). The cause of that stall was not established. It did not affect
the supervisor, which starts the replacement adapter while the load runs.

Samples sent to a dead adapter are lost: there is no buffering in the instrument protocol.

After the recorder began marking silent streams itself, the priority 20 case was repeated on 2026-12-03:
100 kills, median 1.63 ms, worst 1.92 ms, none over 10 ms; SpO₂ 340/340 and blood pressure 68/68; the
recorder added no mark during the kills.

## Network stack restart (R2)

Two runs on 2026-12-03 with the services running and the simulators sending, on the working tree after
commit `95b6834`. The [script](../tests/target/net_recovery.sh) kills `io-sock` (network stack and
Wi-Fi driver) and the network daemons, waits 10 s on purpose and starts them again. A reboot is armed
first and only a new SSH connection from the other computer cancels it.

| Observation | First run | Second run, after two fixes |
| --- | --- | --- |
| Network | **not restored** in two attempts: the script did not recognise the DHCP client, left the old one running and the new one refused to start | restored at the first attempt: address, router and SSH server **23 s** after the kill (log resolution 1 s) |
| Way back | the armed reboot fired at 180 s | no reboot; confirmed over a new SSH connection |
| Recorder and supervisor | same processes throughout | same processes throughout |
| Instrument adapters | exited when the stack died; the replacements reported healthy once `io-sock` was back | the same, without help |
| Gateway | stayed alive with a dead listening socket: **it did not recover** | exited on the dead socket, was restarted by the supervisor and answered again. Sessions are held in memory, so users must sign in again |

Second run, as seen in the recording. The same simulator processes reconnected without help:

| Stream | Time without recorded data | Messages sent or attempted by that simulator run and not recorded |
| --- | --- | --- |
| ECG (250/s) | 21.4 s | 2 940 of 27 500 |
| SpO₂ (1/s) | 22.0 s | 21 of 111 |
| Blood pressure (one every 5 s) | 25.0 s | 4 of 22 |

Limits of this result:

- One successful run. The times include the 10 s pause and depend on Wi-Fi association and DHCP.
- About 2 400 ECG samples that the simulator had held back arrived in one second after reconnecting and
  carry their time of arrival, not the time they were generated.
- **The recording of this run holds no "unavailable" mark for the interruption**: the adapters that would
  have written it were replaced when the stack died, so it appears only as missing time. The recorder now
  writes the mark itself when a stream stays silent 0.5 s past its limit. That was verified by killing the
  ECG adapter with [silent_streams.py](../tests/target/silent_streams.py) (mark 2.01 s after the last
  sample; the previous recorder wrote none), **not by another network restart**.
- The dashboard in a browser was not observed during the run.

## CPU and memory

After 30 min of acquisition and recording, with no dashboard client connected:

| Process | CPU time (s) | Code / data memory |
| --- | --- | --- |
| supervisor | 0.42 | 1 296 K / 224 K |
| recorder | 3.88 | 1 292 K / 10 M |
| ECG adapter | 9.40 | 1 560 K / 228 K |
| SpO₂ adapter | 0.22 | 1 560 K / 228 K |
| blood pressure adapter | 0.19 | 1 560 K / 228 K |
| gateway | 0.26 | 1 584 K / 488 K |

Total 14.4 CPU seconds in about 1 806 s: under 1 % of one of the four cores. The cost of connected
dashboard clients was not measured.

## What measuring found and what was changed

| Finding | Before | Change | After |
| --- | --- | --- | --- |
| Load above the recorder: the supervisor took on a lower priority and killed healthy services; about 60 s of recording lost | 4 false kills | fixed-priority supervisor channel, own log thread, priority and buffer changes | none observed |
| Restarts waited for the recording file system ([decision 0004](decisions.md#0004-supervision-and-acquisition-never-wait-for-the-recording-file-system)) | 45 of 100 over 10 ms, worst 72 ms | services log through the supervisor, inherit no disk file, installed on another file system | 0 of 300, worst 1.8 ms |
| The recorder held a lock while preparing data for disk; under load a publish waited for it | 2 of 4 starved runs over 1 ms (worst 1.5 ms) | only copy under the lock | 5 runs, worst 81 µs |

## Limits of these results

- Under a load above ordinary priority, other things on the system may stall (see the shell above); only
  what is listed here was measured to keep working.
- One board, one microSD card, one day. No long soak, temperature or power tests.
- Instruments are simulators. The link was ordinary Wi-Fi: the longest gap between ECG arrivals in the
  offline run was 291 ms.
- **A CPU load above the network stack (priority about 21) stops instrument input.** No result here
  covers that case.
- Publish latency is internal to the gateway, not instrument to screen.
- "Offline" means every connection outside the local network was blocked with the packet filter and
  checked every 5 min; the local network stayed up, as the simulators need it.
- One earlier 30 min run was discarded because the network of the computer running the simulators was
  reconfigured during it.
- Once, right after a series of restarts, the browser test could not reach the gateway through SSH while
  the log showed it running. Three further full passes did not reproduce it; the cause is unknown.

## Comparison with Linux

Done with experimental programs on the same Raspberry Pi 5, including the cases where QNX performed
worse. See the [report](qnx-linux.md).
