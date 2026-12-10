import { useEffect, useRef, useState } from "react";
import { ApiError, type Fault, type Service, type Session, type Snapshot } from "../api";
import { CLOUD } from "../config";
import { processName } from "../instruments";
import { formatMs } from "../useEvents";
import type { SendFault } from "../useLive";
import { Status } from "./Status";

const LOAD_SECONDS = 20;
/** How long a row stays marked after its process was restarted. */
const RESTARTED_MS = 6000;

/** Instruments first: they are what a demonstration breaks. Then the driver they need, then the rest. */
const ORDER = ["ecg", "spo2", "accel", "usbserial", "recorder", "gateway"];
/** What can be done to each process. A driver sends no heartbeats, so a frozen one would go unseen. */
const ACTIONS: Record<string, { kill: boolean; freeze: boolean }> = {
  ecg: { kill: true, freeze: true },
  spo2: { kill: true, freeze: true },
  accel: { kill: true, freeze: true },
  usbserial: { kill: true, freeze: false },
};

const rank = (name: string) => {
  const i = ORDER.indexOf(name);
  return i < 0 ? ORDER.length : i;
};

function explain(error: unknown): string {
  if (!(error instanceof ApiError)) return "The gateway did not answer. Check the connection and try again.";
  if (error.status === 409) return "That process is not running right now, or a load test or network restart is already active.";
  if (error.status === 429) return "Too many requests. Wait a moment and try again.";
  if (error.status === 401 || error.status === 403) return "This session is not allowed to do that. Sign in again.";
  if (error.status === 503 || error.status === 504) return "The gateway did not answer. Wait for the connection and try again.";
  return `The request failed (code ${error.status}).`;
}

/** An empty action cell: a dash on screen, words for a screen reader. */
const Unavailable = () => <span className="caption"><span aria-hidden="true">—</span><span className="hidden">Not available</span></span>;

function details(s: Service): string {
  const restarts = s.restarts === 1 ? "1 restart" : `${s.restarts} restarts`;
  const recovery = s.last_recovery_ms === null ? "" : ` · last recovery ${formatMs(s.last_recovery_ms)}`;
  return `Priority ${s.priority} · ${restarts}${recovery}`;
}

/** Processes whose restart count went up in the last RESTARTED_MS, as seen by this browser. */
function useRestarted(services: Service[] | undefined): Set<string> {
  const counts = useRef(new Map<string, number>());
  const [marks, setMarks] = useState<Record<string, number>>({});

  useEffect(() => {
    if (!services) return;
    const now = performance.now();
    const fresh: Record<string, number> = {};
    for (const s of services) {
      const old = counts.current.get(s.name);
      counts.current.set(s.name, s.restarts);
      if (old !== undefined && s.restarts > old) fresh[s.name] = now;
    }
    if (Object.keys(fresh).length) {
      setMarks((kept) => Object.fromEntries(
        Object.entries({ ...kept, ...fresh }).filter(([, at]) => now - at < RESTARTED_MS)));
    }
  }, [services]);

  // Snapshots arrive several times a second, so the marks expire on the next render after RESTARTED_MS.
  const now = performance.now();
  return new Set(Object.entries(marks).filter(([, at]) => now - at < RESTARTED_MS).map(([name]) => name));
}

/**
 * Every supervised process with its state, and, when the supervisor allows it, the buttons that break it: a fault
 * and its effect (state, restart count, recovery time) show on the same row. Faults are offered on the gateway's
 * page to an operator, and on the web to any viewer when the bridge passes commands on.
 */
export function Processes({ session, snapshot, sendFault }:
  { session: Session; snapshot: Snapshot | null; sendFault: SendFault }) {
  const [pending, setPending] = useState(false);
  const [message, setMessage] = useState("");
  const [asking, setAsking] = useState(false);
  const dialog = useRef<HTMLDialogElement>(null);
  useEffect(() => { if (asking) dialog.current?.showModal(); }, [asking]);

  const supervisor = snapshot?.supervisor;
  const services = supervisor?.up ? [...snapshot!.services].sort((a, b) => rank(a.name) - rank(b.name)) : undefined;
  const restarted = useRestarted(supervisor?.up ? snapshot!.services : undefined);
  const faults = (CLOUD || session.role === "operator") && !!supervisor?.up && supervisor.fault_injection;

  // aria-disabled instead of disabled: the button keeps keyboard focus while it cannot be used.
  const run = async (blocked: boolean, fault: Fault, done: string) => {
    if (blocked) return;
    setPending(true);
    setMessage("");
    try {
      await sendFault(fault);
      setMessage(`${done} ${new Date().toLocaleTimeString(undefined, { hour12: false })}.`);
    } catch (error) {
      setMessage(explain(error));
    } finally {
      setPending(false);
    }
  };

  const load = supervisor?.up ? Math.ceil(supervisor.load_remaining_ms / 1000) : 0;
  return (
    <section className="panel faults">
      <header>
        <h2>Processes</h2>
        {snapshot && !supervisor?.up && <Status tone="bad">Supervisor unreachable</Status>}
      </header>
      {faults && (
        <p className="caption">Break a process: the supervisor brings it back while the rest keep running.</p>
      )}
      {services?.length ? (
        <div className="scroll">
          <table className="processes">
            <thead>
              <tr>
                <th scope="col">Process</th>
                <th scope="col">State</th>
                {faults && <><th scope="col">Crash</th><th scope="col">Hang</th></>}
              </tr>
            </thead>
            <tbody>
              {services.map((s) => {
                const can = ACTIONS[s.name];
                const name = processName(s.name);
                const blocked = pending || s.state !== "healthy";
                return (
                  <tr key={s.name} data-restarted={restarted.has(s.name)}>
                    <th scope="row">
                      <span className="name">{name}</span>
                      {restarted.has(s.name) && <span className="tag">restarted</span>}
                      <span className="caption">{details(s)}</span>
                    </th>
                    <td>
                      <Status tone={s.state === "healthy" ? "ok" : s.state === "down" ? "bad" : "wait"}>{s.state}</Status>
                    </td>
                    {faults && (
                      <>
                        <td>
                          {can?.kill ? (
                            <button type="button" aria-disabled={blocked}
                              onClick={() => run(blocked, { action: "kill", service: s.name }, `Killed the ${name} at`)}>
                              Kill<span className="hidden"> the {name}</span>
                            </button>
                          ) : <Unavailable />}
                        </td>
                        <td>
                          {can?.freeze ? (
                            <button type="button" aria-disabled={blocked}
                              onClick={() => run(blocked, { action: "freeze", service: s.name }, `Froze the ${name} at`)}>
                              Freeze<span className="hidden"> the {name}</span>
                            </button>
                          ) : <Unavailable />}
                        </td>
                      </>
                    )}
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      ) : (
        <p className="caption">
          {!snapshot ? "Shown once the gateway answers." : "Process status is not available."}
        </p>
      )}
      {faults && (
        <>
          <div className="actions">
            <button type="button" aria-disabled={pending || load > 0}
              onClick={() => run(pending || load > 0, { action: "load", seconds: LOAD_SECONDS }, "CPU load started at")}>
              {load > 0 ? `CPU load running, ${load} s left` : `Load every CPU core for ${LOAD_SECONDS} s`}
            </button>
            <button type="button" className="destructive" aria-disabled={pending}
              onClick={() => { if (!pending) setAsking(true); }}>
              Restart the network stack
            </button>
          </div>
          <p className="message" role="status">{message}</p>
          <dialog ref={dialog} aria-labelledby="network-title" onClose={() => setAsking(false)}>
            <h3 id="network-title">Restart the network stack?</h3>
            <p>The gateway kills its network stack and Wi-Fi driver, waits 5 s and starts them again. USB
              instruments keep recording; the motion sensor and this page lose their connection for about 30 s.</p>
            <p>If the network has not come back within 2 minutes, the gateway reboots.</p>
            <div className="actions">
              <button type="button" autoFocus onClick={() => dialog.current?.close()}>Cancel</button>
              <button type="button" className="destructive" onClick={() => {
                dialog.current?.close();
                void run(false, { action: "network" }, "Network stack restart started at");
              }}>Restart the network</button>
            </div>
          </dialog>
        </>
      )}
    </section>
  );
}
