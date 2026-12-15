> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Codelab: priority inheritance on QNX in 15 minutes

An urgent program asks a less important program for an answer while the CPU is busy with something in
between. Does the answer arrive in microseconds or in seconds? On QNX it depends on **how** you ask.
In this codelab you will see that for yourself, with three small C programs and one shell script.

**What you will do**

1. Build a tiny server that answers the same request through two doors: a QNX native message channel
   and a Unix domain socket.
2. Check that both doors are fast when the system is idle.
3. Fill every CPU with work that is more important than the server, and call it again through each door.
4. Read the results, learn why they differ, and change one flag to make the difference disappear.

**What you will learn**

- What priority inversion is, and how to reproduce it on demand.
- How `MsgSend()`, `MsgReceive()` and `MsgReply()` work, and why the kernel can lend a priority through them.
- How to measure the worst case, not the average.
- When a server must **not** inherit priorities, and how `_NTO_CHF_FIXED_PRIORITY` prevents it.

| | |
| --- | --- |
| Time | about 15 minutes, 2 of them waiting for the experiment |
| Level | you can compile C and use a shell over SSH |
| Hardware | any QNX 8.0 target; we used a Raspberry Pi 5 (8 GB, 4 cores) |
| Software | QNX 8.0 with `gcc`, `git` and `sudo` on the target. The Raspberry Pi Quick Start image has all three |

---

## Step 1. Meet the three programs (2 minutes)

| Program | Priority | Role |
| --- | --- | --- |
| [`codelab_client`](client.c) | **30** | the urgent one: calls the server every millisecond and records the slowest call |
| [`codelab_load`](load.c) | **20** | the busy work: two threads per CPU that only compute, for 15 seconds |
| [`codelab_server`](server.c) | **10** | the helper: answers a one-byte request |

On QNX a higher number runs first. A thread only runs when no thread with a higher priority is ready on
that CPU. While the load runs, every CPU has a priority 20 thread ready, so a priority 10 thread never runs.

That creates the trap. The client (30) is more important than the load (20), but it needs an answer from
the server (10), and the server cannot run. The urgent work ends up waiting for the least important work.
This is **priority inversion**.

> **Checkpoint.** Before going on, guess: how long will the client's slowest call take, over each door?

## Step 2. Read the two doors (3 minutes)

**The message door.** The server registers a name and waits for messages:

```c
name_attach_t *attach = name_attach(dpp, "codelab_server", 0);
for (;;) {
    int rcvid = MsgReceive(attach->chid, &in, sizeof in, NULL);   /* blocks until a client sends */
    ...
    MsgReply(rcvid, EOK, NULL, 0);                                /* unblocks that client */
}
```

The client finds the server by name and sends:

```c
int fd = name_open("codelab_server", 0);
MsgSend(fd, &request, sizeof request, NULL, 0);   /* blocks until the server replies */
```

`MsgSend` is synchronous. The client stays blocked until the server calls `MsgReply`. So the kernel knows
exactly who the client is waiting for.

**The socket door.** The same server also accepts a Unix domain socket at `/tmp/codelab.sock` and echoes
one byte. The client calls `write()` and then `read()`. To the kernel this is just data in a buffer. It
does not know that a specific server thread now has to run.

**The measurement.** The client times every call with `CLOCK_MONOTONIC` and keeps the slowest one:

```c
double before = now_ms();
MsgSend(...);                      /* or write() + read() */
double took = now_ms() - before;
if (took > worst) worst = took;
```

## Step 3. Get the code and build it (3 minutes)

On the target:

```sh
git clone https://github.com/altaga/MedDesk.git
cd MedDesk/docs/codelab
gcc -Wall -Wextra -O2 -o codelab_server server.c -lsocket
gcc -Wall -Wextra -O2 -o codelab_client client.c -lsocket
gcc -Wall -Wextra -O2 -o codelab_load   load.c
```

> **Checkpoint.** `ls codelab_*` lists three programs, and the compiler printed no warnings.
> `-lsocket` is needed because on QNX the socket functions live in their own library.

## Step 4. Check both doors with no load (1 minute)

```sh
./codelab_server &
./codelab_client msg 0 2         # connect, wait 0 s, call for 2 s
./codelab_client socket 0 2
slay codelab_server
```

You should see something close to this:

```text
msg    calls=1001 worst=0.008 ms
socket calls=1001 worst=0.055 ms
```

Both doors answer every call in well under a millisecond. Without competition, the way you ask hardly matters.

## Step 5. Run the experiment (2 minutes, mostly waiting)

```sh
sudo on -p 40 sh run.sh
```

[`run.sh`](run.sh) does this twice, once per door:

1. Starts the server at priority 10.
2. Starts the client at priority 30. It connects and waits 2 seconds.
3. Starts the load at priority 20 for 15 seconds. The client calls the server for 8 seconds during it.

The script itself runs at priority 40 (`on -p 40`) so that it can still start programs while the load owns
every CPU.

> **Your SSH session will freeze for about 15 seconds, twice.** The shell serving your session runs at
> priority 10, below the load. That is the experiment working, not a crash. The load always stops by
> itself, and the session comes back.

## Step 6. Read the results (2 minutes)

You should see something close to this:

```text
--- msg: the load starts in 2 s and runs for 15 s
msg    calls=4001 worst=0.008 ms
load    8 threads for 15 s, finished
--- socket: the load starts in 2 s and runs for 15 s
load    8 threads for 15 s, finished
socket calls=1 worst=13433.677 ms
```

Look at the order of the lines too. Over messages the client finished **while** the load was still
running. Over the socket it could print only **after** the load ended.

Our runs on a Raspberry Pi 5:

| Run | Message: calls / slowest | Socket: calls / slowest |
| --- | --- | --- |
| 1 | 4001 / 0.009 ms | 1 / 13 332 ms |
| 2 | 4001 / 0.007 ms | 1 / 13 119 ms |
| 3 | 4001 / 0.009 ms | 1 / 13 897 ms |
| 4, following this page step by step | 4001 / 0.008 ms | 1 / 13 434 ms |

Over the socket the client sent its first request and got the answer only when the load ended. Every
other call in those 8 seconds never happened.

### Why

When a thread calls `MsgSend`, the kernel knows which server thread will receive the message. It runs that
thread **at the sender's priority** until the server takes its next message
([QNX documentation](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
So the server answered at priority 30, above the load, and went back to 10 afterwards. Nobody had to
configure that.

A `write()` to a socket names no thread. The kernel has nothing to lend its priority to, so the server
stays at 10, below the load, and the client waits behind work less important than itself.

## Step 7. Try this (5 minutes)

**Exercise 1: give the server a higher priority.** In `run.sh`, change `on -p 10 ./codelab_server` to
`on -p 25 ./codelab_server` and run again. Predict first, then look at the answer.

<details><summary>What we got</summary>

```text
msg    calls=4001 worst=0.008 ms
socket calls=4001 worst=0.247 ms
```

Now the socket works too, because the server already sits above the load. But this only holds while you
can promise that every future client is less urgent than 25, and that no load will ever run above 25.
Message passing gives the same result without that promise. Change the line back to 10 when you are done.
</details>

**Exercise 2: turn inheritance off.** Run:

```sh
sudo on -p 40 sh run.sh fixed
```

With `fixed`, the server creates its channel with `_NTO_CHF_FIXED_PRIORITY`:

```c
int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | _NTO_CHF_COID_DISCONNECT);
dpp = dispatch_create_channel(chid, 0);
name_attach_t *attach = name_attach(dpp, "codelab_server", 0);
```

Predict what happens over the message door, then look.

<details><summary>What we got</summary>

```text
msg    calls=1 worst=13648.729 ms
socket calls=1 worst=13543.455 ms
```

Without inheritance, the message door starves just like the socket. Inheritance was the whole difference.
So why would anyone turn it off? See the first surprise below.
</details>

## Two surprises we hit building MedDesk

- **Inheritance also goes down.** A server that receives from a *lower* priority client takes on that
  lower priority too, and keeps it until its next receive. Our supervisor runs at 40 and watches every
  service through heartbeats. It dropped to the gateway's priority (22) every time the gateway asked it for
  status for the dashboard. Under load it then fell behind and killed healthy services as hung. A fixed-priority channel,
  exactly as in exercise 2, fixed it. Use one for any server that must keep its own priority whoever calls
  it. Here is [how our bus does it](../../services/bus.c).
- **Inheritance only covers the path you used.** The network stack (`io-sock`) is a process with its own
  priority, about 21. A load above it stops network input, whatever priorities your own services have.
  That is also why your SSH session froze in step 5.

## Clean up

```sh
slay codelab_server
rm -f /tmp/codelab.sock
```

`run.sh` already does both. Run them only if you stopped the script half way.

## Limits

This shows one mechanism, not that QNX is faster. In the same comparison, Linux was faster than QNX on
idle Unix sockets and pipes. Linux can also avoid this inversion when you design for it, for example by
setting the server's priority correctly or using priority-inheritance mutexes. What QNX messages give you is
that you get it without designing for it. Our [QNX vs Linux report](../qnx-linux.md) has the measurements.
