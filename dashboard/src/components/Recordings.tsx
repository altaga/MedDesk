import { useEffect, useRef, useState } from "react";
import { ApiError, recordingCommand, type RecordingCommand, type RecordingFile, type Session, type Snapshot } from "../api";
import { CLOUD } from "../config";
import { Status } from "./Status";

const started = (r: RecordingFile) => new Date(r.started * 1000).toLocaleString(undefined,
  { month: "short", day: "numeric", hour: "2-digit", minute: "2-digit", second: "2-digit", hour12: false });

function length(seconds: number): string {
  if (seconds < 60) return `${seconds} s`;
  if (seconds < 3600) return `${Math.floor(seconds / 60)} min ${seconds % 60} s`;
  return `${Math.floor(seconds / 3600)} h ${Math.floor((seconds % 3600) / 60)} min`;
}

function size(bytes: number): string {
  if (bytes >= 1e9) return `${(bytes / 1e9).toFixed(1)} GB`;
  if (bytes >= 1e6) return `${(bytes / 1e6).toFixed(1)} MB`;
  return `${Math.ceil(bytes / 1e3)} KB`;
}

function explain(error: unknown): string {
  if (!(error instanceof ApiError)) return "The gateway did not answer. Check the connection and try again.";
  if (error.status === 404) return "That recording is no longer there.";
  if (error.status === 409) return "The recorder is still busy with that. Try again in a moment.";
  if (error.status === 503) return "The recorder is not answering. Try again in a moment.";
  if (error.status === 429) return "Too many requests. Wait a moment and try again.";
  if (error.status === 401 || error.status === 403) return "This session is not allowed to do that. Sign in again.";
  return `The request failed (code ${error.status}).`;
}

/** Recording happens only when the operator asks for it, on the gateway's own page. */
export function Recordings({ session, snapshot }: { session: Session; snapshot: Snapshot | null }) {
  const [pending, setPending] = useState(false);
  const [message, setMessage] = useState("");
  const [doomed, setDoomed] = useState<RecordingFile | null>(null);
  const dialog = useRef<HTMLDialogElement>(null);
  const heading = useRef<HTMLHeadingElement>(null);

  useEffect(() => { if (doomed) dialog.current?.showModal(); }, [doomed]);

  const recorder = snapshot?.recorder.up ? snapshot.recorder : null;
  const list = recorder ? snapshot?.recordings : undefined;
  const control = !CLOUD && session.role === "operator";

  const send = async (command: RecordingCommand) => {
    if (pending) return;
    setPending(true);
    setMessage("");
    try {
      await recordingCommand(session, command);
    } catch (error) {
      setMessage(explain(error));
    } finally {
      setPending(false);
    }
  };

  const remove = async (id: string) => {
    dialog.current?.close();
    heading.current?.focus();       // the row and its button are about to disappear
    await send({ action: "delete", id });
  };

  return (
    <section className="panel recordings">
      <header>
        <h2 ref={heading} tabIndex={-1}>Recordings</h2>
        {!snapshot ? null
          : !recorder ? <Status tone="bad">Recorder unreachable</Status>
          : !recorder.recording ? <Status tone="wait">Not recording</Status>
          : recorder.saving ? <Status tone="ok">Recording</Status>
          : <Status tone="bad">Recording, nothing saved recently</Status>}
      </header>
      {control ? (
        // aria-disabled instead of disabled: the button keeps keyboard focus while it cannot be used.
        <button type="button" className={recorder?.recording ? undefined : "primary"} aria-disabled={pending || !recorder}
          onClick={() => { if (recorder) void send({ action: recorder.recording ? "stop" : "start" }); }}>
          {recorder?.recording ? "Stop recording" : "Start recording"}
        </button>
      ) : (
        <p className="caption">
          {CLOUD ? "Started and stopped on the gateway's own page. Listed here as they are stored on the gateway."
            : "Only the operator can start, stop or delete recordings."}
        </p>
      )}
      <p className="message" role="status">{message}</p>

      {list?.items.length ? (
        <div className="recording-list" role="region" aria-label="Recordings, newest first" tabIndex={0}>
          <ol>
            {list.items.map((r) => (
              <li key={r.id}>
                <time dateTime={new Date(r.started * 1000).toISOString()}>{started(r)}</time>
                <span className="caption">
                  {length(r.seconds)} · {size(r.bytes)}{r.active ? " · recording now" : ""}
                </span>
                {control && !r.active && (
                  <button type="button" onClick={() => setDoomed(r)}>
                    Delete<span className="hidden"> the recording of {started(r)}</span>
                  </button>
                )}
              </li>
            ))}
          </ol>
        </div>
      ) : <p className="caption">
        {list ? "There are no recordings yet." : !snapshot ? "Shown once the gateway answers." : "The list is not available."}
      </p>}
      {list && list.total > list.items.length && (
        <p className="caption">Showing the newest {list.items.length} of {list.total.toLocaleString()}.</p>
      )}

      {/* On the web the caption above already says where recordings are kept. */}
      {(!CLOUD || recorder) && (
        <p className="caption">
          {!CLOUD && "Stored on the gateway itself. "}
          {recorder && `Records saved ${recorder.saved.toLocaleString()}, dropped ${recorder.dropped.toLocaleString()}.`}
        </p>
      )}

      {control && (
        <dialog ref={dialog} aria-labelledby="delete-title" onClose={() => setDoomed(null)}>
          {doomed && (
            <>
              <h3 id="delete-title">Delete this recording?</h3>
              <p>{started(doomed)}, {length(doomed.seconds)}, {size(doomed.bytes)}.</p>
              <p>It is removed from the gateway and cannot be recovered.</p>
              <div className="actions">
                <button type="button" autoFocus onClick={() => dialog.current?.close()}>Keep it</button>
                <button type="button" className="destructive" onClick={() => void remove(doomed.id)}>Delete recording</button>
              </div>
            </>
          )}
        </dialog>
      )}
    </section>
  );
}
