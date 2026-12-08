# SpO₂ adapter

Reads the TTGO LoRa32 V1 + MAX30100 board (firmware in `devices/src/main.cpp`) over USB serial at 115200 baud
and publishes `MD_SIGNAL_SPO2`.

```
meddesk-adapter-spo2 --serial auto --device-id <id> --stale-ms 2500
```

`--serial auto` finds the board on whichever `/dev/serusbN` it got (see [../ecg/README.md](../ecg/README.md)).

| Line | Published |
| --- | --- |
| `SpO2=<pct> R=… PI=…% IR=… RED=… [status]` | SpO₂, 50…100 %, from the 4th number in a row (see below) |
| `SpO2=-- … [status]` | nothing; the stream goes unavailable after `--stale-ms` |
| `[…]`, `=== … ===`, blank | nothing (boot information) |

Anything else is rejected and counted. Parser test: `tests/unit/test_spo2.c`.

The first three numbers in a row are held back: the board was seen reporting 84.9 % with no finger on it,
from the start-up transient. The cause is in the firmware: its "no finger" limit (IR below 5000) is lower
than what this module reads with nothing on it (about 7400), so it says `Senal debil` instead of
`Pon el dedo`.

The firmware's SpO₂ is an uncalibrated estimate (110 − 25·R). It is not a clinical measurement.
