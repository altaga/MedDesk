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

- A stream that is not current shows no number and says so, with a shape and words, not colour alone.
- If updates stop for 1.5 s, everything is cleared and the page says nothing is current.
- The data source ("simulator" or "instrument") is what the instrument protocol declared.
- "Observed changes" lists only what this browser saw; the recording on the target is the record.

Checked with [`tests/integration/dashboard_e2e.py`](../tests/integration/dashboard_e2e.py), including
automated accessibility rules (axe-core) in light, dark and unavailable states. Manual screen reader and
keyboard testing has not been done.
