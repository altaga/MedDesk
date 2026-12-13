# Hardware

![The whole set: two TTGO boards by USB and one M5Stack Core2 over Wi-Fi to a Raspberry Pi 5](../docs/diagrams/connection.png)

## Things

| Part | Qty | What it does here |
| --- | --- | --- |
| Raspberry Pi 5, 8 GB, with its official supply, fan and microSD | 1 | Runs QNX 8.0 and every MedDesk service |
| TTGO LoRa32 V1 (ESP32, 128 × 64 OLED, CP2102 USB bridge) | 2 | One board per wired instrument. The radio is not used |
| MikroE ECG 3 Click (MAX30003) and its electrode cable | 1 | One ECG lead |
| MAX30100 module | 1 | Red and infrared light for SpO₂ and the pulse curve |
| M5Stack Core2 for AWS (ESP32, MPU6886) | 1 | Wireless wearable |

## ECG board

TTGO LoRa32 V1 + ECG 3 Click. Pins from [`devices/ttgo-ecg/src/main.cpp`](../devices/ttgo-ecg/src/main.cpp).

![ECG 3 Click wired to the TTGO: GND, 3V3, SDI to 23, SDO to 19, SCK to 22, CS to 5, INT to 34](../docs/diagrams/wiring-ecg.png)

The colours are the drawing's, not those of the cables inside the box. What each signal needs:

| ECG 3 Click | TTGO | Note |
| --- | --- | --- |
| SCK | GPIO22 | second SPI bus, separate from the radio's |
| MOSI (SDI) | GPIO23 | |
| MISO (SDO) | GPIO19 | shared with the radio, which the firmware keeps deselected |
| CS | GPIO5 | also the radio's clock, so the radio cannot be used |
| INT | GPIO34 | a loose wire shows as `int=0` in the status line, and reading goes on |

Power the click at 3.3 V, with its `PWR SEL` jumper on 3V3: the ESP32's pins are not 5 V tolerant.

The chip's own lead-off detector gave the opposite answer with dry copper electrodes, so contact and heart rate
are judged from the signal itself ([`ecg_check.h`](../devices/ttgo-ecg/src/ecg_check.h)).

## SpO₂ board

TTGO LoRa32 V1 + MAX30100. Pins from [`devices/src/main.cpp`](../devices/src/main.cpp).

![MAX30100 wired to the TTGO: VIN to 3V3, GND, SCL to 22, SDA to 23](../docs/diagrams/wiring-spo2.png)

Only four wires. The module's own interrupt pin is not used, because the firmware asks for the samples:

| MAX30100 | TTGO |
| --- | --- |
| VIN | 3V3 |
| GND | GND |
| SCL | GPIO22 |
| SDA | GPIO23 |

The screen is on its own I²C bus (GPIO4 and GPIO15, reset on GPIO16), so a stuck sensor does not freeze it.

## Wearable

No wiring: the Core2 has the motion chip, screen and battery inside. It joins the same 2.4 GHz network as the
Raspberry Pi.

## Cases

The Raspberry Pi and both instrument boards sit in plastic boxes. This is a prototype: not a medical device, and not
tested against any medical standard.
