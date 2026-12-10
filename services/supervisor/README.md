# supervisor

Starts the services in `config/system.example.conf`, restarts any that exit, and kills those that send no
heartbeat for 2 s. It runs at priority 40 on a fixed-priority channel. The services print into a pipe that the
supervisor reads, and one thread writes the log, so that neither its clients' priorities nor a slow disk
delay supervision or the services ([decision 0004](../../docs/decisions/0004-nothing-critical-waits-for-the-disk.md)). Stale data is marked by
the adapters and the recorder.

A line whose executable is an absolute path is a **system driver**, such as the USB serial driver
(`/system/bin/devc-serusb -o nodaemon`) that the ECG and SpO₂ boards need. It must be owned by root and
writable by nobody else, since root runs it. It gets no `--service-id`, sends no heartbeats and is
restarted when it exits; `nodaemon` keeps it in the process the supervisor started. The QNX image does not
start this driver, so without this line a reboot leaves both boards without a port.

It keeps its newest 32 log lines in memory and sends them with every status reply, so the dashboard can
show what it did (a death the kernel reported, the replacement started and its first heartbeat, the steps
of a network restart). A line equal to one in the last 3 s is left out of that list, so a service retried
every second while the network is down does not push out the rest; `run.log` keeps every line.

`--fault-injection` (off by default) lets the gateway it started:

- kill or freeze a service (a driver can only be killed: with no heartbeat, a frozen one would go unseen);
- run a CPU load for up to 60 s;
- restart the network stack, through [`scripts/netrestart.sh`](../../scripts/netrestart.sh) (installed as
  `netrestart`). It arms a reboot first, kills `io-sock` and the network daemons, waits 5 s, starts them
  again and cancels the reboot once the board has an address, reaches its router and runs its SSH server.
  If the network is not back within 2 minutes, the board reboots. One at a time.

Measured on the Pi on 2026-12-09, one run each, with the boards unplugged: the USB serial driver was
running again 0.47 ms after a kill; the network was back 18 s after the stack was killed (5 s of that on
purpose), with no reboot. The gateway and the motion adapter exited with the stack and were restarted by
the supervisor; the motion sensor and the web bridge reconnected by themselves.

With both boards plugged in (2026-12-09, three driver kills): the driver is back in about 0.5 ms and both ports
in 0.43 s; the ECG and SpO₂ adapters exit with their ports, are restarted, and both instruments report again
3.2–3.5 s after the kill. Most of that is the boards answering on a newly opened port (see
[../adapters/ecg/README.md](../adapters/ecg/README.md)).

A network restart with both boards plugged in (same day): network back in 18 s, no reboot. The USB driver and the
ECG and SpO₂ adapters were not restarted and logged nothing; the recorder marked only the motion sensor's
signals unavailable. The gateway and the motion adapter need `io-sock` even for 127.0.0.1, so they crash-loop
until it is back, then start again.
