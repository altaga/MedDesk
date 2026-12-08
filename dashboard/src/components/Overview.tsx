import type { Snapshot } from "../api";
import { instrumentState, INSTRUMENTS } from "../instruments";
import type { Link } from "../useLive";
import { Status } from "./Status";

const list = (names: string[]) => new Intl.ListFormat("en").format(names);

function headline(snapshot: Snapshot | null, link: Link): { tone: "ok" | "bad" | "wait"; text: string } {
  if (link === "lost") return { tone: "bad", text: "Nothing on screen is current" };
  if (!snapshot) return { tone: "wait", text: "Waiting for the gateway…" };
  const states = INSTRUMENTS.map((i) => ({ label: i.label, state: instrumentState(snapshot, i) }));
  const on = states.filter((s) => s.state === "receiving").map((s) => s.label);
  const off = states.filter((s) => s.state !== "receiving").map((s) => s.label);
  if (!off.length) return { tone: "ok", text: "All streams are receiving" };
  if (!on.length) {
    return states.every((s) => s.state === "no-data")
      ? { tone: "wait", text: "Waiting for instrument data…" }
      : { tone: "bad", text: "No stream is receiving" };
  }
  return { tone: "bad", text: `${list(off)} not receiving. ${list(on)} still receiving.` };
}

/** The one-glance answer to "did one failure take the rest with it?". */
export function Overview({ snapshot, link }: { snapshot: Snapshot | null; link: Link }) {
  const summary = headline(snapshot, link);
  const receiving = INSTRUMENTS.filter((i) => instrumentState(snapshot, i) === "receiving").length;
  const services = snapshot?.supervisor.up ? snapshot.services : null;
  const recorder = snapshot?.recorder;

  return (
    <section className="overview" aria-label="Summary" data-tone={summary.tone}>
      <p className="headline" role="status"><Status tone={summary.tone}>{summary.text}</Status></p>
      <dl className="facts">
        <div><dt>Streams receiving</dt><dd>{snapshot ? `${receiving} of ${INSTRUMENTS.length}` : "—"}</dd></div>
        <div>
          <dt>Processes healthy</dt>
          <dd>{services ? `${services.filter((s) => s.state === "healthy").length} of ${services.length}` : "—"}</dd>
        </div>
        <div>
          <dt>Process restarts</dt>
          <dd>{services ? services.reduce((sum, s) => sum + s.restarts, 0) : "—"}</dd>
        </div>
        <div><dt>Local recording</dt><dd>
          {!recorder ? "—" : !recorder.up ? "Unreachable" : !recorder.recording ? "Off" : recorder.saving ? "Recording" : "Not saving"}
        </dd></div>
      </dl>
    </section>
  );
}
