# MedDesk: Kill One Medical Sensor, the Others Keep Reading

*A QNX 8.0 bedside gateway on a Raspberry Pi 5. An ECG, a pulse oximeter and a wearable, each with its own process, and a button to kill any of them.*

![MedDesk QNX: the Raspberry Pi 5 in its printed case](images/cover.jpg)

> **Disclaimer:** This is a hackathon prototype for demonstration only. It is not a medical device, it has not been
> reviewed by any regulator or validated clinically, and it must not be used on patients or for clinical decisions.

**Are you a judge?** These are the short paths: [the QNX message library](../services/bus.c),
[the supervisor](../services/supervisor.c), [how to build and run it on QNX 8.0](build.md),
[every measurement](benchmarks.md) and [QNX against Linux on the same board](qnx-linux.md).

## Introduction:

Welcome! This is our project for the QNX Global Hackathon 2026, in the Robotics & Medical category.

In intensive care, a nurse makes between **633 and 689 manual chart entries in a single 12-hour shift**. Only 5 to 20 %
of all entries arrive from a device by themselves [1]. Somebody reads a number on one machine and types it into another,
all night long.

So the obvious idea is one small box that reads every instrument. We like that idea, and we built it. But we also think
it hides a trap, and most of this project is about the trap.

![A person wearing the sensors, with the live dashboard behind](images/live.webp)

*Real sensors on one person, and everything live on the wall.*

## First problem: one box, one failure

Connect three instruments to three machines and a broken one is one broken machine. Connect them to one program and they
start sharing their bad days. The pulse oximeter stops answering, the program waits for it, and while it waits nobody
reads the ECG.

The box that was meant to help is now the thing that fails.

## Second problem: the old number

This one is worse, because nobody sees it. A program hangs and the last value stays on the screen. It says 97 %. It is
green. It looks perfectly healthy. It is also two minutes old.

## Solution:

MedDesk is a bedside gateway built around one objective: **ONE FAILURE MUST STAY ONE FAILURE.**

![The four pieces: gateway, ECG, pulse oximeter and wearable](images/the-set.jpg)

*The whole family: one gateway and three instruments.*

We turned that sentence into three rules, and everything below exists because of one of them:

1. **Every instrument gets its own process.** They share no memory and no waiting.
2. **Somebody is always watching.** A supervisor replaces whatever dies, and whatever only pretends to be alive.
3. **An old number is not a number.** If the data stops, the screen goes empty.

Anyone can write three rules, so we also put a **Kill** button next to each instrument. You will see it in action below.

## Things used in this project:

**Hardware**

- Raspberry Pi 5, 8 GB, with its power supply, fan and microSD × 1
- TTGO LoRa32 V1, an ESP32 with a small OLED screen × 2
- MikroE ECG 3 Click, with the Maxim MAX30003 × 1
- MAX30100 pulse oximeter module × 1
- M5Stack Core2 for AWS × 1
- Dry electrodes × 3: polished copper, conductive silver paint, snap stud and elastic band
- 3D-printed cases and finger clip

**Software**

- QNX Software Development Platform 8.0, with all the services in C
- PlatformIO for the firmware of the three boards
- Edge Impulse for the movement model of the wearable
- React and TypeScript for the dashboard

## Connection diagram:

Two instruments arrive by USB. The third one has no cable at all.

![Both TTGO boards by USB and the M5Stack by Wi-Fi to the Raspberry Pi 5](images/connection.png)

Notice what is missing: no sensor is wired to the Raspberry Pi. Each one has its own ESP32 that does the delicate signal
work and sends finished values. If a chip gets stuck, it is stuck in its own box.

## The ECG:

This is the demanding one. It sends 128 samples per second of a signal of about one millivolt, and the human body is a
wonderful antenna.

![The ECG box open, with every part labelled](images/ecg-parts.jpg)

*Everything in the ECG box.*

The chip is a MAX30003 on a MikroE Click board. The TTGO stands in front of it, reads it, draws the trace on its own
screen and passes the samples on.

![Close-up of the ECG 3 Click with the MAX30003, the electrode jack and the 3.3 V jumper](images/ecg-boards.jpg)

Look at the small *PWR SEL* jumper: it is set to 3.3 V, because the pins of the ESP32 do not survive 5 V. Both boards share
one piece of perfboard, since an ECG signal does not enjoy loose jumper wires. This is the wiring:

![ECG wiring, wire by wire](images/wiring-ecg.png)

It is plain SPI plus one interrupt wire, which lets the chip raise its hand when it has new samples.

### Dry electrodes:

The usual ECG electrode is a disposable sticker with gel. One of them for a few minutes is no problem. A patient who has
to wear several every day, or move and do things with them on, has a different experience: stickers that pull on the skin
each time they come off, and have to be replaced again and again. It becomes very uncomfortable. **Dry electrodes were
developed for that patient**: no gel, no adhesive, and the same electrode goes back on the next day.

We had already fallen for them in an earlier project,
[a wearable that looks for cardiac abnormalities](https://www.hackster.io/Altaga/ai-detection-of-cardiac-abnormalities-2ead56),
and we went back to them.

![Front of the electrode: polished copper](images/electrode-front.jpg)

*This side touches the skin. Nothing to peel off, nothing to throw away.*

Ours have three parts, from the skin to the cable:

1. **A polished copper plate**, the side that touches the skin.
2. **Conductive silver paint** on the back of the plate, which makes the electrical contact with the connector.
3. **A snap stud**, the same kind a disposable electrode has, so the normal ECG cable clips on.

![Back of the electrode: silver paint and the snap stud](images/electrode-back.jpg)

*The side nobody sees does the electrical work.*

An elastic band holds the plate against the skin, so putting one on is like putting on a wristband. The price is a worse contact
than gel gives, and more noise when the person moves. That price is paid in software.

### Cleaning the signal:

The chip already removes the slow drift and the fast noise. What survives is the 60 Hz of the mains, so the ESP32 runs a
narrow notch filter over every sample:

```cpp
constexpr float MAINS_HZ = 60.0f;        // set 50 where the grid is 50 Hz
constexpr float NOTCH_WIDTH_HZ = 4.0f;

const float y = b0 * x + b1 * notchIn[0] + b0 * notchIn[1]
              - b1 * notchOut[0] - a2 * notchOut[1];
```

After that, each sample leaves the box as one line that a human can read in any serial monitor:

```
>ecg_mV:0.4127
```

### The table had a pulse:

The MAX30003 can tell whether its electrodes are touching skin. With our dry copper, it told us exactly the opposite. It
said *off* while we were wearing them and *on* while they were lying on the table. It even found the table a heart rate,
between 32 and 52 beats per minute.

A table with a pulse is funny for about a minute. Then you remember what the project is about.

So we stopped asking the chip. The board now looks at the last five seconds of signal and decides by itself whether that
is an ECG at all:

![The signal path and the three checks](images/ecg-signal.png)

The three questions fit in very little code, and the same C file runs on the board and in our automatic tests:

```c
if (peak < ECG_CHECK_MIN_MV || quiet > ECG_CHECK_QUIET_RATIO * peak) return 0;
...
if (interval[intervals - 1] - interval[0] > ECG_CHECK_SPREAD * median) return 0;
```

The limits come from one person, and a very irregular heart would be shown as unreadable. That makes it a signal check,
not a diagnosis.

### First heartbeat:

We press reset and the box starts again. Look at the number, not at the trace:

![The ECG board starting: beats first, heart rate later](images/ecg-board.webp)

The beats are there within seconds, marked as *bad signal*, and the heart rate is still two dashes. The board is drawing what it sees and
refusing to say what it does not know yet.

The number is the last thing to arrive, about nine seconds after the reset. That is on purpose.

## The pulse oximeter:

The second instrument is a small light show. It shines red and infrared light into a finger and measures how much comes
back.

![The pulse oximeter with every part labelled](images/spo2-parts.jpg)

The MAX30100 is a bare module, and a bare module next to a moving finger measures mostly the moving. Pressure and room
light matter as much as the code, so the sensor got its own printed clip:

![The printed finger clip with the red light of the MAX30100 on](images/finger-clip.jpg)

*The MAX30100 at work inside its clip.*

Only four wires leave the clip, and they go straight to the second TTGO:

![SpO2 wiring, wire by wire](images/wiring-spo2.png)

### From light to a percentage:

![The clip with the sensor off](images/finger-clip-off.jpg)

![The same clip with the red LED on](images/finger-clip-on.jpg)

*Off and on. The infrared light is there too, but our eyes miss it.*

Blood that carries oxygen absorbs less red light and a little more infrared. Each heartbeat pushes new blood into the finger, so both lights
pulse, and comparing the two pulses gives the percentage.

![Red and infrared pulses, their ratio and the formula](images/spo2-light.png)

In the firmware it is two lines:

```cpp
float r = (acRed / dcRed) / (acIr / dcIr);
float s = 110.0f - 25.0f * r;
```

Those two constants are a general approximation. A real oximeter is calibrated against blood samples and ours is not, so
read its percentage as an estimate.

### Waiting for the truth:

The first seconds of an oximeter are a lie. The signal is still settling, and once, with no finger in the clip, we got
a very confident 84.9 %.

![The SpO2 board starting with a finger in the clip](images/spo2-board.webp)

That is why the first readings are held back. In this clip the number takes about twelve seconds
to come back after a reset, starts at 90 and settles around 92 %.

The curve explains the number. While it slides downhill, do not believe it. When it becomes a saw, you can.

This is also why the box sends the curve to the gateway, 50 points per second, and not only the percentage. A number
cannot tell you that the clip is badly placed. A curve can, at a glance.

## The wearable:

The third instrument lives on the arm and does everything by itself: it measures, it thinks and it has its own battery.

![The wearable connected: OK, sending to MedDesk](images/wearable-screen.jpg)

Inside the M5Stack Core2 there is an accelerometer and a gyroscope. Every two seconds an Edge Impulse model looks at both
and votes between four movements: rest, bicep curl, elbow flexion and lateral raise. The model runs on the device, so
the Raspberry Pi only receives the result.

It came from our earlier rehabilitation project, and it taught us a lesson on the way in. The old code fed it
acceleration in m/s². The model had been trained in g. So it was receiving numbers almost ten times larger than anything it
had ever seen, and it kept answering without complaining. We have not measured its accuracy here, so treat it as a demonstration.

### Our favourite screen:

![The wearable without a link, with the parts of its screen labelled](images/wearable-parts.jpg)

*NO LINK: MedDesk not answering.*

When this photo was taken, the gateway was not answering. The sensor works, the model works, and yet the most important
words on that screen are that nobody is listening.

## Inside the Raspberry Pi:

![The gateway case with its parts labelled](images/raspberry-parts.jpg)

There is no big MedDesk program inside this case. There are six small ones, and a supervisor that starts them:

![Processes and priorities inside the Raspberry Pi](images/architecture.png)

Each adapter reads one instrument, checks the values and stamps the time. The recorder keeps the latest state of
everything. The gateway feeds the web page. The numbers in the corners are priorities, and their order is the design: a
browser that asks for too much can slow down the page, but it cannot slow down the ECG.

All of that is one short text file. This is the real one:

```
recorder  25 meddesk-recorder ...
usbserial 30 /system/bin/devc-serusb -o nodaemon
ecg       30 meddesk-adapter-ecg   --serial auto --stale-ms 1500
spo2      30 meddesk-adapter-spo2  --serial auto --stale-ms 2500
accel     30 meddesk-adapter-accel --port 1883   --stale-ms 1000
gateway   22 meddesk-gateway --port 8080 ...
```

Look at the second line. On QNX the USB driver is not part of the kernel. It is a program like any other, so our
supervisor starts it, watches it and can bring it back. `--stale-ms` is our third rule, written as a number: after 1.5
seconds without data, an ECG value stops being a value.

### No news from the bus:

Processes talk only through QNX native messages, and every message has a deadline. If the other side does not answer in
250 ms, the kernel wakes the sender up and life goes on:

```c
TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &unblock, &ns, NULL);
return MsgSend(coid, msg, n, NULL, 0) == -1 ? -1 : 0;
```

Nobody in MedDesk is allowed to wait for ever. Everything that touches the kernel's messaging lives in
[one file of about 200 lines](../services/bus.c), so you can read it in one sitting.

## Why QNX?

We did not want to write "because it is real time" and move on. So we took one Raspberry Pi 5, ran the same C program on
QNX 8.0 and on Raspberry Pi OS, ten times per scenario, and wrote down our predictions before looking.

The main question was simple. Somebody urgent needs an answer from somebody unimportant, and the processor is completely
busy. How long does the urgent one wait?

![2.3 microseconds with a QNX message, about 14.5 seconds with a socket, queue or pipe](images/priority-inheritance.png)

With a QNX message, **2.3 µs**. The kernel knows who is waiting for whom and lends the caller's urgency to the one that
has to answer. With a socket, a queue or a pipe, on either system, the request sat there until the load ended, **14.5
seconds** later.

### Where Linux won:

We also restarted a dead adapter over and over on both systems:

![Adapter restart on QNX and Linux, typical and worst case](images/restart-linux-qnx.png)

Linux is about three times faster on a normal day, and it also won with idle sockets and pipes. What we were looking for
was the bad day. Under load, the worst restart on QNX took 3.4 ms. The worst one on Linux took 854.

So, is QNX the only way to build this? No. A careful design on Linux can avoid those 14.5 seconds. On QNX it comes with the
message, and for a box that has to behave on its worst day we prefer not to depend on being careful. [Both sides are in
the report](qnx-linux.md).

### The inheritance that bit us:

Then the feature we had just fallen in love with attacked us.

Borrowed priority works in both directions. Each time the web page asked the supervisor for its status, the most
important process in the box dropped to the priority of a web page. With the processor busy it fell behind, decided that
everybody else was late, and started killing healthy services. Our guardian had become the failure.

![Supervisor priority before and after the fixed priority flag](images/fixed-priority.png)

It cost about 60 seconds of recording in that test. The fix is one flag that tells the kernel that this process listens
to everyone and lowers itself for nobody:

```c
ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | ...);
```

One word in the code, and no false kills since in our tests.

## The dashboard:

Everything ends on one screen. Instruments on the left, the processes that keep them alive on the right.

![The dashboard with the three instruments live](images/dashboard.png)

It is made to be read from the other side of the room, so each instrument is one colour, one curve and one big number. The
ECG comes first, with its one-millivolt bar for scale:

![ECG panel with its trace and heart rate](images/dashboard-ecg.png)

Under the trace it says *not a calibrated ECG*, on the same panel, so the warning travels with every screenshot. The
oximeter follows the same layout with the pulse curve:

![SpO2 panel with the pulse curve and 92 %](images/dashboard-spo2.png)

### Two sensors, one heart:

While writing this story we noticed something in that capture. One sensor listens to electricity on the skin. The other
looks at light in a finger. They use different chips, boards, cables and processes. But there is only one heart, so we measured
the distance between beats on both curves:

![Beats marked on both curves: 86 per minute on each](images/two-sensors-one-heart.png)

*86 and 86. The dashboard says 86 too.*

Both even speed up together. Seven intervals are not a validation, but two independent instruments agreeing on the same
heart is the best sight this project has given us.

### Say it in words:

"No data" is a terrible message. It does not tell you whether to move a cable, a finger or a chair. So each instrument
explains itself:

![The states of an instrument and what to do in each one](images/instrument-states.png)

The words are the same on the dashboard and on the little screens of the boards. They always talk about the equipment
and never about the person's health.

### How it started:

This was the dashboard on 3 December, when the boards were not connected yet and the data came from simulators:

![First version of the dashboard, with simulated instruments and the ECG down](images/dashboard-first-version.png)

*First version, simulated instruments. The ECG is down, and the rest of the page does not care.*

It is not pretty, and it is still the picture that explains the project best. One panel is empty, two are working, and the line on top
says exactly that. The blood pressure panel is gone today because we never had a real instrument behind it.

## Kill it:

Now the fun part. These buttons are real. There is no animation behind them: the supervisor sends a signal and the
operating system ends the process.

![Process list with Kill and Freeze buttons](images/dashboard-processes.png)

There are two buttons because there are two ways to die:

![Kill is reported by the kernel, freeze is found by the missing heartbeat](images/kill-freeze.png)

*Kill* is honest. The process is gone and the kernel tells us immediately. *Freeze* is the nasty one, the second problem
from the beginning of this story: the process is still in the list, looking perfectly fine, doing nothing. It is the missing
heartbeat that gives it away.

Here are three real kills, as the supervisor wrote them:

![Supervisor log after killing the ECG adapter, the SpO2 adapter and the USB driver](images/supervisor-log.png)

Take the first two. One millisecond between the death and the replacement, and 59 ms until the adapter says it is ready. We could stop here and write
"recovers in one millisecond" on the cover. But a process that is back is not a number on the screen, so we measured the
whole way:

![Timeline from the kill to the readings on screen](images/recovery.png)

The readings return in **2.4 to 2.9 seconds**, because the USB port has to open and the board has to speak again. In
between, when the last sample is 1.5 seconds old, the heart rate disappears. An empty space is honest. An old 86 is not.

### The number that disappears:

This is the third rule, caught on camera. The oximeter has gone to standby. At first its last number is still recent enough:

![SpO2 panel in standby, still showing 96](images/number-old.png)

Three seconds later it has passed its limit, and it is gone:

![SpO2 panel in standby with a dash instead of the number](images/number-gone.png)

### Two instruments, one driver:

The third kill in that log is the mean one. Both wired instruments talk through the same USB driver, so we killed the
driver:

![The USB driver was just killed: ECG and SpO2 say No device, motion is still OK, and the log shows every restart](images/driver-killed.png)

Both go dark and say *No device*. The 86 and the 96 are the last numbers, still within their limits, and seconds later
they were gone too. The wearable comes by Wi-Fi and does not even notice. On QNX the driver is one more
process, so it was running again after 0.433 ms, and nobody had to restart the Raspberry Pi.

## Results:

After the adapters we got greedy and killed things that are not supposed to be killed.

| We killed... | What happened |
| --- | --- |
| An adapter, 300 times, with and without load * | Ready again in 1.8 ms at worst |
| The USB driver | Both wired instruments read again in 3.2 to 3.5 s |
| The whole network stack, once | Back in 18 s. ECG and oximeter did not notice |
| The internet, for 30 minutes * | 449,999 of 449,999 ECG samples recorded |

The network row is the one that feels like magic. Wi-Fi, addresses, everything, dead with one command and back without a
reboot, while the two wired instruments kept being read.

The rows with an asterisk used simulated instruments, before the boards were connected. With the real boards we have only
a few repetitions, and there an adapter needs about 59 ms to be ready instead of less than 2.

## Watching from far away:

The gateway has no server open to the internet, and we still wanted to show it from anywhere. The answer is an introduction
service: a small website checks your access key, introduces your browser to the Raspberry Pi, and leaves.

![The web service introduces the browser and the gateway, the readings travel directly](images/web-path.png)

From then on the readings travel straight from the Raspberry Pi to the browser, encrypted, and are stored nowhere on the
way. If the internet goes down, the only one who loses anything is the person watching from far away.

The WebRTC library we chose did not know QNX, so we ported it. In the process we discovered that on QNX it was falling
back to a weak random generator for its credentials. The [patch is in the repository](../scripts/README.md#webrtc-data-channels-on-qnx).

## Updating the boards:

Nobody wants to open a case for every new firmware. The gateway can deliver it, but the board
has the last word:

![Signed update: the board checks the signature and keeps the old version if the new one does not report](images/signed-update.png)

First the signature. Then a trial: if the new version cannot deliver readings, the board goes back to the previous one by
itself. We got to like the idea that even an update has to earn its place.

## Who this is for:

MedDesk is aimed at the people who build the box between bedside instruments and the hospital's systems. Their problem is
not reading one sensor. It is reading many, from different makers, without letting the worst one decide the quality of
all the others.

In this design a new instrument is a new adapter. It does not touch the program that reads the others, and if it
misbehaves, it misbehaves alone. A recording can also be exported to HL7 FHIR, the format that health systems exchange.
That export is experimental and has only been tried with simulated data.

## The final product:

![The Raspberry Pi 5 in its MedDesk QNX case](images/raspberry-case.jpg)

A gateway that fits in a hand, two instrument boxes and a wearable. Nothing here needs the cloud to keep reading.

![From the first services on 2 December to this story on the 13th](images/diary.png)

## Commentary and future rollout:

This is a prototype, and we would rather tell you ourselves where it ends:

- **The oximeter is an estimate.** It needs calibration against a reference.
- **The ECG has been worn by one person** and has not been compared with a clinical one.
- **One Raspberry Pi is still one Raspberry Pi.** If it loses power, everything stops.

What comes next, in order: repeat every measurement with the real boards, calibrate the oximeter, and connect the first
commercial instrument.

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
