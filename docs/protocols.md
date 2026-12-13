# Instrument protocols

Every instrument sends text, one message per line. The adapter accepts only the lines listed here, checks every
number against a range, and counts and drops the rest.

## ECG board over USB serial

115200 baud. Firmware: [devices/ttgo-ecg](../devices/ttgo-ecg/). Parser: [ecg.c](../services/adapters/ecg/ecg.c).

| Line | Rate | Meaning |
| --- | --- | --- |
| `>ecg_mV:<millivolts>` | 128 per second | one filtered sample, accepted within ±10 mV |
| `ecg=ok … leads=on\|off\|nocable … bpm=<n>\|--` | 1 per second | contact and heart rate, accepted from 30 to 240 |
| `ecg=not found (INFO=0x…)` | 1 per second | the chip does not answer |

A sample is good only while the last status said `leads=on`.

## SpO₂ board over USB serial

115200 baud. Firmware: [devices/ttgo-spo2](../devices/ttgo-spo2/src/main.cpp). Parser: [spo2.c](../services/adapters/spo2/spo2.c).

| Line | Rate | Meaning |
| --- | --- | --- |
| `SpO2=<percent> R=… PI=…% IR=… RED=… [<status>]` | 1 per second | a reading, accepted from 50 to 100 % |
| `SpO2=-- IR=… RED=… [<status>]` | 1 per second | no reading; the status says why |
| `P=<n>` | 50 per second | pulse curve, only while there is a reading |

The first three readings in a row are held back, because a start-up transient once looked like 84.9 % with no
finger on the sensor. The status words are in Spanish in the firmware (`Pon el dedo`: no finger, `Sin sensor`: no
sensor) and the adapter translates them into [states](decisions/0010-instrument-states.md).

## MDSIM1, simulators only

MDSIM1 is the protocol spoken by our **simulators**. It is not the protocol of any real instrument, and the
current ECG and SpO₂ adapters do not accept it: they read USB.
Its identity line declares the data as simulated.

ASCII, one message per line, at most 128 bytes. The gateway listens; the instrument connects.

| Stream | Transport | Identity | Data |
| --- | --- | --- | --- |
| ECG | TCP 5001 | `HELLO MDSIM1 ecg simulated=1` once per connection | `ECG <seq> <millivolts> <bpm>` |
| SpO₂ | TCP 5002 | `HELLO MDSIM1 spo2 simulated=1` once per connection | `SPO2 <seq> <percent>` |

Values outside these ranges are rejected: ECG −10…10 mV, heart rate 0…350, SpO₂ 0…100 %.

**Security limitation:** the link has no authentication or encryption. Use it only on an isolated test
network. The adapter option `--allow <ip>` accepts data from a single source address.

## MDDEV1 over MQTT

Used by our wireless accelerometer, a physical sensor, so nothing declares it simulated.

The adapter is the MQTT 3.1.1 endpoint itself, on TCP 1883; there is no broker and nothing can
subscribe. It accepts CONNECT with user `accel` and the password from its secret file, then PUBLISH at
QoS 0 to `meddesk/accel`, PINGREQ and DISCONNECT. Anything else closes the connection.

Each message is one line: `MDDEV1 ACC <seq> <x> <y> <z>`, in g, each within -16..16, or
`MDDEV1 ACC-NOSENSOR <seq>`, once a second while the board's motion chip does not answer.

From firmware 10, twice a second after the first 2 s window: `MDDEV1 MODEL <seq> <baseline> <bicep curl>
<elbow flexion> <lateral raise>`, the movement model's probability for each class, 0 to 100, unfiltered.

**Security limitation:** the password and the data are not encrypted by MQTT (no TLS). Only the Wi-Fi
encryption protects them. Use it on an isolated or trusted network.

## Internal bus

Native QNX messages between processes on the same machine, defined in
`services/bus/include/meddesk/bus.h` and `live.h`. Not a network protocol. The HTTP API is described in
[services/gateway/README.md](../services/gateway/README.md).
