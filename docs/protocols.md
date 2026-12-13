# Instrument protocols

Every instrument sends text, one message per line. The adapter accepts only the lines listed here, checks every
number against a range, and counts and drops the rest.

## ECG board over USB serial

115200 baud. Firmware: [devices/ttgo-ecg](../devices/ttgo-ecg/). Parser: [ecg.c](../services/adapters/ecg.c).

| Line | Rate | Meaning |
| --- | --- | --- |
| `>ecg_mV:<millivolts>` | 128 per second | one filtered sample, accepted within ±10 mV |
| `ecg=ok … leads=on\|off\|nocable … bpm=<n>\|--` | 1 per second | contact and heart rate, accepted from 30 to 240 |
| `ecg=not found (INFO=0x…)` | 1 per second | the chip does not answer |

A sample is good only while the last status said `leads=on`.

## SpO₂ board over USB serial

115200 baud. Firmware: [devices/ttgo-spo2](../devices/ttgo-spo2/src/main.cpp). Parser: [spo2.c](../services/adapters/spo2.c).

| Line | Rate | Meaning |
| --- | --- | --- |
| `SpO2=<percent> R=… PI=…% IR=… RED=… [<status>]` | 1 per second | a reading, accepted from 50 to 100 % |
| `SpO2=-- IR=… RED=… [<status>]` | 1 per second | no reading; the status says why |
| `P=<n>` | 50 per second | pulse curve, only while there is a reading |

The first three readings in a row are held back, because a start-up transient once looked like 84.9 % with no
finger on the sensor. The status words are in Spanish in the firmware (`Pon el dedo`: no finger, `Sin sensor`: no
sensor) and the adapter translates them into [states](decisions.md#0010-each-instrument-reports-a-state-blood-pressure-is-removed).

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
`services/include/meddesk/bus.h` and `live.h`. Not a network protocol. The HTTP API is described in
[services/README.md](../services/README.md#gateway).

## Public datasets

No dataset is included in this repository. The replay tool reads files that you download yourself.

The current ECG and SpO₂ adapters read USB boards and no longer accept the replay; it was used with the earlier
TCP adapters.

### BIDMC PPG and Respiration Dataset (PhysioNet) 1.0.0

- Page: <https://physionet.org/content/bidmc/1.0.0/> (DOI 10.13026/C2208R)
- License stated on the page: Open Data Commons Attribution License v1.0. Attribution is required.
- Cite the original publication: Pimentel, M. A. F. et al., "Towards a Robust Estimation of Respiratory
  Rate from Pulse Oximeters", *IEEE Transactions on Biomedical Engineering* 64(8), 1914–1923,
  doi:10.1109/TBME.2016.2613124.
- Cite PhysioNet as the dataset page asks.
- Signals are sampled at 125 Hz and physiological parameters (heart rate, SpO₂) at 1 Hz. Each recording
  has `bidmc_##_Signals.csv` and `bidmc_##_Numerics.csv`; the full dataset is about 208 MB, one
  recording a few MB. It has no blood pressure.

Replay:

```sh
cd tests
python -m meddesk_sim.replay --host <gateway> --signals bidmc_01_Signals.csv --numerics bidmc_01_Numerics.csv
```

#### Checked with a real record

On 2026-12-03, record `bidmc01` (`bidmc_01_Signals.csv`, `bidmc_01_Numerics.csv`) was replayed to the
Raspberry Pi for 482 s:

- The expected columns are present. The record header gives lead II in millivolts.
- Past 100 s the signal file prints times with so few digits that consecutive samples repeat a time. The
  replay therefore requires evenly spaced samples and uses that grid.
- 60 249 ECG samples and their heart rates, and 469 SpO₂ values, were recorded; compared one by one with
  the file, none differed. The replay starts the file again when it ends.
- Where the file has no SpO₂ value nothing is sent, and the stream was marked unavailable.

This checks the data path, not any clinical property. Replayed data is declared simulated.

## FHIR export

[`scripts/export_fhir.py`](../scripts/export_fhir.py) turns a recording into a FHIR R4 `Bundle` of
`Device` and `Observation` resources. It is experimental.

### Validator result, 2026-12-03

| Item | Value |
| --- | --- |
| Validator | HL7 `validator_cli.jar` 7.0.6, Java 17, FHIR 4.0.1, default terminology server |
| Input | export of a 30 s recording of the simulators on the Raspberry Pi 5: 3 devices, 68 observations, one of them a heart rate marked unavailable |
| First run | **101 errors**, 178 warnings |
| After the fixes below | **0 errors**, 74 warnings, 130 notes |

What was wrong:

- Vital sign observations had no `subject`. It now holds only the text "No patient: the gateway does not
  register patients"; no identity is made up.
- Oxygen saturation lacked LOINC `2708-6`, required by that profile. `59408-5` is kept.
- The blood pressure panel used a display name LOINC does not accept for `85354-9`.

Remaining warnings: 68 observations have no `performer`, and 6 resources have no human-readable
narrative. Both are best practice recommendations.

### What this does not mean

One export of simulated data passing a validator is not conformance to any implementation guide, not a
tested exchange with another system, and not a certification of any kind. The ECG waveform carries only a
text code.

### Repeat it

```powershell
java -jar validator_cli.jar export.json -version 4.0.1
```

Get the validator from the [HL7 releases](https://github.com/hapifhir/org.hl7.fhir.core/releases). It
downloads FHIR packages and sends the codes it checks to the HL7 terminology server.
