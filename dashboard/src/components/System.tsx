import type { Snapshot } from "../api";
import { processName } from "../instruments";
import { formatMs, type Entry } from "../useEvents";
import { Status } from "./Status";

export function Processes({ snapshot }: { snapshot: Snapshot | null }) {
  return (
    <section className="panel">
      <header>
        <h2>Processes</h2>
        {snapshot && !snapshot.supervisor.up && <Status tone="bad">Supervisor unreachable</Status>}
      </header>
      {snapshot?.services.length ? (
        <div className="scroll">
          <table className="processes">
            <thead>
              <tr>
                <th scope="col">Process</th><th scope="col">State</th><th scope="col">Priority</th>
                <th scope="col">Restarts</th><th scope="col">Last recovery</th>
              </tr>
            </thead>
            <tbody>
              {snapshot.services.map((s) => (
                <tr key={s.name}>
                  <th scope="row">{processName(s.name)}</th>
                  <td><Status tone={s.state === "healthy" ? "ok" : s.state === "down" ? "bad" : "wait"}>{s.state}</Status></td>
                  <td>{s.priority}</td>
                  <td>{s.restarts}</td>
                  <td>{s.last_recovery_ms === null ? "—" : formatMs(s.last_recovery_ms)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      ) : <p className="caption">Process status is not available.</p>}
    </section>
  );
}

export function Events({ entries }: { entries: Entry[] }) {
  return (
    <section className="panel">
      <header><h2>Observed changes</h2></header>
      {entries.length ? (
        <ol className="events">
          {entries.map((e) => (
            <li key={e.id}><time>{e.time}</time><Status tone={e.tone}>{e.text}</Status></li>
          ))}
        </ol>
      ) : <p className="caption">Nothing has changed since this page was opened.</p>}
    </section>
  );
}
