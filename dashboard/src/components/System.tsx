import { type Entry } from "../useEvents";
import { Status } from "./Status";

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
