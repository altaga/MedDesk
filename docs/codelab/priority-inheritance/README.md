> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Codelab: what QNX native messages do for an urgent request

About 15 minutes. You will build a server with two doors, a QNX message channel and a Unix domain
socket, starve it with CPU load, and watch an urgent client get through one door and not the other.

## You need

- QNX 8.0 on a target with SSH and `sudo` (tested on a Raspberry Pi 5, 8 GB, Quick Start image of
  2026-09-02) and its on-target `gcc`.
- A bounded CPU load. This repository has one: build the services and use
  `build/meddesk-load` ([source](../../../services/load/load.c)).

## The experiment

| Process | Priority | What it does |
| --- | --- | --- |
| [`codelab_server`](server.c) | 10 | answers a one-byte request, by message and by socket |
| load | 20 | 8 threads that do nothing but compute, for 15 s |
| [`codelab_client`](client.c) | 30 | calls the server every millisecond and records the slowest call |

The server is less important than the load, and the client is more important than the load. With plain
priority scheduling the server never runs while the load does, so the client waits for something less
important than itself. That is priority inversion.

## 1. Build

On the target, in this folder:

```sh
gcc -Wall -Wextra -O2 -o codelab_server server.c -lsocket
gcc -Wall -Wextra -O2 -o codelab_client client.c -lsocket
```

## 2. Run

```sh
sudo on -p 40 sh run.sh <path to meddesk-load>
```

The script runs the experiment twice, first over messages and then over the socket. It runs at priority
40 because it has to be able to act while the load is running. **While each load runs, your SSH session
(priority 10) will appear frozen.** That is the point. The load stops by itself.

## 3. What we got

Three runs on the Raspberry Pi 5:

| Run | Message: calls / worst | Socket: calls / worst |
| --- | --- | --- |
| 1 | 4001 / 0.009 ms | 1 / 13 332 ms |
| 2 | 4001 / 0.007 ms | 1 / 13 119 ms |
| 3 | 4001 / 0.009 ms | 1 / 13 897 ms |

Over the socket, one request was sent and answered only when the load ended.

## Why

When a thread calls `MsgSend`, the kernel knows which server thread will receive it and lets that thread
run at the sender's priority until it takes the next message
([QNX documentation](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)).
The server answers at priority 30, above the load. Writing to a socket does not tell the kernel who
must run next, so the server stays at 10.

## Try this

1. Start the server at priority 25. What changes for the socket, and what would you have to guarantee
   about every future client to rely on that?
2. Give the server a channel created with `_NTO_CHF_FIXED_PRIORITY`
   ([how our bus does it](../../../services/bus/bus.c)) and predict the result before you run it.

## Two surprises we hit building MedDesk

- **Inheritance also goes down.** A server that receives from a *lower* priority client takes on that
  priority too, and keeps it until its next receive. Our supervisor, started high, dropped to the
  priority of the process asking it for status, and under load it then misjudged healthy services as
  hung. A fixed-priority channel was the fix for a process that must keep its own priority.
- **It only covers the path you used.** The network stack is a process with its own priority. A load
  above it stops network input whatever your services do.

## Limits

This shows one mechanism, not that QNX is faster. In the same comparison Linux was faster on idle Unix
sockets and pipes, and Linux can avoid this inversion when you design for it. See the
[measured comparison](../../research/qnx-linux-comparison.md).
