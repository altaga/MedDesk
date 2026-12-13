# Architecture decision records

Each significant technical decision gets a numbered file: `NNNN-short-title.md`, with these sections:
**Status**, **Context**, **Decision**, **Consequences**. Implemented records are not edited; a change of
direction gets a new record that supersedes the old one.

| No. | Title | Status |
| --- | --- | --- |
| 0001 | Use QNX native message passing for inter-process communication | Implemented |
| 0002 | Append-only recording files with a checksum per record | Implemented |
| 0003 | The simulated SpO₂ instrument uses TCP instead of a serial port | Superseded by USB serial |
| 0004 | Supervision and acquisition never wait for the recording file system | Implemented |
| 0005 | The wireless accelerometer sends over MQTT, and its adapter is the endpoint | Implemented |
| 0006 | Firmware updates are signed on the build PC and delivered by the gateway | Implemented |
| 0007 | Viewers on the web connect to the gateway by WebRTC | Implemented |
| 0008 | The gateway records only when the operator asks | Implemented |
| 0009 | The SpO₂ board sends its pulse curve | Implemented |
| 0010 | Each instrument reports a state; blood pressure is removed | Implemented |
| 0011 | The wearable runs a movement model on the device | Implemented |
