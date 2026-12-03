# bus

Wrapper around QNX native IPC. Other services use it instead of calling QNX APIs directly. See
[decision 0001](../../docs/decisions/0001-qnx-native-ipc.md).

- Publishing is a synchronous native message with a send timeout. Only processes of the same user as the
  server may publish.
- Requests (live state, status, fault commands) are replied to without blocking the server.
- Heartbeats are pulses; the unprivileged gateway proves it is alive through its status requests.
- Servers learn the sender's process and user from the kernel.
- A server either inherits each sender's priority or keeps its own (`md_listen_mode_t`). The recorder
  inherits; the supervisor does not.
