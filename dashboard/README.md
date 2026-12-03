> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Dashboard

Live view of the three streams, the processes, the local recording and (for operators, when enabled)
fault injection. React and TypeScript; it reads data only from the gateway API and holds no token in
browser storage.

```sh
npm install
npm run build        # type check and build into dist/, which the gateway serves
npm run dev          # development server; needs an SSH tunnel to a running gateway on port 8080
```

Behaviour that matters:

- One summary line says which streams are receiving and which are not, so it is visible at a glance
  whether one failure took the others with it.
- A stream that is not current shows no number and says so, with a shape and words, not colour alone,
  and counts how long it has been that way.
- Each stream shows the state, restarts and last recovery time of the adapter process that owns it.
- Heart rate and SpO₂ have a 2 minute trend of what this browser saw; gaps stay gaps. The ECG trace has
  a 1 mV bar and is not a calibrated ECG.
- If updates stop for 1.5 s, everything is cleared and the page says nothing is current.
- The data source ("simulator" or "instrument") is what the instrument protocol declared.
- "Observed changes" lists only what this browser saw; the recording on the target is the record.

Checked with [`tests/integration/dashboard_e2e.py`](../tests/integration/dashboard_e2e.py), including
automated accessibility rules (axe-core) in light, dark and unavailable states, and an automated pass with
the keyboard only (every control reachable with a visible focus ring; a fault triggered with Enter keeps
focus). Manual screen reader testing and a manual keyboard review have not been done.
