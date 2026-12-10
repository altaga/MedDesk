import { useEffect, useRef, useState } from "react";
import type { Snapshot } from "../api";
import type { Link } from "../useLive";

const KEEP = 60;

interface Entry { seq: number; at: number; text: string }

/** Words that mark a failure or a recovery, to colour the line. The words stay: colour is never alone. */
const BAD = /exited|kill|freeze|no heartbeat|crash looping|is down|failed|rebooting|not restored/;
const GOOD = /healthy|running again|back after|cancelled/;

const clock = (at: number) =>
  new Date(at).toLocaleTimeString(undefined, { hour12: false }) + "." + String(at % 1000).padStart(3, "0");

/**
 * What the supervisor did, as it logged it: processes started, a death the kernel reported, the first
 * heartbeat of a replacement, the steps of a network restart. Lines are kept across reconnections, so a
 * network restart can be read once the page is back.
 */
export function SupervisorLog({ snapshot, link }: { snapshot: Snapshot | null; link: Link }) {
  const [entries, setEntries] = useState<Entry[]>([]);
  const box = useRef<HTMLDivElement>(null);
  // The newest line stays in view, as in a terminal, unless the reader has scrolled up to read older ones.
  const pinned = useRef(true);
  const shown = entries.length > 0;
  const log = snapshot?.log;

  useEffect(() => {
    if (!log?.length) return;
    setEntries((kept) => {
      const last = kept.at(-1)?.seq ?? 0;
      // A lower number than the last one kept means the supervisor itself started again.
      const base = log[log.length - 1].seq < last ? [] : kept;
      const top = base.at(-1)?.seq ?? 0;
      const now = Date.now();
      const fresh = log.filter((l) => l.seq > top).map((l) => ({ seq: l.seq, at: Math.round(now - l.ago_ms), text: l.text }));
      return fresh.length || base !== kept ? [...base, ...fresh].slice(-KEEP) : kept;
    });
  }, [log]);

  useEffect(() => {
    const el = box.current;
    if (el && pinned.current) el.scrollTop = el.scrollHeight;
  }, [entries]);

  // A box that changes size (a narrower window, a taller column) keeps showing the newest line.
  useEffect(() => {
    const el = box.current;
    if (!el) return;
    const observer = new ResizeObserver(() => { if (pinned.current) el.scrollTop = el.scrollHeight; });
    observer.observe(el);
    return () => observer.disconnect();
  }, [shown]);

  const onScroll = () => {
    const el = box.current;
    if (el) pinned.current = el.scrollHeight - el.scrollTop - el.clientHeight < 4;
  };

  return (
    <section className="panel supervisor">
      <header>
        <h2>Supervisor log</h2>
        <span className="source">{link === "live" ? "live from the gateway" : "not current"}</span>
      </header>
      <p className="caption">
        How the system recovers, as the supervisor logs it. On QNX the USB driver and the network stack are ordinary
        processes, so they restart without a reboot.
      </p>
      {shown ? (
        // The log role sits on the scrolling box; the lines inside stay a list.
        <div className="terminal" ref={box} role="log" aria-label="Supervisor log, oldest first" tabIndex={0}
          onScroll={onScroll}>
          <ol>
            {entries.map((e) => (
              <li key={e.seq} data-tone={BAD.test(e.text) ? "bad" : GOOD.test(e.text) ? "ok" : undefined}>
                <time dateTime={new Date(e.at).toISOString()}>{clock(e.at)}</time> {e.text}
              </li>
            ))}
          </ol>
        </div>
      ) : (
        <p className="caption">{link === "live" ? "Nothing logged yet." : "Waiting for the gateway."}</p>
      )}
    </section>
  );
}
