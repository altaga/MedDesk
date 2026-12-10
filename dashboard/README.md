> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Dashboard

Live view of the three instruments, the processes, the local recording and (for operators, when enabled)
fault injection. React and TypeScript; it reads data only from the gateway API and holds no token in
browser storage.

```sh
npm install
npm run build        # type check and build into dist/, which the gateway serves
npm run dev          # development server; needs an SSH tunnel to a running gateway on port 8080
```

The same app is also published on the web as a read-only view that connects to the gateway (`api/`, `vercel.json`, built with
`VITE_CLOUD=1`): see [decision 0007](../docs/decisions/0007-cloud-view.md).

Behaviour that matters:

- Each instrument shows one state: No device, No sensor, Standby, Bad signal or OK (the ECG also No cable). One summary line
  names every instrument that is not OK, so it is visible at a glance whether one failure took the others.
- A stream that is not current shows no number and says so, with a shape and words, not colour alone,
  and counts how long it has been that way.
- Each stream shows the state, restarts and last recovery time of the adapter process that owns it.
- Heart rate and SpO₂ have a 2 minute trend of what this browser saw; gaps stay gaps. The ECG trace has
  a scale bar in mV and is not a calibrated ECG.
- If updates stop for 1.5 s, everything is cleared and the page says nothing is current.
- The data source ("simulator" or "instrument") is what the instrument protocol declared.
- The gateway records only on request. The operator starts, stops and deletes recordings (delete asks
  first) on the gateway's own page; viewers and the web view only see the list.
- "Observed changes" lists only what this browser saw; a recording on the target is the record.
- "Supervisor log" shows, as a terminal, the supervisor's newest lines: what it did to recover from a fault. It is
  kept across reconnections, so a network restart can be read once the page is back. The web view shows it too.
- With fault injection on, the operator's page can kill or freeze an adapter and kill the USB serial driver from that
  process's row in "Processes", load the CPU and restart the network stack (it asks first; the page loses its
  connection for about 30 s). A process the supervisor has just restarted is marked "restarted" for a few seconds. The web view shows the
  same buttons to any signed-in viewer; the command goes to the gateway on the data channel (see
  [decision 0007](../docs/decisions/0007-cloud-view.md)).

Checked with [`tests/integration/dashboard_e2e.py`](../tests/integration/dashboard_e2e.py), including
automated accessibility rules (axe-core) in light, dark and unavailable states, and an automated pass with
the keyboard only (every control reachable with a visible focus ring; a fault triggered with Enter keeps
focus). Manual screen reader testing and a manual keyboard review have not been done.
