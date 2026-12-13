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

![The Raspberry Pi 5 in its printed MedDesk case](docs/images/cover.jpg)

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

![The four pieces: gateway, ECG, pulse oximeter and wearable](docs/images/the-set.jpg)

That is the whole set: one gateway and three instruments. This is how they connect:

![Wiring picture: an ECG 3 Click and a MAX30100, each on its own TTGO board, go by USB to a Raspberry Pi 5; an M5Stack Core2 joins by Wi-Fi](docs/images/connection.png)

Each board shows its state on its own screen, with the same words the dashboard uses. If the board says *standby* and
the page says something else, the fault is between the two. The parts are these:

| Thing | Qty | Role |
| --- | --- | --- |
| Raspberry Pi 5, 8 GB, **QNX 8.0** | 1 | Every service, the recordings and the dashboard |
| TTGO LoRa32 V1 (ESP32 + OLED) | 2 | One per wired instrument |
| MikroE ECG 3 Click (MAX30003) | 1 | One ECG lead |
| MAX30100 | 1 | SpO₂ and pulse curve |
| M5Stack Core2 for AWS | 1 | Wireless wearable: motion and an on-board movement model |

These are development boards, not medical instruments. The readings are real, from real sensors, and **uncalibrated**.

### The ECG

![The ECG box open, with every part labelled](docs/images/ecg-parts.jpg)

The MAX30003 on the click board reads the heart's signal. The TTGO in front of it draws the trace on its own screen and
sends the samples on. Both share one piece of perfboard, because an ECG signal does not enjoy loose jumper wires:

![Close-up of the ECG 3 Click and the TTGO in the case](docs/images/ecg-boards.jpg)

The connection is plain SPI plus one interrupt wire, which lets the chip say when it has new samples:

![ECG wiring, wire by wire](docs/images/wiring-ecg.png)

The electrodes are dry: a copper plate on an elastic band, with no gel and nothing to throw away. The price is a worse
contact with the skin, and the software has to deal with it.

![A copper electrode on its elastic band](docs/images/electrode.jpg)

### The pulse oximeter

![The pulse oximeter with every part labelled](docs/images/spo2-parts.jpg)

A bare sensor next to a moving finger measures mostly the movement, so the MAX30100 has its own printed clip. The sensor
waits inside, facing the finger:

![The printed finger clip](docs/images/finger-clip.jpg)

Only four wires leave the clip, and they go straight to the second TTGO:

![SpO2 wiring, wire by wire](docs/images/wiring-spo2.png)

With the lid off there is almost nothing else to see:

![The open SpO2 box with a finger in the clip](docs/images/spo2-inside.jpg)

The sensor shines red and infrared light into the finger. Both pulse with each heartbeat, and comparing the two pulses
gives the percentage. The constants are a general approximation, so read it as an estimate:

![Red and infrared pulses, their ratio and the formula](docs/images/spo2-light.png)

This is the board from power-on, with a finger in the clip:

![SpO2 board starting up: dashes first, then a percentage and the pulse curve](docs/images/spo2-board.gif)

It shows dashes until it has a reading. The first numbers are low, about 85 %, and climb to 97 or 98 % within a few
seconds. We left that in: it is how the prototype behaves today. Four moments of the same start:

![Four moments of the SpO2 screen: logo, settling, 88, 98](docs/images/spo2-screen.png)

### The wearable

![The M5Stack Core2 with its screen labelled](docs/images/wearable-parts.jpg)

The Core2 has the motion chip, the screen and the battery inside. A model on the device tells apart four movements, and
the Raspberry Pi receives its raw output. The screen also says when nobody is listening. In this photo the gateway was
not answering:

![The wearable saying NO LINK because the gateway is not answering](docs/images/wearable-screen.jpg)

### The gateway

![The gateway case with its parts labelled](docs/images/raspberry-parts.jpg)

A Raspberry Pi 5 with its fan, in a printed case. The two wired instruments plug into its USB ports. It runs every
service, and it needs no cloud to keep reading.

![The Raspberry Pi 5 in its MedDesk QNX case](docs/images/raspberry-case.jpg)

Pins, jumpers and firmware notes are in [docs/hardware.md](docs/hardware.md).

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

![The signal path and the three checks](docs/images/ecg-signal.png)

This is the board from the moment it gets power:

![ECG board starting up: the trace is already drawn while the heart rate shows dashes, then a number appears](docs/images/ecg-board.gif)

You can see the check at work. The beats are on the screen first, but the heart rate stays as dashes until the board
has enough signal to trust it. The same clip in four moments:

![Four moments of the ECG screen: logo, first beat, beats without number, 106 bpm](docs/images/ecg-screen.png)

## 4. Architecture

Inside the Raspberry Pi there is no big program, only small ones that send each other messages. A supervisor starts
them, watches them and replaces them.

![Processes, priorities and messages inside the Raspberry Pi 5](docs/images/architecture.png)

The order of the priorities is the design. Adapters run at 30, above the recorder at 25, above the gateway at 22. A
browser that asks for too much slows the page down, not the acquisition. The supervisor sits at 40 so that it can
always act.

Every instrument also reports a **state**, because "no data" is not enough for the person in front of it. *No device*
means check the USB cable. *No sensor* means the board is alive and its chip is not. *No cable* means the ECG lead is
unplugged. *Standby* means everything works and nobody is connected. *Bad signal* means look at the electrodes.

![The states of an instrument and what to do in each one](docs/images/instrument-states.png)

### The dashboard

Everything ends on one screen. The instruments are on the left, and the processes that keep them alive on the right.

![The dashboard with the three instruments live](docs/images/dashboard.png)

Each instrument is one colour, one curve and one big number. The ECG has its one-millivolt bar for scale, and says on the
same panel that it is not calibrated:

![ECG panel with its trace and heart rate](docs/images/dashboard-ecg.png)

The oximeter follows the same layout, with the pulse curve:

![SpO2 panel with the pulse curve and 92 %](docs/images/dashboard-spo2.png)

One sensor listens to electricity on the skin and the other looks at light in a finger. They use different chips, boards
and processes, but there is only one heart. We measured the distance between beats on both curves of that capture:

![Beats marked on both curves: 86 per minute on each](docs/images/two-sensors-one-heart.png)

Both give 86 per minute, and so does the dashboard. Seven intervals are not a validation, but the two agree.

This was the first version, on 3 December, when the data still came from **simulators**. The ECG is down and the rest of
the page keeps going. The blood pressure panel is gone today, because there was never a real instrument behind it:

![First version of the dashboard, with simulated instruments and the ECG down](docs/images/dashboard-first-version.png)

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
and restarted a typical process about three times faster. Its worst restart under load was another matter:

![Adapter restart on QNX and Linux, typical and worst case](docs/images/restart-linux-qnx.png)

The worst restart took 3.4 ms on QNX and 854 ms on Linux. Linux can also avoid the 14.5 seconds if you design for it. On
QNX it comes with the message. The [full report](docs/qnx-linux.md) has both sides.

## 6. Kill it

The dashboard has a *Kill* and a *Freeze* button next to each adapter. They are real: the supervisor sends a signal to
the process.

![Process list with Kill and Freeze buttons](docs/images/dashboard-processes.png)

There are two buttons because there are two ways to fail. A killed process is gone, and the kernel says so at once. A
frozen one is still in the list, looking fine and doing nothing, and only its missing heartbeat gives it away:

![Kill is reported by the kernel, freeze is found by the missing heartbeat](docs/images/kill-freeze.png)

Here are two real kills, as the supervisor wrote them:

![Supervisor log after killing the ECG and SpO2 adapters](docs/images/supervisor-log.png)

And this is everything that follows a kill, until the readings are back:

![Timeline: the process is relaunched in under 2 ms, reports ready at about 59 ms, the stream is marked unavailable at 1.5 s, and readings return after 2.4 to 2.9 s](docs/images/recovery.png)

A process that is back is not yet a reading on the screen, so we show each step. **The supervisor relaunches the adapter
in under 2 ms.** With the real boards it reports ready in about 59 ms, and **readings return in 2.4 to 2.9 seconds**. Until 1.5 s
after the last sample the page still counts it as current; after that it shows no number at all.

Other faults, on the real hardware unless noted:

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

![Supervisor priority before and after the fixed priority flag](docs/images/fixed-priority.png)

The fix is one flag:

```c
if (mode == MD_LISTEN_FIXED) {
    int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT |
                             _NTO_CHF_COID_DISCONNECT | _NTO_CHF_UNBLOCK);
    if (chid != -1) dpp = dispatch_create_channel(chid, 0);
```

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

![The web service introduces the browser and the gateway, the readings travel directly](docs/images/web-path.png)

- **Firmware updates** are signed on the build computer. A board checks the signature before writing, refuses older
  versions, and goes back to the previous one by itself if the new one cannot report
  ([decision 0006](docs/decisions.md#0006-firmware-updates-are-signed-on-the-build-pc-and-delivered-by-the-gateway)).

![Signed update: the board checks the signature and keeps the old version if the new one does not report](docs/images/signed-update.png)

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
