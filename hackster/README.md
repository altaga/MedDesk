# MedDesk: Kill One Medical Sensor, the Others Keep Reading

*A QNX 8.0 bedside gateway on a Raspberry Pi 5 that gives an ECG, a pulse oximeter and a wearable their own process, so one failure stays one failure.*

![MedDesk QNX: the Raspberry Pi 5 in its printed case](../docs/images/cover.jpg)

## Things used in this project:

**Hardware components**

- Raspberry Pi 5, 8 GB, with power supply, fan and microSD × 1
- TTGO LoRa32 V1 (ESP32 with OLED) × 2
- MikroE ECG 3 Click (Maxim MAX30003) × 1
- MAX30100 pulse oximeter module × 1
- M5Stack Core2 for AWS × 1
- Dry copper electrodes on elastic bands × 3

**Software**

- QNX Software Development Platform 8.0
- PlatformIO
- Edge Impulse
- React and TypeScript

**Fabrication**

- 3D printer, for the cases and the finger clip

# Story

> **Disclaimer:** This is a hackathon prototype for demonstration only. It is not a medical device, it has not been
> reviewed by any regulator or validated clinically, and it must not be used on patients or for clinical decisions.

## Introduction:

Welcome! This is our project for the QNX Global Hackathon 2026, in the Robotics & Medical category.

In intensive care, a nurse makes between **633 and 689 manual chart entries in a single 12-hour shift**. Only 5 to 20 %
of all entries arrive from a device by themselves [1]. So the obvious idea is to connect every instrument to one box.

We like that idea. We also think it hides a trap, and this project is about the trap.

## First problem: one box, one failure

If one program reads all the instruments, they share their bad days. A loose cable on the pulse oximeter hangs the
program, and the ECG goes with it. The box that was meant to help is now the thing that fails.

## Second problem: the old number

This one is worse because nobody sees it. A program hangs, and the last value stays on the screen. It says 97 %. It
looks fine. It is also two minutes old.

## Solution:

MedDesk is a small bedside gateway built around one objective: **ONE FAILURE MUST STAY ONE FAILURE.**

![A person wearing the sensors, with the live dashboard behind](../docs/images/live.webp)

*Real sensors, one person, live dashboard.*

Each instrument has its own process on QNX. A supervisor watches them all and replaces the one that dies. If a value is
too old, the screen stops showing it. And because anyone can claim that, we put a **Kill** button next to each adapter.

The numbers you see are real and uncalibrated. In that ten-second clip SpO₂ moves between 88 and 99 %, which says more
about our oximeter than about the person wearing it.

## Connection diagram:

Two instruments connect by USB. The third has no cable at all.

![Both TTGO boards by USB and the M5Stack by Wi-Fi to the Raspberry Pi 5](../docs/diagrams/connection.png)

Every board does its own signal work and sends finished values. The Raspberry Pi never talks to a sensor chip directly,
so a stuck chip stays the problem of its own board.

## The ECG:

The ECG is the demanding one: 128 samples every second, from a signal of about one millivolt.

![ECG 3 Click and TTGO in the open case, with the copper electrodes](../docs/images/ecg-device.jpg)

*The MAX30003 board, the TTGO and three dry copper electrodes.*

Dry copper on an elastic band needs no gel and no stickers. It is also harder on the electronics, as we were about to
learn.

![ECG wiring, wire by wire](../docs/diagrams/wiring-ecg.png)

The chip speaks SPI, and the board removes the 60 Hz hum that the mains leaves in any long cable. After that each
sample leaves as one line of plain text:

```
>ecg_mV:0.4127
```

### The chip was wrong:

The MAX30003 can tell whether its electrodes are touching skin. With our dry copper, it told us the opposite. It said
*off* while they were worn and *on* while they lay on the table, and it found a heart rate of 32 to 52 bpm in pure
noise. A table with a pulse is funny for about a minute.

So the board no longer asks the chip. It looks at the last five seconds of signal and decides by itself whether that is
a readable ECG.

![The ECG board starting: beats first, heart rate later](../docs/images/ecg-board.gif)

*The trace is already there, but the heart rate stays as dashes until the board trusts it.*

## The pulse oximeter:

The second board shines red and infrared light through a finger and compares how much of each comes back.

![Printed finger clip and closed case](../docs/images/spo2-device.jpg)

The MAX30100 lives inside a printed clip that holds the finger against it. Only four wires leave it.

![SpO2 wiring, wire by wire](../docs/diagrams/wiring-spo2.png)

The board also sends the pulse curve, 50 points per second. A percentage alone cannot tell you whether the finger is
well placed. A curve can, at a glance.

![The SpO2 board starting with a finger in the clip](../docs/images/spo2-board.gif)

*From power-on: dashes, a first estimate near 85 %, then 97 to 98 %.*

That slow climb is how the prototype behaves today. The formula is a generic one and has not been compared with a
reference oximeter.

## The wearable:

The third instrument is an M5Stack Core2 on the arm. It sends motion over Wi-Fi and runs a small Edge Impulse model on
the device itself, which recognises four states: rest, bicep curl, elbow flexion and lateral raise.
We have not measured its accuracy here, so we treat it as a demonstration.

![The wearable saying NO LINK because the gateway is not answering](../docs/images/wearable-no-link.jpg)

*NO LINK: the gateway is not answering, and the wearable says so.*

This is our favourite state to show. The sensor still works, the model still runs, and yet the most important words on the
screen are that nobody is listening. Every MedDesk board follows the same rule.

## Inside the Raspberry Pi:

There is no big program inside this case. There are several small ones.

![Processes and priorities inside the Raspberry Pi](../docs/diagrams/architecture.png)

One adapter per instrument reads, checks and time-stamps. A recorder keeps the latest state of every stream. A gateway
feeds the web page. The supervisor sits above them all and is the only one allowed to start or kill.

The numbers in the corners are priorities, and their order is the design. A browser asking for too much can slow down
the page. It cannot slow down the ECG.

## Why QNX?

We did not want to say "because it is real time" and move on. So we ran the same C program on QNX 8.0 and on Raspberry
Pi OS, on the same board, ten times per scenario, and wrote our predictions down first.

The question was simple. An urgent program needs an answer from a low-priority one, and every core is busy. How long
does it wait?

![2.3 microseconds with a QNX message, about 14.5 seconds with a socket, queue or pipe](../docs/diagrams/priority-inheritance.png)

With a QNX message the answer takes **2.3 µs**. The kernel knows who is being waited for and lends it the caller's
urgency. With a socket, a queue or a pipe, on either system, the request sat there until the load ended, 14.5 seconds
later.

In fairness, Linux won other rounds. It was faster on idle sockets and pipes, it restarted a typical process about three
times faster, and it can avoid those 14.5 seconds if you design for it. On QNX it comes with the message. Both sides are
in the repository.

### The inheritance that bit us:

Priority inheritance also works downwards, and we found out the hard way. Each time the web page asked the supervisor
for its status, the supervisor dropped to the priority of the web page. Under load it fell behind and started killing
healthy services. About 60 seconds of recording were lost in that test.

The fix is one flag that tells the kernel this server never changes priority:

```c
ChannelCreate(_NTO_CHF_FIXED_PRIORITY | ...);
```

One line in the code, and no more false kills in our tests.

## The dashboard:

Everything ends on one screen: three instruments on the left, the processes behind them on the right.

![The dashboard with the three instruments live](../docs/images/dashboard.png)

Every instrument has a word for its state, because "no data" does not help the person standing in front of it. *No
cable* means plug in the electrodes. *Bad signal* means adjust them. *Standby* means everything works and nobody is
connected.

![ECG panel with its trace and heart rate](../docs/images/dashboard-ecg.png)

Even the small print is on duty here. Under the trace it says that this is not a calibrated ECG, so the warning travels
with the picture.

## Kill it:

Now the fun part. These buttons are real: the supervisor sends a signal to the process and the operating system ends it.

![Process list with Kill and Freeze buttons](../docs/images/dashboard-processes.png)

*Kill* is a crash. *Freeze* is nastier: the process is still there, but it does nothing. The supervisor notices because
its heartbeat stops for two seconds, kills it and starts another.

![Supervisor log after killing the ECG and SpO2 adapters](../docs/images/supervisor-log.png)

*Two real kills, as the supervisor wrote them.*

The log shows the replacement starting within a millisecond and reporting ready 59 ms later. (The 1.6 ms in the panel above is
a later restart, made while the USB driver itself was down.) But a process that is back
is not yet a number on the screen, so we measured the whole path.

![Timeline from the kill to the readings on screen](../docs/diagrams/recovery.png)

Readings return in **2.4 to 2.9 seconds**, while the port opens and the board answers. If the gap passes 1.5 seconds,
the ECG number disappears. An empty space is honest. An old 86 is not.

## Results:

We also killed things that are not supposed to be killed. On QNX the USB driver and the network stack are ordinary
processes, so they can fall and come back without a reboot.

| We killed... | What happened |
| --- | --- |
| An adapter, 300 times, idle and under load * | Back in 1.8 ms at worst |
| The USB driver | Both wired instruments read again in 3.2 to 3.5 s |
| The whole network stack, once | Back in 18 s. ECG and SpO₂ did not notice |
| The internet, for 30 minutes * | 449,999 of 449,999 ECG samples recorded |

The rows with an asterisk were measured with simulated instruments, before the real boards were connected. With the real
boards we have only a few repetitions, and the adapter takes those 59 ms to be ready instead of under 2.

## Security:

A box that can be broken from a web page needs a clear door.

- The local page is only reachable from the Raspberry Pi itself or through SSH.
- The remote page receives its data straight from the Raspberry Pi over an encrypted channel. Nothing is stored on the web.
- The three boards accept new firmware only if it is signed and newer than what they have.

To make the encrypted channel work we had to port a WebRTC library to QNX. On the way we found that it was using a weak
random generator for its credentials on QNX, and fixed it.

## The final product:

![The Raspberry Pi 5 in its MedDesk QNX case](../docs/images/raspberry-case.jpg)

A Raspberry Pi in a case that fits in a hand, two instrument boxes and a wearable. Nothing here needs the cloud to keep
reading.

## Commentary and future rollout:

This is a prototype and we would rather tell you where it ends:

- **SpO₂ is an estimate.** It needs calibration against a reference.
- **The ECG has been worn by one person** and has not been compared with a clinical one.
- **One Raspberry Pi is still one Raspberry Pi.** If it loses power, everything stops.

What comes next, in order: repeat every measurement with the real boards, calibrate the oximeter, and connect the first commercial instrument.

Instruments will keep failing. Cables come loose and programs hang, and no operating system changes that. What we can
choose is how much falls with them.

Thank you for reading, and please, press the Kill button.

## Code:

[github.com/altaga/MedDesk](https://github.com/altaga/MedDesk): the QNX services in C, the firmware of the three boards,
the dashboard, the benchmarks and the full QNX and Linux comparison.

## References:

1. Collins S. et al., *Quantifying and Visualizing Nursing Flowsheet Documentation Burden in Acute and Critical Care*,
   AMIA Annual Symposium Proceedings, 2018. [PMC6371331](https://pmc.ncbi.nlm.nih.gov/articles/PMC6371331/)
2. QNX 8.0, [Priority inheritance and messages](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)
