# Integration tests

End-to-end scenarios: normal operation, one adapter crashing while the others continue, a stream disconnecting,
and network loss with local recording.

`pi_end_to_end.sh` runs on the QNX target with the simulators on another host: it kills the ECG adapter and
the recorder, freezes the SpO₂ adapter, and verifies the recordings. It reports; it does not yet assert.
Network loss is not covered.

`silent_streams.py` runs entirely on the target and asserts that an interruption of the ECG stream is
written to the recording, whether the adapter survives it or is replaced.
