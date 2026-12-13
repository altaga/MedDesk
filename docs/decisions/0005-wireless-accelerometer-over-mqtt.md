# 0005 — The wireless accelerometer sends over MQTT, and its adapter is the endpoint

**Status:** Implemented.

## Context

The motion sensor (M5Stack Core2) is the one wireless instrument. The QNX image has no Bluetooth stack,
and neither it nor its package repository offers an MQTT broker.

## Decision

- Wi-Fi and MQTT 3.1.1. The adapter accepts the connection itself, with a password, QoS 0 and one topic.
  There is no broker.
- Three signals are added to the measurement contract: `MD_SIGNAL_ACCEL_X/Y/Z`, in g.

## Consequences

- One process per instrument still holds: no shared broker whose failure would stop several streams.
- Only what [MDDEV1 over MQTT](../protocols.md#mddev1-over-mqtt) lists is supported; a second subscriber
  or QoS above 0 would need a real broker.
- No TLS: the link relies on Wi-Fi encryption.
- Acceleration is movement, not a vital sign: it is not exported to FHIR.
