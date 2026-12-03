# Interoperability: FHIR export

[`scripts/export_fhir.py`](../scripts/export_fhir.py) turns a recording into a FHIR R4 `Bundle` of
`Device` and `Observation` resources. It is experimental.

## Validator result, 2026-12-03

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

## What this does not mean

One export of simulated data passing a validator is not conformance to any implementation guide, not a
tested exchange with another system, and not a certification of any kind. The ECG waveform carries only a
text code.

## Repeat it

```powershell
java -jar validator_cli.jar export.json -version 4.0.1
```

Get the validator from the [HL7 releases](https://github.com/hapifhir/org.hl7.fhir.core/releases). It
downloads FHIR packages and sends the codes it checks to the HL7 terminology server.
