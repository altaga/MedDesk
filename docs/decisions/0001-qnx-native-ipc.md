# 0001 — Use QNX native message passing for inter-process communication

**Status:** Implemented.

## Context

Each instrument adapter runs as its own process. The supervisor, recorder and gateway need the
measurements and health signals with low, predictable latency. Adapters must not be able to
block one another.

## Decision

Use QNX native IPC (`ChannelCreate`, `MsgSend`, `MsgReceive`) for data exchange between processes,
and QNX timer pulses for liveness and stale-data detection. Wrap these calls in `services/bus/` so the
rest of the code does not depend on QNX APIs directly.

## Consequences

- Priority inheritance and scheduling come from the OS; the project must still implement and test recovery
  behavior itself.
- The bus wrapper must compile or be stubbed on non-QNX hosts for unit tests; those stubs are test-only.
- Choosing a different transport later means changing `services/bus/` only, which is the reason for the wrapper.
