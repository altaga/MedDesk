import type { Snapshot } from "../api";
import { CLOUD } from "../config";
import { conditionOf, CONDITIONS, INSTRUMENTS, isFault } from "../instruments";
import type { Link } from "../useLive";
import { Status } from "./Status";

const list = (names: string[]) => new Intl.ListFormat("en").format(names);

function headline(snapshot: Snapshot | null, link: Link): { tone: "ok" | "bad" | "wait"; text: string } {
  if (link === "lost") return { tone: "bad", text: "Nothing on screen is current" };
  // The web view waits for the gateway to pick up its request (it asks every 10 s), then for a direct link.
  if (!snapshot) return { tone: "wait", text: CLOUD ? "Connecting to the gateway. This can take up to 30 s…" : "Waiting for the gateway…" };
  const states = INSTRUMENTS.map((i) => ({ label: i.label, condition: conditionOf(snapshot, i) }));
  const rest = states.filter((s) => s.condition !== "ok");
  if (!rest.length) return { tone: "ok", text: "All instruments are OK" };
  const fine = states.filter((s) => s.condition === "ok").map((s) => s.label);
  const said = rest.map((s) => `${s.label}: ${CONDITIONS[s.condition].word.toLowerCase()}`).join(" · ");
  return {
    tone: rest.some((s) => isFault(s.condition)) ? "bad" : "wait",
    text: fine.length ? `${said}. ${list(fine)} OK.` : said,
  };
}

/** The one-glance answer to "did one failure take the rest with it?". */
export function Overview({ snapshot, link }: { snapshot: Snapshot | null; link: Link }) {
  const summary = headline(snapshot, link);
  const fine = INSTRUMENTS.filter((i) => conditionOf(snapshot, i) === "ok").length;
  const services = snapshot?.supervisor.up ? snapshot.services : null;
  const recorder = snapshot?.recorder;

  return (
    <section className="overview" aria-label="Summary" data-tone={summary.tone}>
      <p className="headline" role="status"><Status tone={summary.tone}>{summary.text}</Status></p>
      <dl className="facts">
        <div><dt>Instruments OK</dt><dd>{snapshot ? `${fine} of ${INSTRUMENTS.length}` : "—"}</dd></div>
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
