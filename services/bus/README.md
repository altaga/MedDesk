# bus

Wrapper around QNX native IPC (`ChannelCreate`, `MsgSend`, `MsgReceive`) and timer pulses.
Other services use this wrapper instead of calling QNX APIs directly. See
[decision 0001](../../docs/decisions/0001-qnx-native-ipc.md).

Status: implemented (`bus.c`). Publishing is a synchronous native message with a send timeout; heartbeats
are pulses.
