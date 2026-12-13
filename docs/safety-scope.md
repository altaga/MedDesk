> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Safety scope and limitations

MedDesk is a research and engineering prototype. It is **not a medical device** and it is not
cleared, certified or validated for clinical use in any jurisdiction.

## What MedDesk does

- Receives measurements from our own prototype boards and normalizes them. No commercial or certified instrument
  is connected, and the SpO₂ value is an uncalibrated estimate.
- Timestamps, records and displays those measurements.
- Detects when a stream stops arriving or a process stops responding, and says so.
- Shows the raw output of the movement model that runs on the wearable
  ([review](decisions/0011-exercise-recognition-on-the-wearable.md)): movement only, not an assessment.

## What MedDesk does not do

- It does not diagnose, interpret waveforms, or recommend treatment.
- It does not raise clinical alarms. Any display of a stream being unavailable is a technical status,
  not a patient alert.
- It does not replace the instrument's own monitoring or alarms.
- It makes no claim that QNX, or this architecture, guarantees clinical safety. Fault tolerance has to be
  implemented and tested.

## Rules for contributors

1. Do not present simulated data as real patient data. Simulated streams must be labelled as simulated
   at the source (the simulator's configuration and the protocol identity), not with fake clinical values in
   product code.
2. Do not add diagnostic or AI interpretation features without a separate, documented safety review.
3. Do not use real patient data in the repository. Public datasets (for example PhysioNet) are allowed,
   with their license and citation recorded in `docs/`.
4. Do not claim measured performance that has not been produced by a benchmark in [benchmarks.md](benchmarks.md).
5. Report any gap, stub or limitation honestly in the docs and in the change description.
