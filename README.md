# MedDesk: one instrument fails, the others keep reading

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo/meddesk-lockup-on-dark.svg">
    <img src="docs/images/logo/meddesk-lockup.svg" alt="MedDesk" width="360">
  </picture>
</p>

> ⚠️ **Hackathon prototype, proof of concept only.** MedDesk is **not a medical device**. It is not certified,
> cleared or approved by any agency, has not been clinically validated, and must not be used on patients or for any
> clinical decision.

**A bedside gateway on QNX 8.0 and a Raspberry Pi 5 that reads an ECG, a pulse oximeter and a wireless wearable, gives
each one its own process, and lets you kill any of them live to see what happens to the rest.**

![One person wearing the instruments; behind, the dashboard shows ECG, pulse curve, SpO2 and motion live](docs/images/live.webp)

Real sensors on a person, live on the dashboard: 3 of 3 instruments and 6 of 6 processes healthy. The readings are
uncalibrated and move around, SpO₂ from 88 to 99 % in these ten seconds.

Built for the [QNX Global Hackathon 2026](https://qnx.devpost.com/), category *Robotics & Medical*.

## Fast links

- **The full story, with photos of every board:** [project story](docs/story.md)
- **Build and run on QNX 8.0:** [docs/build.md](docs/build.md)
- **Where QNX is used, file by file:** [jump ↓](#7-where-to-find-qnx-in-the-code)
- **Measured results:** [docs/benchmarks.md](docs/benchmarks.md)
- **QNX against Linux on the same board, including where Linux won:** [report](docs/qnx-linux.md)
- **Try the key QNX idea alone, without any sensor:** [priority inheritance codelab](docs/codelab/)
- **Parts and wiring:** [docs/hardware.md](docs/hardware.md)

Humans: this README. AI agents: read [AGENTS.md](AGENTS.md).

## 1. The problem

Intensive care nurses make **633 to 689 manual chart entries in every 12-hour shift**, and only 5 to 20 % of all entries
arrive from a device by themselves ([Collins et al., AMIA 2018](#references)). Connecting the instruments to
one box is the obvious answer. It also creates a new problem: now everything depends on that box.

If one program reads every instrument, a bad cable on the pulse oximeter can take the ECG down with it. Worse, a
program that hangs leaves the last number on the screen, and an old number looks exactly like a current one.

**MedDesk is built around those two failures.** One instrument must never take another one down, and a value that is
no longer current must never look current.

## 2. What we built

Three instruments, three processes. Two small boards read the body and talk over USB. The third is worn on the arm and
talks over Wi-Fi. All of them end in a Raspberry Pi 5 running QNX.

<p align="center"><img src="docs/images/the-set.jpg" alt="The four pieces: gateway, ECG, pulse oximeter and wearable" width="640"></p>

These are development boards, not medical instruments. The readings are real, from real sensors, and **uncalibrated**.

<details>
<summary><b>Parts list and connection diagram</b></summary>

| Thing | Qty | Role |
| --- | --- | --- |
| Raspberry Pi 5, 8 GB, **QNX 8.0** | 1 | Every service, the recordings and the dashboard |
| TTGO LoRa32 V1 (ESP32 + OLED) | 2 | One per wired instrument |
| MikroE ECG 3 Click (MAX30003) | 1 | One ECG lead |
| MAX30100 | 1 | SpO₂ and pulse curve |
| M5Stack Core2 for AWS | 1 | Wireless wearable: motion and an on-board movement model |

![Wiring picture: an ECG 3 Click and a MAX30100, each on its own TTGO board, go by USB to a Raspberry Pi 5; an M5Stack Core2 joins by Wi-Fi](docs/images/connection.png)

Pins, jumpers and firmware notes are in [docs/hardware.md](docs/hardware.md).

</details>

### The ECG

<table><tr>
<td width="50%" valign="top"><img src="docs/images/ecg-parts.jpg" alt="The ECG box open, with every part labelled"><br><sub>Everything in the ECG box.</sub></td>
<td width="50%" valign="top"><img src="docs/images/ecg-boards.jpg" alt="Close-up of the ECG 3 Click with the MAX30003, the electrode jack and the 3.3 V jumper"><br><sub>The ECG 3 Click, set to the 3.3 V that the ESP32 needs.</sub></td>
</tr></table>

The MAX30003 on the click board reads the heart's signal. The TTGO draws the trace on its own screen and sends the
samples on.

<details>
<summary><b>ECG wiring, wire by wire</b></summary>

Plain SPI plus one interrupt wire, which lets the chip say when it has new samples.

![ECG wiring, wire by wire](docs/images/wiring-ecg.png)

</details>

**Why dry electrodes.** The usual ECG electrode is a disposable sticker with gel. One of them for a few minutes is no problem. A patient who has
to wear several every day, or move and do things with them on, has a different experience: stickers that pull on the skin
each time they come off, and have to be replaced again and again. It becomes very uncomfortable. **Dry electrodes were
developed for that patient**: no gel, no adhesive, and the same electrode goes back on the next day.

<table><tr>
<td width="50%" valign="top"><img src="docs/images/electrode-front.jpg" alt="Front of the electrode: polished copper"><br><sub>Front: polished copper, the side that touches the skin.</sub></td>
<td width="50%" valign="top"><img src="docs/images/electrode-back.jpg" alt="Back of the electrode: silver paint and the snap stud"><br><sub>Back: conductive silver paint and the stud for the cable.</sub></td>
</tr></table>

Ours have three parts, from the skin to the cable:

1. **A polished copper plate**, the side that touches the skin.
2. **Conductive silver paint** on the back of the plate, which makes the electrical contact with the connector.
3. **A snap stud**, the same kind a disposable electrode has, so the normal ECG cable clips on.

An elastic band holds each one in place, so putting them on is like putting on a wristband. The price is a worse contact
with the skin than gel gives, and more noise when the person moves. The software has to deal with that, and
[section 3](#3-one-heartbeat-end-to-end) shows how.

### The pulse oximeter

<table><tr>
<td width="50%" valign="top"><img src="docs/images/spo2-parts.jpg" alt="The pulse oximeter with every part labelled"><br><sub>Only four wires leave the clip.</sub></td>
<td width="50%" valign="top"><img src="docs/images/finger-clip.jpg" alt="The printed finger clip with the red light of the MAX30100 on"><br><sub>The MAX30100 at work inside its printed clip.</sub></td>
</tr></table>

A bare sensor next to a moving finger measures mostly the movement, so the MAX30100 has its own printed clip. This is its
board starting again, with a finger in the clip:

<p align="center"><img src="docs/images/spo2-board.webp" alt="SpO2 board after a reset: logo, dashes, then a percentage and the pulse curve" width="480"></p>

We press reset, and the number takes about twelve seconds to come back. Until then there are only dashes. It starts at 90
and settles around 92 %. No reference oximeter was connected, so we cannot say how close that is.

<details>
<summary><b>From light to a percentage, and the wiring</b></summary>

The sensor shines red and infrared light into the finger. Both pulse with each heartbeat, and comparing the two pulses
gives the percentage. The constants are a general approximation, so read it as an estimate.

<table><tr>
<td width="50%" valign="top"><img src="docs/images/finger-clip-off.jpg" alt="The clip with the sensor off"><br><sub>Off.</sub></td>
<td width="50%" valign="top"><img src="docs/images/finger-clip-on.jpg" alt="The same clip with the red LED on"><br><sub>On. The infrared light is there too, but the eye does not see it.</sub></td>
</tr></table>

![Red and infrared pulses, their ratio and the formula](docs/images/spo2-light.png)

Four wires go straight to the second TTGO:

![SpO2 wiring, wire by wire](docs/images/wiring-spo2.png)

</details>

### The wearable

<table><tr>
<td width="50%" valign="top"><img src="docs/images/wearable-screen.jpg" alt="The wearable connected: OK, sending to MedDesk"><br><sub><b>OK</b>: sending to MedDesk.</sub></td>
<td width="50%" valign="top"><img src="docs/images/wearable-parts.jpg" alt="The wearable without a link, with the parts of its screen labelled"><br><sub><b>NO LINK</b>: the gateway is not answering.</sub></td>
</tr></table>

A model on the device tells apart four movements, and the Raspberry Pi receives its raw output. The sensor keeps
working without the gateway, and the screen says that nobody is listening.

### The gateway

<table><tr>
<td width="50%" valign="top"><img src="docs/images/raspberry-parts.jpg" alt="The gateway case with its parts labelled"><br><sub>Both wired instruments plug into its USB ports.</sub></td>
<td width="50%" valign="top"><img src="docs/images/raspberry-case.jpg" alt="The Raspberry Pi 5 in its MedDesk QNX case"><br><sub>The printed case, closed.</sub></td>
</tr></table>

A Raspberry Pi 5 with its fan. It runs every service, and it needs no cloud to keep reading.

## 3. One heartbeat, end to end

Follow a single beat from the skin to the browser:

1. **The chip** (MAX30003) samples the electrodes 128 times a second and keeps 0.5 to 40 Hz.
2. **The board** removes 60 Hz mains hum with a notch, then looks at the last 5 seconds and decides whether that is a
   readable ECG. Only then does it report a heart rate.
3. **The USB line** is plain text: `>ecg_mV:0.4127`. One sample per line, 115200 baud.
4. **The ECG adapter** on QNX rejects anything it does not recognise or that is out of range, stamps the time of
   arrival and sends it to the recorder with `MsgSend`.
5. **The recorder** keeps the latest state of every stream and, when the operator asks, writes it to disk with a
   checksum per record.
6. **The gateway** reads that state ten times a second and pushes it to the page.

Step 2 exists because the chip was wrong. With dry copper electrodes, its own contact detector said *off* while they
were worn and *on* while they lay on the table, and it reported 32 to 52 bpm from noise. We replaced it with a check on
the signal itself: [`ecg_check.h`](devices/ttgo-ecg/src/ecg_check.h).

<details>
<summary><b>The signal path and the three checks</b></summary>

![The signal path and the three checks](docs/images/ecg-signal.png)

</details>

This is the board after we press reset:

<p align="center"><img src="docs/images/ecg-board.webp" alt="ECG board after a reset: logo, beats marked as bad signal with dashes, then the heart rate" width="480"></p>

You can see the check at work. The beats are on the screen within seconds, but the board calls them *bad signal* and
shows dashes. The heart rate comes back about nine seconds after the reset, when there is enough signal to trust it.

## 4. Architecture

Inside the Raspberry Pi there is no big program, only small ones that send each other messages. A supervisor starts
them, watches them and replaces them.

![Processes, priorities and messages inside the Raspberry Pi 5](docs/images/architecture.png)

The order of the priorities is the design. Adapters run at 30, above the recorder at 25, above the gateway at 22. A
browser that asks for too much slows the page down, not the acquisition. The supervisor sits at 40 so that it can
always act.

Every instrument also reports a **state**, in words, because "no data" does not tell you whether to move a cable or a
finger. Each board shows the same words on its own screen.

<details>
<summary><b>The six states and what to do in each one</b></summary>

![The states of an instrument and what to do in each one](docs/images/instrument-states.png)

</details>

### The dashboard

Everything ends on one screen. The instruments are on the left, and the processes that keep them alive on the right.

![The dashboard with the three instruments live](docs/images/dashboard.png)

Each reading is one colour, one curve and one big number. Both panels say that they are not calibrated.

<table><tr>
<td width="50%" valign="top"><img src="docs/images/dashboard-ecg.png" alt="ECG panel with its trace and heart rate"><br><sub>ECG, with its one-millivolt bar for scale.</sub></td>
<td width="50%" valign="top"><img src="docs/images/dashboard-spo2.png" alt="SpO2 panel with the pulse curve and 92 %"><br><sub>Pulse curve and SpO₂.</sub></td>
</tr></table>

One sensor listens to electricity on the skin and the other looks at light in a finger. They use different chips, boards
and processes, but there is only one heart. We measured the distance between beats on both curves of that capture:

<p align="center"><img src="docs/images/two-sensors-one-heart.png" alt="Beats marked on both curves: 86 per minute on each" width="600"></p>

Both give 86 per minute, and so does the dashboard. Seven intervals are not a validation, but the two agree.

<details>
<summary><b>The first version, with simulated data</b></summary>

On 3 December the data still came from **simulators**. The ECG is down and the rest of the page keeps going. The blood
pressure panel is gone today, because there was never a real instrument behind it.

![First version of the dashboard, with simulated instruments and the ECG down](docs/images/dashboard-first-version.png)

</details>

## 5. Why QNX

We did not assume QNX was the right choice. We ran the same C code on QNX 8.0 and on Raspberry Pi OS, on the same
board, ten runs per scenario, and wrote the predictions down first.

One result decided it. Take a server with low priority, keep every core busy with more important work, and let an
urgent client call that server:

![An urgent request answered in 2.3 microseconds by native message and in about 14.5 seconds by socket, queue or pipe](docs/images/priority-inheritance.png)

With a QNX message, the kernel knows who has to answer, so it lends that process the urgency of the caller. With a
socket, a queue or a pipe, on either system, the request waited until the load ended. In MedDesk this means an adapter
can always deliver a sample, even if the recorder alone would be starved. In the product itself, with the recorder
starved on purpose, the **worst delivery took 81 µs** and nothing was lost.

**We are not claiming that QNX is better at everything.** In the same tests Linux was faster on idle sockets and pipes,
and restarted a typical process about three times faster. Its worst restart under load was another matter: 854 ms, against
3.4 ms on QNX. Linux can also avoid the 14.5 seconds if you design for it. On QNX it comes with the message.

<details>
<summary><b>Adapter restart on both systems, typical and worst case</b></summary>

![Adapter restart on QNX and Linux, typical and worst case](docs/images/restart-linux-qnx.png)

The [full report](docs/qnx-linux.md) has both sides.

</details>

## 6. Kill it

The dashboard has a *Kill* and a *Freeze* button next to each adapter. They are real: the supervisor sends a signal to
the process.

<table><tr>
<td width="50%" valign="top"><img src="docs/images/dashboard-processes.png" alt="Process list with Kill and Freeze buttons"><br><sub>The buttons on the dashboard.</sub></td>
<td width="50%" valign="top"><img src="docs/images/supervisor-log.png" alt="Supervisor log after killing the ECG adapter, the SpO2 adapter and the USB driver"><br><sub>Three real kills, as the supervisor wrote them.</sub></td>
</tr></table>

There are two buttons because there are two ways to fail. A killed process is gone, and the kernel says so at once. A
frozen one is still in the list, looking fine and doing nothing, and only its missing heartbeat gives it away.

<details>
<summary><b>Kill and freeze, step by step</b></summary>

![Kill is reported by the kernel, freeze is found by the missing heartbeat](docs/images/kill-freeze.png)

</details>

This is everything that follows a kill, until the readings are back:

![Timeline: the process is relaunched in under 2 ms, reports ready at about 59 ms, the stream is marked unavailable at 1.5 s, and readings return after 2.4 to 2.9 s](docs/images/recovery.png)

A process that is back is not yet a reading on the screen, so we show each step. **The supervisor relaunches the adapter
in under 2 ms.** With the real boards it reports ready in about 59 ms, and **readings return in 2.4 to 2.9 seconds**. Until 1.5 s
after the last ECG sample the page still counts it as current; after that it shows no number at all.

The pulse oximeter has its own limit, 2.5 s. The board went to standby, and these two captures are three seconds apart:

<table><tr>
<td width="50%" valign="top"><img src="docs/images/number-old.png" alt="SpO2 panel in standby, still showing 96"><br><sub>18:57:37. The last number is still within its limit.</sub></td>
<td width="50%" valign="top"><img src="docs/images/number-gone.png" alt="SpO2 panel in standby with a dash instead of the number"><br><sub>18:57:40. Too old, so it is gone.</sub></td>
</tr></table>

### Kill the driver they share

Both wired instruments depend on one USB driver, so we killed that too. This is the page at that moment:

![The USB driver was just killed: ECG and SpO2 say No device, motion is still OK, and the log shows every restart](docs/images/driver-killed.png)

ECG and SpO₂ say *No device* and their curves go dark. The last 86 and 96 were still within their limits. After four
seconds without data both panels were empty. Motion comes by Wi-Fi and does not notice. The log on the right
shows the driver running again after 0.433 ms. Nobody restarted the Raspberry Pi.

### The other faults

On the real hardware unless noted:

| Fault | What happens |
| --- | --- |
| An adapter is killed 300 times, with and without CPU load *(simulated instruments)* | Worst process restart 1.81 ms, none over 10 ms |
| An adapter freezes *(simulated instruments)* | No heartbeat for 2 s: the supervisor kills it and starts another |
| The USB driver is killed | Both USB instruments read again in 3.2 to 3.5 s |
| The whole network stack is killed *(one run)* | Network back in 18 s without a reboot. ECG and SpO₂ do not notice |
| 30 minutes with the internet blocked *(simulated instruments)* | 449 999 of 449 999 ECG samples recorded |

The fourth row is possible because on QNX the network stack is one more process. Killing it does stop the wearable and
the page, which need the network. Conditions, repetitions and limits are in [benchmarks](docs/benchmarks.md).

## 7. Where to find QNX in the code

All the QNX message passing is behind one small library, so it can be read in one sitting.

| QNX feature | Where | What for |
| --- | --- | --- |
| `MsgSend`, `MsgReceive`, `name_attach` | [`bus.c`](services/bus.c) | Every sample, state and command |
| Priority inheritance | [`bus.c`](services/bus.c), [`recorder.c`](services/recorder/recorder.c) | Adapters lend the recorder their priority |
| `_NTO_CHF_FIXED_PRIORITY` | [`bus.c`](services/bus.c) | The supervisor must not inherit anyone's priority |
| Pulses | [`bus.c`](services/bus.c) | Heartbeats that never block the sender |
| `TimerTimeout` | [`bus.c`](services/bus.c) | No message can wait for ever: 250 ms at most |
| `ConnectClientInfo` | [`bus.c`](services/bus.c) | The kernel says who is calling, not the caller |
| `devc-serusb`, `io-sock` as processes | [`supervisor.c`](services/supervisor.c), [`netrestart.sh`](scripts/netrestart.sh) | Drivers and network restarted like any service |

The third row fixes a fault we caused ourselves. Inheritance also works downwards: a server takes on the priority of a
*less* important client too. Our supervisor was dropping to the gateway's priority every time the page asked for its
status, and under load it then killed healthy services.

The fix is one flag:

```c
if (mode == MD_LISTEN_FIXED) {
    int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT |
                             _NTO_CHF_COID_DISCONNECT | _NTO_CHF_UNBLOCK);
    if (chid != -1) dpp = dispatch_create_channel(chid, 0);
```

<details>
<summary><b>The supervisor's priority, before and after</b></summary>

![Supervisor priority before and after the fixed priority flag](docs/images/fixed-priority.png)

</details>

## 8. What measuring made us change

We found these by measuring, not by reading the code.

| Symptom | Cause | After the fix |
| --- | --- | --- |
| Healthy services killed under load, about 60 s of recording lost | The supervisor inherited a lower priority | None seen |
| 45 of 100 restarts over 10 ms, worst 72 ms | Starting a program waited for the microSD card | 0 of 300, worst 1.8 ms |
| Some samples took over 1 ms to deliver | The recorder held a lock while preparing data for the disk | Worst 81 µs |

The second one changed the architecture. While a recording is being made durable, anything else that touches that file
system waits. So services are installed on another file system, print through the supervisor, and never open a file on
the recording disk ([decision 0004](docs/decisions.md#0004-supervision-and-acquisition-never-wait-for-the-recording-file-system)).

## 9. Security

A box that can be killed from a web page needs a clear boundary.

- **The local page** is served on the loopback interface only and reached through SSH. Sessions live in a
  `__Host-` cookie that scripts cannot read, and every command needs a role and a CSRF value.
- **The web page** gets its readings straight from the Raspberry Pi over an encrypted WebRTC channel. They are not
  stored on the web. This needed a [port of libdatachannel to QNX](scripts/web/), in which we found that its
  ICE library was falling back to `rand()` for credentials on QNX, and fixed it.
- **Firmware updates** are signed on the build computer. A board checks the signature before writing, refuses older
  versions, and goes back to the previous one by itself if the new one cannot report
  ([decision 0006](docs/decisions.md#0006-firmware-updates-are-signed-on-the-build-pc-and-delivered-by-the-gateway)).

<details>
<summary><b>How the web view and the updates work</b></summary>

The web service introduces the browser and the gateway. The readings travel directly:

![The web service introduces the browser and the gateway, the readings travel directly](docs/images/web-path.png)

A new firmware has to prove itself twice, by its signature and by reporting readings:

![Signed update: the board checks the signature and keeps the old version if the new one does not report](docs/images/signed-update.png)

</details>

Not covered: the wearable's MQTT link has a password but no encryption of its own, and the gateway has no TLS or audit
trail. With fault injection on, anyone holding the web access key can kill processes
([decision 0007](docs/decisions.md#0007-viewers-on-the-web-connect-to-the-gateway-by-webrtc)).

## 10. What works and what does not

**Working now:** the three instruments with their states, supervision and restart, recording on request, the dashboard,
fault injection, signed updates on the three boards, and an experimental FHIR R4 export that passed the HL7 validator
with no errors on simulator data ([what that does not mean](docs/protocols.md#fhir-export)).

**Limits we know about:**

- The SpO₂ number is an uncalibrated estimate. The ECG has been worn by one person and checked against no reference.
- The movement model on the wearable only knows four classes and its accuracy has not been measured here. It describes
  an arm, not a patient. Its file cannot be redistributed, so a build from this repository sends motion only.
- The long benchmark runs used simulated instruments. With the real boards there are only a few repetitions.
- A CPU load above the network stack's priority stops the wearable.
- One Raspberry Pi is a single point of failure.

**Next:** repeat the benchmarks with the real boards, calibrate SpO₂ against a reference, give the integration tests an
input the USB adapters accept, add TLS and an audit trail to the gateway, and connect one commercial instrument.

## 11. Code map

| Path | What is there |
| --- | --- |
| [services/](services/) | QNX services in C: adapters, bus, recorder, supervisor, gateway |
| [devices/](devices/) | Firmware for the three boards |
| [dashboard/](dashboard/) | React and TypeScript page, local and web |
| [docs/hardware.md](docs/hardware.md) | Parts, pins and cases |
| [docs/](docs/) | Build, architecture, protocols, benchmarks, decisions, codelab |
| [scripts/](scripts/) | Build, install, signed updates, web view |
| [tests/](tests/) | Unit tests, tests that run on the target, simulators |

This repository was started on 2 December 2026, inside the submission period. The movement model is older: the same
author trained it for another project, Armic.

![From the first services on 2 December to the story on the 13th](docs/images/diary.png)

## References

1. Collins S. et al., *Quantifying and Visualizing Nursing Flowsheet Documentation Burden in Acute and Critical Care*,
   AMIA Annual Symposium Proceedings 2018, 348–357. [PMC6371331](https://pmc.ncbi.nlm.nih.gov/articles/PMC6371331/).
   The counts exclude entries that came from devices.
2. QNX, [priority inheritance and messages](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html).
3. [libdatachannel](https://github.com/paullouisageneau/libdatachannel), used for the web view.

## License

[Apache License 2.0](LICENSE). The MedDesk name and logo are not covered by it ([NOTICE](NOTICE)).
