# SpO₂ adapter

Reads the TTGO LoRa32 V1 + MAX30100 board (firmware in `devices/ttgo-spo2/src/main.cpp`) over USB serial at 115200 baud
and publishes `MD_SIGNAL_SPO2` and the pulse curve, `MD_SIGNAL_PLETH_WAVEFORM`
(firmware 3 or newer).

```
meddesk-adapter-spo2 --serial auto --device-id <id> --stale-ms 2500
```

`--serial auto` finds the board on whichever `/dev/serusbN` it got (see [../ecg/README.md](../ecg/README.md)).

| Line | Published |
| --- | --- |
| `SpO2=<pct> R=… PI=…% IR=… RED=… [status]` | SpO₂, 50…100 %, from the 4th number in a row (see below) |
| `P=<n>` | pulse curve sample, relative sensor units, only while the SpO₂ number is published |
| `SpO2=-- … [status]` | nothing; the stream goes unavailable after `--stale-ms` |
| `[…]`, `=== … ===`, blank | nothing (boot information) |

## State

| Seen | State |
| --- | --- |
| no board recognised on a port, or no known line for 4 s | no device |
| `[Sin sensor]` (firmware 4 or newer) or `[max30100] no response` | no sensor |
| `[Pon el dedo]`, or the first three numbers in a row | standby |
| any other `SpO2=--` | bad signal |
| a number, from the 4th in a row | OK |

Anything else is rejected and counted. Parser test: `tests/unit/test_spo2.c`.

The first three numbers in a row are held back: with older firmware the board was seen reporting 84.9 % with
no finger on it, from the start-up transient. Firmware 5 treats a mean IR below 11000 as no finger (this
module reads about 7480 empty and 16000 to 16700 with a finger, measured with one person). A weaker contact
could read below the limit and show as standby.

The firmware's SpO₂ is an uncalibrated estimate (110 − 25·R). It is not a clinical measurement.
