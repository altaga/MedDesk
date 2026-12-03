# supervisor

Starts the services in `config/system.example.conf`, restarts any that exit, and kills those that send no
heartbeat for 2 s. It runs at priority 40 on a fixed-priority channel. The services print into a pipe that the
supervisor reads, and one thread writes the log, so that neither its clients' priorities nor a slow disk
delay supervision or the services ([decision 0004](../../docs/decisions/0004-nothing-critical-waits-for-the-disk.md)). Stale data is marked by
the adapters and the recorder.

`--fault-injection` (off by default) lets the gateway it started kill or freeze a service, or run a CPU
load for up to 60 s.
