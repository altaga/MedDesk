# 0004 — Supervision and acquisition never wait for the recording file system

**Status:** Implemented.

## Context

Two faults found while measuring the prototype on the Raspberry Pi 5 with a microSD card:

- Under CPU load the supervisor was blocked for tens of seconds writing its own log, and then judged
  healthy services as hung.
- While the recorder made data durable (`fsync`), other operations on the same file system waited. In a
  diagnostic run of 40 adapter kills, 17 restarts took more than 10 ms (worst 93 ms). With recordings
  kept in RAM the worst was 6 ms, which identified the cause. Three things made a restart wait: loading
  the executable from that file system, the new adapter printing its first line to the log on it, and
  the new process inheriting the supervisor's open log file. In 100 kills each: with none of them fixed,
  45 restarts exceeded 10 ms; with the first two fixed, 11; with all three, none.

## Decision

- The supervisor writes its log from its own thread. Services print into a pipe read by the supervisor,
  which queues the lines for that thread. When the queue is full, lines are dropped.
- Services inherit no descriptor of a file on disk from the supervisor.
- Services are installed ([`scripts/install.sh`](../../scripts/install.sh)) on a file system other than
  the one that holds recordings.
- The recorder writes and syncs from a thread separate from the one that receives messages.

## Consequences

- A slow or busy card delays the log and the recording, not supervision, acquisition or restarts.
- Log lines can be lost under extreme conditions; the recording, not the log, is the record of data.
- Services started by hand from the recording file system lose the restart timing measured with the
  installed layout.
- The gateway still reads its web files and keys from the data file system when it starts.
- A single card remains a single point of failure, and card-level stalls have not been characterised.
