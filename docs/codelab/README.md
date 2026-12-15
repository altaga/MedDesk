> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Codelab: priority inheritance on QNX in 15 minutes

An urgent program needs an answer from a less important program, and the CPU is busy with work that sits
between them. Does the answer arrive in microseconds or in seconds? On QNX it depends on **how you ask**.
In this codelab you will measure it yourself on a Raspberry Pi 5, with three small C programs and one script.

![Slowest call in each run: about 8 µs over QNX messages, about 13 s over a Unix socket](../images/codelab/results.png)

**By the end you will know how to:**

- reproduce priority inversion on demand;
- use `MsgSend()`, `MsgReceive()` and `MsgReply()`, and explain why the kernel can lend a priority through them;
- measure the worst case, not the average;
- tell when a server must **not** inherit priorities, and turn inheritance off with `_NTO_CHF_FIXED_PRIORITY`.

| | |
| --- | --- |
| Time | 15 minutes once QNX is running on the board; step 0 covers getting it there |
| Level | you can compile C and use a shell over SSH |
| Board | Raspberry Pi 5 with 8 GB of RAM (any QNX 8.0 target works) |
| On the board | QNX 8.0 Quick Start image; we used the one dated 2026-09-02 |

**Contents:** [0. Get QNX on the board](#step-0-get-qnx-80-running-on-the-raspberry-pi-5) ·
[1. The cast](#step-1-meet-the-cast-2-minutes) · [2. The two doors](#step-2-read-the-two-doors-3-minutes) ·
[3. Build](#step-3-get-the-code-and-build-it-3-minutes) · [4. Idle check](#step-4-check-both-doors-with-no-load-1-minute) ·
[5. Experiment](#step-5-run-the-experiment-2-minutes-mostly-waiting) · [6. Results](#step-6-read-the-results-2-minutes) ·
[7. Exercises](#step-7-exercises-5-minutes) · [Surprises](#two-surprises-we-hit-building-meddesk) · [Limits](#limits)

---

## Step 0. Get QNX 8.0 running on the Raspberry Pi 5

Skip this step if you can already open an SSH session to a QNX 8.0 target.

**You need:** a Raspberry Pi 5 (8 GB), a microSD card of 32 GB or more from a well-known brand, the official
5 V / 5 A USB-C power supply, and a Windows or Linux computer on the same network.

1. **Get a license.** Create a free myQNX account at [qnx.com](https://www.qnx.com/) and activate the free
   non-commercial QNX SDP 8.0 license.
2. **Install the SDK.** Install the QNX Software Center, then a QNX SDP 8.0 installation. In the wizard, check
   the target architecture `aarch64le` (the Pi 5 is ARMv8) and turn on **Allow experimental packages**. Without
   either one, the Raspberry Pi 5 image never shows up in the list, and you get no error.
3. **Add the board image.** In the Software Center: **Install New Packages → Reference Images → Quick Start
   Target Image for RPi5** (about 2.2 GB). It lands in your SDK folder, under `images/rpi5/`. Unpack it there:

   ```sh
   cd <your SDK folder>/images/rpi5
   sh unpack_rpi5_image.sh
   ```

   The `.img` file appears in `images/rpi5/rpi5/`.
4. **Flash the card.** Open [Raspberry Pi Imager](https://www.raspberrypi.com/software/), choose **Use custom**,
   select the `.img`, choose your card, and answer **No** to *Use OS customisation?*
5. **Set up Wi-Fi before you eject the card.** Skip this if you use an Ethernet cable. Open the card's boot
   partition and edit `wpa_supplicant.conf` (create it if it is missing):

   ```text
   network={
       ssid="<your network>"
       key_mgmt=WPA-PSK
       psk="<your password>"
   }
   ```

6. **Boot and connect.** Put the card in the Pi, power it on, wait about half a minute, then from your computer:

   ```sh
   ssh qnxuser@qnxpi.local                      # Linux and macOS
   ssh -m hmac-sha2-256 qnxuser@qnxpi.local     # Windows
   ```

   The user name and password are both `qnxuser`. If `qnxpi.local` does not resolve, use the board's IP
   address: your router lists it, or run `ifconfig bcm0` on the board's own screen.

> **Checkpoint.** You have a prompt on the board. `uname -a` shows `QNX ... RaspberryPi5 aarch64le`, and
> `gcc --version` and `git --version` answer. The Quick Start image ships both, along with `sudo`.

The official guide for this step is
[QNX Everywhere: Quick Start Target Image](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/intro.html).

<details><summary>If the connection fails</summary>

- **`Corrupted MAC on input`:** add `-m hmac-sha2-256` (Windows) or `-o MACs=hmac-sha2-256`, or put
  `MACs hmac-sha2-256` in that host's entry in `~/.ssh/config`.
- **The board boots but has no network:** run `ifconfig` on the board. If `bcm0` has no `inet` address, check
  `wpa_supplicant.conf` on the boot partition: the SSID, the password and the quotes.
- **You changed `wpa_supplicant.conf` and nothing happened:** the copy on the boot partition is used only when
  it is newer than the copy already on the system.
- **Two boards on the same network:** they can end up with the same Wi-Fi MAC address. Give each board its own
  `macaddr=` in `/etc/wifi/firmware/brcmfmac43455-sdio.raspberrypi,5-model-b.txt`.
</details>

---

## Step 1. Meet the cast (2 minutes)

![The cast by priority: run.sh 40, client 30, io-sock about 21, load 20, server 10, SSH shell 10](../images/codelab/cast.png)

| Program | Priority | Role |
| --- | --- | --- |
| [`codelab_client`](client.c) | **30** | the urgent one: calls the server every millisecond and records the slowest call |
| [`codelab_load`](load.c) | **20** | the busy work: two threads per CPU that only compute, for 15 seconds |
| [`codelab_server`](server.c) | **10** | the helper: answers a one-byte request |

On QNX the higher number runs first. A thread runs only when nothing with a higher priority is ready on that
CPU. While the load runs, every CPU has a priority 20 thread ready, so no priority 10 thread can run.

That creates the trap. The client (30) is more important than the load (20), but it needs an answer from the
server (10), and the server cannot run. The urgent work ends up waiting for the least important work. This is
**priority inversion**.

> **Checkpoint.** Before you go on, guess: how long will the client's slowest call take through each door?
> Write your guesses down.

## Step 2. Read the two doors (3 minutes)

The server answers the same request in two ways. This picture is the whole idea of the codelab:

![Message door: the server runs at the client's priority. Socket door: the server stays at 10 and waits for the load](../images/codelab/doors.png)

**The message door.** The server registers a name and waits for messages ([server.c](server.c)):

```c
name_attach_t *attach = name_attach(dpp, "codelab_server", 0);
for (;;) {
    int rcvid = MsgReceive(attach->chid, &in, sizeof in, NULL);   /* blocks until a client sends */
    ...
    MsgReply(rcvid, EOK, NULL, 0);                                /* unblocks that client */
}
```

The client finds the server by name and sends to it ([client.c](client.c)):

```c
int fd = name_open("codelab_server", 0);
MsgSend(fd, &request, sizeof request, NULL, 0);   /* blocks until the server replies */
```

`MsgSend` is synchronous: the client stays blocked until the server calls `MsgReply`. So the kernel knows
exactly which thread the client is waiting for.

**The socket door.** The same server also listens on a Unix domain socket at `/tmp/codelab.sock` and echoes one
byte. The client calls `write()`, then `read()`. To the kernel this is just a byte in a buffer. Nothing tells
it which thread has to run next.

**The measurement.** The client times every call with a monotonic clock and keeps the slowest one:

```c
double before = now_ms();
MsgSend(...);                      /* or write() + read() */
double took = now_ms() - before;
if (took > worst) worst = took;
```

## Step 3. Get the code and build it (3 minutes)

On the board, in your SSH session:

```sh
git clone https://github.com/altaga/MedDesk.git
cd MedDesk/docs/codelab
gcc -Wall -Wextra -O2 -o codelab_server server.c -lsocket
gcc -Wall -Wextra -O2 -o codelab_client client.c -lsocket
gcc -Wall -Wextra -O2 -o codelab_load   load.c
ls codelab_*
```

![Terminal: the three gcc commands print nothing, and ls lists codelab_client, codelab_load and codelab_server](../images/codelab/term-build.png)

> **Checkpoint.** `ls` lists the three programs, and the compiler printed no warnings. You need `-lsocket`
> because QNX keeps the socket functions in their own library.

<details><summary>No compiler or no git on your board?</summary>

Cross-compile on your computer with the SDK, then copy the programs over:

```sh
source <your SDK folder>/qnxsdp-env.sh
ntoaarch64-gcc -Wall -Wextra -O2 -o codelab_server server.c -lsocket
ntoaarch64-gcc -Wall -Wextra -O2 -o codelab_client client.c -lsocket
ntoaarch64-gcc -Wall -Wextra -O2 -o codelab_load   load.c
scp codelab_* run.sh qnxuser@qnxpi.local:     # add -o MACs=hmac-sha2-256 on Windows
```
</details>

## Step 4. Check both doors with no load (1 minute)

Start the server in the background, then call it for 2 seconds through each door:

```sh
./codelab_server &
./codelab_client msg 0 2         # door, seconds to wait before measuring, seconds to measure
./codelab_client socket 0 2
slay codelab_server
```

![Terminal: msg calls=1001 worst=0.009 ms; socket calls=1001 worst=0.054 ms](../images/codelab/term-idle.png)

> **Checkpoint.** Both doors answered all 1001 calls, and the slowest call was well under a millisecond.
> Without competition, the way you ask hardly matters.

## Step 5. Run the experiment (2 minutes, mostly waiting)

```sh
sudo on -p 40 sh run.sh
```

`on -p 40` starts the script at priority 40. It needs to be above the load to start and stop programs while
the load runs. [`run.sh`](run.sh) runs this sequence twice, once per door:

![Timeline: server from 0 s, client connects at 1 s and measures from 3 to 11 s, load from 2 to 17 s](../images/codelab/timeline.png)

> ⏳ **Your SSH session will freeze for about 15 seconds, twice.** The shell behind your session runs at
> priority 10, below the load. The experiment is working; nothing has crashed. The load always ends by itself,
> and your session comes back. The whole script takes about 40 seconds.

## Step 6. Read the results (2 minutes)

![Terminal: msg calls=4001 worst=0.008 ms; socket calls=1 worst=13433.677 ms](../images/codelab/term-run.png)

Read it line by line:

- **`msg calls=4001 worst=0.008 ms`:** through the message door, the client made all 4001 calls while the load
  was running, and the slowest took 8 microseconds. This line prints **before** the load finishes.
- **`socket calls=1 worst=13433.677 ms`:** through the socket door, the client's first call waited 13.4 seconds
  and was the only call it made. This line prints **after** the load finishes, because the answer could only
  come then.

Compare with your guesses from step 1. Our four runs on the Raspberry Pi 5:

| Run | Message: calls / slowest | Socket: calls / slowest |
| --- | --- | --- |
| 1 | 4001 / 0.009 ms | 1 / 13 332 ms |
| 2 | 4001 / 0.007 ms | 1 / 13 119 ms |
| 3 | 4001 / 0.009 ms | 1 / 13 897 ms |
| 4, following this tutorial | 4001 / 0.008 ms | 1 / 13 434 ms |

### Why

When a thread calls `MsgSend`, the kernel knows which server thread will receive the message. It runs that
thread **at the sender's priority** until the server receives its next message
([QNX documentation](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
So the server answered at priority 30, above the load, and dropped back to 10 afterwards. You did not configure
anything for that.

A `write()` to a socket names no thread. The kernel has nothing to lend the priority to, so the server stays at
10, below the load, and the urgent client waits behind work less important than itself.

## Step 7. Exercises (5 minutes)

### Exercise 1: give the server a higher priority

Open `run.sh` and change `on -p 10 ./codelab_server` to `on -p 25 ./codelab_server`. Predict what will happen
over each door, then run `sudo on -p 40 sh run.sh` again.

<details><summary>What we got</summary>

```text
msg    calls=4001 worst=0.008 ms
socket calls=4001 worst=0.247 ms
```

The socket works now, because the server already sits above the load. But this only holds while you can promise
two things: every future client is less urgent than 25, and no load ever runs above 25. Message passing gives the
same result with no such promise. Put the line back to `10` when you are done.
</details>

### Exercise 2: turn inheritance off

Run the experiment with a server whose channel never inherits a priority:

```sh
sudo on -p 40 sh run.sh fixed
```

With `fixed`, the server creates its channel with `_NTO_CHF_FIXED_PRIORITY` and attaches its name to it:

```c
int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | _NTO_CHF_COID_DISCONNECT);
dpp = dispatch_create_channel(chid, 0);
name_attach_t *attach = name_attach(dpp, "codelab_server", 0);
```

Predict what happens over the message door before you look.

<details><summary>What we got</summary>

![Terminal: with the fixed channel, msg calls=1 worst=13648.729 ms and socket calls=1 worst=13543.455 ms](../images/codelab/term-fixed.png)

Without inheritance, the message door starves just like the socket. Inheritance was the whole difference. So why
would anyone turn it off? The first surprise below answers that.
</details>

## Two surprises we hit building MedDesk

- **Inheritance also lowers priorities.** A server that receives from a *lower* priority client takes on that
  lower priority too, and keeps it until its next receive. Our supervisor runs at 40 and watches every service
  through heartbeats. It dropped to the gateway's priority (22) every time the gateway asked it for status for
  the dashboard. Under load it then fell behind and killed healthy services as hung. A fixed-priority channel,
  exactly as in exercise 2, fixed it. Use one for any server that must keep its own priority whoever calls it.
  Here is [how our bus does it](../../services/bus.c).
- **Inheritance only covers the path you used.** The network stack (`io-sock`) is a process with its own
  priority, about 21. A load above it stops network input, whatever priorities your own services have. That is
  why your SSH session froze in step 5.

## Clean up

`run.sh` stops the server and deletes the socket by itself. If you stopped it half way:

```sh
slay codelab_server
rm -f /tmp/codelab.sock
```

## Limits

This codelab shows one mechanism. It does not show that QNX is faster. In the same comparison, Linux was faster
than QNX on idle Unix sockets and pipes. Linux can also avoid this inversion if you design for it: set the
server's priority correctly, or use priority-inheritance mutexes. With QNX messages you get it without designing
for it. Our [QNX vs Linux report](../qnx-linux.md) has the measurements.
