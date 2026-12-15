# Devpost: one section per bonus prize

Paste each section into the Devpost story. Every number comes from the repository: `docs/qnx-linux.md`,
`docs/benchmarks.md`, `docs/codelab/README.md`, `scripts/README.md`.

---

## Open-source QNX Codelab: Understanding Priority Inheritance in 15 Minutes

While developing MedDesk, we ran into a classic real-time problem: how can a high-priority request be held up by
lower-priority work?

We didn't want that lesson to stay inside MedDesk, so we turned it into a hands-on tutorial for the QNX developer
community. The codelab is a reproducible experiment that compares native QNX message passing with Unix domain sockets
under the same CPU contention.

Developers will learn how to:

- Reproduce priority inversion on QNX 8.0.
- Implement native IPC using `MsgSend()` and `MsgReceive()`.
- Observe priority inheritance under CPU contention.
- Measure worst-case request latency.
- Understand when to use fixed-priority channels.

![Native QNX IPC vs. Unix domain socket](5-codelab-message-vs-socket.png)

In four runs on our Raspberry Pi 5, the slowest native QNX message took 7–9 microseconds. Under the same workload
the socket version waited more than 13 seconds: it completed one request, and only after the load ended. The fourth
run was made by following the tutorial page step by step.

The codelab is self-contained: three small C programs and one script, built on the target with its own `gcc`. It
starts from a blank Raspberry Pi 5 (license, SDK, image, flashing, first SSH session) and explains each idea with a
diagram. Each step has a checkpoint and a capture of the real terminal output from our board. Both exercises can be run as written and have measured answers.
Raising the server to priority 25 rescues the socket (slowest call 0.25 ms). Creating the server's channel with
`_NTO_CHF_FIXED_PRIORITY` turns inheritance off, and the message door starves too (13.6 s).

The tutorial also documents two surprises we hit while developing MedDesk. One of them is how inherited priorities can
weaken a supervisor's ability to detect failures.

The codelab includes source code, build instructions, an automated experiment script, measured results and two
exercises with answers. It turns a real engineering problem into a practical learning resource for QNX developers.

**[Start the 15-minute codelab →](https://github.com/altaga/MedDesk/blob/main/docs/codelab/README.md)**

Submitted for the **Best Codelab / Tutorial** bonus prize.

---

## Why QNX, measured rather than assumed

Before building MedDesk on QNX, we asked whether we actually needed it. We ran the same C code on the same Raspberry
Pi 5 under QNX 8.0 and under Raspberry Pi OS. We wrote our predictions down before running the tests, made 10 runs per
scenario, and named a winner only when the ranges did not overlap.

What QNX gave us, and what we built on it:

- **Priority inheritance through native messages.** Under CPU load, a high-priority client calling a low-priority
  server got an answer in 2.3 µs (median; worst 17 µs) and made 3.16 million calls in 8 s. Unix sockets, POSIX queues
  and pipes completed one call on either system, after a 14.5 s wait. MedDesk's bus therefore uses only `MsgSend`,
  `MsgReceive`, pulses and `name_attach`.
- **`_NTO_CHF_FIXED_PRIORITY`.** Inheritance also lowers priority: our supervisor dropped to the dashboard's priority
  every time the dashboard asked for status, and under load it killed healthy services. One flag on its channel fixed
  that.
- **Drivers are processes.** `devc-serusb` (USB serial) and `io-sock` (the whole network stack) can be killed and
  restarted without a reboot. In the comparison, the network stack was back 13 s after restart while local
  processing kept running.
- **Bounded restarts under load.** QNX had 0 of 800 adapter restarts above 5 ms (worst 3.4 ms). Linux without the
  real-time patch had 4, with a worst case of 854 ms.
- **`TimerTimeout` and `ConnectClientInfo`.** No message waits longer than 250 ms, and the kernel, not the caller,
  says who is calling.

![Restart times, Linux vs QNX](https://raw.githubusercontent.com/altaga/MedDesk/main/docs/images/restart-linux-qnx.png)

We also report where Linux won: idle Unix sockets and pipes, typical restart time, and `fsync` (the last measured on
different SD cards). Our conclusion is that QNX is a justified choice for MedDesk, not a mandatory one. The full report
says exactly when each holds.

**[Read the QNX vs Linux report →](https://github.com/altaga/MedDesk/blob/main/docs/qnx-linux.md)** ·
**[Where each QNX feature is in the code →](https://github.com/altaga/MedDesk#10-where-to-find-qnx-in-the-code)**

Submitted for the **Best use of QNX-specific Technologies** bonus prize.

---

## Port: WebRTC data channels on QNX 8.0

To let a doctor watch the dashboard from outside the room without opening a web server on the gateway, we ported
[libdatachannel](https://github.com/paullouisageneau/libdatachannel) v0.24.8 to QNX 8.0 on aarch64. The readings go
straight from the Raspberry Pi to the browser, encrypted. The web service only introduces the two sides.

What had to change for QNX:

| Problem | Fix |
| --- | --- |
| libjuice has no source of system randomness on QNX, so it falls back to `random()` seeded from the clock, and ICE credentials become predictable | Our patch: use OpenSSL's `RAND_bytes`, and abort if it fails, because ICE credentials must be unpredictable. We found no upstream fix or proposal for this |
| usrsctp declared `sockaddr_conn` without the BSD length byte, so `bind` failed with `EAFNOSUPPORT` | Add `__QNXNTO__` to the BSD branch and build with `-DHAVE_SCONN_LEN`. This fix was already proposed upstream in [sctplab/usrsctp#665](https://github.com/sctplab/usrsctp/pull/665) (2022, still open); we apply it and confirm it works on QNX 8.0 aarch64 |
| `CMSG_ALIGN` is declared only for the QNX kernel | Define it on the command line |

One script clones the pinned sources, applies the two patches and cross-compiles. TLS uses the OpenSSL 3 that ships
with QNX. For upstream libjuice we wrote a cleaner version of our fix, with no OpenSSL dependency. It reads `/dev/urandom` on QNX
and links `libsocket`, without which libjuice's own tests do not link on QNX. Built on the Raspberry Pi with
warnings as errors, it passes 23 of 23 libjuice tests.

Measured on the Raspberry Pi 5: the channel opened in 80 ms with Chromium on the same LAN, 200 of 200 echoes came
back, and the round trip was 3 ms median and 5.7 ms at the 95th percentile, over direct UDP.

![How readings reach a browser](https://raw.githubusercontent.com/altaga/MedDesk/main/docs/images/web-path.png)

**[Build it yourself →](https://github.com/altaga/MedDesk/blob/main/scripts/README.md#webrtc-data-channels-on-qnx)**

Submitted for the **Best Open-Source Contribution & Ports** bonus prize.

---

## Low-level: a gateway where every driver can fail

MedDesk is low-level code from the boards up:

- **Firmware** for three ESP32 boards (ECG, SpO₂, wearable). An update is written to flash only after its ECDSA
  (SHA-256) signature is verified, and only if its version is higher. This is verified on all three boards.
- **One process per instrument**, all talking through a single file, `bus.c`, which is the only code that calls QNX
  IPC. Every message has a 250 ms timeout.
- **A supervisor at priority 40** that sees every exit through `waitpid` and every silence through missing
  heartbeats. When we killed the shared USB driver, the log showed it running again after 0.433 ms, and both USB
  instruments were reading again 3.2–3.5 s later. The Wi-Fi wearable never stopped.
- **No old value ever looks current.** Each instrument has a limit (ECG 1.5 s, SpO₂ 2.5 s, wearable 1 s) enforced in
  two places.

Submitted for the **Best Low-level Software** bonus prize.
