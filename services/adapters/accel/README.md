# Accelerometer adapter

Receives X, Y and Z acceleration in g from the wireless Core2 ([firmware](../../../devices/m5core2-accel/))
and publishes `MD_SIGNAL_ACCEL_X/Y/Z`. Movement only: it is not a vital sign.

The adapter is its own MQTT endpoint ([protocol](../../../docs/protocols.md#mddev1-over-mqtt)). It needs
`--secret-file`, one line with the instrument's password; without it every connection is refused.
