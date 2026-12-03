# QNX educational codelab (draft)

> **Status: outline.** Nothing on this page is verified yet. Every section marked `TODO` needs a real run
> before it is published. Prototype data is simulated and must be shown as such.
>
> A finished and verified codelab is in [priority-inheritance/](priority-inheritance/).

Part of the QNX Global Hackathon 2026 [roadmap](../roadmap.md), item "Bonus: QNX educational codelab".

## Goal

At the end, the reader will have:

1. Prepared a Raspberry Pi 5 with QNX 8.0 and SSH access.
2. Built a minimal resource manager natively.
3. Watched a supervisor detect that an adapter died and restart it.
4. Seen what a client observes when the adapter dies.

## Requirements

- Raspberry Pi 5 with 8 GB of RAM, a microSD card of 32 GB or more, a 5 V / 5 A USB-C PD supply.
- QNX 8.0 SDK (see [resources](../research/qnx-rpi5-recursos.md)).
- QSTI image for the Raspberry Pi 5, or the BSP and your own build. `TODO`: confirm which one the run uses.

## Step 1: prepare the image and the network

`TODO`: flashing and first boot steps, with the real output of each command.

**Common problem: `Corrupted MAC on input`.** `TODO`: confirm the exact output.
Fix seen to work in a work session: `MACs=hmac-sha2-256` in the SSH client configuration.
`TODO`: record the run that confirms it.

**`wpa_supplicant.conf` rule.** The file on the boot partition must be newer than the one on the system to
be applied. `TODO`: verify with real dates.

**SSH access without a password.** `TODO`: steps with a test key (no personal data).

## Step 2: build the resource manager on the Pi

`TODO`: the source (`adapter_rm.c`) **is not in the repository** at the time of writing. Before publishing,
add it to `docs/codelab/` or `services/` and link it here.

```
TODO: native build command and real output
```

## Step 3: run supervisor, adapter and client

`TODO`: the supervisor uses `waitpid` to detect that the adapter died.
`TODO`: the client measures the time between the crash and the first error it sees.

Results of one run (measured only):

```
TODO: real output
```

The adapter data is simulated. `TODO`: mark it as such in the output.

## Step 4: what happens when a driver dies

Behaviour to verify:

- Drivers are processes that **do not restart by themselves**; `slm.cfg` does not do it.
  `TODO`: confirm with a run.
- What a client sees when the adapter dies. `TODO`: document the exact error.

## Limitations

- No benchmarks in this codelab, only results of one run.
- `TODO`: list of applicable QNX issues (QNXE-2016, QNXE-421, QNXE-554, others).

## References

- [Official QNX codelabs](https://qnx.github.io/codelabs/)
- [Raspberry Pi 5 resources](../research/qnx-rpi5-recursos.md)
