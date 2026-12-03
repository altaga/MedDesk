> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Team technical review

**Status: not completed.** Nobody has filled this in yet. Until the three reviewers do, the project must
not say it has been reviewed.

This is the opinion of the team's own biomedical engineers about the design choices of a prototype. It is
not a clinical validation, a certification or an independent assessment, and completing it does not change
the notice above.

**How to fill it in.** Each reviewer marks every row `OK`, `Change` or `N/A` in their column and explains
every `Change` in the comment. Do not mark what you did not look at. The "Today" column describes the code
as it is; correct it if you find it wrong.

## 1. Signals, units and accepted ranges

Lines outside these ranges are rejected. They are input sanity limits, **not alarm limits**: MedDesk has no
alarms.

| # | Item | Today | R1 | R2 | R3 | Comment |
| --- | --- | --- | --- | --- | --- | --- |
| 1.1 | ECG sample | millivolts, accepted −10 to 10, simulator sends 250/s | | | | |
| 1.2 | Heart rate | beats/min, accepted 0 to 350, shown as a whole number | | | | |
| 1.3 | SpO₂ | percent, accepted 0 to 100, shown rounded to a whole number | | | | |
| 1.4 | Non-invasive blood pressure | mmHg, systolic 30 to 300, diastolic 10 to 200 and below systolic; no mean pressure | | | | |
| 1.5 | Signal quality | only "good" or "unavailable"; no probe-off, lead-off, motion or low-perfusion states | | | | |
| 1.6 | Timestamps | time of arrival at the gateway, not the instrument's time | | | | |

## 2. When data counts as gone

| # | Item | Today | R1 | R2 | R3 | Comment |
| --- | --- | --- | --- | --- | --- | --- |
| 2.1 | ECG and heart rate | unavailable after 1.5 s without data | | | | |
| 2.2 | SpO₂ | unavailable after 2.5 s without data (simulator sends one per second) | | | | |
| 2.3 | Blood pressure | unavailable after 12 s (simulator sends every 5 s). A real cuff measures every few minutes, so this limit would not suit one | | | | |
| 2.4 | Dashboard loses the gateway | everything is cleared after 1.5 s without updates | | | | |
| 2.5 | What an unavailable stream shows | no number, the words "Unavailable" or "No data", ECG trace covered by a message | | | | |
| 2.6 | Blood pressure age | the dashboard shows how long ago the shown pressure was received | | | | |

## 3. Display

| # | Item | Today | R1 | R2 | R3 | Comment |
| --- | --- | --- | --- | --- | --- | --- |
| 3.1 | ECG trace | one lead, last 6 s, vertical scale adjusts to the data with a 1 mV bar, a line every second; **no calibrated gain or paper speed**, no filtering | | | | |
| 3.2 | Gaps in the trace | samples more than 60 ms apart are not joined | | | | |
| 3.3 | Source of each stream | "Source: simulator" or "instrument", as declared by the instrument protocol | | | | |
| 3.4 | Wording on screen | states, process panel, recording panel, fault buttons: can any be misread by clinical staff? | | | | |
| 3.5 | Disclaimer | shown at the top of every screen | | | | |
| 3.6 | Summary line | names the streams that are not receiving and those that still are | | | | |
| 3.7 | Trends | heart rate and SpO₂, last 2 minutes seen by the browser, scale fits the data; numbers hidden while the stream is not current | | | | |

## 4. Interoperability export (experimental)

[`scripts/export_fhir.py`](../../scripts/export_fhir.py). What the HL7 validator found is in [interoperability](../interoperability.md).

| # | Item | Today | R1 | R2 | R3 | Comment |
| --- | --- | --- | --- | --- | --- | --- |
| 4.1 | Heart rate | LOINC 8867-4, UCUM `/min` | | | | |
| 4.2 | SpO₂ | LOINC 2708-6 and 59408-5, UCUM `%` | | | | |
| 4.3 | Blood pressure | panel LOINC 85354-9 with 8480-6 and 8462-4, UCUM `mm[Hg]` | | | | |
| 4.4 | ECG waveform | sampled data in mV with a text code only; sample period estimated from arrival times | | | | |
| 4.5 | Status and subject | observations are `preliminary`; there is no patient, and the subject says so in text | | | | |
| 4.6 | Simulated data | tagged `HTEST` (test health data) | | | | |

## 5. Safety scope and honesty of claims

| # | Item | Today | R1 | R2 | R3 | Comment |
| --- | --- | --- | --- | --- | --- | --- |
| 5.1 | [Safety scope](../safety-scope.md) | no diagnosis, alarms or recommendations | | | | |
| 5.2 | [Pitch](../submission/pitch.md) | every claim is one the team can defend | | | | |
| 5.3 | [Video script](../submission/demo-script.md) | nothing suggests clinical use or validation | | | | |
| 5.4 | Instrument links | no authentication or encryption; isolated test network only | | | | |

## 6. First-hand maintenance experience

For the team member who has maintained this kind of equipment. Answer from your own experience, without
patient data, names of institutions or anything you are not allowed to share.

| Question | Answer |
| --- | --- |
| Your role then, and roughly for how long | |
| Which instruments did you maintain? | |
| How did their readings get anywhere other than their own screen? | |
| A time one of those links failed: how was it noticed, and what happened to the other data? | |
| How could staff tell that a value on a screen was old? | |
| Who fixed it, how long did it take, and what did people do meanwhile? | |
| What had to keep working when the network was down? | |
| What would make you distrust a box that combines several instruments? | |
| What is missing or misleading in MedDesk? | |

## Sign-off

Write a name only if its owner agrees to have it published.

| Reviewer | Name | Background | Date | Commit reviewed | Overall remarks |
| --- | --- | --- | --- | --- | --- |
| R1 | | | | | |
| R2 | | | | | |
| R3 | | | | | |

## Changes agreed

| Item | Change | Done in commit |
| --- | --- | --- |
| | | |
