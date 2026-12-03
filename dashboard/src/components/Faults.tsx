import { useState } from "react";
import { ApiError, injectFault, type Fault, type Session, type Snapshot } from "../api";
import { INSTRUMENTS } from "../instruments";

const LOAD_SECONDS = 20;

function explain(error: unknown): string {
  if (!(error instanceof ApiError)) return "The gateway did not answer. Check the connection and try again.";
  if (error.status === 409) return "That process is not running right now, or a load test is already active.";
  if (error.status === 429) return "Too many requests. Wait a moment and try again.";
  if (error.status === 401 || error.status === 403) return "This session is not allowed to do that. Sign in again.";
  return `The request failed (code ${error.status}).`;
}

/** These buttons act on the real processes. They appear only when the supervisor was started to allow it. */
export function Faults({ session, snapshot }: { session: Session; snapshot: Snapshot | null }) {
  const [pending, setPending] = useState(false);
  const [message, setMessage] = useState("");
  const supervisor = snapshot?.supervisor;
  if (session.role !== "operator" || !supervisor?.up || !supervisor.fault_injection) return null;

  const running = (name: string) => snapshot?.services.find((s) => s.name === name)?.state === "healthy";

  // aria-disabled instead of disabled: the button keeps keyboard focus while it cannot be used.
  const run = async (blocked: boolean, fault: Fault, done: string) => {
    if (blocked) return;
    setPending(true);
    setMessage("");
    try {
      await injectFault(session, fault);
      setMessage(`${done} ${new Date().toLocaleTimeString(undefined, { hour12: false })}`);
    } catch (error) {
      setMessage(explain(error));
    } finally {
      setPending(false);
    }
  };

  const load = Math.ceil(supervisor.load_remaining_ms / 1000);
  return (
    <section className="panel faults">
      <header><h2>Fault injection</h2></header>
      <p className="caption">Acts on the real processes. Watch the other streams while the supervisor detects the fault and recovers.</p>
      <table>
        <thead><tr><th scope="col">Adapter</th><th scope="col">Crash</th><th scope="col">Hang</th></tr></thead>
        <tbody>
          {INSTRUMENTS.map((i) => (
            <tr key={i.id}>
              <th scope="row">{i.label}</th>
              <td>
                <button type="button" aria-disabled={pending || !running(i.service)}
                  onClick={() => run(pending || !running(i.service), { action: "kill", service: i.service },
                    `Killed the ${i.label} adapter at`)}>
                  Kill<span className="hidden"> the {i.label} adapter</span>
                </button>
              </td>
              <td>
                <button type="button" aria-disabled={pending || !running(i.service)}
                  onClick={() => run(pending || !running(i.service), { action: "freeze", service: i.service },
                    `Froze the ${i.label} adapter at`)}>
                  Freeze<span className="hidden"> the {i.label} adapter</span>
                </button>
              </td>
            </tr>
          ))}
        </tbody>
      </table>
      <button type="button" aria-disabled={pending || load > 0}
        onClick={() => run(pending || load > 0, { action: "load", seconds: LOAD_SECONDS }, "CPU load started at")}>
        {load > 0 ? `CPU load running, ${load} s left` : `Load every CPU core for ${LOAD_SECONDS} s`}
      </button>
      <p className="message" role="status">{message}</p>
    </section>
  );
}
